# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
"""In-memory network trials for editor_local. All operations run under the store lock."""
import copy
from ipaddress import IPv4Address, IPv4Network
import json
import math
from pathlib import Path
import re
import time

FIXTURE = json.loads((Path(__file__).parent / 'editor_local/network-scenarios.json').read_text(encoding='utf-8'))
BASE_MAC = bytes.fromhex('02 42 00 0A 1A 2B')  # Synthetic chip identity, independent of the active interface.
SCENARIOS = FIXTURE['scenarios']
IP_FIELDS = ('address', 'netmask', 'gateway', 'dns1', 'dns2')
UPLINKS = ('wifi', 'ethernet')
TRIAL_SECONDS = 180


class NetworkError(ValueError):
    def __init__(self, code, field=None, status=400):
        super().__init__(code)
        self.status = status
        self.data = {'ok': False, 'error': code}
        if field:
            self.data['field'] = field


def seed_network(settings, wired, scenario):
    preset = SCENARIOS[scenario]
    setup = preset.get('setup', False)
    settings['mdns_hostname'] = 'betta-' + BASE_MAC[-3:].hex()
    settings['wifi'] = dict(ssid='' if setup else FIXTURE['scan'][0]['ssid'], country_code='US', bssid='',
                            password_set=not setup, ap=dict(policy='always' if preset.get('always') else 'auto',
                                                            password_set=False))
    if setup:
        settings['ha'] = dict(configured=False, setup_complete=False)
    if wired:
        settings['ethernet'] = {}
    for name in UPLINKS:
        if name in settings:
            profile = dict.fromkeys(IP_FIELDS, '')
            profile.update(enabled=preset.get('uplinks', True), mode='dhcp')
            if preset.get('static'):
                profile.update(FIXTURE[name]['static'], mode='static')
            settings[name]['ipv4'] = profile


def check_fields(value, allowed, path):
    if not isinstance(value, dict):
        raise NetworkError('invalid_type', path)
    if value.keys() - allowed:
        raise NetworkError('unknown_field', path)


def check_profile(profile, path):
    if type(profile['enabled']) is not bool:
        raise NetworkError('invalid_type', path + '.enabled')
    if profile['mode'] not in ('dhcp', 'static'):
        raise NetworkError('invalid_mode', path + '.mode')
    for key in IP_FIELDS:
        text = profile[key]
        if text == '':
            continue
        try:
            if not isinstance(text, str):
                raise ValueError
            ip = IPv4Address(text)
            if key == 'netmask':
                subnet = IPv4Network('0.0.0.0/' + text)
                if subnet.netmask != ip or not 1 <= subnet.prefixlen <= 30:
                    raise ValueError
            elif ip.packed[0] in (0, 127) or ip.packed[0] >= 224:
                raise ValueError
        except ValueError:
            raise NetworkError('invalid_netmask' if key == 'netmask' else 'invalid_ipv4', path + '.' + key) from None
    if not profile['enabled'] or profile['mode'] == 'dhcp':
        return
    if not profile['netmask']:
        raise NetworkError('invalid_netmask', path + '.netmask')
    if not profile['address']:
        raise NetworkError('invalid_host', path + '.address')
    subnet = IPv4Network((profile['address'], profile['netmask']), strict=False)
    reserved = (subnet.network_address, subnet.broadcast_address)
    address = IPv4Address(profile['address'])
    if address in reserved:
        raise NetworkError('invalid_host', path + '.address')
    if profile['gateway']:
        gateway = IPv4Address(profile['gateway'])
        if gateway not in subnet or gateway == address or gateway in reserved:
            raise NetworkError('invalid_gateway', path + '.gateway')
    for key in ('dns1', 'dns2'):
        if profile[key] and IPv4Address(profile[key]) in reserved:
            raise NetworkError('invalid_host', path + '.' + key)


def set_password(target, fields, path):
    # The simulator never authenticates. Only the presence bit survives the request.
    if 'password' not in fields:
        return
    value = fields['password']
    station = path == 'wifi'
    if not isinstance(value, str) or 'clear_password' in fields or not (
            re.fullmatch(r'[ -~]{8,63}', value) or station and (not value or re.fullmatch(r'[a-fA-F0-9]{64}', value))):
        raise NetworkError('invalid_password', path + '.password')
    target['password_set'] = bool(value)


def update_wifi(wifi, fields):
    check_fields(fields, {'ssid', 'country_code', 'bssid', 'password', 'ipv4', 'ap'}, 'wifi')
    for key in ('ssid', 'country_code', 'bssid'):
        if key in fields:
            text = fields[key]
            if key == 'bssid' and text is None:
                text = ''
            if not isinstance(text, str) or '\0' in text:
                raise NetworkError('invalid_type', 'wifi.' + key)
            if key == 'ssid' and len(text.encode('utf-8')) > 32:
                raise NetworkError('invalid_ssid', 'wifi.ssid')
            if key == 'country_code' and not re.fullmatch('[A-Za-z]{2}', text):
                raise NetworkError('invalid_country', 'wifi.country_code')
            if key == 'bssid' and text and not re.fullmatch(r'(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}', text):
                raise NetworkError('invalid_bssid', 'wifi.bssid')
            wifi[key] = text if key == 'ssid' else text.upper()
    set_password(wifi, fields, 'wifi')
    if not wifi['ssid']:
        wifi.update(password_set=False, bssid='')
    ap = fields.get('ap', {})
    check_fields(ap, {'policy', 'password', 'clear_password'}, 'wifi.ap')
    if 'policy' in ap:
        if ap['policy'] not in ('auto', 'always'):
            raise NetworkError('invalid_mode', 'wifi.ap.policy')
        wifi['ap']['policy'] = ap['policy']
    if 'clear_password' in ap:
        if ap['clear_password'] is not True:
            raise NetworkError('invalid_type', 'wifi.ap.clear_password')
        wifi['ap']['password_set'] = False
    set_password(wifi['ap'], ap, 'wifi.ap')


def effective_profile(profile):
    if not profile['enabled']:
        return None
    return profile['mode'] if profile['mode'] == 'dhcp' else profile


def ap_address(profiles):
    subnets = [IPv4Network((p['address'], p['netmask']), strict=False) for p in profiles if p.get('address')]
    for address in FIXTURE['ap']['addresses']:
        if not any(net.overlaps(IPv4Network(address + '/24', strict=False)) for net in subnets):
            return address
    raise NetworkError('ap_subnet_conflict', 'wifi.ap.policy')


def configured_uplinks(config):
    return {name for name in UPLINKS if name in config and config[name]['ipv4']['enabled']
            and (name != 'wifi' or config['wifi']['ssid'].strip())}


def apply_patch(saved, candidate, body):
    """Merge partial writes, retaining hidden static fields and ignoring runtime-only state."""
    changes = set()
    static = []
    if 'ethernet' in body:
        if 'ethernet' not in saved:
            raise NetworkError('unsupported', 'ethernet.ipv4')
        check_fields(body['ethernet'], {'ipv4'}, 'ethernet')
        if 'ipv4' not in body['ethernet']:
            raise NetworkError('unknown_field', 'ethernet.ipv4')
    if 'wifi' in body:
        fields = body['wifi']
        before, after = saved['wifi'], candidate['wifi']
        update_wifi(after, fields)
        if before['ap'] != after['ap'] or 'password' in fields.get('ap', {}):
            changes.add('ap')
        enabled = fields.get('ipv4', {})
        if not isinstance(enabled, dict):
            raise NetworkError('invalid_type', 'wifi.ipv4')
        if before['country_code'] != after['country_code'] or (
                enabled.get('enabled', after['ipv4']['enabled']) and
                ('password' in fields or any(before[k] != after[k] for k in ('ssid', 'bssid')))):
            changes.add('wifi')
    for name in UPLINKS:
        if name not in saved:
            continue
        path = name + '.ipv4'
        delta = body.get(name, {}).get('ipv4', {})
        check_fields(delta, {'enabled', 'mode', *IP_FIELDS}, path)
        profile = candidate[name]['ipv4']
        profile.update(delta)
        check_profile(profile, path)
        if effective_profile(profile) != effective_profile(saved[name]['ipv4']):
            changes.add(name)
        if profile['enabled'] and profile['mode'] == 'static':
            if any(p['address'] == profile['address'] for p in static):
                raise NetworkError('duplicate_address', path + '.address')
            static.append(profile)
    ap_address(static)
    if changes and not configured_uplinks(candidate):
        field = 'ethernet.ipv4.enabled' if 'ethernet' in candidate else 'wifi.ipv4.enabled'
        raise NetworkError('no_management_path', 'wifi.ssid' if candidate['wifi']['ipv4']['enabled'] else field)
    return changes


class NetworkDemo:
    def __init__(self, scenario, manual=False):
        self.scenario, self.manual = scenario, manual
        self.reset()

    def reset(self):
        self.links = dict(wifi='up', ethernet=SCENARIOS[self.scenario].get('ethernet', 'up'))
        self.offset = 0
        self.offline = False
        self.finish('idle')

    def now(self):
        return self.offset + (0 if self.manual else time.monotonic())

    def finish(self, state, error='ESP_OK'):
        self.state, self.error = state, error
        self.candidate = self.destination = None
        self.changes = set()

    def tick(self):
        # Reconcile on every read/write, even after the last browser has closed.
        if self.candidate is None:
            return
        elapsed = self.now() - self.start
        if elapsed >= TRIAL_SECONDS:
            self.finish('rolled_back', 'ESP_ERR_TIMEOUT')
        else:
            self.state = 'pending' if elapsed < 0.4 else 'applying' if elapsed < 1 else 'awaiting_confirmation'

    def controls(self, wired):
        return dict(manual=self.manual, offline=self.offline, wifi=self.links['wifi'],
                    ethernet=self.links['ethernet'] if wired else None)

    def control(self, fields, saved):
        if len(fields) != 1:
            raise NetworkError('Expected one simulator control')
        key, value = next(iter(fields.items()))
        if key == 'advance' and type(value) is int and 1 <= value <= 3600:
            self.offset += value
        elif key in UPLINKS and key in saved and value in ('up', 'down', 'no_lease'):
            self.links[key] = value
        elif key == 'offline' and type(value) is bool:
            self.offline = value
        elif key == 'destination' and value in self.status(saved)['apply']['reconnect']:
            self.destination = value
            self.offline = False
        else:
            raise NetworkError('Invalid simulator control')
        self.tick()
        return self.controls('ethernet' in saved)

    def link(self, name, config):
        supported = name in config
        profile = config.get(name, {}).get('ipv4', {})
        enabled = profile.get('enabled', False)
        mode = profile.get('mode', 'dhcp')
        linked = enabled and self.links[name] != 'down' and (name != 'wifi' or bool(config['wifi']['ssid']))
        ready = linked and (mode == 'static' or self.links[name] != 'no_lease')
        data = (profile if mode == 'static' else FIXTURE[name]['lease']) if ready else {}
        state = ('unsupported' if not supported else 'disabled' if not enabled else 'disconnected' if not linked
                 else 'awaiting_address' if not ready else mode + '_ready')
        link = dict(state=state, mode=mode, configured_enabled=enabled, initialized=enabled, link_up=linked,
                    has_ip=ready, address_ready=ready, ip=data.get('address', ''), error='ESP_OK',
                    mac=FIXTURE[name]['mac'] if supported else '')
        link.update({key: data.get(key, '') for key in IP_FIELDS[1:]})
        if name == 'ethernet':
            link.update(enabled=supported, speed_mbps=100 if linked else 0, full_duplex=linked)
        return link

    def status(self, saved):
        self.tick()
        config = self.candidate if self.state in ('applying', 'awaiting_confirmation') else saved
        wifi = config['wifi']
        links = {name: self.link(name, config) for name in UPLINKS}
        sta = links['wifi']
        upstream = next((name for name in ('ethernet', 'wifi') if links[name]['has_ip']), 'none')
        connected = upstream != 'none'
        always = wifi['ap']['policy'] == 'always'
        ap_active = always or not connected or (self.candidate is not None and not saved['wifi']['ssid'])
        station = next((item for item in FIXTURE['scan'] if item['ssid'] == wifi['ssid']), FIXTURE['scan'][0])
        sta.update(ssid=wifi['ssid'] if sta['link_up'] else '', channel=station['channel'] if sta['link_up'] else None,
                   rssi_dbm=station['rssi'] if sta['link_up'] else None, scan_available=self.candidate is None,
                   provisioning_required=not always and not connected)
        profiles = [dict(address=link['ip'], netmask=link['netmask']) for link in links.values()]
        links['ap'] = dict(state='active' if ap_active else 'inactive', active=ap_active, policy=wifi['ap']['policy'],
                           ssid=FIXTURE['ap']['ssid'], ip=ap_address(profiles) if ap_active else '',
                           channel=(sta['channel'] or 1) if ap_active else 0, clients=int(ap_active), error='ESP_OK')
        ready = {key: link['ip'] for key, link in links.items() if link['ip']}
        uplinks = configured_uplinks(config)
        required = self.changes & uplinks
        if not required and self.changes.intersection(UPLINKS):
            required = uplinks
        if always and 'ap' in self.changes:
            required.add('ap')
        # Auto-reconnect to a changed interface unless the user picked a simulated address.
        destinations = [ip for key, ip in ready.items() if not required or key in required]
        possible = any(list(ready.values()).count(ip) == 1 and self.destination in (None, ip) for ip in destinations)
        allowed = self.state == 'awaiting_confirmation' and required <= ready.keys() and possible and not self.offline
        if self.state == 'pending':
            for key in UPLINKS:
                profile = self.candidate.get(key, {}).get('ipv4', {})
                if profile.get('enabled') and profile['mode'] == 'static':
                    ready[key] = profile['address']
        remaining = max(0, math.ceil(self.start + TRIAL_SECONDS - self.now())) if self.candidate else 0
        trial = dict(state=self.state, seconds_remaining=remaining, confirmable=allowed and remaining > 0,
                     reconnect=list(dict.fromkeys(ready.values())), error=self.error)
        return dict(connected=connected, interface=upstream, ip=links.get(upstream, {}).get('ip', ''),
                    wifi_connected=sta['has_ip'], apply=trial, **links)

    def full_settings(self, saved):
        value = copy.deepcopy(saved)
        network = value['network'] = self.status(saved)
        sta, ap = network['wifi'], network['ap']
        wifi = value['wifi']
        wifi.update(configured=bool(wifi['ssid']), connected=sta['has_ip'], setup_ap_active=ap['active'],
                    setup_ap_ssid=ap['ssid'], provisioning_required=sta['provisioning_required'],
                    scan_supported=True, scan_available=sta['scan_available'], connected_ssid=sta['ssid'],
                    connected_channel=sta['channel'], rssi_dbm=sta['rssi_dbm'],
                    connected_bssid=(wifi['bssid'] or next((item['bssid'] for item in FIXTURE['scan']
                                                            if item['ssid'] == sta['ssid']), '')) if sta['link_up'] else '')
        return value

    def scan(self, saved):
        network = self.status(saved)
        if not network['wifi']['scan_available']:
            raise NetworkError('Scan unavailable during network trial', status=409)
        return dict(items=[dict(item, connected=network['wifi']['ssid'] == item['ssid']) for item in FIXTURE['scan']])

    def write(self, saved, body, candidate, commit):
        """Only commit a sanitized full settings snapshot after successful confirmation."""
        self.tick()
        if self.offline:
            raise NetworkError('Simulated connection interrupted', status=503)
        if 'network_confirm' in body or 'network_cancel' in body:
            if len(body) != 1 or next(iter(body.values())) is not True:
                raise NetworkError('Send network_confirm or network_cancel as true by itself')
            if not self.candidate:
                raise NetworkError('No active network trial', status=409)
            if 'network_confirm' in body:
                if not self.status(saved)['apply']['confirmable']:
                    raise NetworkError('Connect to a ready management address before confirming', status=409)
                commit(self.candidate)
                self.finish('confirmed')
            else:
                self.finish('rolled_back')
        else:
            if self.candidate:
                raise NetworkError('A network trial is active', status=409)
            if 'mdns_hostname' in body:
                name = body['mdns_hostname']
                if not isinstance(name, str):
                    raise NetworkError('invalid_type', 'mdns_hostname')
                if name and not re.fullmatch(r'[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?', name):
                    raise NetworkError('invalid_hostname', 'mdns_hostname')
                candidate['mdns_hostname'] = name.lower()
            changes = apply_patch(saved, candidate, body) if body.keys() & set(UPLINKS) else set()
            if 'wifi_csi' in body:
                update = body['wifi_csi']
                if not isinstance(update, dict) or 'wifi_csi' not in saved:
                    raise NetworkError('Unsupported Wi-Fi CSI settings', 'wifi_csi')
                values = candidate['wifi_csi']
                for key in ('enabled', 'night_wake'):
                    if key in update:
                        if type(update[key]) is not bool:
                            raise NetworkError('invalid_type', f'wifi_csi.{key}')
                        values[key] = update[key]
                for key, low, high in (('sensitivity', 1, 10), ('hold_seconds', 5, 300)):
                    if key in update:
                        if type(update[key]) is not int or not low <= update[key] <= high:
                            raise NetworkError('invalid_range', f'wifi_csi.{key}')
                        values[key] = update[key]
                if not candidate['wifi']['ipv4']['enabled'] and values != saved['wifi_csi']:
                    raise NetworkError('Enable the Wi-Fi station first', 'wifi_csi')
            if not changes:
                commit(candidate)
                return None
            self.changes, self.candidate, self.start = changes, candidate, self.now()
            self.state, self.error, self.destination = 'pending', 'ESP_OK', None
        return self.status(saved)['apply']
