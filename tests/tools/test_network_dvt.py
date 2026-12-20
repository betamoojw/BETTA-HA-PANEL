# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Offline DVT contract tests. Only the transport test opens a loopback listener."""
from contextlib import redirect_stderr, redirect_stdout
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, HTTPServer
from io import StringIO
import csv
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import threading
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import network_dvt as cli
import dvt_api as api
from dvt_cases import CASES, PROJECTS, WIRED
from dvt_mock import Transcript
from dvt_runner import Operator, run


def config(board="panel86-v1"):
    data = json.loads((cli.DVT / "bench.example.json").read_text(encoding="utf-8"))
    return dict(data, variant=board)


def replay(case, change=None, board="panel86-v1"):
    cfg = config(board)
    fake = Transcript(cfg, case)
    get = fake.get

    def intercept(host, path):
        response = get(host, path)
        if change:
            change(fake, path, response)
        return response

    fake.get = intercept
    return run(cfg, case, "mock", fake, fake)


def mutate(step, path, keys, new):
    def change(fake, uri, data):
        if fake.step == step and path == uri:
            for key in keys[:-1]:
                data = data[key]
            data[keys[-1]] = new
    return change


class NetworkDVT(unittest.TestCase):
    def invoke(self, *args, code=0):
        with TemporaryDirectory() as directory, redirect_stdout(StringIO()), redirect_stderr(StringIO()):
            with patch("socket.getaddrinfo", side_effect=AssertionError("DNS access")), \
                    patch("socket.socket", side_effect=AssertionError("network access")), \
                    patch.object(cli, "credentials", side_effect=AssertionError("credential access")):
                self.assertEqual(cli.main(["--out", directory, *args]), code)
            folders = list(Path(directory).iterdir())
            if code == 2:
                self.assertEqual(folders, [])
                return
            self.assertEqual(len(folders), 1)
            with (folders[0] / "matrix.csv").open(encoding="utf-8-sig", newline="") as stream:
                matrix = list(csv.DictReader(stream))
            report = (folders[0] / "report.zh-CN.md").read_text(encoding="utf-8")
            data = json.loads((folders[0] / "results.json").read_text(encoding="utf-8"))
            return data, matrix, report

    def test_offline_default_matrix(self):
        data, matrix, report = self.invoke()
        self.assertEqual(data["mode"], "dry-run")
        self.assertCountEqual((row["固件配置"] for row in matrix), PROJECTS.keys())
        self.assertIn("panels3-ws4", PROJECTS)
        self.assertEqual(len(data["results"]), 112)
        self.assertTrue(all(not r["steps"] and r["hardware"] == "NOT_TESTED" for r in data["results"]))
        self.assertIn("未连接设备", report)
        for row in matrix:
            board = row["固件配置"]
            self.assertEqual(row["WIFI"], "PLANNED")
            self.assertEqual(row["ETH"], "PLANNED" if board in WIRED else "N/A")

    def test_mock_matrix_no_socket_no_hardware_credit(self):
        data, matrix, report = self.invoke("--mode", "mock")
        self.assertEqual(data["summary"], {"counts": {"MOCK_OK": 112}, "hardware_pass": 0})
        self.assertIn("不计入实机验收", report)
        self.assertNotIn("PASS", str(matrix))
        for r in data["results"]:
            self.assertEqual(r["hardware"], "NOT_TESTED")
            self.assertEqual(len(r["steps"]), len(CASES[r["case"]].steps))
            self.assertTrue(all(len(p["samples"]) == 2 for p in r["steps"]))

    def test_gate_rejects_incomplete_or_example_live_selection(self):
        self.invoke("--mode", "live", code=2)
        self.invoke("--mode", "live", "--case", "CAP", "--config", str(cli.DVT / "bench.example.json"),
                    "--authorize-read", "EXAMPLE-ONLY", code=2)
        self.invoke("--variant", "panels3", "--case", "ETH", code=2)
        self.invoke("--authorize-read", "EXAMPLE-ONLY", code=2)
        cfg = config()
        fake = Transcript(cfg, "CAP")
        self.assertEqual(run(cfg, "CAP", "live", fake, fake)["hardware"], "BLOCKED")
        self.assertFalse(fake.calls)

    def test_missing_manual_evidence_cannot_pass(self):
        cfg = config()
        clock = Operator()
        fake = Transcript(cfg, "CAP")
        client = api.ReadOnly([cfg["wifi"]["dhcp"]["ip"]], {})
        clock.arm, clock.time, clock.sleep = fake.arm, fake.time, fake.sleep
        with patch.object(client, "get", side_effect=fake.get), patch("builtins.input", return_value=""), \
                patch("socket.socket", side_effect=AssertionError("network access")), redirect_stdout(StringIO()):
            record = run(cfg, "CAP", "live", client, clock)
        self.assertEqual(record["hardware"], "PENDING_REVIEW")
        self.assertEqual(record["manual"][0]["status"], "OPEN")

    def test_authentication_and_interruption_stay_blocked(self):
        cfg = config()
        fake = Transcript(cfg, "CAP")
        client = api.ReadOnly([cfg["wifi"]["dhcp"]["ip"]], {})
        clock = Operator()
        clock.arm = fake.arm
        for refusal in (api.Blocked("HTTP_401"), KeyboardInterrupt()):
            with patch.object(client, "get", side_effect=refusal):
                record = run(cfg, "CAP", "live", client, clock)
            self.assertEqual(record["hardware"], "BLOCKED")
            self.assertEqual(len(record["steps"][0]["samples"]), 1)

    def test_targets_and_resolvers(self):
        for bad in ("127.0.0.1", "10.0.0.1:80", "8.8.8.8", "localhost", "https://192.168.1.1"):
            cfg = config()
            cfg["wifi"]["dhcp"]["ip"] = bad
            with self.assertRaises((api.Blocked, ValueError)):
                api.validate(cfg)
        cfg = config()
        cfg["ethernet"]["static"]["dns1"] = cfg["wifi"]["dhcp"]["dns1"]
        with self.assertRaises(api.Blocked):
            api.validate(cfg)
        cfg = config()
        cfg["password"] = "do-not-store"
        with self.assertRaises(api.Blocked):
            api.validate(cfg)

    def test_manifest_matches_existing_editor_fixture(self):
        # The downloaded standalone kit need not include the entire docs toolchain.
        if not (ROOT / "tools/generate_docs_examples.py").exists():
            self.skipTest("repository-only fixture cross-check")
        sys.path.insert(0, str(ROOT / "tools"))
        try:
            from generate_docs_examples import demo_capabilities
        finally:
            sys.path.pop(0)
        for board in PROJECTS:
            if board == "panel10-ip101":
                continue
            cfg = config(board)
            fake = Transcript(cfg, "CAP")
            fake.arm(CASES["CAP"].steps[0])
            manifest = fake.get("unused", api.VERSION)["capabilities"]
            fixture = demo_capabilities(board)
            self.assertEqual(manifest["limits"], fixture["limits"])
            for key, value in manifest["features"].items():
                if key in fixture["features"]:
                    self.assertIs(fixture["features"][key], value, f"{board} {key}")

    def test_wrong_unit_or_build_stops_before_private_config(self):
        for path, keys, value in [
            (api.VERSION, ["project"], "betta-ha-panel-86-v3"),
            (api.VERSION, ["silicon", "chip_revision"], 300),
            (api.VERSION, ["capabilities", "features", "ethernet_ipv4"], False),
            (api.VERSION, ["git_commit"], "0e1b7a20-dirty"),
            (api.VERSION, ["safe_mode"], True),
            (api.NETWORK, ["network", "wifi", "mac"], "02:11:22:33:44:55"),
        ]:
            record = replay("WIFI", mutate("base", path, keys, value))
            self.assertEqual(record["status"], "MOCK_FAILED")
            self.assertNotIn(api.SETTINGS, record["steps"][0]["samples"][0]["requests"])

    def test_panel10_profiles_are_distinct(self):
        change = mutate("identity", api.VERSION, ["capabilities", "features", "ethernet"], True)
        self.assertEqual(replay("CAP", change, "panel10")["status"], "MOCK_FAILED")
        self.assertEqual(replay("CAP", change, "panel10-ip101")["status"], "MOCK_OK")

    def test_no_sta_boot_requires_correct_wired_mac(self):
        self.assertEqual(replay("WIRED_ONLY")["status"], "MOCK_OK")
        wrong = mutate("wired_only", api.NETWORK, ["network", "ethernet", "mac"], "02:0A:0B:0C:0D:0E")
        self.assertEqual(replay("WIRED_ONLY", wrong)["reason"], "wrong_wired_unit")

    def test_cycle_failures(self):
        cases = [
            ("WIFI", "trial_static", api.SETTINGS, ["wifi", "ipv4", "mode"], "static"),
            ("ETH", "trial_static", api.NETWORK, ["network", "apply", "confirmable"], False),
            ("ETH", "saved_static", api.NETWORK, ["network", "wifi", "dns1"], "192.168.42.4"),
            ("WIFI", "boot_static", api.SETTINGS, ["wifi", "ipv4", "mode"], "dhcp"),
            ("WIFI", "saved_dhcp", api.SETTINGS, ["wifi", "ipv4", "dns1"], ""),
            ("ETH", "boot_dhcp", api.NETWORK, ["network", "ethernet", "dns2"], "192.168.42.5"),
            ("WIFI", "boot_static", api.KNX, ["instance"], 11),
            ("WIFI", "trial_dhcp", api.NETWORK, ["network", "apply", "reconnect"], []),
        ]
        for case, step, path, keys, value in cases:
            with self.subTest(case=case, step=step):
                self.assertEqual(replay(case, mutate(step, path, keys, value))["status"], "MOCK_FAILED")

    def test_link_recovery_services_and_integrity(self):
        for step, path, keys, value in [
            ("unplug", api.NETWORK, ["network", "interface"], "ethernet"),
            ("no_lease", api.NETWORK, ["network", "ethernet", "link_up"], False),
            ("restore", api.SETTINGS, ["ha", "connected"], False),
            ("restore", api.SETTINGS, ["mqtt", "connected"], False),
            ("restore", api.SETTINGS, ["time", "clock_valid"], False),
            ("unplug", api.OBJECTS, ["routing_epoch"], 20),
            ("restore", api.KNX, ["object_count"], 4),
            ("unplug", api.IO, ["relays"], [True, True]),
            ("restore", api.IO, ["relays"], None),
            ("restore", api.KNX_CONFIG, ["comObjects"], []),
            ("unplug", api.LAYOUT, ["pages", 0, "widgets", 0, "id"], "changed"),
        ]:
            with self.subTest(step=step, path=path, key=keys[-1]):
                self.assertEqual(replay("NOLEASE", mutate(step, path, keys, value))["status"], "MOCK_FAILED")

    def test_ap_and_rollback_faults(self):
        for case, step, path, keys, value in [
            ("AP", "dual", api.NETWORK, ["network", "ap", "channel"], 7),
            ("AP", "only", api.NETWORK, ["network", "wifi", "configured_enabled"], False),
            ("AP", "only", api.SETTINGS, ["wifi", "ipv4", "enabled"], False),
            ("AP", "only", api.NETWORK, ["network", "wifi", "link_up"], True),
            ("RECOVER", "rescue", api.NETWORK, ["network", "ap", "clients"], 0),
            ("CONFLICT", "conflict", api.NETWORK, ["network", "ap", "ip"], "192.168.4.1"),
            ("CANCEL", "cancelled", api.NETWORK, ["network", "apply", "error"], "ESP_ERR_TIMEOUT"),
            ("POWER", "power", api.VERSION, ["reset_reason"], "software"),
            ("POWER", "power", api.SETTINGS, ["wifi", "ipv4", "mode"], "static"),
            ("INVALID", "rejected", api.NETWORK, ["network", "apply", "state"], "confirmed"),
        ]:
            with self.subTest(case=case, step=step):
                self.assertEqual(replay(case, mutate(step, path, keys, value))["status"], "MOCK_FAILED")

    def test_timer_is_observed_and_not_inferred_from_outage(self):
        success = replay("BROWSER")["steps"][-1]
        self.assertEqual(success["observed_delay_s"], 178)
        self.assertEqual(success["countdown"][-1]["remaining"], 2)
        static = replay("TIMEOUT")["steps"][-1]
        self.assertEqual(static["countdown"][-1]["host"], config()["wifi"]["static"]["ip"])
        self.assertEqual(static["samples"][-1]["host"], config()["wifi"]["dhcp"]["ip"])

        def outage(fake, path, data):
            if fake.step == "expired":
                raise api.Unreachable(path)

        for change in (outage,
                       mutate("expired", api.NETWORK, ["network", "apply", "seconds_remaining"], 40),
                       mutate("expired", api.NETWORK, ["network", "apply", "state"], "confirmed"),
                       mutate("expired", api.IO, ["relays"], [False, False])):
            self.assertEqual(replay("TIMEOUT", change)["status"], "MOCK_FAILED")

    def test_rejection_requires_matching_response(self):
        with self.assertRaises(api.Failed):
            api.check_rejection({"status": 400, "body": {"ok": False, "error": "invalid_ipv4"}})
        with self.assertRaises(api.Failed):
            api.check_rejection({"status": 200, "body": {"ok": True}})

    def test_reports_exclude_raw_data(self):
        def inject(fake, path, response):
            response.update(ssid="SENSITIVE", access_token="SENSITIVE", password="SENSITIVE")
            if path == api.LAYOUT:
                response["pages"][0]["widgets"][0]["camera_url"] = "SENSITIVE"

        record = replay("WIFI", inject)
        self.assertEqual(record["status"], "MOCK_OK")
        self.assertNotIn("SENSITIVE", json.dumps(record))
        self.assertNotIn(config()["wifi_mac"], json.dumps(record))

    def test_http_loopback_allowlist_auth_and_no_redirects(self):
        requests = []
        connections = []

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"
            timeout = 2  # Bound server shutdown if a failed test leaves a keep-alive socket open.

            def log_message(self, *args):
                pass

            def do_GET(self):
                requests.append((self.command, self.path, self.headers["Cookie"]))
                # The second GET loses its connection before the HTTP status line.
                if len(requests) == 2:
                    self.close_connection = True
                    return
                self.close_connection = self.server.status != 200
                self.send_response(self.server.status)
                self.send_header("Content-Length", str(len(self.server.payload)))
                if self.server.status == 302:
                    self.send_header("Location", "/other")
                self.end_headers()
                self.wfile.write(self.server.payload)

        with HTTPServer(("127.0.0.1", 0), Handler) as server:
            thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.02}, daemon=True)
            thread.start()
            try:
                def local_connection(host, timeout):
                    conn = HTTPConnection("127.0.0.1", server.server_port, timeout=timeout)
                    connections.append(conn)
                    return conn

                host = config()["wifi"]["dhcp"]["ip"]
                with patch.object(api, "HTTPConnection", side_effect=local_connection):
                    client = api.ReadOnly([host], {"Cookie": "betta_session=synthetic"})
                    server.status, server.payload = 200, b'{"ok":true}'
                    self.assertTrue(client.get(host, api.NETWORK)["ok"])
                    self.assertIsNone(connections[0].sock)
                    # No response Connection: close. Do not carry a pre-reboot socket or replay a failed GET.
                    with self.assertRaises(api.Unreachable):
                        client.get(host, api.SETTINGS)
                    self.assertTrue(all(conn.sock is None for conn in connections))
                    self.assertTrue(client.get(host, api.SETTINGS)["ok"])
                    server.payload = b""
                    for status in (302, 401, 403, 429, 500):
                        server.status = status
                        with self.assertRaisesRegex(api.Blocked, str(status)):
                            client.get(host, api.VERSION)
                    server.status, server.payload = 200, b"PRIVATE"
                    with self.assertRaisesRegex(api.Blocked, "invalid_json"):
                        client.get(host, api.VERSION)
                    for target, path in [(host, "/api/board/relay"), ("192.168.41.99", api.VERSION)]:
                        with self.assertRaises(api.Blocked):
                            client.get(target, path)
            finally:
                server.shutdown()
                thread.join()
        self.assertEqual(len(connections), 9)
        self.assertTrue(all(conn.sock is None for conn in connections))
        self.assertEqual(len(requests), 9)
        self.assertTrue(all(m == "GET" for m, _, _ in requests))
        self.assertEqual([path for _, path, _ in requests[:3]], [api.NETWORK, api.SETTINGS, api.SETTINGS])
        self.assertTrue(all(cookie == "betta_session=synthetic" for _, _, cookie in requests[:3]))
        self.assertTrue(all(cookie is None for _, _, cookie in requests[3:]))


if __name__ == "__main__":
    unittest.main()
