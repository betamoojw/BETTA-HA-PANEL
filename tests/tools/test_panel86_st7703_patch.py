# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Exercise the conditional ST7703 2.0.0 cleanup edits, including retry after failed deletion."""
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from apply_component_patches import PATCHES
from patch_panel86_st7703 import patch_panel86_st7703

# Anchor blocks from the Waveshare ST7703 2.0.0 driver (Apache-2.0,
# Espressif Systems). The surrounding stubs model the IDF 6.1 DPI lifetime.
SOURCE = r'''
#include <stdbool.h>
#include <stdlib.h>
#include "esp_lcd_st7703.h"
#define assert(expr) do {if (!(expr)) abort();} while (0)
enum { ESP_OK, ESP_FAIL };
typedef int esp_err_t;
static int failure, dma_releases, gpio_releases, dpi_releases;
static bool allocated, gpio, dma;
#define ESP_GOTO_ON_ERROR(op, label, ...) do {ret = op; if (ret) goto label;} while (0)
#define ESP_RETURN_ON_ERROR(op, ...) do {int err = op; if (err) return err;} while (0)
typedef struct {
    int reset_gpio_num;
    esp_err_t (*del)(void *);
} st7703_panel_t;
static int gpio_config(const int *conf) {
    (void)conf;
    if (failure == 1) return ESP_FAIL;
    gpio = true; return ESP_OK;
}
static int gpio_reset_pin(int pin) {
    assert(pin == 27 && gpio); ++gpio_releases;
    if (failure == 4) return ESP_FAIL;
    gpio = false; return ESP_OK;
}
static int esp_lcd_dpi_panel_enable_dma2d(void *panel) {
    assert(panel && allocated && !dma);
    if (failure == 2) return ESP_FAIL;
    dma = true; return ESP_OK;
}
static int esp_lcd_dpi_panel_disable_dma2d(void *panel) {
    assert(panel && dma); ++dma_releases;
    if (failure == 3) return ESP_FAIL;
    dma = false; return ESP_OK;
}
static int esp_lcd_panel_del(void *panel) {
    assert(panel && allocated && !dma); ++dpi_releases;
    if (failure == 5) return ESP_FAIL;
    allocated = false; return ESP_OK;
}
static st7703_panel_t *live;
static int create(void) {
    int ret = ESP_OK, io_conf = 0;
    st7703_panel_t *st7703 = calloc(1, sizeof(*st7703));
    {
        ESP_GOTO_ON_ERROR(gpio_config(&io_conf), err, TAG, "configure GPIO for RST line failed");
    }
    st7703->reset_gpio_num = 27;
    void *panel_handle = &allocated;
    allocated = true;
    ESP_GOTO_ON_ERROR(esp_lcd_dpi_panel_enable_dma2d(panel_handle), err, TAG, "enable MIPI DPI DMA2D failed");
    st7703->del = esp_lcd_panel_del;
    live = st7703; return ret;
err:
    gpio_reset_pin(27);
    free(st7703); return ret;
}
static int destroy(void *panel) {
    st7703_panel_t *st7703 = live;
    if (st7703->reset_gpio_num >= 0)
    {
        gpio_reset_pin(st7703->reset_gpio_num);
    }
    // Delete MIPI DPI panel
    st7703->del(panel);
    free(st7703); live = NULL; return ESP_OK;
}
int main(void) {
    failure = 1;
    assert(create() == ESP_FAIL && !live && !gpio && !allocated && !gpio_releases);
    failure = 2;
    assert(create() == ESP_FAIL && !live && !gpio && !allocated);
    assert(dpi_releases == 1 && gpio_releases == 1 && !dma_releases);
    failure = 0;
    assert(create() == ESP_OK && live && dma);
    failure = 3;
    assert(destroy(&allocated) == ESP_FAIL && allocated && gpio && dma);
    failure = 4;
    assert(destroy(&allocated) == ESP_FAIL && allocated && gpio && !dma);
    failure = 5;
    assert(destroy(&allocated) == ESP_FAIL && allocated && !gpio && !dma);
    failure = 0;
    assert(destroy(&allocated) == ESP_OK && !live && !allocated && !gpio && !dma);
    assert(dma_releases == 2 && gpio_releases == 3 && dpi_releases == 3);
    return 0;
}
'''


class Panel86St7703PatchTests(unittest.TestCase):
    def test_failed_enable_and_retryable_deletion(self):
        cc = shlex.split(os.environ.get("CC", "cc"))
        if not shutil.which(cc[0]):
            self.skipTest("Provide a host C compiler (CC)")
        self.assertTrue(any(e[0] == "waveshare__esp_lcd_st7703" and e[3] == patch_panel86_st7703 for e in PATCHES))
        with tempfile.TemporaryDirectory() as tmp:
            for header in ("esp_lcd_st7703.h", "esp_lcd_panel_ops.h"):
                Path(tmp, header).touch()
            original = Path(tmp, "original.c")
            original.write_text(SOURCE, encoding="utf-8")
            patched = Path(tmp, "patched.c")
            state, code = patch_panel86_st7703(original)
            self.assertEqual(state, "applied")
            patched.write_text(code, encoding="utf-8")
            self.assertEqual(patch_panel86_st7703(patched), ("present", None))
            original.write_text(SOURCE.replace("// Delete MIPI DPI panel", "// unknown vendor change"), encoding="utf-8")
            before = original.read_bytes()
            self.assertEqual(patch_panel86_st7703(original), ("missing", None))
            self.assertEqual(original.read_bytes(), before)
            original.write_text(SOURCE, encoding="utf-8")
            eth, pre_v3 = "-DCONFIG_APP_PANEL_86_ETH_2RO=1", "-DCONFIG_ESP32P4_SELECTS_REV_LESS_V3=1"
            for flags in ([eth], [pre_v3]):
                command = [*cc, "-std=c11", "-E", "-P", *flags]
                self.assertEqual(subprocess.check_output([*command, str(original)]).split(),
                                 subprocess.check_output([*command, str(patched)]).split())
            exe = Path(tmp, "test.exe" if os.name == "nt" else "test")
            subprocess.run([*cc, "-std=c11", "-Wall", "-Wextra", "-Werror", eth, pre_v3,
                            str(patched), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True, timeout=15)


if __name__ == "__main__":
    unittest.main()
