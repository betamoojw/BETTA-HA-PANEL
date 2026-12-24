# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
import contextlib
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import ci_regressions as ci
import check_ctest


class CIRegressions(unittest.TestCase):
    def test_check_entire_component_before_selecting_headers(self):
        digest = hashlib.sha256()
        for path, data in (("include/esp32p4/type.h", b"header"), ("lib/archive.a", b"binary")):
            digest.update((path + hashlib.sha256(data).hexdigest()).encode())
        lock = f"dependencies:\n  espressif/esp-sr:\n    component_hash: {digest.hexdigest()}\n"
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "esp-sr"
            for library in (b"tampered", b"binary"):
                with zipfile.ZipFile(io.BytesIO(), "w") as archive:
                    archive.writestr("lib/archive.a", library)
                    archive.writestr("include/esp32p4/type.h", b"header")
                    if library == b"tampered":
                        with self.assertRaisesRegex(ValueError, "dependencies.lock.panel10"):
                            ci.extract(archive, dest, "esp-sr", lock)
                        self.assertFalse(dest.exists())
                    else:
                        ci.extract(archive, dest, "esp-sr", lock)
            self.assertEqual((dest / "include/esp32p4/type.h").read_bytes(), b"header")
            self.assertFalse((dest / "lib").exists())

    def test_verify_both_idf_sources_from_locked_version(self):
        version = ci.parse_lock(ci.ROOT / "dependencies.lock.panel10")["idf"]
        files = {path: hashlib.sha256(path.encode()).hexdigest() for path in ci.IDF_FILES}

        def download(url, target):
            path = target.relative_to(sdk).as_posix()
            self.assertEqual(url, f"https://raw.githubusercontent.com/espressif/esp-idf/v{version}/{path}")
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(path, encoding="utf-8")

        with tempfile.TemporaryDirectory() as tmp, patch.object(ci, "download", download), \
                patch.object(ci, "IDF_FILES", files), contextlib.redirect_stdout(io.StringIO()):
            sdk = Path(tmp)
            ci.fetch_idf(sdk, version)
            for path in files:
                self.assertTrue((sdk / path).is_file())
                with self.subTest(path=path), patch.dict(files, {path: "0" * 64}), self.assertRaisesRegex(ValueError, path):
                    ci.fetch_idf(sdk, version)

    def test_never_replace_firmware_dependencies(self):
        for directory in ("managed_components", "build/ci-idf"):
            with tempfile.TemporaryDirectory() as tmp:
                (Path(tmp) / directory).mkdir(parents=True)
                with self.assertRaises(FileExistsError):
                    ci.prepare(Path(tmp))

    def test_only_host_backed_editor_skips_are_allowed(self):
        summary = ["# tests 14", "# pass 12", "# fail 0", "# cancelled 0", "# skipped 2", "# todo 0"]
        skips = [f"ok {i} - {name} # SKIP" for i, name in enumerate(ci.NODE_CASES.values(), 1)]
        results = [f"ok {i} - assertion {i}" for i in range(1, 15)]
        report = skips + results[2:] + ["1..14"] + summary
        with contextlib.redirect_stdout(io.StringIO()):
            ci.verify_editor(report)
            ci.verify_editor(results[:12] + ["1..12", "# tests 12", *summary[1:4], "# skipped 0", "# todo 0"])
        for lines in ([], summary, report + ["# skipped 3"], skips + ["1..14"] + summary,
                      skips + ["1..2", "# tests 2", "# pass 0", *summary[2:]],
                      [skips[0], skips[0].replace("ok 1", "ok 2"), *report[2:]],
                      [skips[0], "ok 2 - unrelated # SKIP missing component", *report[2:]]):
            with self.assertRaises(ValueError):
                ci.verify_editor(lines)
        for field in report:
            wrong = "ok 1 - duplicate" if field.startswith("ok ") else field.rsplit(" ", 1)[0] + " 1"
            for replacement in ("", wrong):
                with self.subTest(field=field, replacement=replacement), self.assertRaises(ValueError):
                    ci.verify_editor([replacement if line == field else line for line in report])
        for extra in ("not ok 15 - failed", "1..14", "ok 15 - unexpected"):
            with self.assertRaises(ValueError):
                ci.verify_editor(report + [extra])

    def test_require_each_result_even_with_successful_process_exit(self):
        native = ["Xiaozhi input calibration: gain passed", "Xiaozhi duplex teardown passed",
                  "Xiaozhi wake lifecycle tests passed", "Custom wake: checks passed"]
        browser = "test_editor_browser.EditorBrowserTest.test_visible_fields_have_an_accessible_name"
        names = {*ci.PYTHON, browser}
        tooling = [f'{name.split(".")[-1]} ({name}) ... ok' for name in ci.PYTHON]
        tooling += [f'{browser.split(".")[-1]} ({browser}) ... ok', f"Ran {len(names)} tests in 1.23s", "OK"]
        with contextlib.redirect_stdout(io.StringIO()), patch.object(ci, "discovered_cases", return_value=names):
            ci.verify(native, tooling)
            ci.verify(native, tooling[:-3] + [tooling[-3][:-2] + '"PUT /api/layout HTTP/1.1" 200 -', "ok", *tooling[-2:]])
            with self.assertRaisesRegex(ValueError, "test_editor_browser"):
                ci.verify(native, tooling[:-3] + [f"Ran {len(ci.PYTHON)} tests in 1.23s", "OK"])
            with self.assertRaisesRegex(ValueError, "without skips"):
                ci.verify(native, tooling[:-1] + ["OK (skipped=1)"])
            for extra in ("OK", "OK (skipped=1)", "FAILED (failures=1)"):
                with self.subTest(extra=extra), self.assertRaisesRegex(ValueError, "without skips"):
                    ci.verify(native, tooling + [extra])
            without_ws = [line for line in tooling if "WebSocketTransport" not in line]
            without_ws.append("setUpClass (test_websocket_transport.WebSocketTransport) ... skipped 'missing source'")
            with self.assertRaisesRegex(ValueError, "WebSocketTransport"):
                ci.verify(native, without_ws)
            for results in (native, tooling):
                for index, line in enumerate(results):
                    for replacement in ("", line + " # SKIP", "skipped 'missing components'", "FAIL"):
                        with self.subTest(line=line, replacement=replacement), self.assertRaises(ValueError):
                            results[index] = replacement
                            ci.verify(native, tooling)
                    results[index] = line

    def test_loopback_rejects_partial_or_duplicate_results(self):
        names = {"test_collect.ProbeTests.test_read", "test_recovery.RecoveryTests.test_recovery"}
        records = [f'{name.split(".")[-1]} ({name}) ... ok' for name in sorted(names)]
        summary = ["Ran 2 tests in 0.020s", "OK"]
        with contextlib.redirect_stdout(io.StringIO()):
            ci.verify_unittest(records + summary, names)
        for actual in (records[:1], records[:1] * 2, [records[0], records[1][:-2] + "skipped"]):
            with self.assertRaises(ValueError):
                ci.verify_unittest(actual + summary, names)
        for status in ("FAIL", "ERROR", "skipped 'missing'", "expected failure", "unexpected success"):
            with self.subTest(status=status), self.assertRaisesRegex(ValueError, "test_recovery"):
                ci.verify_unittest([records[0], records[1][:-2] + status, "ok", *summary], names)
        with self.assertRaises(ValueError):
            ci.verify_unittest([records[0].replace("test_read (", "test_other ("), records[1], *summary], names)

    def test_simulator_requires_actual_ctest_passes(self):
        with patch.dict("os.environ", CI="true"):
            required = check_ctest.simulator_cases("panel4")
            self.assertEqual(required - {"screenshot-jpeg-retry"}, check_ctest.simulator_cases("tab5"))
        root = ET.Element("testsuite")
        for name in sorted(required):
            ET.SubElement(root, "testcase", name=name, status="run")

        def verify():
            return check_ctest.passed_cases(io.BytesIO(ET.tostring(root)), required)

        self.assertEqual(verify().keys(), required)
        for name in ("screenshot-jpeg-retry", "panel10-lock-recovery", "clock-480x480", "remote-720x720-1-2"):
            case = root.find(f"testcase[@name='{name}']")
            for status in ("notrun", "disabled"):
                case.set("status", status)
                with self.assertRaisesRegex(ValueError, name):
                    verify()
            root.remove(case)
            with self.assertRaisesRegex(ValueError, name):
                verify()
            case.set("status", "run")
            root.append(case)
