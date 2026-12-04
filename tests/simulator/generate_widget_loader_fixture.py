# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
"""Compile the device widget loader for SDL without its FreeRTOS task."""
import json
from pathlib import Path
import sys

from generate_panel10_lock_fixture import ROOT, function


def main(output):
    runtime = (ROOT / "main/ui/ui_runtime.c").read_text(encoding="utf-8")
    parts = [function(runtime, name) for name in (
        "ui_runtime_clamp_widget_rect", "ui_runtime_copy_json_string", "ui_runtime_widget_from_json",
    )]
    fixture = (ROOT / "tests/knx/sensor-layout.json").read_text(encoding="utf-8")
    parts.append(f"static const char sensor_layout[] = {json.dumps(fixture)};")
    Path(output).write_text("\n\n".join(parts) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main(sys.argv[1])
