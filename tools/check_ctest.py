# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Require real CTest passes. A skipped case can still give CTest exit code zero."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def passed_cases(report, required):
    cases = {}
    for case in ET.parse(report).iter("testcase"):
        name = case.get("name")
        if not name or name in cases:
            raise ValueError(f"Missing or duplicate CTest name: {name}")
        if case.get("status") != "run" or any(case.find(tag) is not None for tag in ("skipped", "failure", "error")):
            raise ValueError(f"{name}: CTest did not run and pass")
        cases[name] = case
    missing = set(required) - cases.keys()
    if missing or not cases:
        raise ValueError(f"Missing CTest results: {sorted(missing)}")
    return cases


def simulator_cases(variant):
    required = {
        "license-warning-lifecycle-and-layout", "weather-legacy-layout-compat", "ota-progress-layout",
        "display-cpu-rotation", "screen-settings-events-and-layout", "screen-settings-fixed-clock-events-and-layout",
        "screenshot-bmp-dark", "screenshot-bmp-panel10", "screenshot-bmp-light", "xiaozhi-view-lifecycle",
        "lossless-image-compression", "xiaozhi-reply-font", "boot-splash-deferred-hide", "panel10-lock-recovery",
        "alert-center-events-and-layout", "page-transition-lifecycle", "popup-transition-lifecycle",
    }
    required.update(f"geometry-{board}" for board in ("4INCH_720", "10INCH_1280", "10INCH_JC", "TAB5_1280", "S3_480"))
    sizes = ("480x480", "720x720", "1280x800", "1280x720")
    required.update(f"clock-{size}" for size in (*sizes, "720x1280", "800x1280"))
    required.update(f"remote-{size}-{mode}-{rotation}" for size in sizes for mode in range(3) for rotation in range(4))
    # Local builds may lack zlib. CI always installs it for panel4.
    if variant == "panel4" and os.environ.get("CI"):
        required.add("screenshot-jpeg-retry")
    return required


def run_simulator(build, case=None):
    required = {case} if case else simulator_cases(build.name)
    options = ["-R", f"^{case}$", "-V"] if case else ["--output-on-failure"]
    with tempfile.TemporaryDirectory() as folder:
        report = Path(folder) / "sim.xml"
        subprocess.run(["ctest", "--test-dir", build, "--no-tests=error", *options,
                        "--output-junit", report], check=True)
        cases = passed_cases(report, required)
        print(f"Verified {len(cases)} simulator CTest results for {build.name}")


if __name__ == "__main__":
    run_simulator(Path(sys.argv[1]), *sys.argv[2:])
