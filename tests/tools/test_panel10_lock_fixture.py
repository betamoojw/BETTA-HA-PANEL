# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'simulator'))
import generate_panel10_lock_fixture as fixture


class LockFixtureTests(unittest.TestCase):
    def test_generator_preserves_definitions_in_both_brace_styles(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'main/ha').mkdir(parents=True)
            (root / 'main/ui').mkdir()
            for gap in (' ', '\n', '\n    '):
                with self.subTest(gap=gap):
                    ha = 'bool ha_client_try_ui_status(bool *a, bool *b)' + gap + '{ if (a) { /* } */ return b; } return false; }'
                    cache = 'typedef  struct' + gap + '{ int hour; } ui_topbar_cache_t;'
                    topbar = 'static void ui_runtime_refresh_topbar(void)' + gap + '{ trace("}"); }'
                    periodic = 'static void ui_runtime_periodic_refresh(void)' + gap + '{ refresh(); }'
                    cache_var = 'static\tui_topbar_cache_t s_topbar_cache = {0};'
                    timer = 'static ui_periodic_refresh_t  s_periodic_refresh = {.run = ui_runtime_periodic_refresh};'
                    (root / 'main/ha/ha_client.c').write_text(
                        'bool ha_client_try_ui_status(bool *a, bool *b);\n' + ha)
                    (root / 'main/ui/ui_runtime.c').write_text('\n'.join(
                        ['typedef struct { int other; } other_t;', cache, cache_var, topbar, periodic, timer]))
                    output = root / 'fixture.h'
                    with mock.patch.object(fixture, 'ROOT', root):
                        fixture.main(output)
                    generated = output.read_text()
                    for definition in (ha, cache, cache_var, topbar, periodic, timer):
                        self.assertIn(definition, generated)
                    self.assertNotIn('other_t', generated)
                    self.assertNotIn('*b);', generated)
