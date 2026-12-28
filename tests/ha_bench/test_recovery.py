# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Transport checks on IPv4 loopback and negative controls for acceptance scoring."""
import asyncio
from copy import deepcopy
import io
import json
import unittest

from websockets.asyncio.client import connect

from capture import Trace, capture, loopback
from collect import Panel
from evaluate import evaluate, memory_summary, select
from ha_stub import Bench, CASES
from loop_panel import LoopPanel


class RecoveryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        saved = io.StringIO()
        trace = Trace(saved, "loopback", CASES, speed=20)
        asyncio.run(loopback(trace))
        cls.rows = [json.loads(line) for line in saved.getvalue().splitlines()]

    def test_energy_config_before_first_preferences(self):
        config, = select(self.rows, "energy_config")
        first = select(self.rows, "begin")[0]
        self.assertEqual(config["cycle"], 0)
        self.assertLess(config["id"], first["id"])
        rejection, = select(self.rows, "negative")
        self.assertEqual(rejection["code"], "unauthorized")

    def test_recovery(self):
        summary = evaluate(self.rows)
        self.assertEqual(summary["verdict"], "PASS", summary)
        self.assertEqual([c["kwh"] for c in summary["cycles"]], [7, 8, 9, 10, 11, 12])
        self.assertEqual([c["revision"] for c in summary["cycles"]], list(range(1, 7)))
        self.assertEqual([c["delta"]["timeouts"] for c in summary["cycles"]], [0, 1, 1, 0, 1, 0])
        self.assertEqual([c["delta"]["rejected"] for c in summary["cycles"]], [0, 0, 0, 0, 0, 1])
        self.assertEqual(len(select(self.rows, "ping_ack")), 3)
        fake, = select(self.rows, "synthetic")
        self.assertEqual((len(fake["ignored"]), fake["changes"]), (5, 3))
        self.assertGreater(fake["pongs"], 0)
        # The real energy endpoint can initiate a read. Avoid it before final completion.
        for n in range(1, 7):
            group = [r for r in self.rows if r["cycle"] == n]
            self.assertGreater(min(r["start"] for r in select(group, "energy")), select(group, "complete")[0]["t"])

    def test_false_passes_are_blocked(self):
        for event, cycle, change, expected in (
            ("energy", 5, dict(from_grid_kwh=101), "wrong_total"),
            ("energy", 4, dict(revision=99), "republished"),
            ("diagnostics", 2, dict(timeouts=0), "counter_delta"),
            ("retry", 2, dict(t=1), "retry_window"),
            ("late", 3, dict(id=9001), "wrong_late_id"),
            ("clock", 4, dict(ha_epoch=5), "clock_or_connection_change"),
            ("version", 4, dict(uptime_s=0), "uptime_reset"),
            ("batch", 5, dict(count=2), "wrong_batch_sequence"),
        ):
            with self.subTest(issue=expected):
                rows = deepcopy(self.rows)
                select([r for r in rows if r["cycle"] == cycle], event)[-1].update(change)
                report = evaluate(rows)
                self.assertEqual(report["verdict"], "FAIL")
                self.assertIn(expected, report["issues"] + report["cycles"][cycle - 1]["issues"])

    def test_stale_success_and_incomplete_capture(self):
        rows = deepcopy(self.rows)
        late, release = select(rows, "late")[0], select(rows, "release")[0]
        for r in select(rows, "diagnostics"):
            if late["t"] < r["start"] < release["t"]:
                r.update(degraded=False, busy_ms=0)
        self.assertIn("old_reply_completed_retry", evaluate(rows)["cycles"][2]["issues"])
        self.assertEqual(evaluate(rows[:5])["verdict"], "FAIL")
        self.assertEqual(evaluate([r for r in self.rows if r["event"] != "ping_ack"])["verdict"], "FAIL")
        self.assertEqual(evaluate([r for r in self.rows if r["event"] != "done"])["verdict"], "FAIL")

    def test_serial_and_disconnect_require_evidence(self):
        rows = deepcopy(self.rows)
        rows[0]["serial"] = True
        self.assertIn("serial_timeout_mismatch", evaluate(rows)["cycles"][1]["issues"])
        for r in select(rows, "withheld"):
            rows.append(dict(r, event="timeout"))
        self.assertEqual(evaluate(rows)["verdict"], "PASS")
        rows.append(dict(event="closed", t=4, cycle=1))
        self.assertIn("early_disconnect", evaluate(rows)["issues"])

    def test_shortened_cadence_cannot_certify_a_device(self):
        rows = deepcopy(self.rows)
        rows[0]["mode"] = "bench"
        report = evaluate(rows)
        self.assertEqual(report["verdict"], "FAIL")
        self.assertIn("unexpected_cycle_interval", report["cycles"][1]["issues"])
        self.assertIn("missing_memory_window", report["cycles"][0]["issues"])

    def test_memory_comparison(self):
        rows = []
        for i, case in enumerate("CPCLCSCPCLCS", start=1):
            rows.append(dict(event="begin", case=case, cycle=i))
            rows.append(dict(event="version", cycle=i, offset=180, free_heap_internal=24000,
                             largest_free_block_internal=14000, free_psram=1200000, min_free_heap_internal=1800))
        self.assertEqual(memory_summary(rows[:-1])["trend"], "insufficient_pairs")
        self.assertEqual(memory_summary(rows)["trend"], "no_staircase_detected")
        for i, r in enumerate(select(rows, "version")[1::2]):
            r["largest_free_block_internal"] -= i * 256
        memory = memory_summary(rows)
        self.assertEqual(memory["trend"], "review_decline")
        self.assertEqual(memory["comparison"]["largest_free_block_internal"]["bytes_per_recovery"], -256)
        select(rows, "version")[7]["largest_free_block_internal"] += 300
        self.assertEqual(memory_summary(rows)["trend"], "review_decline")


class IsolationTests(unittest.IsolatedAsyncioTestCase):
    async def test_observation_never_triggers_energy(self):
        trace = Trace(io.StringIO(), "observe", "", speed=20)
        async with LoopPanel() as fake:
            fake.connected = True
            await capture(Panel("127.0.0.1", fake.port), trace, duration=2)
        self.assertEqual(evaluate(trace.rows)["verdict"], "OBSERVED")
        self.assertFalse(select(trace.rows, "energy"))
        self.assertFalse(select(trace.rows, "begin"))

    async def test_auth_and_write_rejection(self):
        log = io.StringIO()
        trace = Trace(log, "loopback", "C")
        srv = Bench("C", "isolated-secret", trace.record)
        async with srv.listen() as listener:
            uri = "ws://127.0.0.1:%s/api/websocket" % listener.sockets[0].getsockname()[1]
            for token in ("denied", "isolated-secret"):
                async with connect(uri, proxy=None) as ws:
                    self.assertEqual(json.loads(await ws.recv())["type"], "auth_required")
                    await ws.send(json.dumps({"type": "auth", "access_token": token}))
                    auth = json.loads(await ws.recv())["type"]
                    if token == "denied":
                        self.assertEqual(auth, "auth_invalid")
                        self.assertFalse(srv.connected.is_set())
                        continue
                    self.assertEqual(auth, "auth_ok")
                    await ws.send(json.dumps(dict(id=1, type="call_service", service="private-payload")))
                    self.assertFalse(json.loads(await ws.recv())["success"])
                    self.assertTrue(trace.abort)
        self.assertNotIn("private-payload", log.getvalue())
        self.assertNotIn("isolated-secret", log.getvalue())
        self.assertNotIn("denied", log.getvalue())
