# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
import contextlib
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import voice_ci


class VoiceCI(unittest.TestCase):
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
                            voice_ci.extract(archive, dest, "esp-sr", lock)
                        self.assertFalse(dest.exists())
                    else:
                        voice_ci.extract(archive, dest, "esp-sr", lock)
            self.assertEqual((dest / "include/esp32p4/type.h").read_bytes(), b"header")
            self.assertFalse((dest / "lib").exists())

    def test_never_replace_firmware_dependencies(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "managed_components").mkdir()
            with self.assertRaises(FileExistsError):
                voice_ci.prepare(Path(tmp))

    def test_require_each_result_even_with_successful_process_exit(self):
        native = ["Xiaozhi input calibration: gain passed", "Xiaozhi duplex teardown passed",
                  "Xiaozhi wake lifecycle tests passed", "Custom wake: checks passed"]
        tooling = [f'{name.split(".")[-1]} ({name}) ... ok' for name in voice_ci.PYTHON]
        with contextlib.redirect_stdout(io.StringIO()):
            voice_ci.verify(native, tooling)
            for results in (native, tooling):
                for index, line in enumerate(results):
                    for replacement in ("", line + " # SKIP", "skipped 'missing components'", "FAIL"):
                        with self.subTest(line=line, replacement=replacement), self.assertRaises(ValueError):
                            results[index] = replacement
                            voice_ci.verify(native, tooling)
                    results[index] = line
