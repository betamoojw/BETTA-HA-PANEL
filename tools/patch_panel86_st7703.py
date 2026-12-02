# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Adapt the fetched Waveshare ST7703 2.0.0 lifecycle on BETTA panel86-v1."""


def patch_panel86_st7703(path):
    text = path.read_text(encoding="utf-8")
    edits = [
        ('#include "esp_lcd_st7703.h"', '''#include "esp_lcd_st7703.h"
#if CONFIG_APP_PANEL_86_ETH_2RO && CONFIG_ESP32P4_SELECTS_REV_LESS_V3
#define BETTA_PANEL86_ST7703_CLEANUP 1
#include "esp_lcd_panel_ops.h"
#endif'''),
        ("    int reset_gpio_num;", """    int reset_gpio_num;
#ifdef BETTA_PANEL86_ST7703_CLEANUP
    bool dma2d_enabled;
#endif"""),
        ('        ESP_GOTO_ON_ERROR(gpio_config(&io_conf), err, TAG, "configure GPIO for RST line failed");',
         """#ifdef BETTA_PANEL86_ST7703_CLEANUP
        ret = gpio_config(&io_conf);
        if (ret != ESP_OK) {
            free(st7703);
            return ret;
        }
#else
        ESP_GOTO_ON_ERROR(gpio_config(&io_conf), err, TAG, "configure GPIO for RST line failed");
#endif"""),
        ('    ESP_GOTO_ON_ERROR(esp_lcd_dpi_panel_enable_dma2d(panel_handle), err, TAG, "enable MIPI DPI DMA2D failed");',
         """#ifdef BETTA_PANEL86_ST7703_CLEANUP
    ret = esp_lcd_dpi_panel_enable_dma2d(panel_handle);
    if (ret != ESP_OK) {
        // IDF unwinds a failed enable; this is still the unwrapped DPI handle.
        esp_lcd_panel_del(panel_handle);
        goto err;
    }
    st7703->dma2d_enabled = true;
#else
    ESP_GOTO_ON_ERROR(esp_lcd_dpi_panel_enable_dma2d(panel_handle), err, TAG, "enable MIPI DPI DMA2D failed");
#endif"""),
    ]
    original = """    if (st7703->reset_gpio_num >= 0)
    {
        gpio_reset_pin(st7703->reset_gpio_num);
    }
    // Delete MIPI DPI panel
    st7703->del(panel);"""
    replacement = """#ifdef BETTA_PANEL86_ST7703_CLEANUP
    if (st7703->dma2d_enabled) {
        ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_disable_dma2d(panel), TAG, "release DMA2D");
        st7703->dma2d_enabled = false;
    }
    if (st7703->reset_gpio_num >= 0) {
        ESP_RETURN_ON_ERROR(gpio_reset_pin(st7703->reset_gpio_num), TAG, "release LCD reset");
        st7703->reset_gpio_num = -1;
    }
    ESP_RETURN_ON_ERROR(st7703->del(panel), TAG, "release DPI panel");
#else
""" + original + "\n#endif"
    edits.append((original, replacement))
    changed = False
    for old, new in edits:
        if new in text:
            continue
        if text.count(old) != 1:
            return "missing", None
        text = text.replace(old, new)
        changed = True
    return ("applied", text) if changed else ("present", None)
