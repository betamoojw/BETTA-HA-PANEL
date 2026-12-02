/*
 * SPDX-FileCopyrightText: 2024-2026 Espressif Systems (Shanghai) CO LTD
 * SPDX-License-Identifier: Apache-2.0
 *
 * The 8904ANT register sequence and the 720x720 DPI timings are from
 * Waveshare's ESP32-P4-WIFI6-Touch-LCD-4B factory BSP at 6453df39.
 * Each table entry is {command, single parameter, delay in milliseconds}.
 */
#include "panel86_jd9365da.h"
#include "panel86_lcd_probe_hw.h"

#include <stdlib.h>
#include "esp_check.h"
#include "esp_lcd_panel_commands.h"
#include "esp_lcd_panel_interface.h"
#include "esp_lcd_panel_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *const TAG = "panel86_jd9365da";

typedef struct {
    uint8_t colmod;
    uint8_t madctl;
    bool dma2d_enabled;
    bool reset_owned;
    esp_err_t (*dpi_init)(esp_lcd_panel_t *);
    esp_err_t (*dpi_del)(esp_lcd_panel_t *);
} panel86_jd_t;

static const struct {
    uint8_t command, parameter, delay_ms;
} jd_8904ant_init[] = {
    /* Page 0 */
    {0xe0, 0x00, 0},
    {0xe1, 0x93, 0},
    {0xe2, 0x65, 0},
    {0xe3, 0xf8, 0},
    {0x80, 0x01, 0},

    /* Page 1 */
    {0xe0, 0x01, 0},
    {0x00, 0x00, 0},
    {0x01, 0x85, 0},
    {0x03, 0x00, 0},
    {0x04, 0x73, 0},
    {0x17, 0x00, 0},
    {0x18, 0xbf, 0},
    {0x19, 0x00, 0},
    {0x1a, 0x00, 0},
    {0x1b, 0xbf, 0},
    {0x1c, 0x00, 0},
    {0x1f, 0x7e, 0},
    {0x20, 0x24, 0},
    {0x21, 0x24, 0},
    {0x22, 0x4e, 0},
    {0x24, 0xfe, 0},
    {0x37, 0x09, 0},
    {0x38, 0x04, 0},
    {0x3c, 0x76, 0},
    {0x3d, 0xff, 0},
    {0x3e, 0xff, 0},
    {0x3f, 0x7f, 0},
    {0x40, 0x04, 0},
    {0x41, 0x5a, 0},
    {0x44, 0x11, 0},
    {0x55, 0x02, 0},
    {0x56, 0x01, 0},
    {0x57, 0x69, 0},
    {0x58, 0x09, 0},
    {0x59, 0xea, 0},
    {0x5a, 0x1e, 0},
    {0x5b, 0x1e, 0},
    {0x5d, 0x78, 0},
    {0x5e, 0x64, 0},
    {0x5f, 0x54, 0},
    {0x60, 0x48, 0},
    {0x61, 0x43, 0},
    {0x62, 0x35, 0},
    {0x63, 0x3a, 0},
    {0x64, 0x24, 0},
    {0x65, 0x3d, 0},
    {0x66, 0x3c, 0},
    {0x67, 0x3c, 0},
    {0x68, 0x5c, 0},
    {0x69, 0x4d, 0},
    {0x6a, 0x56, 0},
    {0x6b, 0x49, 0},
    {0x6c, 0x45, 0},
    {0x6d, 0x37, 0},
    {0x6e, 0x25, 0},
    {0x6f, 0x0f, 0},
    {0x70, 0x78, 0},
    {0x71, 0x64, 0},
    {0x72, 0x54, 0},
    {0x73, 0x48, 0},
    {0x74, 0x43, 0},
    {0x75, 0x35, 0},
    {0x76, 0x3a, 0},
    {0x77, 0x24, 0},
    {0x78, 0x3d, 0},
    {0x79, 0x3c, 0},
    {0x7a, 0x3c, 0},
    {0x7b, 0x5c, 0},
    {0x7c, 0x4d, 0},
    {0x7d, 0x56, 0},
    {0x7e, 0x49, 0},
    {0x7f, 0x45, 0},
    {0x80, 0x37, 0},
    {0x81, 0x25, 0},
    {0x82, 0x0f, 0},

    /* Page 2 */
    {0xe0, 0x02, 0},
    {0x00, 0x35, 0},
    {0x01, 0x5f, 0},
    {0x02, 0x40, 0},
    {0x03, 0x42, 0},
    {0x04, 0x5f, 0},
    {0x05, 0x17, 0},
    {0x06, 0x18, 0},
    {0x07, 0x5e, 0},
    {0x08, 0x48, 0},
    {0x09, 0x4a, 0},
    {0x0a, 0x44, 0},
    {0x0b, 0x46, 0},
    {0x0c, 0x5f, 0},
    {0x0d, 0x5f, 0},
    {0x0e, 0x5f, 0},
    {0x0f, 0x5f, 0},
    {0x10, 0x5f, 0},
    {0x11, 0x5f, 0},
    {0x12, 0x5f, 0},
    {0x13, 0x5f, 0},
    {0x14, 0x5f, 0},
    {0x15, 0x5f, 0},
    {0x16, 0x35, 0},
    {0x17, 0x5f, 0},
    {0x18, 0x41, 0},
    {0x19, 0x43, 0},
    {0x1a, 0x5f, 0},
    {0x1b, 0x17, 0},
    {0x1c, 0x18, 0},
    {0x1d, 0x5e, 0},
    {0x1e, 0x49, 0},
    {0x1f, 0x4b, 0},
    {0x20, 0x45, 0},
    {0x21, 0x47, 0},
    {0x22, 0x5f, 0},
    {0x23, 0x5f, 0},
    {0x24, 0x5f, 0},
    {0x25, 0x5f, 0},
    {0x26, 0x5f, 0},
    {0x27, 0x5f, 0},
    {0x28, 0x5f, 0},
    {0x29, 0x5f, 0},
    {0x2a, 0x5f, 0},
    {0x2b, 0x5f, 0},
    {0x2c, 0x35, 0},
    {0x2d, 0x5e, 0},
    {0x2e, 0x43, 0},
    {0x2f, 0x41, 0},
    {0x30, 0x5f, 0},
    {0x31, 0x17, 0},
    {0x32, 0x18, 0},
    {0x33, 0x5f, 0},
    {0x34, 0x47, 0},
    {0x35, 0x45, 0},
    {0x36, 0x4b, 0},
    {0x37, 0x49, 0},
    {0x38, 0x5f, 0},
    {0x39, 0x5f, 0},
    {0x3a, 0x5f, 0},
    {0x3b, 0x5f, 0},
    {0x3c, 0x5f, 0},
    {0x3d, 0x5f, 0},
    {0x3e, 0x5f, 0},
    {0x3f, 0x5f, 0},
    {0x40, 0x5f, 0},
    {0x41, 0x5f, 0},
    {0x42, 0x35, 0},
    {0x43, 0x5e, 0},
    {0x44, 0x42, 0},
    {0x45, 0x40, 0},
    {0x46, 0x5f, 0},
    {0x47, 0x17, 0},
    {0x48, 0x18, 0},
    {0x49, 0x5f, 0},
    {0x4a, 0x46, 0},
    {0x4b, 0x44, 0},
    {0x4c, 0x4a, 0},
    {0x4d, 0x48, 0},
    {0x4e, 0x5f, 0},
    {0x4f, 0x5f, 0},
    {0x50, 0x5f, 0},
    {0x51, 0x5f, 0},
    {0x52, 0x5f, 0},
    {0x53, 0x5f, 0},
    {0x54, 0x5f, 0},
    {0x55, 0x5f, 0},
    {0x56, 0x5f, 0},
    {0x57, 0x5f, 0},
    {0x58, 0x40, 0},
    {0x59, 0x00, 0},
    {0x5a, 0x00, 0},
    {0x5b, 0x30, 0},
    {0x5c, 0x07, 0},
    {0x5d, 0x30, 0},
    {0x5e, 0x01, 0},
    {0x5f, 0x02, 0},
    {0x60, 0x40, 0},
    {0x61, 0x01, 0},
    {0x62, 0x02, 0},
    {0x63, 0x06, 0},
    {0x64, 0x68, 0},
    {0x65, 0x42, 0},
    {0x66, 0xe5, 0},
    {0x67, 0x73, 0},
    {0x68, 0x0b, 0},
    {0x69, 0x06, 0},
    {0x6a, 0x68, 0},
    {0x6b, 0x08, 0},
    {0x6c, 0x00, 0},
    {0x6d, 0x08, 0},
    {0x6e, 0x08, 0},
    {0x6f, 0x08, 0},
    {0x70, 0x00, 0},
    {0x71, 0x00, 0},
    {0x72, 0x06, 0},
    {0x73, 0x68, 0},
    {0x74, 0x00, 0},
    {0x75, 0xf8, 0},
    {0x76, 0x00, 0},
    {0x77, 0xaa, 0},
    {0x78, 0xdf, 0},
    {0x79, 0xe1, 0},
    {0x7a, 0x06, 0},
    {0x7b, 0x00, 0},
    {0x7c, 0x00, 0},
    {0x7d, 0x03, 0},
    {0x7e, 0x7b, 0},
    {0x81, 0x20, 0},
    {0x83, 0xd6, 0},

    /* Page 0 */
    {0xe0, 0x00, 0},
    {0xe6, 0x02, 0},
    {0xe7, 0x02, 0},
    {0x11, 0x00, 120},
    {0x29, 0x00, 20},
};

static esp_err_t jd_reset(esp_lcd_panel_t *panel)
{
    panel86_jd_t *jd = panel->user_data;
    return panel86_lcd_reset(&jd->reset_owned);
}

static esp_err_t jd_init(esp_lcd_panel_t *panel)
{
    panel86_jd_t *jd = panel->user_data;
    const uint8_t page_zero = 0, two_lanes = 1;
    ESP_RETURN_ON_ERROR(panel86_lcd_write_dcs(0xe0, &page_zero), TAG, "select user page");
    ESP_RETURN_ON_ERROR(panel86_lcd_write_dcs(LCD_CMD_MADCTL, &jd->madctl), TAG, "set RGB order");
    ESP_RETURN_ON_ERROR(panel86_lcd_write_dcs(LCD_CMD_COLMOD, &jd->colmod), TAG, "set pixel format");
    ESP_RETURN_ON_ERROR(panel86_lcd_write_dcs(0x80, &two_lanes), TAG, "set DSI lanes");
    for (size_t i = 0; i < sizeof(jd_8904ant_init) / sizeof(jd_8904ant_init[0]); ++i) {
        ESP_RETURN_ON_ERROR(panel86_lcd_write_dcs(jd_8904ant_init[i].command, &jd_8904ant_init[i].parameter),
                            TAG, "init command %02X", jd_8904ant_init[i].command);
        if (jd_8904ant_init[i].delay_ms) {
            vTaskDelay(pdMS_TO_TICKS(jd_8904ant_init[i].delay_ms));
        }
    }
    return jd->dpi_init(panel);
}

static esp_err_t jd_del(esp_lcd_panel_t *panel)
{
    panel86_jd_t *jd = panel->user_data;
    if (jd->dma2d_enabled) {
        ESP_RETURN_ON_ERROR(esp_lcd_dpi_panel_disable_dma2d(panel), TAG, "release DMA2D");
        jd->dma2d_enabled = false;
    }
    ESP_RETURN_ON_ERROR(panel86_lcd_release_reset(&jd->reset_owned), TAG, "release LCD reset");
    ESP_RETURN_ON_ERROR(jd->dpi_del(panel), TAG, "release DPI panel");
    free(jd);
    return ESP_OK;
}

static esp_err_t jd_display(esp_lcd_panel_t *panel, bool on)
{
    (void)panel;
    return panel86_lcd_write_dcs(on ? LCD_CMD_DISPON : LCD_CMD_DISPOFF, NULL);
}

static esp_err_t jd_invert(esp_lcd_panel_t *panel, bool invert)
{
    (void)panel;
    return panel86_lcd_write_dcs(invert ? LCD_CMD_INVON : LCD_CMD_INVOFF, NULL);
}

static esp_err_t jd_mirror(esp_lcd_panel_t *panel, bool mirror_x, bool mirror_y)
{
    panel86_jd_t *jd = panel->user_data;
    /* JD9365DA uses MADCTL bits 0 and 1 for GS and SS. The vendor table
     * ends on page zero. Its page-two 0x36 is a separate register. */
    uint8_t madctl = (mirror_x ? 1 : 0) | (mirror_y ? 2 : 0);
    ESP_RETURN_ON_ERROR(panel86_lcd_write_dcs(LCD_CMD_MADCTL, &madctl), TAG, "mirror");
    jd->madctl = madctl;
    return ESP_OK;
}

esp_err_t panel86_new_jd9365da(esp_lcd_dsi_bus_handle_t bus, esp_lcd_panel_io_handle_t io,
                              lcd_color_format_t format, uint8_t num_fbs, esp_lcd_panel_handle_t *ret_panel)
{
    if (!ret_panel) {
        return ESP_ERR_INVALID_ARG;
    }
    *ret_panel = NULL;
    if (!bus || !io || !num_fbs || (format != LCD_COLOR_FMT_RGB565 && format != LCD_COLOR_FMT_RGB888)) {
        return ESP_ERR_INVALID_ARG;
    }
    const esp_lcd_dpi_panel_config_t dpi = {
        .virtual_channel = 0,
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = 240.0f / 7.0f,
        .in_color_format = format,
        .out_color_format = format,
        .num_fbs = num_fbs,
        .video_timing = {
            .h_size = 720, .v_size = 720,
            .hsync_pulse_width = 24, .hsync_back_porch = 30, .hsync_front_porch = 30,
            .vsync_pulse_width = 2, .vsync_back_porch = 16, .vsync_front_porch = 12,
        },
    };
    panel86_jd_t *jd = calloc(1, sizeof(*jd));
    if (!jd) {
        return ESP_ERR_NO_MEM;
    }
    esp_lcd_panel_handle_t panel = NULL;
    esp_err_t ret = esp_lcd_new_panel_dpi(bus, &dpi, &panel);
    if (ret != ESP_OK) {
        free(jd);
        return ret;
    }
    ret = esp_lcd_dpi_panel_enable_dma2d(panel);
    if (ret != ESP_OK) {
        esp_lcd_panel_del(panel);
        free(jd);
        return ret;
    }
    jd->dma2d_enabled = true;
    jd->colmod = format == LCD_COLOR_FMT_RGB565 ? 0x55 : 0x77;
    jd->dpi_init = panel->init;
    jd->dpi_del = panel->del;
    panel->user_data = jd;
    panel->init = jd_init;
    panel->reset = jd_reset;
    panel->del = jd_del;
    panel->disp_on_off = jd_display;
    panel->invert_color = jd_invert;
    panel->mirror = jd_mirror;
    *ret_panel = panel;
    return ESP_OK;
}
