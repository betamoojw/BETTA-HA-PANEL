# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Offline checks for the KNX Host job, including Node's successful skip exit."""
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import test_knx_host as host


class KnxHostGateTest(unittest.TestCase):
    def setUp(self):
        self.suite = ET.Element("testsuite")
        self.cases = {}
        for name, output in (
            (host.FIXTURE, "Cold start (virtual clock): 61 reads\nReconnect (virtual clock): 61 reads"),
            (host.IMPORT, f"ok 1 - {host.NODE_CASE}"),
        ):
            case = ET.SubElement(self.suite, "testcase", name=name, status="run")
            ET.SubElement(case, "system-out").text = output
            self.cases[name] = case

    def verify(self):
        host.verify_results(io.BytesIO(ET.tostring(self.suite)))

    def test_requires_one_passing_result_per_case(self):
        self.verify()
        for name, case in self.cases.items():
            with self.subTest(name=name):
                self.suite.remove(case)
                with self.assertRaisesRegex(ValueError, name):
                    self.verify()
                self.suite.extend([case, case])
                with self.assertRaisesRegex(ValueError, name):
                    self.verify()
                self.suite.remove(case)
                case.set("status", "notrun")
                with self.assertRaisesRegex(ValueError, name):
                    self.verify()
                case.set("status", "run")
                for tag in ("failure", "error", "skipped"):
                    mark = ET.SubElement(case, tag)
                    with self.assertRaisesRegex(ValueError, name):
                        self.verify()
                    case.remove(mark)

    def test_missing_reconnect_and_unrelated_or_todo_node_passes(self):
        output = self.cases[host.IMPORT].find("system-out")
        for line in ("ok 1 - knx.test.mjs", f"ok 1 - {host.NODE_CASE} # TODO", ""):
            output.text = line
            with self.assertRaisesRegex(ValueError, host.IMPORT):
                self.verify()
        output.text = f"ok 1 - {host.NODE_CASE}"
        self.cases[host.FIXTURE].find("system-out").text = "Cold start (virtual clock): 61 reads"
        with self.assertRaisesRegex(ValueError, "Reconnect"):
            self.verify()

    def test_node_skip_exits_zero_but_cannot_pass_host(self):
        env = os.environ.copy()
        env.pop("BETTA_KNX_SERVICE_TEST", None)
        result = subprocess.run(
            ["node", "--test", "--test-reporter=tap", "--test-name-pattern=shipped registry",
             "tests/webui/knx.test.mjs"],
            cwd=host.ROOT, env=env, capture_output=True, text=True, check=True,
        )
        self.assertIn(host.NODE_CASE + " # SKIP", result.stdout)
        self.cases[host.IMPORT].find("system-out").text = result.stdout
        with self.assertRaisesRegex(ValueError, host.IMPORT):
            self.verify()

    def test_rejects_unpinned_or_stale_dependencies(self):
        with tempfile.TemporaryDirectory() as tmp:
            lock = Path(tmp) / "dependencies.lock"
            source = (host.ROOT / lock.name).read_text(encoding="utf-8")
            lock.write_text(source, encoding="utf-8")
            knx, _ = host.revisions(lock)
            lock.write_text(source.replace(knx, "main"), encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "full Git commit"):
                host.revisions(lock)
            lock.write_text(source, encoding="utf-8")
            managed = lock.parent / "managed_components" / "esp_knx_ip"
            managed.mkdir(parents=True)
            (managed / ".component_hash").write_text("0" * 64, encoding="ascii")
            with self.assertRaisesRegex(ValueError, "does not match"):
                host.revisions(lock)
