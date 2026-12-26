# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
"""HTTP contract checks for the offline editor. No real wait, browser, panel or external network."""
from http.client import HTTPConnection
import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from editor_local import build_server
from editor_local_network import FIXTURE, SCENARIOS

SETTINGS = '/api/settings'
STATUS = SETTINGS + '?network_only=1'
CONTROL = '/api/local/network'
CONFIRM = {'network_confirm': True}
CANCEL = {'network_cancel': True}


def static(name, address=None):
    values = dict(FIXTURE[name]['static'], mode='static')
    if address:
        values['address'] = address
    return {name: {'ipv4': values}}


class OfflineNetworkTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name) / 'local.json'
        self.server = None
        self.addCleanup(self.stop)

    def stop(self):
        if self.server:
            self.server.shutdown()
            self.thread.join()
            self.server.server_close()
            self.server = None

    def start(self, variant='panel86-v1', scenario='dhcp', *, wired=False, reset=True, manual=True):
        self.stop()
        self.csi_supported = variant in ('panels3', 'panels3-ws4')
        self.server = build_server(0, variant, state_path=self.path, reset=reset, network_scenario=scenario,
                                   panel10_ethernet=wired, manual_clock=manual, language='zh-cn')
        self.assertEqual(self.server.server_address[0], '127.0.0.1')
        self.thread = threading.Thread(target=self.server.serve_forever, args=(0.01,), daemon=True)
        self.thread.start()

    def request(self, path=SETTINGS, body=None, status=200, origin=None):
        connection = HTTPConnection('127.0.0.1', self.server.server_port, timeout=5)
        try:
            method = 'GET' if body is None else 'POST' if path.startswith('/api/local/') else 'PUT'
            connection.request(method, path, None if body is None else json.dumps(body),
                               {'Origin': origin} if origin else {})
            response = connection.getresponse()
            result = json.loads(response.read())
            self.assertEqual(response.status, status, result)
            return result
        finally:
            connection.close()

    def put(self, body, status=200):
        return self.request(SETTINGS, body, status)

    def control(self, **kwargs):
        self.request(CONTROL, kwargs)

    def network(self):
        result = self.request(STATUS)
        self.assertEqual(set(result), {'network', 'ok', 'wifi_csi_available'})
        self.assertIs(result['wifi_csi_available'], self.csi_supported)
        self.assertTrue(result['ok'])
        return result['network']

    def trial(self, body):
        result = self.put(body)
        self.assertFalse(result['rebooting'])
        self.assertEqual(result['network_apply']['state'], 'pending')
        self.assertEqual(result['network_apply']['seconds_remaining'], 180)
        self.control(advance=1)
        trial = self.network()['apply']
        self.assertEqual(trial['state'], 'awaiting_confirmation')
        return trial

    def test_capabilities_and_board_specific_writes(self):
        for variant in ('panel4', 'panel86-v1', 'panel86-v3', 'panel10', 'paneljc', 'paneljc-v2', 'tab5',
                        'panels3', 'panels3-ws4'):
            with self.subTest(variant=variant):
                self.start(variant)
                features = self.request('/api/version')['capabilities']['features']
                self.assertEqual(self.request()['mdns_hostname'], 'betta-0a1a2b')
                self.assertTrue(all(features[key] for key in ('wifi', 'wifi_ipv4', 'wifi_ap')))
                wired = variant.startswith('panel86-')
                self.assertEqual((features['ethernet'], features['ethernet_ipv4']), (wired, wired))
                self.assertEqual('ethernet' in self.request(), wired)
                if not wired:
                    self.assertEqual(self.network()['ethernet']['state'], 'unsupported')
                    self.assertEqual(self.put(static('ethernet'), 400)['error'], 'unsupported')
                    self.request(CONTROL, {'ethernet': 'up'}, 400)
        self.start('panel10', wired=True)
        self.assertTrue(self.request('/api/version')['capabilities']['features']['ethernet_ipv4'])
        self.assertEqual(self.network()['interface'], 'ethernet')
        with self.assertRaises(ValueError):
            build_server(0, 'panels3', panel10_ethernet=True)
        self.start('panel10', reset=False)
        self.assertNotIn('ethernet', self.request())

    def test_mdns_saves_without_a_trial_and_migrates_old_state(self):
        self.start('panels3')
        self.assertEqual(self.request()['mdns_hostname'], 'betta-0a1a2b')
        saved = json.loads(self.path.read_text(encoding='utf-8'))
        del saved[SETTINGS]['mdns_hostname']
        self.path.write_text(json.dumps(saved), encoding='utf-8')
        self.start('panels3', reset=False)
        self.assertEqual(self.request()['mdns_hostname'], 'betta-0a1a2b')
        wifi = self.request()['wifi']
        result = self.put({'mdns_hostname': 'Betta-55A9A8'})
        self.assertNotIn('network_apply', result)
        self.assertFalse(result['rebooting'])
        self.start('panels3', reset=False)
        self.assertEqual(self.request()['mdns_hostname'], 'betta-55a9a8')
        self.assertEqual(self.request()['wifi'], wifi)
        before = self.path.read_bytes()
        for name in ('a.local', 'a b', '-a', 'a-', 'a' * 64, '汉', None):
            error = self.put({'mdns_hostname': name}, 400)
            self.assertEqual(error['field'], 'mdns_hostname')
            self.assertEqual(error['error'], 'invalid_type' if name is None else 'invalid_hostname')
            self.assertEqual(self.path.read_bytes(), before)
        self.put({'mdns_hostname': ''})
        self.start('panels3', reset=False)
        self.assertEqual(self.request()['mdns_hostname'], '')

    def test_mdns_follows_the_network_trial_when_saved_together(self):
        self.start()
        self.put({'mdns_hostname': 'before'})
        trial = dict(static('ethernet'), mdns_hostname='After')
        for action in (CANCEL, None, CONFIRM):
            self.trial(trial)
            self.assertEqual(self.request()['mdns_hostname'], 'before')
            if action:
                self.put(action)
            else:
                self.control(advance=180)
            self.start(reset=False)
            self.assertEqual(self.request()['mdns_hostname'], 'after' if action == CONFIRM else 'before')

    def test_scenarios_and_ethernet_priority_require_a_lease(self):
        for scene in SCENARIOS:
            self.start(scenario=scene)
            link = self.network()
            expected = 'none' if scene in ('setup', 'ap-only') else 'ethernet' if scene in ('dhcp', 'static') else 'wifi'
            self.assertEqual(link['interface'], expected, scene)
            self.assertEqual(link['ap']['active'], scene in ('setup', 'ap-only', 'ap-sta'))
            self.assertEqual(self.request()['wifi']['provisioning_required'], scene == 'setup')
        self.control(ethernet='up')
        self.assertEqual(self.network()['interface'], 'ethernet')
        self.control(ethernet='no_lease')
        self.assertEqual(self.network()['ethernet']['state'], 'awaiting_address')
        self.assertEqual(self.network()['interface'], 'wifi')
        self.control(ethernet='down')
        self.control(wifi='down')
        self.assertTrue(self.network()['ap']['active'])
        self.control(wifi='up')
        self.assertFalse(self.network()['ap']['active'])

    def test_setup_scan_and_ha_skip_survive_restart_without_secrets(self):
        self.start('panels3', 'setup')
        initial = self.path.read_bytes()
        ssid = self.request('/api/wifi/scan')['items'][0]['ssid']
        trial = self.trial({'wifi': {'ssid': ssid, 'password': 'only-demo', 'bssid': None},
                            'ui': {'language': 'en'}, 'ha': {'access_token': 'fake-token'}})
        self.assertTrue(trial['confirmable'])
        self.assertIn('192.168.4.1', trial['reconnect'])
        self.assertFalse(self.request()['wifi']['configured'])
        self.assertEqual(self.path.read_bytes(), initial)
        self.assertNotIn('only-demo', json.dumps(self.request()))
        self.request('/api/wifi/scan', status=409)
        self.control(destination='192.168.4.1')
        self.put(CONFIRM, 409)
        self.control(destination=self.network()['ip'])
        self.assertEqual(self.put(CONFIRM)['network_apply']['state'], 'confirmed')
        self.assertEqual(self.request()['ui']['language'], 'en')
        self.put({'skip_ha_setup': True})
        self.start('panels3', 'setup', reset=False)
        self.assertTrue(self.request()['wifi']['password_set'])
        self.assertTrue(self.request()['ha']['setup_complete'])
        self.assertEqual(self.request()['wifi']['ssid'], ssid)
        self.assertFalse(self.request()['wifi']['provisioning_required'])
        self.assertNotIn('only-demo', self.path.read_text(encoding='utf-8'))
        self.assertNotIn('fake-token', self.path.read_text(encoding='utf-8'))
        self.assertEqual(self.network()['apply']['state'], 'idle')

    def test_both_changed_uplinks_must_be_ready_and_static_survives_disabled_dhcp(self):
        self.start()
        self.control(ethernet='down')
        self.assertFalse(self.trial({**static('ethernet'), **static('wifi')})['confirmable'])
        self.assertEqual(self.network()['wifi']['state'], 'static_ready')
        self.assertEqual(self.request()['wifi']['ipv4']['mode'], 'dhcp')
        self.put(CONFIRM, 409)
        self.control(ethernet='no_lease')
        self.assertTrue(self.network()['apply']['confirmable'])
        self.put(CONFIRM)
        self.assertEqual(self.network()['interface'], 'ethernet')
        self.trial({'ethernet': {'ipv4': {'enabled': False}}})
        self.put(CONFIRM)
        self.assertEqual(self.network()['interface'], 'wifi')
        self.assertNotIn('network_apply', self.put({'ethernet': {'ipv4': {'mode': 'dhcp'}}}))
        self.assertFalse(self.trial({'ethernet': {'ipv4': {'enabled': True}}})['confirmable'])
        self.control(ethernet='up')
        self.put(CONFIRM)
        self.start(reset=False)
        self.assertEqual(self.network()['ethernet']['state'], 'dhcp_ready')
        self.assertEqual(self.request()['ethernet']['ipv4']['address'], '198.51.100.42')
        self.assertEqual(self.network()['wifi']['state'], 'static_ready')

    def test_last_uplink_is_required_for_either_ap_policy(self):
        off = {'ipv4': {'enabled': False}}
        for variant, optional_wired in [('panel86-v1', False), ('panel86-v3', False), ('panel10', True),
                                        ('panels3', False), ('panel10', False), ('panel4', False),
                                        ('paneljc', False), ('paneljc-v2', False), ('tab5', False)]:
            with self.subTest(variant=variant, optional_wired=optional_wired):
                self.start(variant, wired=optional_wired)
                wired = 'ethernet' in self.request()
                other = {'ethernet': off} if wired else {}
                for policy in ['auto', 'always']:
                    before = self.path.read_bytes()
                    for wifi, field in [(off, 'ethernet.ipv4.enabled' if wired else 'wifi.ipv4.enabled'),
                                        ({'ssid': ''}, 'wifi.ssid'), ({'ssid': '  '}, 'wifi.ssid')]:
                        result = self.put({'wifi': {**wifi, 'ap': {'policy': policy}}, **other}, 400)
                        self.assertEqual((result['field'], result['error']), (field, 'no_management_path'))
                        self.assertEqual(self.network()['apply']['state'], 'idle')
                        self.assertEqual(self.path.read_bytes(), before)
                self.trial({'wifi': {'ap': {'policy': 'always'}}})
                self.put(CONFIRM)
                if wired:
                    self.trial({'ethernet': off})
                    self.put(CONFIRM)
                before = self.path.read_bytes()
                self.assertEqual(self.put({'wifi': off}, 400)['error'], 'no_management_path')
                self.assertEqual(self.path.read_bytes(), before)
                self.start(variant, wired=optional_wired, reset=False)
                self.assertTrue(self.request()['wifi']['ipv4']['enabled'])
                self.assertEqual(self.network()['interface'], 'wifi')

    def test_retained_uplink_required_on_handoff_and_after_timeout(self):
        self.start()
        self.trial({'wifi': {'ap': {'policy': 'always'}}})
        self.put(CONFIRM)
        before = self.path.read_bytes()
        off = {'ipv4': {'enabled': False}}
        self.control(wifi='down')
        self.assertFalse(self.trial({'ethernet': off})['confirmable'])
        self.control(destination=self.network()['ap']['ip'])
        self.put(CONFIRM, 409)
        self.control(advance=179)
        self.assertEqual(self.network()['apply']['error'], 'ESP_ERR_TIMEOUT')
        self.assertEqual(self.network()['interface'], 'ethernet')
        self.assertEqual(self.path.read_bytes(), before)
        self.control(wifi='up')
        self.trial({'ethernet': off})
        self.control(destination=self.network()['ap']['ip'])
        self.put(CONFIRM, 409)
        self.control(destination=self.network()['wifi']['ip'])
        self.put(CONFIRM)
        self.assertEqual(self.network()['interface'], 'wifi')
        self.trial({'ethernet': {'ipv4': {'enabled': True}}, 'wifi': off})
        self.put(CONFIRM)
        self.assertEqual(self.network()['interface'], 'ethernet')
        self.assertEqual(self.put({'ethernet': off}, 400)['error'], 'no_management_path')

    def test_legacy_ap_only_recovery_shared_channel_and_clear_password(self):
        self.start('panels3', 'ap-only')
        self.assertFalse(self.network()['connected'])
        self.assertFalse(self.request()['wifi']['provisioning_required'])
        self.assertTrue(self.network()['ap']['active'])
        self.put({'wifi': {'ap': {'policy': 'auto'}}}, 400)
        self.trial({'wifi': {'ipv4': {'enabled': True}, 'ap': {'password': 'demo-test'}}})
        self.put(CONFIRM)
        self.assertTrue(self.request()['wifi']['ap']['password_set'])
        self.assertNotIn('demo-test', self.path.read_text(encoding='utf-8'))
        self.trial({'wifi': {'ipv4': {'mode': 'static', 'address': '192.168.4.40',
                                      'netmask': '255.255.255.0'}, 'ap': {'clear_password': True}}})
        self.put(CONFIRM)
        link = self.network()
        self.assertEqual(link['ap']['channel'], link['wifi']['channel'])
        self.assertEqual(link['ap']['ip'], '172.31.255.1')
        self.assertFalse(self.request()['wifi']['ap']['password_set'])

    def test_cancel_timeout_and_restart_discard_whole_candidate(self):
        self.start()
        previous = self.path.read_bytes()
        body = {**static('ethernet'), 'ha': {'enabled': False}, 'ui': {'brightness': 7}}
        self.trial(body)
        self.assertEqual(self.put(CANCEL)['network_apply']['state'], 'rolled_back')
        self.assertEqual(self.request()['ui']['brightness'], 80)
        self.assertEqual(self.path.read_bytes(), previous)
        self.trial(body)
        self.control(advance=178)
        self.assertEqual(self.network()['apply']['seconds_remaining'], 1)
        self.control(offline=True)
        self.request(STATUS, status=503)
        self.put(CONFIRM, 503)
        self.control(advance=1)
        self.control(offline=False)
        self.put(CONFIRM, 409)
        result = self.network()
        self.assertEqual(result['apply']['state'], 'rolled_back')
        self.assertEqual(result['apply']['error'], 'ESP_ERR_TIMEOUT')
        self.assertEqual(result['ethernet']['state'], 'dhcp_ready')
        self.assertTrue(self.request()['ha']['enabled'])
        self.assertEqual(self.path.read_bytes(), previous)
        self.trial(body)
        self.start(reset=False)
        self.assertEqual(self.network()['ethernet']['state'], 'dhcp_ready')
        self.assertEqual(self.network()['apply']['state'], 'idle')

    def test_monotonic_deadline_without_poll_and_reset(self):
        self.start(manual=False)
        with patch('editor_local_network.time.monotonic', return_value=100) as clock:
            self.put(static('wifi'))
            clock.return_value = 100.5
            self.assertEqual(self.network()['apply']['state'], 'applying')
            clock.return_value = 280
            self.put(CONFIRM, 409)
            self.assertEqual(self.network()['apply']['state'], 'rolled_back')
            self.put(static('wifi'))
            self.control(wifi='down')
            self.request('/api/local/reset', {})
            self.assertEqual(self.network()['apply']['state'], 'idle')
            self.assertEqual(self.network()['wifi']['state'], 'dhcp_ready')

    def test_static_dns_rejects_local_network_and_broadcast_addresses(self):
        self.start()
        for name, key, address in [('wifi', 'dns1', '192.0.2.0'), ('ethernet', 'dns2', '198.51.100.255')]:
            settings = static(name)
            settings[name]['ipv4'][key] = address
            response = self.put(settings, 400)
            self.assertEqual(response['error'], 'invalid_host')
            self.assertEqual(response['field'], f'{name}.ipv4.{key}')
        # A different subnet can have a different mask.
        settings = static('wifi')
        settings['wifi']['ipv4']['dns2'] = '198.51.100.255'
        self.put(settings)
        self.put(CANCEL)

    def test_validation_and_concurrent_clients(self):
        self.start()
        for fields, error in [({'wifi': {'ipv4': {'enabled': 1}}}, 'invalid_type'),
                              ({'wifi': {'ipv4': {'mode': 'auto'}}}, 'invalid_mode'),
                              ({'wifi': {'ipv4': {'netmask': '255.0.255.0'}}}, 'invalid_netmask'),
                              ({'wifi': {'ipv4': {'dns1': '127.0.0.1'}}}, 'invalid_ipv4'),
                              (static('wifi', '192.0.2.255'), 'invalid_host'),
                              (static('wifi', '192.0.3.42'), 'invalid_gateway'),
                              ({'wifi': {'ap': {'password': 'short'}}}, 'invalid_password'),
                              ({'wifi': {'password': 'short'}}, 'invalid_password'),
                              ({'wifi': {'country_code': 'USA'}}, 'invalid_country'),
                              ({'wifi': {'bssid': 'invalid'}}, 'invalid_bssid'),
                              ({'wifi': {'ap': {'policy': 'off'}}}, 'invalid_mode'),
                              ({**static('wifi'), 'ethernet': static('wifi')['wifi']}, 'duplicate_address')]:
            response = self.put(fields, 400)
            self.assertEqual(response['error'], error)
            self.assertIn('field', response)
        self.request(CONTROL, {'advance': 180}, 403, 'https://unrelated.invalid')
        for control in ({'advance': -1}, {'advance': True}, {'advance': 0.2}, {'destination': '8.8.8.8'}, {'wifi': 'bad'}):
            self.request(CONTROL, control, 400)
        self.put(CANCEL, 409)
        self.put(static('wifi'))
        self.put(CONFIRM, 409)
        self.put({'ui': {'brightness': 5}}, 409)
        self.put(static('ethernet'), 409)
        self.put({'network_confirm': False}, 400)
        self.put({**CONFIRM, **CANCEL}, 400)
        self.put({**CANCEL, 'ui': {}}, 400)
        self.put(CANCEL)
        self.assertNotIn('wifi', self.request(SETTINGS + '?time_only=1'))


if __name__ == '__main__':
    unittest.main()
