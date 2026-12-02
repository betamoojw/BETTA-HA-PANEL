/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the actual 8904ANT driver with a recording DSI writer and a DPI/DMA lifecycle stub. */
#include "esp_err.h"
#include "util/sha256_soft.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef enum { LCD_COLOR_FMT_RGB565, LCD_COLOR_FMT_RGB888 } lcd_color_format_t;
enum { MIPI_DSI_DPI_CLK_SRC_DEFAULT, LCD_CMD_MADCTL = 0x36, LCD_CMD_COLMOD = 0x3a, LCD_CMD_DISPON = 0x29,
       LCD_CMD_DISPOFF = 0x28, LCD_CMD_INVON = 0x21, LCD_CMD_INVOFF = 0x20 };
typedef struct esp_lcd_panel_t esp_lcd_panel_t, *esp_lcd_panel_handle_t;
struct esp_lcd_panel_t
{
    void *user_data;
    esp_err_t (*init)(esp_lcd_panel_t *), (*del)(esp_lcd_panel_t *), (*reset)(esp_lcd_panel_t *);
    esp_err_t (*disp_on_off)(esp_lcd_panel_t *, bool), (*invert_color)(esp_lcd_panel_t *, bool);
    esp_err_t (*mirror)(esp_lcd_panel_t *, bool, bool);
};
typedef void *esp_lcd_dsi_bus_handle_t, *esp_lcd_panel_io_handle_t;
typedef struct
{
    int virtual_channel, dpi_clk_src, num_fbs;
    float dpi_clock_freq_mhz;
    lcd_color_format_t in_color_format, out_color_format;
    struct
    {
        int h_size, v_size, hsync_pulse_width, hsync_back_porch, hsync_front_porch;
        int vsync_pulse_width, vsync_back_porch, vsync_front_porch;
    } video_timing;
} esp_lcd_dpi_panel_config_t;
#define ESP_RETURN_ON_ERROR(call, tag, ...) do { (void)(tag); esp_err_t e = (call); if (e != ESP_OK) return e; } while (0)
#define pdMS_TO_TICKS(ms) (ms)

static esp_lcd_dpi_panel_config_t captured;
static esp_lcd_panel_t dpi;
static int enabled, disabled, deleted, initialized, resets;
static bool dma, fail_enable, fail_disable, fail_delete;
static bool fail_release, gpio_owned;
static int gpio_claims, gpio_releases;
static size_t count, fail_write;
static uint8_t commands[224][3]; /* command, parameter, delay */
static bool had_parameter[224];

esp_err_t panel86_lcd_reset(bool *owned)
{
    ++resets;
    assert(*owned == gpio_owned);
    if (!*owned)
    {
        ++gpio_claims;
        *owned = gpio_owned = true;
    }
    return ESP_OK;
}
esp_err_t panel86_lcd_release_reset(bool *owned)
{
    assert(*owned == gpio_owned);
    if (*owned)
    {
        ++gpio_releases;
        if (fail_release)
            return ESP_FAIL;
        *owned = gpio_owned = false;
    }
    return ESP_OK;
}
esp_err_t panel86_lcd_write_dcs(uint8_t cmd, const uint8_t *parameter)
{
    assert(dma && count < sizeof(commands) / sizeof(commands[0]));
    if (fail_write && count == fail_write)
        return ESP_ERR_TIMEOUT;
    had_parameter[count] = parameter != NULL;
    commands[count][0] = cmd;
    commands[count][1] = parameter ? *parameter : 0;
    commands[count++][2] = 0;
    return ESP_OK;
}
static void vTaskDelay(int milliseconds)
{
    assert(count && milliseconds >= 0 && milliseconds < 256);
    commands[count - 1][2] += (uint8_t)milliseconds;
}
static esp_err_t dpi_init(esp_lcd_panel_t *panel)
{
    assert(panel == &dpi && dma && count == 214);
    ++initialized;
    return ESP_OK;
}
static esp_err_t dpi_del(esp_lcd_panel_t *panel)
{
    assert(panel == &dpi && !dma && !gpio_owned);
    ++deleted;
    return fail_delete ? ESP_FAIL : ESP_OK;
}
static esp_err_t esp_lcd_new_panel_dpi(esp_lcd_dsi_bus_handle_t bus, const esp_lcd_dpi_panel_config_t *cfg,
                                       esp_lcd_panel_handle_t *panel)
{
    assert(bus && panel);
    captured = *cfg;
    dpi = (esp_lcd_panel_t){.init = dpi_init, .del = dpi_del};
    *panel = &dpi;
    return ESP_OK;
}
static esp_err_t esp_lcd_dpi_panel_enable_dma2d(esp_lcd_panel_t *panel)
{
    assert(panel == &dpi && !dma);
    ++enabled;
    dma = !fail_enable;
    return dma ? ESP_OK : ESP_FAIL;
}
static esp_err_t esp_lcd_dpi_panel_disable_dma2d(esp_lcd_panel_t *panel)
{
    assert(panel == &dpi && dma);
    ++disabled;
    dma = fail_disable;
    return dma ? ESP_FAIL : ESP_OK;
}
static esp_err_t esp_lcd_panel_del(esp_lcd_panel_t *panel) { return panel->del(panel); }

#include "../../third_party/waveshare__esp32_p4_wifi6_touch_lcd_4b/panel86_jd9365da.c"

static void check_factory_commands(uint8_t colmod)
{
    const uint8_t prefix[][3] = {{0xe0, 0, 0}, {0x36, 0, 0}, {0x3a, colmod, 0}, {0x80, 1, 0}};
    assert(count == 214 && !memcmp(commands, prefix, sizeof(prefix)));
    for (size_t i = 0; i < count; ++i)
        assert(had_parameter[i]);
    /* Independently parsed 210 {command, parameter, delay_ms} triples from Waveshare's
     * esp_lcd_jd9365.c at 6453df39. Hash the transmitted bytes and their delays. */
    const char *factory_digest = "a0b64b3fa54d4f8919c03b074ad1047cf7f664791701ded981c53d4d66ac8172";
    sha256_soft_t ctx;
    uint8_t digest[32];
    char hex[65];
    sha256_soft_init(&ctx);
    sha256_soft_update(&ctx, &commands[4][0], (count - 4) * sizeof(commands[0]));
    sha256_soft_final(&ctx, digest);
    for (size_t i = 0; i < sizeof(digest); ++i)
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    assert(strcmp(hex, factory_digest) == 0);
}

static void test_init(lcd_color_format_t format, int fbs)
{
    esp_lcd_panel_t *panel;
    count = 0;
    enabled = disabled = initialized = deleted = resets = gpio_claims = gpio_releases = 0;
    assert(panel86_new_jd9365da(&captured, &dpi, format, fbs, &panel) == ESP_OK);
    assert(enabled == 1 && panel == &dpi && captured.virtual_channel == 0);
    assert(captured.num_fbs == fbs && captured.in_color_format == format && captured.out_color_format == format);
    assert(captured.dpi_clk_src == MIPI_DSI_DPI_CLK_SRC_DEFAULT && captured.dpi_clock_freq_mhz == 240.0f / 7.0f);
    assert(captured.video_timing.h_size == 720 && captured.video_timing.v_size == 720);
    assert(captured.video_timing.hsync_pulse_width == 24 && captured.video_timing.hsync_back_porch == 30 &&
           captured.video_timing.hsync_front_porch == 30);
    assert(captured.video_timing.vsync_pulse_width == 2 && captured.video_timing.vsync_back_porch == 16 &&
           captured.video_timing.vsync_front_porch == 12);
    assert(panel->reset(panel) == ESP_OK && resets == 1);
    fail_write = 37;
    assert(panel->init(panel) == ESP_ERR_TIMEOUT && count == fail_write && initialized == 0);
    fail_write = count = 0;
    assert(panel->reset(panel) == ESP_OK && panel->init(panel) == ESP_OK);
    assert(resets == 2 && gpio_owned && gpio_claims == 1);
    assert(initialized == 1 && enabled == 1);
    check_factory_commands(format == LCD_COLOR_FMT_RGB565 ? 0x55 : 0x77);
    assert(panel->disp_on_off(panel, false) == ESP_OK && commands[214][0] == 0x28 && !had_parameter[214]);
    assert(panel->disp_on_off(panel, true) == ESP_OK && commands[215][0] == 0x29 && !had_parameter[215]);
    fail_disable = true;
    assert(panel->del(panel) == ESP_FAIL && dma && deleted == 0);
    fail_disable = false;
    fail_release = true;
    assert(panel->del(panel) == ESP_FAIL && !dma && gpio_owned && deleted == 0);
    fail_release = false;
    fail_delete = true;
    assert(panel->del(panel) == ESP_FAIL && !dma && deleted == 1);
    fail_delete = false;
    assert(panel->del(panel) == ESP_OK && disabled == 2 && deleted == 2 && gpio_releases == 2 && !gpio_owned);
}

int main(void)
{
    test_init(LCD_COLOR_FMT_RGB565, 2);
    test_init(LCD_COLOR_FMT_RGB888, 1);
    esp_lcd_panel_t *panel = &dpi;
    assert(panel86_new_jd9365da(NULL, &dpi, LCD_COLOR_FMT_RGB565, 2, &panel) == ESP_ERR_INVALID_ARG && !panel);
    fail_enable = true;
    int deletes_before = deleted;
    assert(panel86_new_jd9365da(&captured, &dpi, LCD_COLOR_FMT_RGB565, 2, &panel) == ESP_FAIL);
    assert(!panel && !dma && deleted == deletes_before + 1);
    return 0;
}
