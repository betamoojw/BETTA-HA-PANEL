# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Verify the Windows Panel10 build and the compiler invocation that exceeded CreateProcess limits."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys


def check_response_file(build):
    cache = (build / "CMakeCache.txt").read_text(encoding="utf-8")
    if not re.search(r"^CMAKE_NINJA_FORCE_RESPONSE_FILE:\w+=ON$", cache, re.M):
        raise ValueError("Panel10 must enable Ninja response files through scripts/build.ps1")
    ninja = re.search(r"^CMAKE_MAKE_PROGRAM:FILEPATH=(.+)$", cache, re.M).group(1)

    # Ninja removes .rsp files after success. Use the completed application object, not the bootloader.
    obj = "CMakeFiles/betta-ha-panel-10.1.elf.dir/project_elf_src_esp32p4.c.obj"
    log = (build / ".ninja_log").read_text(encoding="utf-8")
    if f"\t{obj}\t" not in log or not (build / obj).stat().st_size:
        raise ValueError(f"Ninja did not compile {obj}")

    def tool(*args):
        return subprocess.check_output([ninja, "-C", build, "-t", *args], encoding="utf-8").strip()

    command = tool("commands", "-s", obj)
    if f"@{obj}.rsp" not in command.replace("\\", "/") or len(command) >= 32767:
        raise ValueError(f"Expected a short @{obj}.rsp compiler invocation, got {len(command)} characters")
    rule = re.search(r"^\s*input: (\S+)", tool("query", obj), re.M).group(1)
    entries = json.loads(tool("compdb", "-x", rule))
    expanded, = (entry["command"] for entry in entries if entry["output"] == obj)
    if len(expanded) <= len(command) or " -I" not in expanded or " -D" not in expanded:
        raise ValueError("Ninja did not expand the compiler definitions and include paths")
    print(f"PASS {obj}: {len(command)} characters with @{obj}.rsp, {len(expanded)} expanded")


def check_image(build):
    config = json.loads((build / "config/sdkconfig.json").read_bytes())
    if config["IDF_TARGET"] != "esp32p4" or not config["APP_PANEL_VARIANT_10INCH_1280"]:
        raise ValueError("Expected the Panel10 ESP32-P4 configuration")
    app = build / "betta-ha-panel-10.1.bin"
    image = app.read_bytes()
    version = image[144:176].split(b"\0", 1)[0].decode()
    if version not in ("v6.1.1", "v6.1.1-dirty") or image[80:112].rstrip(b"\0") != app.stem.encode():
        raise ValueError(f"Wrong Panel10 image or ESP-IDF version: {version}")
    if hashlib.sha256(image[:-32]).digest() != image[-32:]:
        raise ValueError("Invalid application image digest")
    if hashlib.sha256(app.with_suffix(".elf").read_bytes()).digest() != image[176:208]:
        raise ValueError("Application image does not match the linked ELF")
    print(f"PASS {app.name}: ESP-IDF {version}, {len(image)} bytes, SHA-256 {hashlib.sha256(image).hexdigest()}")


if __name__ == "__main__":
    directory = Path(sys.argv[1])
    check_response_file(directory)
    check_image(directory)
