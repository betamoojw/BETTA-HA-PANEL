# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Build the offline KNX suite and verify the required CTest and Node results."""
from pathlib import Path
import argparse
import json
import os
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from check_ctest import passed_cases
from generate_component_versions import parse_lock

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "knx-host"
FIXTURE = "knx_initial_sync_fixture"
PREVIEW = "knx_editor_preview"
WORKER = "knx_editor_worker"
NODE_CASES = {
    WORKER: "command-only and feedback sliders agree with the KNX worker after save and reload",
    "knx_editor_registry_import": "shipped registry survives editor import, worker save and reload",
}
SLIDER_RESULT = "# 16 native slider labels matched the editor"
NATIVE_CASES = (
    "knx_codec", "knx_config", "knx_saved_fixture", "knx_widget_model", "knx_mcp",
    "xiaozhi_mcp_network", "net_mgr", "xiaozhi_mcp_ha", "knx_mcp_link", "knx_protocol",
    "knx_service", "knx_status_card", "knx_status_rejected_frame", "knx_status_rejected_revoked",
    "knx_status_rejected_transport", "knx_initial_sync", "knx_registry_capacity", "knx_api",
)


def revisions(lock):
    versions = parse_lock(lock)
    knx = versions.get("esp_knx_ip", "")
    if not re.fullmatch(r"[0-9a-f]{40}", knx):
        raise ValueError("esp_knx_ip must be locked to a full Git commit")
    # Upstream commit recorded in espressif/cjson's sbom_cJSON.yml.
    if versions.get("espressif/cjson") != "1.7.19~2":
        raise ValueError("Update the host cJSON pin from the locked component's SBOM")
    # A previous firmware build may have left a different component version.
    locked = lock.read_text(encoding="utf-8")
    for name in ("esp_knx_ip", "espressif/cjson"):
        managed = lock.parent / "managed_components" / name.replace("/", "__")
        if managed.exists():
            digest = (managed / ".component_hash").read_text(encoding="ascii").strip()
            if f"\n  {name}:\n    component_hash: {digest}\n" not in locked:
                raise ValueError(f"{name}: managed component does not match {lock.name}")
    return knx, "b2890c8d76bbb64e710585ebc0a917196b9c67e7"


def verify_results(report, sliders=False):
    required = (WORKER,) if sliders else (FIXTURE, PREVIEW, *NODE_CASES)
    cases = passed_cases(report, required if sliders else (*NATIVE_CASES, *required))
    for name in required:
        lines = cases[name].findtext("system-out", "").splitlines()
        if name in NODE_CASES:
            # Node exits 0 for skipped tests and empty name matches. Require the
            # exact passing TAP record without a SKIP or TODO directive.
            title = NODE_CASES[name]
            passed = [line for line in lines if re.fullmatch(r"ok \d+ - " + re.escape(title), line)]
            if len(passed) != 1:
                raise ValueError(f"{name}: missing passing Node result for {title}")
            if sliders and lines.count(SLIDER_RESULT) != 1:
                raise ValueError(f"{name}: missing LVGL comparison")
        elif name == PREVIEW:
            if sorted(json.loads(line).get("count") for line in lines if line.startswith("{")) != [20, 302, 512]:
                raise ValueError(f"{name}: expected 20, 302 and 512 object measurements")
        else:
            for phase in ("Cold start", "Reconnect"):
                if not any(line.startswith(f"{phase} (virtual clock):") for line in lines):
                    raise ValueError(f"{name}: missing {phase} measurement")
    return cases


def run_ctest(build, sliders=False):
    # Never reuse an old report after an empty, interrupted or filtered run.
    with tempfile.TemporaryDirectory() as tmp:
        report = Path(tmp) / "knx.xml"
        selection = ["-R", f"^{WORKER}$"] if sliders else []
        subprocess.run(["ctest", "--test-dir", build, "-V", "--no-tests=error", *selection,
                        "--output-junit", report, "--test-output-size-passed", "65536"], check=True)
        for name in verify_results(report, sliders):
            print(f"Verified {name}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--slider-simulator", type=Path, help="Only compare editor, KNX worker and LVGL slider values")
    simulator = parser.parse_args().slider_simulator
    knx, cjson = revisions(ROOT / "dependencies.lock")
    print(f"KNX host pins: esp_knx_ip {knx}, cJSON {cjson}", flush=True)
    subprocess.run(["cmake", "-S", ROOT / "tests" / "knx", "-B", BUILD,
                    "-DCMAKE_BUILD_TYPE=Debug", f"-DKNX_HOST_REVISION={knx}",
                    f"-DCJSON_HOST_REVISION={cjson}"], check=True)
    target = []
    if simulator:
        os.environ["BETTA_KNX_SIMULATOR"] = str(simulator.resolve(strict=True))
        target = ["--target", "knx_service_test"]
    subprocess.run(["cmake", "--build", BUILD, "--parallel", "4", *target], check=True)
    run_ctest(BUILD, sliders=bool(simulator))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ET.ParseError, subprocess.CalledProcessError) as exc:
        raise SystemExit(f"KNX host checks failed: {exc}")
