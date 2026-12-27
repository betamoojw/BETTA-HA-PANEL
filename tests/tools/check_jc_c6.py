# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Verify the JC firmware's C6 update path before packaging."""
import argparse
import json
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from check_release_assets import VARIANTS


def check_build(build, variant, original, *, diagnostics=False):
    commands = json.loads((build / "compile_commands.json").read_bytes())
    # These are target definitions on the updater, not sdkconfig options.
    updater = [entry["command"] for entry in commands
               if entry["file"].replace("\\", "/").endswith("/main/net/wifi_mgr.c")]
    if len(updater) != 1:
        raise ValueError(f"{variant}: expected one wifi_mgr.c compiler invocation")
    for macro in ("APP_HAVE_HOSTED_C6_FW_IMAGE", "APP_HOSTED_C6_FW_COMPRESSED"):
        flags = [arg for arg in updater[0].split() if arg.partition("=")[0] in ("-D" + macro, "-U" + macro)]
        if flags != [f"-D{macro}=1"]:
            raise ValueError(f"{variant}: expected {macro}=1 on wifi_mgr.c, got {flags}")

    archive = build / "esp-idf/main/hosted_c6_fw/hosted_c6_fw.bin"
    packed = archive.read_bytes()
    if not packed.startswith(b"BC6Z") or len(packed) >= len(original):
        raise ValueError(f"{variant}: expected a smaller BC6Z archive")
    project, _ = VARIANTS[variant]
    app = (build / f"{project}.bin").read_bytes()
    if app[80:112].rstrip(b"\0") != project.encode():
        raise ValueError(f"{variant}: unexpected application identity")
    # The decoder also contains the magic string. Match the complete archive.
    if app.count(packed) != 1 or original in app:
        raise ValueError(f"{variant}: expected one complete BC6Z archive and no raw C6 image")
    # The native simulator runs both modes regardless of how the P4 application was built.
    config = json.loads((build / "config/sdkconfig.json").read_bytes())
    enabled = config.get("APP_JC_C6_UPDATE_DIAGNOSTICS")
    tagged = b"c6_diag\0" in app
    if enabled is not diagnostics or tagged != diagnostics:
        raise ValueError(f"{variant}: expected C6 diagnostics={diagnostics}, sdkconfig={enabled}, BIN tag={tagged}")
    print(f"{variant}: C6 diagnostics={diagnostics} verified in sdkconfig and BIN", flush=True)
    print(f"{variant}: APP_HOSTED_C6_FW_COMPRESSED=1, embedded BC6Z {len(packed)} bytes", flush=True)
    return archive


def verify(variant, source, build_root=Path("build"), *, diagnostics=False):
    original = source.read_bytes()
    archive = check_build(build_root / variant, variant, original, diagnostics=diagnostics)
    result = subprocess.run(["bash", "tools/test_host.sh", "--c6-only", archive.as_posix(), source.as_posix()],
                            check=True, stdout=subprocess.PIPE, text=True)
    print(result.stdout, end="")
    lines = result.stdout.splitlines()
    if lines.count(f"C6 native decode: {len(original)} bytes match the original byte for byte") != 1:
        raise ValueError(f"{variant}: missing or duplicate native C6 comparison result")
    for mode in ("default", "diagnostics"):
        if lines.count(f"C6 OTA simulation: all scenarios passed ({mode}, {len(original)} bytes)") != 1:
            raise ValueError(f"{variant}: missing or duplicate C6 OTA simulation result ({mode})")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("variant", choices=("paneljc", "paneljc-v2"))
    parser.add_argument("source", type=Path, help="SHA-256 checked C6 firmware")
    parser.add_argument("--diagnostics", action="store_true", help="expect an opt-in bench image")
    args = parser.parse_args()
    verify(args.variant, args.source, diagnostics=args.diagnostics)
