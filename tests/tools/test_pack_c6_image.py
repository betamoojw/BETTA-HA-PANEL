# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from check_jc_c6 import check_build, verify
from pack_c6_image import pack


def image():
    data = bytearray(1024)
    data[0] = 0xE9
    struct.pack_into("<H", data, 12, 13)
    struct.pack_into("<I", data, 32, 0xABCD5432)
    return data


class C6PackingTest(unittest.TestCase):
    def test_deterministic_verified_round_trip(self):
        data = image()
        archive = pack(data)
        self.assertEqual(archive, pack(data))
        self.assertEqual(archive[:4], b"BC6Z")
        self.assertEqual(struct.unpack_from("<I", archive, 4)[0], len(data))
        self.assertEqual(archive[8:40], hashlib.sha256(data).digest())
        self.assertEqual(zlib.decompress(archive[40:]), data)

    def test_wrong_chip_header_and_descriptor_are_rejected(self):
        for offset in (0, 12, 32):
            data = image()
            data[offset] ^= 1
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                pack(data)

    def test_truncated_and_oversize_images_are_rejected(self):
        for data in (image()[:287], image() + bytearray(4 * 1024 * 1024)):
            with self.assertRaises(ValueError):
                pack(data)


class JCArchiveTest(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.source = self.root / "original.bin"
        self.source.write_bytes(image())
        self.packed = pack(image())

    def build(self, variant="paneljc", flags="-DAPP_HOSTED_C6_FW_COMPRESSED=1"):
        build = self.root / variant
        archive = build / "esp-idf/main/hosted_c6_fw/hosted_c6_fw.bin"
        archive.parent.mkdir(parents=True, exist_ok=True)
        archive.write_bytes(self.packed)
        project = "betta-ha-panel-jc-v2" if variant == "paneljc-v2" else "betta-ha-panel-jc"
        app = build / (project + ".bin")
        app.write_bytes(bytes(80) + project.encode().ljust(32, b"\0") + b"BC6Z" + self.packed)
        commands = [{"file": "/repo/main/net/wifi_mgr.c", "command": "cc -DAPP_HAVE_HOSTED_C6_FW_IMAGE=1 " + flags}]
        (build / "compile_commands.json").write_text(json.dumps(commands), encoding="utf-8")
        return build, archive, app

    @patch("check_jc_c6.print")
    def test_both_revisions_use_their_own_archive_and_require_native_comparison(self, _print):
        marker = "C6 native decode: 1024 bytes match the original byte for byte\n"
        for variant in ("paneljc", "paneljc-v2"):
            _, archive, _ = self.build(variant)
            with self.subTest(variant=variant), patch("check_jc_c6.subprocess.run") as run:
                run.return_value.stdout = marker
                verify(variant, self.source, self.root)
                self.assertEqual(run.call_args.args[0][-3:], ["--c6-only", archive.as_posix(), self.source.as_posix()])
                self.assertTrue(run.call_args.kwargs["check"])
                for output in ("C6 archive: 64 checks passed\n", marker * 2):
                    run.return_value.stdout = output
                    with self.assertRaisesRegex(ValueError, "native C6 comparison"):
                        verify(variant, self.source, self.root)
                run.side_effect = subprocess.CalledProcessError(1, "decoder")
                with self.assertRaises(subprocess.CalledProcessError):
                    verify(variant, self.source, self.root)

    def test_reject_missing_disabled_or_conflicting_compression(self):
        flag = "-DAPP_HOSTED_C6_FW_COMPRESSED="
        for flags in ("", flag + "0", flag + "1 " + flag + "0"):
            with self.subTest(flags=flags), self.assertRaisesRegex(ValueError, "COMPRESSED=1"):
                check_build(self.build(flags=flags)[0], "paneljc", image())

    def test_reject_raw_stale_duplicate_or_wrong_board_images(self):
        build, archive, app = self.build()
        valid = app.read_bytes()
        archive.write_bytes(image())
        with self.assertRaisesRegex(ValueError, "smaller BC6Z"):
            check_build(build, "paneljc", image())
        archive.write_bytes(self.packed)
        for invalid in (valid[:-1], valid + self.packed, valid + image(), valid.replace(b"-jc", b"-xx")):
            app.write_bytes(invalid)
            with self.assertRaises(ValueError):
                check_build(build, "paneljc", image())
