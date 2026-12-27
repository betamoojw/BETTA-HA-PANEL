# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
"""Exercise the offline ESP-IDF constraint command against every committed lock."""
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import check_component_updates as updates
from generate_component_versions import parse_lock


def constraints(path):
    return subprocess.run([sys.executable, updates.__file__, "--constraints-from", str(path)],
                          capture_output=True, text=True, timeout=10)


class ComponentLocks(unittest.TestCase):
    def test_every_preset_has_an_audited_lock(self):
        configure = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8").split("project(${_PROJECT_NAME})")[0]
        self.assertIn('set(ENV{IDF_COMPONENT_CONSTRAINTS} "${_constraints}")', configure)
        presets = json.loads((ROOT / "CMakePresets.json").read_bytes())["configurePresets"]
        self.assertCountEqual(updates.VARIANTS, [preset["name"] for preset in presets])
        self.assertCountEqual([updates.VARIANTS[v][0] for v in updates.DEFAULT_VARIANTS],
                              {lock for lock, _ in updates.VARIANTS.values()})
        for variant in updates.VARIANTS:
            with self.subTest(variant=variant):
                self.assertFalse(updates.lock_seems_stale(variant))

    def test_exact_registry_pins_only(self):
        for variant in updates.DEFAULT_VARIANTS:
            lock = ROOT / updates.VARIANTS[variant][0]
            with self.subTest(lock=lock.name):
                versions = parse_lock(lock)
                result = constraints(lock)
                self.assertEqual(result.returncode, 0, result.stderr)
                pins = result.stdout.strip().split(";")
                # Compare against the versions used by /api/version, including ~ revisions.
                blocks = re.split(r"(?m)^  ([\w./-]+):$", lock.read_text(encoding="utf-8"))
                registry = [name for name, body in zip(blocks[1::2], blocks[2::2]) if "type: service" in body]
                self.assertTrue(registry)
                self.assertCountEqual(pins, [f"{name}=={versions[name]}" for name in registry])

    def test_no_silent_unlocked_build(self):
        with tempfile.TemporaryDirectory() as tmp:
            lock = Path(tmp) / "dependencies.lock"
            self.assertNotEqual(constraints(lock).returncode, 0)
            lock.write_text("dependencies: {}\n", encoding="utf-8")
            self.assertNotEqual(constraints(lock).returncode, 0)
