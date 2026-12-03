# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Build the offline KNX suite and verify the required CTest and Node results."""
from pathlib import Path
import re
import subprocess
import tempfile
import xml.etree.ElementTree as ET

from generate_component_versions import parse_lock

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build" / "knx-host"
FIXTURE = "knx_initial_sync_fixture"
IMPORT = "knx_editor_registry_import"
NODE_CASE = "shipped registry survives editor import, worker save and reload"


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


def verify_results(report):
    suite = ET.parse(report)
    for name in (FIXTURE, IMPORT):
        matches = suite.findall(f".//testcase[@name='{name}']")
        if len(matches) != 1:
            raise ValueError(f"{name}: expected one CTest result, found {len(matches)}")
        case = matches[0]
        if case.get("status") != "run" or any(case.find(tag) is not None for tag in ("skipped", "failure", "error")):
            raise ValueError(f"{name}: CTest did not run and pass")
        lines = case.findtext("system-out", "").splitlines()
        if name == IMPORT:
            # Node exits 0 for skipped tests and empty name matches. Require the
            # exact passing TAP record without a SKIP or TODO directive.
            passed = [line for line in lines if re.fullmatch(r"ok \d+ - " + re.escape(NODE_CASE), line)]
            if len(passed) != 1:
                raise ValueError(f"{name}: missing passing Node result for {NODE_CASE}")
        else:
            for phase in ("Cold start", "Reconnect"):
                if not any(line.startswith(f"{phase} (virtual clock):") for line in lines):
                    raise ValueError(f"{name}: missing {phase} measurement")


def run_ctest(build):
    # Never reuse an old report after an empty, interrupted or filtered run.
    with tempfile.TemporaryDirectory() as tmp:
        report = Path(tmp) / "knx.xml"
        subprocess.run(["ctest", "--test-dir", build, "-V", "--no-tests=error",
                        "--output-junit", report, "--test-output-size-passed", "65536"], check=True)
        verify_results(report)
        for name in (FIXTURE, IMPORT):
            print(f"Verified {name}", flush=True)


def main():
    knx, cjson = revisions(ROOT / "dependencies.lock")
    print(f"KNX host pins: esp_knx_ip {knx}, cJSON {cjson}", flush=True)
    subprocess.run(["cmake", "-S", ROOT / "tests" / "knx", "-B", BUILD,
                    "-DCMAKE_BUILD_TYPE=Debug", f"-DKNX_HOST_REVISION={knx}",
                    f"-DCJSON_HOST_REVISION={cjson}"], check=True)
    subprocess.run(["cmake", "--build", BUILD, "--parallel", "4"], check=True)
    run_ctest(BUILD)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, ET.ParseError, subprocess.CalledProcessError) as exc:
        raise SystemExit(f"KNX host checks failed: {exc}")
