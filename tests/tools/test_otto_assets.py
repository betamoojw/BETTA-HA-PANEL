# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
"""Compare the compact firmware animations with the pinned Otto originals."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys
import unittest

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from generate_otto_assets import ASSETS, compact_gif


class OttoAssetsTest(unittest.TestCase):
    def test_all_frames_transparency_timing_and_loop(self):
        manifest = json.loads((ASSETS / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(len(manifest["assets"]), 21)
        saved = 0
        for name, entry in manifest["assets"].items():
            with self.subTest(name=name):
                raw = (ASSETS / (name + ".gif")).read_bytes()
                self.assertEqual(hashlib.sha256(raw).hexdigest(), entry["sha256"])
                packed = compact_gif(raw)
                saved += len(raw) - len(packed)
                with Image.open(BytesIO(raw)) as original, Image.open(BytesIO(packed)) as smaller:
                    self.assertEqual(original.n_frames, smaller.n_frames)
                    self.assertEqual(original.size, smaller.size)
                    self.assertEqual(original.info["loop"], smaller.info["loop"])
                    duration = 0
                    for frame in range(original.n_frames):
                        original.seek(frame)
                        smaller.seek(frame)
                        self.assertEqual(original.info["duration"], smaller.info["duration"])
                        duration += smaller.info["duration"]
                        self.assertTrue(original.convert("RGBA").tobytes() == smaller.convert("RGBA").tobytes(),
                                        f"{name} frame {frame}")
                    self.assertEqual(duration, entry["duration_ms"])
        self.assertGreater(saved, 45 * 1024)

    def test_reject_unexpected_palette_or_truncated_image(self):
        raw = (ASSETS / "neutral.gif").read_bytes()
        for invalid in (raw[:10] + b"\x87" + raw[11:], raw[:-1], raw[:len(raw) // 2]):
            with self.assertRaises(ValueError):
                compact_gif(invalid)
