#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
"""Serve the current web editor with synthetic API responses and local saves. No firmware build, panel or HA connection."""
import argparse
import copy
import datetime
import json
import os
import secrets
import subprocess
import tempfile
from functools import partial
from http.server import SimpleHTTPRequestHandler
from pathlib import Path
import threading
import time
import math
import sys
import webbrowser
from urllib.parse import parse_qs, urlsplit
from zoneinfo import ZoneInfo

KNX_MAX_OBJECTS = 512
KNX_MAX_CONFIG_BYTES = 262144

from editor_local_network import NetworkDemo, NetworkError, SCENARIOS, seed_network
from generate_docs_examples import DemoHTTPServer, WWW, demo_api, fixtures
from generate_timezones import DB, load_date_patterns
from generate_simulator_gallery import DATA, FIXED_NOW, GEOMETRY, build_simulator, demo_page, prepare_fixture

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(WWW.parent))
from bundle_assets import editor_html

SIMULATOR_LOCK = threading.Lock()  # one build/render at a time: the simulator build directory is shared
ZONE_RULES = json.loads((DB / 'zones.json').read_text(encoding='utf8'))
DATE_PATTERNS = load_date_patterns()
SIMULATOR_STYLES = ('flat', 'glow', 'glass', 'matte')
SUPPORT = Path(__file__).resolve().parent / 'editor_local'
# These builds share the panel4 LVGL geometry, but expose different Web settings.
PANEL86_PROFILES = ('panel86-v1', 'panel86-v3')
CSP = "default-src 'self'; connect-src 'self'; img-src 'self' data: blob:; style-src 'self' 'unsafe-inline'; script-src 'self'; font-src 'self' data:; object-src 'none'; base-uri 'self'"


def camera_defaults():
    return {'local': {'enabled': False, 'stream_enabled': False, 'hflip': False, 'vflip': False,
                     'resolution': 0, 'jpeg_quality': 55,
                     'image': {'brightness': 0, 'contrast': 128, 'saturation': 128, 'hue': 0,
                               'wb_red': 100, 'wb_blue': 100, 'sharpen': 100, 'denoise': 100,
                               'tone_shadows': 0, 'tone_highlights': 0},
                     'motion': {'enabled': False, 'ignore_lighting': True, 'threshold': 8,
                                'min_area': 0, 'min_duration_ms': 0, 'cooldown_ms': 1000,
                                'start_delay_ms': 2000, 'zones': []}}, 'sources': []}


def demo_fixture(variant):
    wide, compact, _devices = fixtures()
    _, gallery = prepare_fixture(json.loads(DATA.read_text(encoding='utf-8')), variant)
    templates = {}
    for page in gallery['pages']:
        for widget in page.get('widgets', []):
            templates.setdefault(widget['type'], copy.deepcopy(widget))
    fixture = compact if variant == 'panel4' else wide
    if variant == 'panels3':
        fixture = json.loads((ROOT / 'tests/simulator/panels3.json').read_text(encoding='utf-8'))
        for kind in ('wallbox_evcc', 'bambu_printer', 'weather_3day'):
            widget = copy.deepcopy(templates['weather_tile' if kind == 'weather_3day' else kind])
            if kind == 'weather_3day':
                widget.update(weather_view='days', forecast_days=3)
            widget['rect'] = {'x': 12, 'y': 12, 'w': 456, 'h': 336}
            fixture['pages'].append({'id': kind, 'title': widget['title'], 'widgets': [widget]})
        fixture['pages'].append(copy.deepcopy(next(p for p in gallery['pages'] if p.get('type') == 'energy_dashboard')))
        fixture['states'].extend(copy.deepcopy(gallery['states']))
    elif variant == 'tab5':
        fixture['pages'][0] = demo_page(gallery, variant)
    elif variant != 'panel4':
        choices = [('weather_tile', 'Wetter', (20, 20, 600, 280)),
                   ('light_tile', 'Stehlampe', (650, 20, 280, 320)),
                   ('sensor', 'Luftfeuchte', (960, 20, 300, 160)),
                   ('media_player', 'Wohnzimmer', (20, 330, 600, 310)),
                   ('room_tile', 'Raumklima', (650, 380, 610, 260))]
        widgets = []
        for kind, title, rect in choices:
            item = copy.deepcopy(templates[kind])
            item.update(id='demo_' + kind, title=title, rect=dict(zip(('x', 'y', 'w', 'h'), rect)))
            if kind == 'weather_tile': item.update(weather_selector=True, forecast_days=4)
            if kind == 'sensor': item['entity_id'] = 'sensor.demo_humidity'
            widgets.append(item)
        fixture['pages'][0].update(title='Wohnzimmer', widgets=widgets)
        office = copy.deepcopy(compact['pages'][0])
        office.update(id='office', title='Arbeitszimmer')
        for widget in office['widgets']: widget['id'] = 'office_' + widget['id']
        fixture['pages'].insert(1, office)
    for page in fixture['pages']:
        if page['id'] == 'house': page['title'] = 'Raumübersicht'
        if page['id'] == 'energy': page['title'] = 'Energie'
    return fixture, templates


def demo_responses(variant, fixture_path=None, all_widgets=False, panel10_ethernet=False, scenario='dhcp'):
    if panel10_ethernet and variant != 'panel10':
        raise ValueError('--panel10-ethernet is only available for panel10')
    geometry_variant = 'panel4' if variant in PANEL86_PROFILES else variant
    if variant == 'panels3-ws4':
        geometry_variant = 'panels3'
    fixture, templates = demo_fixture(geometry_variant)
    templates['empty_tile'] = {'type': 'empty_tile', 'entity_id': '', 'rect': {'x': 0, 'y': 0, 'w': 200, 'h': 120}}
    if all_widgets:
        from editor_local_demo import all_widgets_fixture
        if fixture_path is not None:
            raise ValueError('Choose either --demo all or --fixture')
        fixture = all_widgets_fixture(geometry_variant)
    if fixture_path is not None:
        supplied = json.loads(Path(fixture_path).read_text(encoding='utf-8'))
        if not isinstance(supplied, dict) or not isinstance(supplied.get('pages'), list):
            raise ValueError('Fixture must be a layout object with a pages array')
        fixture.update({key: supplied[key] for key in ('version', 'pages', 'alerts', 'states') if key in supplied})
    if fixture_path is None and not all_widgets:
        from editor_local_demo import add_quote_samples
        add_quote_samples(fixture['states'])
    for state in fixture['states']:
        # Synthetic picture URLs are unnecessary here; no external resource is fetched.
        if 'entity_picture' in state.get('attributes', {}): state['attributes']['entity_picture'] = ''
    responses = demo_api(fixture, variant, panel10_ethernet)
    # What the LVGL preview adds around the edited layout: the demo's states and its other simulator inputs.
    responses['__simulator__'] = {key: copy.deepcopy(value) for key, value in fixture.items() if key not in ('pages', 'alerts')}
    # Explicit synthetic integration metadata also makes unbound quote samples searchable.
    quote_ids = {s['entity_id'] for s in fixture['states'] if s.get('platform') == 'easy_stock'}
    discovery_metadata = {s['entity_id']: s for s in fixture['states']
                          if 'main_device' in s or 'area_name' in s}
    for entity in responses['/api/entities']['items']:
        if entity['id'] in quote_ids:
            entity['search_flags'] |= 8
        meta = discovery_metadata.get(entity['id'], {})
        entity.update({key: meta[key] for key in ('main_device', 'area_name', 'area_id') if key in meta})
    if all_widgets:
        widgets = [w for page in fixture['pages'] for w in page.get('widgets', [])]
        def bindings(kind):
            widget = next(w for w in widgets if w['type'] == kind)
            return {key: value for key, value in widget.items() if key.endswith('entity_id')}
        responses['/api/ha/printers'] = {'status': 'ready', 'printers': [
            {'id': 'demo_bambu_a1', 'name': 'Demo Bambu A1', 'entities': bindings('bambu_printer')}]}
        responses['/api/ha/evcc'] = {'status': 'ready', 'loadpoints': [
            {'id': 'demo_wallbox', 'name': 'Garage', 'instance': 'Demo evcc', 'entities': bindings('wallbox_evcc')}]}
    width, height, canvas_height = GEOMETRY[geometry_variant]
    version = responses['/api/version']
    version.update(board=variant, screen_w=width, screen_h=height, canvas_w=width, canvas_h=canvas_height,
                   max_pages=5 if geometry_variant == 'panels3' else (8 if width < 1000 else 12),
                   full_nav_pages=3 if geometry_variant == 'panels3' else (5 if width < 1000 else 10),
                   version='LOCAL-EDITOR', safe_mode=False)
    version.update(max_pages_capacity=version['max_pages'], max_widgets_per_page=32,
                   max_widgets_total=min(224, version['max_pages'] * 32))
    sizes = (16, 20, 24, 28, 32, 36, 42, 48, 56, 64)
    offset = -1 if geometry_variant == 'panels3' else (1 if variant == 'tab5' else 0)
    version['text'].update(board=geometry_variant, floor=20 if geometry_variant in ('panel4', 'tab5') else 16,
                           sizes=[[sizes[index + offset + step] for index in (1, 2, 3, 5, 6)] for step in range(3)])
    responses['/api/settings']['ui'].update(language='de', text_step=0, page_animations=True)
    responses['/api/settings']['device'] = {'id': 'local-editor', 'room': 'Lokaler Editor'}
    responses['/api/knx'] = {'enabled': False, 'state': 'disabled', 'object_count': 0, 'local_only': True}
    responses['/api/knx/config'] = {
        'media_type': 'knx_ip', 'physical_address': '15.15.199',
        'media_parameters': {'multicast_address': '224.0.23.12', 'udp_port': 3671,
                             'transport_mode': 'routing', 'interface_identifier': 'Local simulation', 'nat': False},
        'comObjects': []}
    features = version['capabilities']['features']
    seed_network(responses['/api/settings'], features['ethernet_ipv4'], scenario)
    if features.get('wifi_csi'):
        responses['/api/settings']['wifi_csi'] = dict(enabled=False, night_wake=False, sensitivity=5, hold_seconds=30)
    # The local server has no display transport. Preserve the distinction from compiled support.
    version['remote_display_supported'] = False
    if features['local_relay'] or features['rs485']:
        limits = version['capabilities']['limits']
        responses['/api/board/io'] = dict(relays=[False] * limits['relay_count'], baud=115200, local_only=True)
    responses['/api/camera/config'] = dict(camera_defaults(), defaults=camera_defaults(),
                                          supported=features['local_camera'], motion_supported=features['ambient_camera'], local_only=True)
    responses['/api/settings']['hardware'] = dict(version['capabilities']['defaults'], sound_supported=features['sound'],
                                                   rotation_supported=features['rotation'], auto_rotation_supported=features['auto_rotation'])
    responses['/api/xiaozhi'] = dict(supported=features['voice_assistant'], enabled=False, state='disabled', local_only=True)
    responses['/api/camera/status'] = dict(valid=False, ready=False, trigger_count=0, zones=[], local_only=True)
    return responses, templates


def local_knx_object(obj):
    """Project configured objects for the offline picker. Only hardware receives bus feedback."""
    dpt = str(obj.get('datapoint_type', '')).removeprefix('DPT-')
    family = dpt.split('.')[0]
    numeric = family in {'5', '6', '7', '8', '9', '12', '13', '14', '29'} and dpt != '6.020'
    scaling = dpt == '5.001'
    read, write = obj.get('readable') is True, obj.get('writable') is True
    types = []
    if read:
        types.append('sensor')
        if numeric: types.extend(('gauge', 'graph'))
        if family == '1': types.extend(('binary_tile', 'contact_tile'))
    if read and write:
        if family == '1': types.append('button')
        if scaling: types.append('slider')
        if family in ('1', '232') or scaling: types.append('light_tile')
    if write: types.append('scene_tile')
    roles = []
    if family == '1' and write: roles.append('switch_command')
    if family == '1' and read: roles.append('switch_feedback')
    if scaling and write: roles.append('brightness_command')
    if scaling and read: roles.append('brightness_feedback')
    if read: roles.append('value_feedback')
    if numeric and read: roles.append('number_feedback')
    if write: roles.append('action')
    return dict(obj, valid=False, live_feedback=False, widget_types=types, widget_roles=roles)


def built_in_camera_ids(layout):
    return {widget.get('id') for page in layout.get('pages', []) for widget in page.get('widgets', [])
            if isinstance(widget, dict) and widget.get('type') == 'camera_tile' and widget.get('camera_source') == 'local'
            and isinstance(widget.get('id'), str)}


class Store:
    def __init__(self, responses, path, reset=False, scenario='dhcp', manual=False, language=None):
        self.responses, self.seed = responses, copy.deepcopy(responses)
        self.path, self.lock = Path(path), threading.RLock()
        self.knx_generation = 1
        self.network = NetworkDemo(scenario, manual)
        self.display_test = {"kind": "active", "percent": 0, "until": 0.0}
        if self.path.exists() and not reset:
            saved = json.loads(self.path.read_text(encoding='utf-8'))
            for key in ('/api/layout', '/api/settings', '/api/knx', '/api/knx/config', '/api/camera/config'):
                if key in saved: responses[key] = saved[key]
            for key in ('sound_supported', 'rotation_supported', 'auto_rotation_supported'):
                responses['/api/settings'].setdefault('hardware', {})[key] = self.seed['/api/settings']['hardware'][key]
            for key in ('supported', 'motion_supported', 'defaults'):
                responses['/api/camera/config'][key] = self.seed['/api/camera/config'][key]
            # Migrate pre-trial fixtures. A state file cannot enable an uncompiled interface.
            settings, seed = responses['/api/settings'], self.seed['/api/settings']
            settings.setdefault('mdns_hostname', seed['mdns_hostname'])
            if 'wifi_csi' in seed:
                settings.setdefault('wifi_csi', copy.deepcopy(seed['wifi_csi']))
            else:
                settings.pop('wifi_csi', None)
            if 'ipv4' not in settings.get('wifi', {}):
                settings['wifi'] = copy.deepcopy(seed['wifi'])
            if 'ethernet' in seed:
                settings.setdefault('ethernet', copy.deepcopy(seed['ethernet']))
            else:
                settings.pop('ethernet', None)
        if language:
            responses['/api/settings']['ui']['language'] = self.seed['/api/settings']['ui']['language'] = language
        self.knx_instance = secrets.randbits(32)
        self.knx_session = int(responses['/api/knx']['enabled'])
        if reset: self.persist()

    def knx_status(self):
        """Expose switch and registry changes to concurrent local editor windows."""
        return dict(self.responses['/api/knx'], instance=self.knx_instance,
                    generation=self.knx_generation, enable_session=self.knx_session)

    def ha_status(self):
        """Report the synthetic connection without loading or saving any credentials."""
        ha = self.responses['/api/settings'].get('ha', {})
        enabled = ha.get('enabled', bool(ha.get('configured')))
        return dict(ha_enabled=enabled, ha_epoch=ha.get('epoch', 0),
                    ha_connected=enabled and bool(ha.get('configured')) and ha.get('connected', True))

    def display_test_status(self):
        remaining = max(0, math.ceil(self.display_test['until'] - time.monotonic()))
        return {'active': remaining > 0, 'remaining_s': remaining, 'kind': self.display_test['kind'],
                'brightness_percent': self.display_test['percent'], 'local_only': True}

    def persist(self, settings=None):
        self.path.parent.mkdir(parents=True, exist_ok=True)
        saved = {key: self.responses[key] for key in ('/api/layout', '/api/settings', '/api/knx', '/api/knx/config', '/api/camera/config')}
        if settings is not None:
            saved['/api/settings'] = settings
        temporary = self.path.with_suffix('.tmp')
        temporary.write_text(json.dumps(saved, ensure_ascii=False, indent=2), encoding='utf-8')
        temporary.replace(self.path)
        if settings is not None:
            self.responses['/api/settings'].clear()
            self.responses['/api/settings'].update(settings)


SIMULATOR_SOURCE_DIRS = ('main', 'components', 'tests/simulator')
SIMULATOR_SOURCE_SUFFIXES = ('.c', '.h', '.inc', '.cmake', 'CMakeLists.txt')


def current_simulator(variant):
    """The simulator binary; configure and build only when a source it compiles is newer than the binary (saves ~1.3 s a render)."""
    binary = ROOT / 'build/simulator' / variant / 'betta-widget-sim'
    try:
        built = binary.stat().st_mtime
        for directory in SIMULATOR_SOURCE_DIRS:
            for folder, _, names in os.walk(ROOT / directory):
                if any(os.stat(os.path.join(folder, name)).st_mtime > built for name in names if name.endswith(SIMULATOR_SOURCE_SUFFIXES)):
                    return build_simulator(variant)
        return binary
    except OSError:
        return build_simulator(variant)


def local_clock_status(zone):
    clock = {'active_timezone': zone, 'date_pattern': DATE_PATTERNS.get(zone, 'Y-M-D'),
             'timezone_rules': ZONE_RULES.get(zone, zone), 'clock_valid': False, 'local_time': ''}
    try:
        clock.update(clock_valid=True, local_time=datetime.datetime.now(ZoneInfo(zone)).strftime('%Y-%m-%dT%H:%M:%S'))
    except (KeyError, ValueError):
        pass
    return clock


def render_lvgl(variant, layout, base, page_id, style, text_step, language, timezone):
    """The page as the LVGL simulator draws it (a BMP), for the layout as edited. Raises ValueError for bad input."""
    pages = copy.deepcopy(layout.get('pages') or [])
    page = next((item for item in pages if item.get('id') == page_id), pages[0] if pages else None)
    if page is None: raise ValueError('The layout has no page')
    if style not in SIMULATOR_STYLES: style = 'glow'
    text_step = text_step if type(text_step) is int and 0 <= text_step <= 2 else 0
    language = language if language in ('de', 'en') else 'de'
    fixture = dict(base, version=1, alerts=layout.get('alerts', []), pages=pages)
    # The fixture clock is noon in Berlin, independent of the web editor or host location.
    now = str(int(datetime.datetime.fromisoformat(FIXED_NOW + '+02:00').timestamp()))
    with SIMULATOR_LOCK, tempfile.TemporaryDirectory(prefix='betta_editor_sim_') as temp:
        binary = current_simulator(variant)
        source, image = Path(temp) / 'layout.json', Path(temp) / 'page.bmp'
        source.write_text(json.dumps(fixture, ensure_ascii=False), encoding='utf-8')
        subprocess.run([str(binary), '--fixture', str(source), '--page', page['id'], '--theme', 'dark_v2', '--style', style,
                        '--text-step', str(text_step), '--language', language, '--screenshot', str(image),
                        '--exit-after-ms', '300'],
                       env=dict(os.environ, SDL_VIDEODRIVER='dummy', BETTA_SIM_NOW=now,
                                BETTA_SIM_TIMEZONE=timezone, TZ=ZONE_RULES.get(timezone, timezone)), check=True,
                       capture_output=True, timeout=60)
        return image.read_bytes()


def build_server(port=8766, variant='paneljc', fixture_path=None, state_path=None, spike_dir=None,
                 default_ui='classic', reset=False, all_widgets=False, network_scenario=None,
                 panel10_ethernet=False, manual_clock=False, language=None):
    scenario = network_scenario or 'dhcp'
    responses, templates = demo_responses(variant, fixture_path, all_widgets, panel10_ethernet, scenario)
    if network_scenario:
        responses['/api/settings']['device']['room'] = 'Studio'
        responses['/api/settings']['ui']['language'] = 'en'
    geometry_variant = 'panel4' if variant in PANEL86_PROFILES else variant
    if variant == 'panels3-ws4':
        geometry_variant = 'panels3'
    suffix = 'all-widgets-state' if all_widgets else 'state'
    if panel10_ethernet: suffix += '-eth'
    if network_scenario: suffix += '-network-' + scenario
    store = Store(responses, state_path or ROOT / '.local/editor-local' / f'{variant}-{suffix}.json', reset,
                  scenario, manual_clock, language)
    network = store.network
    wired = responses['/api/version']['capabilities']['features']['ethernet_ipv4']
    extra = Path(spike_dir).resolve() if spike_dir else None
    extra_files = ('spike.css', 'widget-icons.js', 'spike.js')
    if extra and any(not (extra / name).is_file() for name in extra_files):
        raise ValueError(f'Spike directory must contain {", ".join(extra_files)}')
    if default_ui == 'spike' and extra is None:
        extra = SUPPORT / 'spike'
        if any(not (extra / name).is_file() for name in extra_files):
            raise ValueError('Bundled spike adapter is unavailable; supply --spike DIR')
    # Additional prototype helpers are optional for externally supplied adapters.
    if extra and (extra / 'entity-fields.js').is_file():
        extra_files += ('entity-fields.js',)

    class Handler(SimpleHTTPRequestHandler):
        def log_message(self, fmt, *args):
            if self.command != 'GET' or (len(args) > 1 and str(args[1]).startswith(('4', '5'))):
                print(fmt % args, flush=True)

        def end_headers(self):
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Content-Security-Policy', CSP)
            super().end_headers()

        def send(self, data, content_type, status=200):
            self.send_response(status)
            self.send_header('Content-Type', content_type)
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            if self.command != 'HEAD': self.wfile.write(data)

        def reply(self, value, status=200):
            self.send(json.dumps(value, ensure_ascii=False).encode(), 'application/json; charset=utf-8', status)

        def index(self, ui):
            if ui not in ('classic', 'spike') or (ui == 'spike' and extra is None):
                return self.reply({'error': 'Requested editor view is unavailable'}, 404)
            text = editor_html(WWW)
            clock_mode = 'manual' if manual_clock else 'real'
            text = text.replace('<body>', f'<body data-local-ui="{ui}" data-local-language="{language or ""}" '
                                f'data-local-clock="{clock_mode}">')
            css = '<link rel="stylesheet" href="/__local__/local-editor.css">'
            scripts = ''
            if ui == 'spike':
                css += '\n<link rel="stylesheet" href="/__local__/spike.css">'
                scripts += '\n<script src="/__local__/widget-icons.js"></script>'
                if 'entity-fields.js' in extra_files:
                    scripts += '\n<script src="/__local__/entity-fields.js"></script>'
                scripts += '\n<script src="/__local__/spike.js"></script>'
            main = '<script src="/js/main.js"></script>'
            text = text.replace(main, '<script src="/__local__/local-network.js"></script>\n'
                                '<script src="/__local__/local-editor.js"></script>\n' + main)
            text = text.replace('</head>', css + '\n</head>').replace('</body>', scripts + '\n</body>')
            self.send(text.encode(), 'text/html; charset=utf-8')

        def do_GET(self):
            url = urlsplit(self.path)
            query = parse_qs(url.query)
            if url.path == '/api/display/test':
                with store.lock: return self.reply(store.display_test_status())
            if url.path in ('/', '/index.html', '/classic.html'):
                return self.index('classic' if url.path == '/classic.html' else query.get('ui', [default_ui])[0])
            if url.path.startswith('/__local__/') and url.path not in (
                    '/__local__/config.json', '/__local__/templates.json'):
                name = url.path[len('/__local__/'):]
                allowed = {key: SUPPORT / key for key in ('local-editor.js', 'local-editor.css', 'local-network.js')}
                if extra: allowed.update({name: extra / name for name in extra_files})
                if name not in allowed: return self.reply({'error': 'Unknown local asset'}, 404)
                return self.send(allowed[name].read_bytes(), 'text/css' if name.endswith('.css') else 'text/javascript')
            if url.path in ('/spike-templates.json', '/__local__/templates.json'): return self.reply(templates)
            if url.path == '/__local__/config.json':
                return self.reply({'spike': bool(extra), 'ui': default_ui, 'variant': variant, 'lvgl_preview': True,
                                   'network_scenario': network_scenario,
                                   'canvas_w': GEOMETRY[geometry_variant][0], 'canvas_h': GEOMETRY[geometry_variant][2]})
            if not url.path.startswith('/api/'): return super().do_GET()
            if url.path == '/api/board/io' and url.path not in responses:
                return self.reply({'error': 'Board I/O unsupported'}, 404)
            if url.path in ('/api/camera/snapshot', '/api/camera/stream'):
                return self.reply({'error': 'Local simulation has no camera image'}, 503)
            with store.lock:
                if url.path == '/api/local/network':
                    return self.reply(network.controls(wired))
                if url.path == '/api/wifi/scan':
                    try: return self.reply(network.scan(responses['/api/settings']))
                    except NetworkError as error: return self.reply(error.data, error.status)
                status = store.ha_status()
                if not status['ha_enabled']:
                    if url.path == '/api/state':
                        return self.reply(dict(status, items=[], total=0))
                    if url.path.startswith('/api/ha/') or url.path == '/api/entities':
                        return self.reply(dict(status='disabled', pending=False, connected=False, items=[], total=0))
                if url.path == '/api/ha/light_entities':
                    if query.get('status_only') == ['1']:
                        ha = responses['/api/settings'].get('ha', {})
                        status = ha.get('auth', 'ok')
                        if status not in ('token_rejected', 'forbidden'):
                            if not ha.get('configured'):
                                status = 'not_configured'
                            else:
                                status = 'ready' if ha.get('connected', True) else 'disconnected'
                        return self.reply({'status': status})
                    domains = query.get('domain', ['sensor'])[0].split(',')
                    search = query.get('search', [''])[0].lower()
                    candidates = [dict(item, entity_id=item['id'], room=item.get('area_name', 'Demo'))
                                  for item in responses['/api/entities']['items']
                                  if item['domain'] in domains or 'room' in domains or 'any' in domains]
                    items = [item for item in candidates if search in ' '.join(
                        (item['id'], item['name'], item['room'], item.get('main_device', ''))).lower()]
                    names = {item['name'].strip().lower() for item in items}
                    matches = {item['id'] for item in items}
                    context = [item for item in candidates if item['id'] not in matches
                               and item['name'].strip().lower() in names] if 'room' not in domains else []
                    return self.reply({'items': items, 'status': 'ready', 'pending': False,
                                       'context': context, 'total': len(items), 'loaded': len(items)})
                if url.path == '/api/settings':
                    if query.get('network_only') == ['1']:
                        current = network.status(responses[url.path])
                        if network.offline: return self.reply({'error': 'Simulated connection interrupted'}, 503)
                        return self.reply(dict(ok=True, network=current, wifi_csi_available='wifi_csi' in responses[url.path]))
                    clock = local_clock_status(responses[url.path].get('time', {}).get('timezone', ''))
                    if query.get('time_only') == ['1']: return self.reply(dict(clock, **status))
                    value = network.full_settings(responses[url.path])
                    if 'wifi_csi' in value:
                        value['wifi_csi_available'] = True
                        active = value['wifi_csi']['enabled'] and value['wifi']['ipv4']['enabled']
                        value['wifi_csi_status'] = dict(state='waiting' if active else 'off', score=0, threshold=0,
                                                        local_only=True)
                    value.setdefault('ha', {}).update(enabled=status['ha_enabled'], epoch=status['ha_epoch'],
                                                      connected=status['ha_connected'])
                    value.setdefault('time', {}).update(clock)
                    value['time']['timezones'] = sorted(ZONE_RULES)
                    return self.reply(value)
                if url.path == '/api/knx':
                    return self.reply(store.knx_status())
                if url.path == '/api/knx/objects':
                    objects = responses['/api/knx/config']['comObjects']
                    try: offset = int(query.get('offset', ['0'])[0])
                    except ValueError: return self.reply({'error': 'Invalid offset'}, 400)
                    if not 0 <= offset <= KNX_MAX_OBJECTS:
                        return self.reply({'error': 'Invalid offset'}, 400)
                    return self.reply({'objects': [local_knx_object(o) for o in objects[offset:offset+20]],
                                       'state': responses['/api/knx']['state'], 'generation': store.knx_generation,
                                       'instance': store.knx_instance,
                                       'has_more': offset+20 < len(objects), 'next_offset': min(len(objects), offset+20),
                                       'local_only': True})
                if url.path == '/api/layout' and query.get('limits') == ['1']:
                    version = responses['/api/version']
                    return self.reply({key: version[key] for key in ('screen_w', 'screen_h', 'max_pages',
                        'max_pages_capacity', 'max_widgets_per_page', 'max_widgets_total', 'full_nav_pages')})
                value = responses.get(url.path, {'items': []})
                if url.path == '/api/state' and 'entity_id' in query:
                    value = {'items': [s for s in value['items'] if s['entity_id'] == query['entity_id'][0]]}
                if url.path == '/api/state':
                    value = dict(value, **status)
                return self.reply(value)

        def mutation(self):
            origin = self.headers.get('Origin')
            if origin not in (None, f'http://127.0.0.1:{self.server.server_port}', f'http://localhost:{self.server.server_port}'):
                return self.reply({'error': 'Only local browser requests are accepted'}, 403)
            try: length = int(self.headers.get('Content-Length', '0'))
            except ValueError: return self.reply({'error': 'Invalid Content-Length'}, 400)
            path = urlsplit(self.path).path
            size_limit = KNX_MAX_CONFIG_BYTES if path == '/api/knx/config' else 131072
            if not 0 <= length <= size_limit: return self.reply({'error': 'Request too large'}, 413)
            try: body = json.loads(self.rfile.read(length) or b'{}')
            except (ValueError, UnicodeError): return self.reply({'error': 'Invalid JSON'}, 400)
            if not isinstance(body, dict): return self.reply({'error': 'Expected a JSON object'}, 400)
            if path == '/api/local/simulator' and self.command == 'POST':
                with store.lock:
                    layout = body.get('layout') if isinstance(body.get('layout'), dict) else responses['/api/layout']
                    base = copy.deepcopy(responses['__simulator__'])
                    timezone = responses['/api/settings'].get('time', {}).get('timezone', '')
                try:
                    image = render_lvgl(geometry_variant, layout, base, body.get('page_id'), body.get('style'),
                                        body.get('text_step'), body.get('language'), timezone)
                except ValueError as error: return self.reply({'error': str(error)}, 400)
                except (OSError, subprocess.SubprocessError) as error:
                    return self.reply({'error': 'The simulator could not render the page: ' + str(error)[:300]}, 500)
                return self.send(image, 'image/bmp')
            with store.lock:
                if path == '/api/local/network' and self.command == 'POST':
                    try: return self.reply(network.control(body, responses['/api/settings']))
                    except NetworkError as error: return self.reply(error.data, error.status)
                if path == '/api/camera/config' and self.command == 'PUT':
                    value = responses[path]
                    if (not body or not set(body) <= {'sources', 'local'} or
                            not isinstance(body.get('local', {}), dict) or not isinstance(body.get('sources', []), list)):
                        return self.reply({'error': 'Invalid local camera configuration'}, 400)
                    if any(not isinstance(source, dict) for source in body.get('sources', [])):
                        return self.reply({'error': 'Invalid camera source'}, 400)
                    # This editor never opens a camera or connects to saved URLs.
                    local = copy.deepcopy(value['local'])
                    for key, entry in body.get('local', {}).items():
                        if key not in local:
                            return self.reply({'error': 'Unknown local camera field'}, 400)
                        if isinstance(local[key], dict):
                            if not isinstance(entry, dict):
                                return self.reply({'error': 'Invalid local camera field'}, 400)
                            entry = {**local[key], **entry}
                        supported = value['motion_supported'] if key == 'motion' else value['supported']
                        if not supported and entry != local[key]:
                            return self.reply({'error': 'Unsupported local camera setting'}, 400)
                        local[key] = entry
                    value.update(local=local, sources=body.get('sources', value['sources']))
                    for source in value['sources']:
                        source['password_set'] = bool(source.pop('password', source.get('password_set', False)))
                    store.persist()
                    return self.reply(value)
                if path == '/api/camera/test' and self.command == 'POST':
                    return self.reply({'ok': False, 'local_only': True, 'error': 'Local simulation has no motion sensor'}, 503)
                if path == '/api/knx' and self.command == 'PUT':
                    if set(body) != {'enabled'} or type(body['enabled']) is not bool:
                        return self.reply({'error': 'Expected boolean enabled'}, 400)
                    if responses[path]['enabled'] != body['enabled']:
                        responses[path].update(enabled=body['enabled'], state='running' if body['enabled'] else 'disabled')
                        store.knx_generation += 1
                        store.knx_session += 1
                        store.persist()
                    return self.reply(store.knx_status())
                if path == '/api/knx/config' and self.command == 'PUT':
                    if body.get('media_type') != 'knx_ip' or not isinstance(body.get('comObjects'), list):
                        return self.reply({'error': 'Invalid local KNX configuration'}, 400)
                    if len(body['comObjects']) > KNX_MAX_OBJECTS:
                        return self.reply({'error': 'Too many KNX communication objects'}, 400)
                    responses[path] = body
                    store.knx_generation += 1
                    responses['/api/knx']['object_count'] = len(body['comObjects'])
                    store.persist()
                    return self.reply(store.knx_status())
                if path == '/api/knx/command' and self.command == 'POST':
                    if not responses['/api/knx']['enabled']:
                        return self.reply({'error': 'KNX is disabled', 'local_only': True}, 400)
                    return self.reply({'queued': False, 'bus_confirmed': False, 'local_only': True,
                                       'message': 'Local simulation: no KNX telegram was sent'})
                if path == '/api/display/test' and self.command == 'POST':
                    action, percent, kind = body.get('action'), body.get('percent'), body.get('kind')
                    valid_percent = type(percent) is int and 0 <= percent <= 100
                    if action not in ('start', 'update', 'stop') or (action != 'stop' and not valid_percent) or (
                            action == 'start' and kind not in ('active', 'dim', 'night')):
                        return self.reply({'error': 'Invalid brightness test'}, 400)
                    if action == 'start':
                        store.display_test.update(kind=kind, percent=percent, until=time.monotonic() + 30)
                    elif action == 'update' and store.display_test_status()['active']:
                        store.display_test['percent'] = percent
                    elif action == 'stop': store.display_test['until'] = 0
                    return self.reply(store.display_test_status())
                if path == '/api/layout' and self.command == 'PUT':
                    pages = body.get('pages')
                    if not isinstance(pages, list) or len(pages) > responses['/api/version']['max_pages']:
                        return self.reply({'errors': ['Invalid page count']}, 400)
                    if len(json.dumps(body, ensure_ascii=False).encode()) > 32768:
                        return self.reply({'errors': ['Layout exceeds 32 KiB']}, 400)
                    if any(not isinstance(page, dict) or not isinstance(page.get('widgets', []), list)
                           or len(page.get('widgets', [])) > 32 for page in pages):
                        return self.reply({'errors': ['Invalid widget list or too many widgets']}, 400)
                    if sum(len(page.get('widgets', [])) for page in pages) > responses['/api/version']['max_widgets_total']:
                        return self.reply({'errors': ['Too many widgets in layout']}, 400)
                    if not responses['/api/camera/config']['supported'] and built_in_camera_ids(body) - built_in_camera_ids(responses[path]):
                        return self.reply({'errors': ['Built-in camera is unsupported on this device']}, 400)
                    responses[path] = body
                    store.persist()
                    return self.reply({'ok': True, 'local_only': True})
                if path == '/api/settings' and self.command == 'PUT':
                    if 'skip_ha_setup' in body:
                        if body.get('skip_ha_setup') is not True or len(body) != 1:
                            return self.reply({'error': 'Send skip_ha_setup: true by itself'}, 400)
                        body = {'ha': {'enabled': False}}
                    choice = body.get('ha', {})
                    if not isinstance(choice, dict) or ('enabled' in choice and type(choice['enabled']) is not bool):
                        return self.reply({'error': 'Expected boolean ha.enabled'}, 400)
                    candidate = copy.deepcopy(responses[path])
                    if 'enabled' in choice:
                        previous = store.ha_status()
                        epoch = previous['ha_epoch'] + int(previous['ha_enabled'] != choice['enabled'])
                        candidate.setdefault('ha', {}).update(enabled=choice['enabled'], epoch=epoch, setup_complete=True)
                    for group in ('ui', 'hardware', 'topbar', 'time'):
                        if isinstance(body.get(group), dict): candidate.setdefault(group, {}).update(body[group])
                    try:
                        trial = network.write(responses[path], body, candidate, store.persist)
                    except NetworkError as error:
                        return self.reply(error.data, error.status)
                    except OSError:
                        return self.reply({'error': 'Could not save local settings'}, 500)
                    if trial:
                        return self.reply(dict(ok=True, rebooting=False, local_only=True, network_apply=trial))
                    if isinstance(body.get('time'), dict) and 'timezone' in body['time'] and not body.get('reboot'):
                        return self.reply(dict(ok=True, local_only=True, **local_clock_status(body['time']['timezone'])))
                    return self.reply(dict(ok=True, rebooting=False, local_only=True, **store.ha_status()))
                if path in ('/api/local/reset', '/api/spike/reset') and self.command == 'POST':
                    if responses['/api/knx']['enabled'] != store.seed['/api/knx']['enabled']:
                        store.knx_session += 1
                    store.knx_generation += 1
                    responses.clear()
                    responses.update(copy.deepcopy(store.seed))
                    network.reset()
                    store.persist()
                    return self.reply({'ok': True})
                if path == '/api/ha/light_entities' and self.command == 'DELETE': return self.reply({'ok': True})
                return self.reply({'error': 'Unavailable in local editor mode'}, 405)

        do_PUT = mutation
        do_POST = mutation
        do_DELETE = mutation

    server = DemoHTTPServer(('127.0.0.1', port), partial(Handler, directory=str(WWW)))
    server.local_store = store
    return server


def open_browser_on_enter(url):
    try:
        input('Press Enter to open the editor in your default browser. Ctrl+C stops the server.\n')
    except EOFError:
        return
    try:
        opened = webbrowser.open(url)
    except (webbrowser.Error, OSError):
        opened = False
    if not opened:
        print(f'Could not open the browser. Open {url} manually.', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', type=int, default=8766, help='localhost port (default 8766; 0 chooses a free port)')
    parser.add_argument('--variant', choices=sorted((*GEOMETRY, *PANEL86_PROFILES)), default='paneljc')
    parser.add_argument('--network-scenario', choices=SCENARIOS, help='open Network or first setup with a synthetic profile')
    parser.add_argument('--panel10-ethernet', action='store_true', help='simulate the optional Panel10 Ethernet build')
    parser.add_argument('--manual-clock', action='store_true', help='advance network trials only with local time controls')
    parser.add_argument('--language', choices=('en', 'zh-cn', 'de'), help='initial local editor language')
    parser.add_argument('--fixture', type=Path, help='layout JSON; optional synthetic states array')
    parser.add_argument('--demo', choices=('all', 'compact'),
                        help='demo layout (default: all widgets on wide boards, compact on panel4); all requires a wide board')
    parser.add_argument('--state-file', type=Path, help='local persistence file (default: separate per variant and demo)')
    parser.add_argument('--spike', type=Path, help='optional local spike adapter directory')
    parser.add_argument('--ui', choices=('classic', 'spike'), default='classic',
                        help='initial view; spike loads the bundled local prototype unless --spike overrides it')
    parser.add_argument('--reset', action='store_true', help='replace local saved state with the supplied/default fixture')
    args = parser.parse_args()
    wide = args.variant not in (*PANEL86_PROFILES, 'panel4', 'panels3', 'panels3-ws4')
    all_widgets = args.demo == 'all' or (args.demo is None and args.fixture is None and wide)
    try:
        server = build_server(args.port, args.variant, args.fixture, args.state_file, args.spike, args.ui, args.reset,
                              all_widgets=all_widgets, network_scenario=args.network_scenario, panel10_ethernet=args.panel10_ethernet,
                              manual_clock=args.manual_clock, language=args.language)
    except (OSError, ValueError) as error:
        parser.exit(2, f'Cannot start local editor: {error}\n')
    url = f'http://127.0.0.1:{server.server_port}/'
    print(f'Local editor: {url}', flush=True)
    if all_widgets:
        print('Demo: all widget types with optional bindings. Use --reset to reload it instead of a local save.', flush=True)
    if args.spike or args.ui == 'spike': print(f'View switch: {url}?ui=classic / {url}?ui=spike', flush=True)
    print(f'Local saves: {server.local_store.path}\nSources served live; refresh the browser after edits. Ctrl+C stops the server.', flush=True)
    if sys.stdin.isatty():
        threading.Thread(target=open_browser_on_enter, args=(url,), daemon=True).start()
    try: server.serve_forever()
    except KeyboardInterrupt: pass
    finally: server.server_close()


if __name__ == '__main__': main()
