# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Run the firmware's provisioning and pre-write OTA paths against host drivers."""
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from check_simulator_fields import function_body


def functions(path, names):
    source = (ROOT / "main" / path).read_text(encoding="utf-8")
    result = []
    for name in names:
        match = re.search(r"^(?:static )?[\w *]+\b" + name + r"\([^;{}]*\)\s*(?=\{)", source, re.MULTILINE)
        if not match:
            raise ValueError(f"No definition for {name} in {path}")
        result.append(match.group() + function_body(source, match.group()))
    return "\n".join(result)


class Panel86Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cc = shlex.split(os.environ.get("CC", "cc"))
        if not shutil.which(cls.cc[0]):
            raise unittest.SkipTest("Provide a host C compiler (CC)")

    def run_c(self, fixture, units, flags=(), files=(), args=()):
        with tempfile.TemporaryDirectory(prefix="betta-eth2ro-") as tmp:
            temp = Path(tmp)
            (temp / "firmware.inc").write_text("\n".join(functions(p, f) for p, f in units), encoding="utf-8")
            exe = temp / ("test.exe" if os.name == "nt" else "test")
            subprocess.run([*self.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", *flags,
                            "-I", tmp, "-I", "tests/host/storage_stubs", "-I", "tests/host/stubs", "-I", "main",
                            "tests/host/" + fixture, *files, "-o", str(exe)], cwd=ROOT, check=True)
            subprocess.run([str(exe), *args], cwd=ROOT, check=True, timeout=15)

    def test_provisioning_and_route_changes(self):
        units = [
            ("net/eth_mgr.c", ["eth_mgr_has_ip", "eth_mgr_netif"]),
            ("net/net_mgr.c", ["net_mgr_active_netif", "net_mgr_is_connected", "net_mgr_sync_default_route"]),
            ("net/eth_mgr.c", ["eth_event"]),
            ("net/wifi_mgr.c", ["wifi_event_handler", "wifi_mgr_start_setup_ap", "wifi_mgr_stop_setup_ap"]),
            ("app_main.c", ["app_finish_panel86_provisioning"]),
        ]
        self.run_c("test_panel86_provisioning.c", units)

    def test_ota_identity_before_first_write(self):
        # Optional local run against all three real BINs after a firmware build.
        folder = os.environ.get("PANEL86_IMAGE_DIR")
        projects = [("panel4", "betta-ha-panel"), ("panel86-v1", "betta-ha-panel-86-v1"),
                    ("panel86-v3", "betta-ha-panel-86-v3")]
        images = [str(Path(folder, variant, project + ".bin")) for variant, project in projects] if folder else []
        self.run_c("test_panel86_ota.c", [("api/api_ota.c", ["ota_stream_validate_header", "ota_stream_begin",
                                                            "ota_stream_write_checked"])],
                   files=["main/util/ota_chip_rev.c", "main/util/sha256_soft.c"], args=images)


if __name__ == "__main__":
    unittest.main()
