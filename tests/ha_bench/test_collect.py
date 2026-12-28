# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Test the read-only probes on a real HTTP loopback socket and synthetic logs."""
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import threading
import unittest

from collect import MAX_BYTES, Panel, ProbeError, identify, serial_event


VERSION = dict(project="betta-ha-panel-s3", board="Guition ESP32-S3-4848S040",
               git_commit="b72b7bb6", build_time="01:02:03", uptime_s=100, ota_image_state="valid",
               screen_w=480, screen_h=480, memory=dict(free_heap_internal=24576, min_free_heap_internal=1624,
                                                       largest_free_block_internal=14336, free_psram=1262972))
HEALTH = dict(timeouts=1, rejected=0, send_failures=0, rx_drops=0, recoveries=0, busy_ms=0,
              last_success_age_ms=None, failed_request="energy_preferences", last_failure="timeout", degraded=True)
OTA = dict(running=False, running_partition="ota_1", state="idle", slot_size=6815744)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        self.server.seen.append((self.path, self.headers.get("Authorization")))
        self.send_response(self.server.status)
        if self.server.status == 302:
            self.send_header("Location", "/forbidden")
        self.end_headers()
        self.wfile.write(self.server.body)


class ProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = HTTPServer(("127.0.0.1", 0), Handler)
        cls.addClassCleanup(cls.server.server_close)
        thread = threading.Thread(target=cls.server.serve_forever, args=(0.025,), daemon=True)
        thread.start()
        cls.addClassCleanup(thread.join)
        cls.addClassCleanup(cls.server.shutdown)
        cls.panel = Panel(*cls.server.server_address, headers={"Authorization": "bench-only"})

    def setUp(self):
        self.server.seen = []

    def probe(self, kind, body, status=200):
        self.server.status = status
        self.server.body = body if isinstance(body, bytes) else json.dumps(body).encode()
        return self.panel.read(kind)

    def test_read_only_routes_strip_unrelated_data(self):
        version = self.probe("version", dict(VERSION, wifi_diag="private"))
        ota = self.probe("ota", dict(OTA, source="private"))
        identify(version, ota)
        self.assertNotIn("wifi_diag", version)
        self.assertEqual(version["free_heap_internal"], 24576)
        self.assertEqual(ota, OTA)
        tasks = self.probe("tasks", dict(VERSION, tasks=[
            dict(name="ha_client", stack_free_min=2050), dict(name="ha_client", stack_free_min=1901),
            dict(name="httpd", stack_free_min=5160), dict(name="private", stack_free_min=1000)]))
        self.assertEqual(tasks["stacks"], {"ha_client": 1901, "httpd": 5160})
        self.assertEqual(tasks["stack_counts"], {"ha_client": 2, "httpd": 1})
        self.assertEqual(self.probe("diagnostics", dict(requests=dict(HEALTH, token="private"),
                                                        missing_entities=["private"])), HEALTH)
        clock = dict(clock_valid=True, ha_connected=True, ha_enabled=True, ha_epoch=1)
        self.assertEqual(self.probe("clock", dict(clock, local_time="private")), clock)
        energy = dict(available=True, revision=5, updated_unix_ms=20200, from_grid_kwh=7.0)
        self.assertEqual(self.probe("energy", dict(energy, gas_unit="private")), energy)
        self.assertEqual(self.server.seen, [("/api/version", None)] + [
            (path, "bench-only") for path in ("/api/ota/status", "/api/version?tasks=1", "/api/ha/diagnostics",
                                             "/api/settings?time_only=1", "/api/ha/energy")])

    def test_energy_config_timeout(self):
        health = dict(HEALTH, failed_request="energy_config")
        self.assertEqual(self.probe("diagnostics", dict(requests=health)), health)
        self.assertEqual(serial_event("W ha_client: HA energy_config request timed out (id=481)"),
                         dict(event="timeout", kind="energy_config", id=481))

    def test_reject_mismatch_or_missing_evidence(self):
        for version, ota in ((dict(VERSION, project="betta-ha-panel-s3-ws4"), OTA),
                             (dict(VERSION, screen_w=720), OTA), (dict(VERSION, ota_image_state="pending"), OTA),
                             (VERSION, dict(OTA, running=True)), (VERSION, dict(OTA, running_partition="factory"))):
            with self.subTest(version=version, ota=ota), self.assertRaises(ProbeError):
                identify(version, ota)
        for kind, body in (("version", dict(VERSION, board="wrong")), ("diagnostics", {}),
                           ("diagnostics", dict(requests=dict(HEALTH, timeouts=True))),
                           ("diagnostics", dict(requests=dict(HEALTH, failed_request="private"))),
                           ("energy", dict(from_grid_kwh=float("nan"))), ("tasks", dict(VERSION, tasks=[])),
                           ("clock", b'{"private":'), ("diagnostics", b" " * (MAX_BYTES + 1))):
            with self.subTest(kind=kind), self.assertRaises(ProbeError) as caught:
                self.probe(kind, body)
            self.assertNotIn("private", str(caught.exception))

    def test_no_redirect_retry_or_arbitrary_target(self):
        for host in ("0.0.0.0", "example.org", "192.0.2.1", "127.0.0.1:23", "169.254.1.2"):
            with self.subTest(host=host), self.assertRaises(ProbeError):
                Panel(host)
        with self.assertRaises(ProbeError):
            self.panel.read("/api/settings")
        for status in (302, 401, 503):
            with self.assertRaisesRegex(ProbeError, f"^HTTP_{status}$"):
                self.probe("diagnostics", b"private", status)
        self.assertEqual(len(self.server.seen), 3)


class SerialTests(unittest.TestCase):
    def test_project_numeric_evidence(self):
        self.assertEqual(serial_event("W ha_client: HA energy_statistics request timed out (id=482)"),
                         dict(event="timeout", kind="energy_statistics", id=482))
        self.assertEqual(serial_event("BG budget=protect free_internal=7771 ws_q=0/96 (0%) ws_err_streak=0"),
                         dict(event="budget", level="protect", free_heap_internal=7771,
                              ws_queue=0, ws_capacity=96, ws_err_streak=0))
        self.assertEqual(serial_event("mem[ws_connected] int_free=12000 int_largest=9000 int_min=900 "
                                      "heap8_free=86000 psram_free=74000"),
                         dict(event="memory", free_heap_internal=12000, largest_free_block_internal=9000,
                              min_free_heap_internal=900, free_psram=74000))
        self.assertEqual(serial_event("HA energy preferences request failed"),
                         dict(event="rejected", kind="energy_preferences"))
        self.assertEqual(serial_event("WebSocket disconnected private"), dict(event="ws_disconnected"))
        self.assertIsNone(serial_event("HA private request timed out (id=42)"))
        self.assertIsNone(serial_event("Wi-Fi private"))
