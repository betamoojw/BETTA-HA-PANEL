# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
"""Compile the production lock and refresh paths without a device SDK."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
import apply_component_patches


def declaration(source, pattern):
    match = re.search(r'^[ \t]*' + pattern, source, re.M)
    if match is None:
        raise ValueError(f'Missing fixture declaration: {pattern}')
    return match


def function(source, name):
    header = declaration(source, rf'(?:static\s+)?(?:bool|void)\s+{name}\s*\([^();{{}}]*\)\s*\{{')
    depth = 1
    # Ignore braces in comments and literals while preserving the original function text.
    tokens = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|[{}]''', re.S)
    for token in tokens.finditer(source, header.end()):
        if token[0] == '{':
            depth += 1
        elif token[0] == '}':
            depth -= 1
            if depth == 0:
                return source[header.start():token.end()]
    raise ValueError(f'Unclosed fixture function: {name}')


def main(output):
    runtime = (ROOT / "main/ui/ui_runtime.c").read_text(encoding="utf-8")
    ha = (ROOT / "main/ha/ha_client.c").read_text(encoding="utf-8")
    # Use the same lock code as firmware without requiring managed components.
    _, adapter = apply_component_patches.panel10_lock_context_sources()

    parts = [
        adapter,
        function(ha, "ha_client_try_ui_status"),
        declaration(runtime, r'typedef\s+struct\s*\{[^{}]*\}\s*ui_topbar_cache_t\s*;')[0],
        declaration(runtime, r'static\s+ui_topbar_cache_t\s+s_topbar_cache\s*=[^;]+;')[0],
        function(runtime, "ui_runtime_refresh_topbar"),
        function(runtime, "ui_runtime_periodic_refresh"),
        declaration(runtime, r'static\s+ui_periodic_refresh_t\s+s_periodic_refresh\s*=[^;]+;')[0],
    ]
    Path(output).write_text("\n\n".join(parts) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main(sys.argv[1])
