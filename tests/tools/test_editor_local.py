# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
"""Exercise local saves/restart and device isolation through the actual HTTP API."""
import io
import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest
from unittest.mock import Mock, patch
from urllib.error import HTTPError
from urllib.request import Request, build_opener, ProxyHandler

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from editor_local import build_server, demo_responses
import editor_local
from editor_local_demo import all_widgets_fixture
import re


class EditorMarkupTest(unittest.TestCase):
    def test_missing_duplicate_and_unused_parts_fail_assembly(self):
        with tempfile.TemporaryDirectory() as directory:
            www = Path(directory)
            (www / 'parts').mkdir()
            slot = '<template data-part="settings"></template>\n'
            scripts = ('  <template id="editorScripts">\n  <script src="/js/main.js"></script>\n'
                       '  </template>\n  <script src="/source.js"></script>\n')
            for count, present in ((1, False), (2, True), (0, True)):
                with self.subTest(slots=count, file=present):
                    if present:
                        (www / 'parts/settings.html').write_text('<section></section>\n')
                    (www / 'index.html').write_text('<!DOCTYPE html>\n' + slot * count + scripts)
                    with self.assertRaisesRegex(ValueError, 'exactly once'):
                        editor_local.editor_html(www)


class LocalCapacityHandlerTest(unittest.TestCase):
    """Exercise real handlers without requiring a listening network socket."""

    def handler(self, variant, directory):
        fixture = {'version': 1, 'pages': [], 'states': [
            {'entity_id': 'sensor.demo_quote', 'state': '100', 'platform': 'easy_stock',
             'attributes': {'symbol': 'DEMO', 'friendly_name': 'Demo quote'}}]}
        with patch.object(editor_local, 'demo_fixture', return_value=(fixture, {})), \
                patch.object(editor_local, 'DemoHTTPServer') as server:
            instance = build_server(variant=variant, state_path=Path(directory) / f'{variant}.json')
            handler_type = server.call_args.args[1].func
            handler = handler_type.__new__(handler_type)
            handler.server = instance
            handler.reply = lambda value, status=200: (status, json.loads(json.dumps(value)))
            return handler

    def request(self, handler, path, method='GET', body=None):
        raw = json.dumps(body).encode() if body is not None else b''
        handler.path, handler.command = path, method
        handler.headers = {'Content-Length': str(len(raw))}
        handler.rfile = io.BytesIO(raw)
        return handler.do_GET() if method == 'GET' else handler.mutation()

    def test_csi_settings_and_local_status(self):
        with tempfile.TemporaryDirectory() as directory:
            for board in ('panels3', 'panels3-ws4', 'panel4', 'panel86-v1', 'panel86-v3', 'panel10', 'tab5', 'paneljc', 'paneljc-v2'):
                with self.subTest(board=board):
                    handler = self.handler(board, directory)
                    features = self.request(handler, '/api/version')[1]['capabilities']['features']
                    path = '/api/settings'
                    supported = board in ('panels3', 'panels3-ws4')
                    self.assertEqual(features['wifi_csi'], supported)
                    initial = self.request(handler, path)[1]
                    self.assertEqual('wifi_csi' in initial, supported)
                    self.assertEqual(initial.get('wifi_csi_available', False), supported)
                    poll = self.request(handler, path + '?network_only=1')[1]
                    self.assertIs(poll['wifi_csi_available'], supported)
                    self.assertNotIn('wifi_csi', poll)
                    options = dict(enabled=True, sensitivity=9, hold_seconds=60, night_wake=True)
                    result = self.request(handler, path, 'PUT', {'wifi_csi': options})
                    if not supported:
                        self.assertEqual(result[0], 400)
                        continue
                    self.assertEqual(result[0], 200)
                    self.assertEqual(initial['wifi_csi_status']['state'], 'off')
                    for invalid in ({'sensitivity': True}, {'hold_seconds': 3}, {'enabled': 1}, {'night_wake': 'yes'}):
                        self.assertEqual(self.request(handler, path, 'PUT', {'wifi_csi': invalid})[0], 400)
                    saved = self.request(self.handler(board, directory), path)[1]
                    self.assertEqual(saved['wifi_csi'], options)
                    self.assertEqual(saved['wifi_csi_status']['state'], 'waiting')

    def test_default_board_capabilities_and_external_camera_round_trip(self):
        with tempfile.TemporaryDirectory() as directory:
            for variant in ('panel4', 'panel86-v1', 'panel86-v3', 'panel10', 'paneljc', 'paneljc-v2', 'tab5', 'panels3', 'panels3-ws4'):
                with self.subTest(variant=variant):
                    handler = self.handler(variant, directory)
                    manifest = self.request(handler, '/api/version')[1]['capabilities']
                    self.assertEqual(manifest['schema_version'], 1)
                    if variant == 'panels3-ws4':
                        features = manifest['features']
                        self.assertTrue(features['wifi'] and features['wifi_ap'])
                        self.assertFalse(any(features[k] for k in ('hosted_c6', 'ethernet', 'local_camera', 'voice_assistant', 'sound')))
                    self.assertEqual(manifest['limits']['relay_count'], 2 if variant.startswith('panel86-') else 0)
                    path = '/api/camera/config'
                    io_status, io = self.request(handler, '/api/board/io')
                    self.assertEqual(io_status, 200 if variant.startswith('panel86-') else 404)
                    if io_status == 200:
                        self.assertEqual(io['relays'], [False, False])
                        self.assertEqual(io['baud'], 115200)
                    config = self.request(handler, path)[1]
                    self.assertEqual(config['motion_supported'], manifest['features']['ambient_camera'])
                    self.assertEqual(config['supported'], variant == 'panel10')
                    sources = [{'id': 'entry', 'name': 'Entry', 'source': 'http',
                                'snapshot_url': 'http://example.invalid/still.jpg'}]
                    self.assertEqual(self.request(handler, path, 'PUT', {'sources': sources})[0], 200)
                    restored = self.request(self.handler(variant, directory), path)[1]
                    self.assertEqual(restored['sources'][0]['id'], 'entry')
                    self.assertEqual(restored['local'], config['local'])
                    if not config['supported']:
                        self.assertEqual(self.request(handler, path, 'PUT', {'sources': [], 'local': {'enabled': True}})[0], 400)
                        self.assertEqual(self.request(handler, path)[1], restored)
                    layout_path = '/api/layout'
                    tile = {'id': 'preview', 'type': 'camera_tile', 'camera_source': 'entry'}
                    layout = {'pages': [{'id': 'p1', 'widgets': [tile]}]}
                    self.assertEqual(self.request(handler, layout_path, 'PUT', layout)[0], 200)
                    tile['camera_source'] = 'local'
                    expected_status = 200 if config['supported'] else 400
                    self.assertEqual(self.request(handler, layout_path, 'PUT', layout)[0], expected_status)
                    loaded = self.request(self.handler(variant, directory), layout_path)[1]
                    self.assertEqual(loaded['pages'][0]['widgets'][0]['camera_source'], 'local' if config['supported'] else 'entry')

    def test_ha_choice_persists_and_hides_synthetic_readings_without_saving_tokens(self):
        with tempfile.TemporaryDirectory() as directory:
            handler = self.handler('panel10', directory)
            get = lambda path: self.request(handler, path)[1]
            put = lambda body: self.request(handler, '/api/settings', 'PUT', body)
            self.assertTrue(get('/api/settings')['ha']['enabled'])
            self.assertEqual(put({'ha': {'enabled': 'false'}})[0], 400)
            ack = put({'ha': {'enabled': False, 'access_token': 'synthetic-secret'}})[1]
            self.assertFalse(ack['ha_enabled'])
            self.assertNotIn('synthetic-secret', (Path(directory) / 'panel10.json').read_text(encoding='utf-8'))
            handler = self.handler('panel10', directory)
            self.assertFalse(get('/api/settings?time_only=1')['ha_enabled'])
            self.assertEqual(get('/api/state')['items'], [])
            self.assertEqual(get('/api/ha/light_entities?status_only=1')['status'], 'disabled')
            self.assertTrue(put({'ha': {'enabled': True}})[1]['ha_enabled'])
            self.assertEqual(get('/api/state')['ha_epoch'], ack['ha_epoch'] + 1)
            self.assertTrue(get('/api/state')['items'])

    def test_capacity_metadata_and_atomic_total_limit_on_all_variants(self):
        with tempfile.TemporaryDirectory() as directory:
            for variant, page_limit, widget_limit in [('panel4', 8, 224), ('panel10', 12, 224),
                    ('paneljc', 12, 224), ('paneljc-v2', 12, 224), ('tab5', 12, 224), ('panels3', 5, 160),
                    ('panels3-ws4', 5, 160)]:
                with self.subTest(variant=variant):
                    handler = self.handler(variant, directory)
                    status, limits = self.request(handler, '/api/layout?limits=1')
                    self.assertEqual(status, 200)
                    self.assertEqual(limits['max_pages'], page_limit)
                    self.assertEqual(limits['max_widgets_per_page'], 32)
                    self.assertEqual(limits['max_widgets_total'], widget_limit)
                    self.assertNotIn('pages', limits)
                    original = self.request(handler, '/api/layout')[1]
                    pages = [{'id': f'p{p}', 'visible': False, 'widgets': [
                        {'id': f'w{p}_{w}'} for w in range(32)]} for p in range(widget_limit // 32)]
                    pages.append({'id': 'overflow', 'widgets': [{'id': 'overflow'}]})
                    layout = {'version': 1, 'pages': pages}
                    self.assertEqual(self.request(handler, '/api/layout', 'PUT', layout)[0], 400)
                    self.assertEqual(self.request(handler, '/api/layout')[1], original)
                    pages.pop()
                    self.assertEqual(self.request(handler, '/api/layout', 'PUT', layout)[0], 200)
                    self.assertEqual(self.request(handler, '/api/layout')[1], layout)
                    stored = json.loads((Path(directory) / f'{variant}.json').read_text())
                    self.assertEqual(stored['/api/layout'], layout)

    def test_layout_limit_does_not_interfere_with_knx_configuration(self):
        with tempfile.TemporaryDirectory() as directory:
            handler = self.handler('panel10', directory)
            original = self.request(handler, '/api/layout')[1]
            config = {'media_type': 'knx_ip', 'comObjects': []}
            self.assertEqual(self.request(handler, '/api/knx/config', 'PUT', config)[0], 200)
            self.assertEqual(self.request(handler, '/api/knx/config')[1], config)
            self.assertEqual(self.request(handler, '/api/layout')[1], original)

    def test_knx_widget_picker_uses_saved_objects_offline(self):
        with tempfile.TemporaryDirectory() as directory:
            handler = self.handler('panel10', directory)
            config = {'media_type': 'knx_ip', 'comObjects': [
                {'id': 'level', 'name': 'Desk', 'datapoint_type': 'DPT-5.001', 'group_address': '1/0/1',
                 'readable': True, 'writable': True}]}
            self.assertEqual(self.request(handler, '/api/knx/config', 'PUT', config)[0], 200)
            page = self.request(handler, '/api/knx/objects?offset=0')[1]
            self.assertEqual(page['objects'][0]['widget_types'],
                             ['sensor', 'gauge', 'graph', 'slider', 'light_tile', 'scene_tile'])
            self.assertEqual(page['objects'][0]['widget_roles'],
                             ['brightness_command', 'brightness_feedback', 'value_feedback', 'number_feedback', 'action'])
            self.assertFalse(page['objects'][0]['live_feedback'])
            self.assertEqual(page['state'], 'disabled')

    def test_knx_switch_lifetime_survives_registry_edits_and_invalidates_late_work(self):
        with tempfile.TemporaryDirectory() as directory:
            h = self.handler('panel10', directory)
            read = lambda: self.request(h, '/api/knx')[1]
            switch = lambda enabled: self.request(h, '/api/knx', 'PUT', {'enabled': enabled})[1]
            original = read()
            self.assertFalse(original['enabled'])
            enabled = switch(True)
            self.assertEqual(read(), enabled)
            self.assertEqual(switch(True), enabled)
            config = {'media_type': 'knx_ip', 'comObjects': []}
            saved = self.request(h, '/api/knx/config', 'PUT', config)[1]
            self.assertEqual(saved['enable_session'], enabled['enable_session'])
            self.assertGreater(saved['generation'], enabled['generation'])
            disabled = switch(False)
            self.assertEqual(disabled['enable_session'], original['enable_session'] + 2)
            self.assertEqual(disabled['instance'], original['instance'])
            self.assertEqual(self.request(h, '/api/knx/command', 'POST',
                                         {'object_id': 'unused', 'action': 'read'})[0], 400)
            reopened = self.handler('panel10', directory)
            self.assertFalse(self.request(reopened, '/api/knx')[1]['enabled'])
            self.assertEqual(self.request(reopened, '/api/knx/config')[1], config)

    def test_full_knx_registry_survives_rejected_replacement(self):
        with tempfile.TemporaryDirectory() as directory:
            handler = self.handler('panel10', directory)
            points = [{'id': f'point-{i}', 'name': 'Lighting', 'description': 'A' * 160,
                       'group_address': f'1/{i // 256}/{i % 256}', 'datapoint_type': 'DPT-1.001',
                       'readable': True, 'writable': True} for i in range(512)]
            config = {'media_type': 'knx_ip', 'comObjects': points}
            self.assertGreater(len(json.dumps(config).encode()), 131072)
            self.assertEqual(self.request(handler, '/api/knx/config', 'PUT', config)[0], 200)
            page = self.request(handler, '/api/knx/objects?offset=500')[1]
            self.assertEqual([o['id'] for o in page['objects']], [o['id'] for o in points[500:]])
            self.assertFalse(page['has_more'])
            self.assertEqual(self.request(handler, '/api/knx/objects?offset=512')[1]['objects'], [])
            self.assertEqual(self.request(handler, '/api/knx/objects?offset=513')[0], 400)
            extra = dict(points[0], id='point-512', group_address='1/2/0')
            invalid = dict(config, comObjects=points + [extra])
            rejected, error = self.request(handler, '/api/knx/config', 'PUT', invalid)
            self.assertEqual(rejected, 400)
            self.assertEqual(error['error'], 'Too many KNX communication objects')
            self.assertEqual(self.request(handler, '/api/knx/config')[1], config)
            self.assertEqual(self.request(handler, '/api/knx/objects?offset=500')[1], page)


class LocalEditorTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.state = Path(self.temp.name) / 'state.json'
        self.opener = build_opener(ProxyHandler({}))
        self.start()

    def start(self):
        self.server = build_server(port=0, state_path=self.state, default_ui='spike')
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.base = f'http://127.0.0.1:{self.server.server_port}'

    def stop(self):
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()

    def tearDown(self):
        self.stop()
        self.temp.cleanup()

    def request(self, path, method='GET', body=None, origin=None):
        headers = {'Content-Type':'application/json'}
        if origin: headers['Origin'] = origin
        data = json.dumps(body).encode() if body is not None else None
        request = Request(self.base + path, data=data, headers=headers, method=method)
        try:
            with self.opener.open(request, timeout=5) as response:
                return response.status, response.read()
        except HTTPError as error:
            try: return error.code, error.read()
            finally: error.close()

    def test_save_reload_and_restart_share_one_layout(self):
        _, raw = self.request('/api/layout')
        layout = json.loads(raw)
        layout['pages'][0]['widgets'][0]['title'] = 'Local draft'
        status, _ = self.request('/api/layout', 'PUT', layout, self.base)
        self.assertEqual(status, 200)
        self.assertEqual(json.loads(self.state.read_text())['/api/layout'], layout)
        # HTML view requests must not save or rewrite the persistent state.
        saved = self.state.read_bytes()
        for view, path in (('classic', '/?ui=classic'), ('spike', '/?ui=spike'), ('spike', '/')):
            status, html = self.request(path)
            self.assertEqual(status, 200)
            self.assertIn(b'/__local__/local-editor.js', html)
            self.assertNotIn(b'/source.js', html)
            self.assertNotIn(b'data-part=', html)
            for control in (b'settingsPageAnimations', b'inspectorGroupStyle', b'addTileOverlay'):
                self.assertEqual(html.count(b'id="' + control + b'"'), 1)
            self.assertLess(html.index(b'/__local__/local-editor.js'), html.index(b'/js/main.js'))
            self.assertEqual(b'/__local__/spike.js' in html, view == 'spike')
            self.assertEqual(b'/__local__/entity-fields.js' in html, view == 'spike')
            if view == 'spike':
                self.assertLess(html.index(b'/__local__/entity-fields.js'), html.index(b'/__local__/spike.js'))
            self.assertEqual(self.state.read_bytes(), saved)
        self.stop()
        self.start()
        self.assertEqual(json.loads(self.request('/api/layout')[1]), layout)
        self.assertEqual(self.request('/__local__/entity-fields.js')[0], 200)

    def test_capacity_endpoint_and_total_widget_save_limit(self):
        status, raw = self.request('/api/layout?limits=1')
        self.assertEqual(status, 200)
        limits = json.loads(raw)
        self.assertEqual(limits['max_pages'], 12)
        self.assertEqual(limits['max_widgets_per_page'], 32)
        self.assertEqual(limits['max_widgets_total'], 224)
        self.assertNotIn('pages', limits)
        original = self.request('/api/layout')[1]
        pages = [{'id': f'p{p}', 'widgets': [{'id': f'w{p}_{w}'} for w in range(32)]} for p in range(7)]
        pages.append({'id': 'p7', 'widgets': [{'id': 'overflow'}]})
        status, _ = self.request('/api/layout', 'PUT', {'version': 1, 'pages': pages}, self.base)
        self.assertEqual(status, 400)
        self.assertEqual(self.request('/api/layout')[1], original)
        pages[-1]['widgets'] = []
        self.assertEqual(self.request('/api/layout', 'PUT', {'version': 1, 'pages': pages}, self.base)[0], 200)

    def test_brightness_preview_is_temporary_and_updates_do_not_extend_it(self):
        original = json.loads(self.request('/api/settings')[1])
        status, raw = self.request('/api/display/test', 'POST', {'action':'start', 'kind':'night', 'percent':0})
        self.assertEqual(status, 200)
        self.assertTrue(json.loads(raw)['active'])
        self.assertTrue(json.loads(raw)['local_only'])
        until = self.server.local_store.display_test['until']
        _, raw = self.request('/api/display/test', 'POST', {'action':'update', 'percent':7})
        self.assertEqual(json.loads(raw)['brightness_percent'], 7)
        self.assertEqual(self.server.local_store.display_test['until'], until)
        self.assertEqual(json.loads(self.request('/api/settings')[1]), original)
        self.assertFalse(self.state.exists())
        self.assertEqual(self.request('/api/display/test', 'POST', {'action':'start','kind':'night','percent':101})[0], 400)
        self.assertEqual(self.request('/api/display/test', 'POST', {'action':'start','kind':'night','percent':True})[0], 400)
        self.assertFalse(json.loads(self.request('/api/display/test', 'POST', {'action':'stop'})[1])['active'])
        self.assertFalse(json.loads(self.request('/api/display/test', 'POST', {'action':'update','percent':3})[1])['active'])
        self.request('/api/display/test', 'POST', {'action':'start','kind':'dim','percent':20})
        self.server.local_store.display_test['until'] = 0
        self.assertFalse(json.loads(self.request('/api/display/test')[1])['active'])

    def test_display_preferences_survive_a_local_restart(self):
        hardware = {'night_enabled':False, 'night_brightness_percent':7, 'dim_brightness':20}
        self.assertEqual(self.request('/api/settings', 'PUT', {'hardware':hardware})[0], 200)
        self.stop(); self.start()
        for key,value in hardware.items():
            self.assertEqual(json.loads(self.request('/api/settings')[1])['hardware'][key], value)
        self.assertFalse(json.loads(self.request('/api/display/test')[1])['active'])

    def test_device_commands_and_foreign_origin_cannot_write(self):
        _, raw = self.request('/api/layout')
        self.assertEqual(self.request('/api/layout', 'PUT', json.loads(raw), 'https://example.org')[0], 403)
        for path in ('/api/reboot', '/api/ota/upload', '/api/ha/service', '/api/wifi'):
            self.assertEqual(self.request(path, 'POST', {})[0], 405)
        self.assertFalse(self.state.exists())
        self.assertEqual(self.request('/api/layout', 'PUT', {'pages':None})[0], 400)
        self.assertFalse(self.state.exists())

    def test_empty_layout_survives_save_and_restart(self):
        layout = {'version':1, 'pages':[]}
        self.assertEqual(self.request('/api/layout', 'PUT', layout)[0], 200)
        self.stop(); self.start()
        self.assertEqual(json.loads(self.request('/api/layout')[1]), layout)

    def test_quote_search_offers_ten_values_and_filters_by_name(self):
        status, raw = self.request('/api/ha/light_entities?domain=sensor&search=demo')
        self.assertEqual(status, 200)
        quotes = [item for item in json.loads(raw)['items'] if item['search_flags'] & 8]
        self.assertEqual(len(quotes), 10)
        status, raw = self.request('/api/ha/light_entities?domain=sensor&search=apple')
        self.assertEqual(status, 200)
        self.assertEqual([item['id'] for item in json.loads(raw)['items']], ['sensor.demo_tech'])



class AllWidgetsDemoTest(unittest.TestCase):
    def test_shared_demo_reports_device_classes_without_capture_only_overrides(self):
        expected = {
            'sensor.demo_room_temperature': 'temperature', 'sensor.demo_humidity': 'humidity',
            'sensor.demo_power': 'power', 'sensor.demo_robot_battery': 'battery',
            'sensor.demo_car_battery': 'battery', 'sensor.demo_evcc_soc': 'battery',
            'sensor.demo_evcc_energy': 'energy', 'sensor.demo_evcc_remaining': 'duration',
            'sensor.demo_printer_nozzle': 'temperature', 'sensor.demo_printer_bed': 'temperature',
            'sensor.demo_car_interior_temperature': 'temperature',
            'sensor.demo_solar_today': 'energy', 'sensor.demo_portfolio_value': 'monetary',
            'binary_sensor.demo_front_door': 'door', 'binary_sensor.demo_motion': 'motion',
            'cover.demo_blind': 'blind', 'switch.demo_lamp': 'outlet',
            'media_player.demo_music': 'speaker', 'media_player.demo_sonos': 'speaker',
        }
        for all_widgets in (False, True):
            responses, _ = demo_responses('paneljc', all_widgets=all_widgets)
            entities = {e['id']: e for e in responses['/api/entities']['items']}
            for entity_id, device_class in expected.items():
                self.assertEqual(entities[entity_id]['device_class'], device_class, entity_id)
            self.assertEqual(entities['sensor.demo_printer_status']['device_class'], '')

    def test_all_types_bindings_geometry_and_save_budget(self):
        root = Path(__file__).resolve().parents[2]
        registry = (root / 'main/layout/widget_types.c').read_text().split('s_variant_sizes')[0]
        # The legacy forecast tile is shown by the weather tile's switch (weather_view / weather_selector).
        types = set(re.findall(r'\{"([a-z0-9_]+)",\s*\{', registry)) - {'roborock_tile'}
        for variant in ('paneljc', 'paneljc-v2', 'panel10', 'tab5'):
            with self.subTest(variant=variant):
                fixture = all_widgets_fixture(variant)
                widgets = [w for p in fixture['pages'] for w in p['widgets']]
                self.assertEqual({w['type'] for w in widgets}, types)
                self.assertEqual(len(fixture['pages']), 11)
                # Compact navigation needs a distinct, explicit icon for every page.
                icons = [page['icon'] for page in fixture['pages']]
                self.assertEqual(len(set(icons)), len(icons))
                self.assertNotIn('none', icons)
                entities = {s['entity_id'] for s in fixture['states']}

                def bindings(value):
                    if isinstance(value, dict):
                        for key, child in value.items():
                            if key.endswith('entity_id') and child:
                                self.assertIn(child, entities, key)
                            elif key == 'room_entities':
                                self.assertTrue(set(child) <= entities)
                            else: bindings(child)
                    elif isinstance(value, list):
                        for child in value: bindings(child)
                bindings(fixture['pages'])
                for page in fixture['pages']:
                    for i, widget in enumerate(page['widgets']):
                        r = widget['rect']
                        self.assertGreaterEqual(min(r['x'], r['y']), 0)
                        self.assertLessEqual(r['x'] + r['w'], 1280)
                        self.assertLessEqual(r['y'] + r['h'], 600)
                        for other in page['widgets'][i + 1:]:
                            b = other['rect']
                            self.assertTrue(r['x'] + r['w'] <= b['x'] or b['x'] + b['w'] <= r['x'] or
                                            r['y'] + r['h'] <= b['y'] or b['y'] + b['h'] <= r['y'])
                responses, templates = demo_responses(variant, all_widgets=True)
                self.assertLess(len(json.dumps(responses['/api/layout'], ensure_ascii=False).encode()), 32768)
                self.assertIn('empty_tile', templates)
                # Heavy Inspectors must exercise their optional bindings, not just show blank forms.
                for kind, minimum in [('energy_timeline', 7), ('car_widget', 6), ('bambu_printer', 10), ('wallbox_evcc', 11), ('vacuum_tile', 4)]:
                    sample = next(w for w in widgets if w['type'] == kind)
                    self.assertGreaterEqual(sum(bool(v) for k, v in sample.items() if k.endswith('entity_id')), minimum)

    def test_stock_demo_covers_all_views_and_ten_searchable_quotes(self):
        for variant in ('paneljc', 'tab5'):
            responses, _ = demo_responses(variant, all_widgets=True)
            page = next(p for p in responses['/api/layout']['pages'] if p['title'] == 'Aktien & ETFs')
            widgets = page['widgets']
            self.assertEqual([w['stock_view'] for w in widgets], ['list', 'chart', 'grid'])
            self.assertEqual(len({(w['entity_id'], tuple(w['stock_entities'])) for w in widgets}), 1)
            self.assertEqual({w['stock_period'] for w in widgets}, {'ytd'})
        for all_widgets in (False, True):
            responses, _ = demo_responses('paneljc', all_widgets=all_widgets)
            quotes = [e for e in responses['/api/entities']['items'] if e['search_flags'] & 8]
            self.assertEqual(len(quotes), 10)
            self.assertEqual(len({e['id'] for e in quotes}), 10)
            states = {s['entity_id']: s for s in responses['/api/state']['items']}
            for quote in quotes:
                self.assertTrue(states[quote['id']]['attributes']['symbol'])
                self.assertTrue(float(states[quote['id']]['state']) > 0)

    def test_demo_uses_separate_default_save_file(self):
        with tempfile.TemporaryDirectory() as directory:
            # Inspect construction without persisting anything in the repository.
            original = build_server(port=0)
            demo = build_server(port=0, all_widgets=True)
            try:
                self.assertNotEqual(original.local_store.path, demo.local_store.path)
                self.assertEqual(len(demo.local_store.seed['/api/layout']['pages']), 11)
            finally:
                original.server_close()
                demo.server_close()
        with self.assertRaises(ValueError): all_widgets_fixture('panel4')


class LocalEditorLaunchTest(unittest.TestCase):
    def test_enter_opens_the_root_url_but_closed_stdin_does_not(self):
        url = 'http://127.0.0.1:18766/'
        with patch('builtins.input', return_value=''), patch.object(editor_local.webbrowser, 'open', return_value=True) as browser:
            editor_local.open_browser_on_enter(url)
            browser.assert_called_once_with(url)
        with patch('builtins.input', side_effect=EOFError), patch.object(editor_local.webbrowser, 'open') as browser:
            editor_local.open_browser_on_enter(url)
            browser.assert_not_called()

    def test_browser_failure_keeps_a_manual_url_available(self):
        url = 'http://127.0.0.1:18766/'
        with patch('builtins.input', return_value=''), patch.object(editor_local.webbrowser, 'open', side_effect=OSError), patch('builtins.print') as output:
            editor_local.open_browser_on_enter(url)
            output.assert_called_once_with(f'Could not open the browser. Open {url} manually.', flush=True)

    def test_noninteractive_start_serves_without_waiting_for_input(self):
        server = Mock(server_port=18766)
        server.serve_forever.side_effect = KeyboardInterrupt
        with patch.object(sys, 'argv', ['editor_local.py']), patch.object(editor_local, 'build_server', return_value=server), \
                patch.object(sys.stdin, 'isatty', return_value=False), patch.object(editor_local.threading, 'Thread') as thread, \
                patch('builtins.print') as output:
            editor_local.main()
            output.assert_any_call('Local editor: http://127.0.0.1:18766/', flush=True)
            thread.assert_not_called()
        server.serve_forever.assert_called_once()
        server.server_close.assert_called_once()

    def test_startup_selects_all_widgets_without_overriding_explicit_layouts(self):
        cases = [([], True), (['--ui', 'spike'], True), (['--demo', 'compact'], False),
                 (['--fixture', 'custom.json'], False), (['--variant', 'panel4'], False),
                 (['--variant', 'tab5'], True), (['--demo', 'all'], True)]
        for arguments, expected in cases:
            with self.subTest(arguments=arguments):
                server = Mock(server_port=18766)
                server.serve_forever.side_effect = KeyboardInterrupt
                with patch.object(sys, 'argv', ['editor_local.py', *arguments]), \
                        patch.object(editor_local, 'build_server', return_value=server) as build, \
                        patch.object(sys.stdin, 'isatty', return_value=False), patch('builtins.print'):
                    editor_local.main()
                    self.assertEqual(build.call_args.kwargs['all_widgets'], expected)


if __name__ == '__main__': unittest.main()
