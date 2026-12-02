/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Boot the real BSP display entry point with fixture IDs and strict probe-bus ownership. */
#include "../../third_party/waveshare__esp32_p4_wifi6_touch_lcd_4b/priv_include/panel86_lcd_probe.h"
#include "esp_err.h"
#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef int bsp_display_config_t;
typedef struct { int bus_id, num_data_lanes, phy_clk_src, lane_bit_rate_mbps; } esp_lcd_dsi_bus_config_t;
typedef struct { int virtual_channel, lcd_cmd_bits, lcd_param_bits; } esp_lcd_dbi_io_config_t;
typedef void *esp_lcd_dsi_bus_handle_t, *esp_lcd_panel_io_handle_t, *esp_lcd_panel_handle_t;
typedef struct { void *io, *mipi_dsi_bus, *panel, *control; } bsp_lcd_handles_t;
enum { BSP_LCD_MIPI_DSI_LANE_NUM = 2, BSP_LCD_MIPI_DSI_LANE_BITRATE_MBPS = 480, CONFIG_BSP_LCD_DPI_BUFFER_NUMS = 2 };
#define ESP_RETURN_ON_ERROR(call, ...) do { esp_err_t err_ = (call); if (err_ != ESP_OK) return err_; } while (0)
#define ESP_GOTO_ON_ERROR(call, label, ...) do { ret = (call); if (ret != ESP_OK) goto label; } while (0)
#define ESP_LOGI(tag, ...) do { if (0) fprintf(stderr, __VA_ARGS__); } while (0)
#define ESP_LOGW(tag, ...) report_warning(__VA_ARGS__)
#define bsp_display_brightness_init() ESP_OK
#define bsp_enable_dsi_phy_power() ESP_OK
#define bsp_enable_ldo_vo4() ESP_OK
static bool bus, io, panel, warning;
static bool fail_reset, fail_delete;
static int allocations, probes, selected_jd, selected_st, resets, inits;
static esp_err_t esp_lcd_new_dsi_bus(const esp_lcd_dsi_bus_config_t *cfg, esp_lcd_dsi_bus_handle_t *handle)
{
    assert(!bus && !io && cfg->num_data_lanes == 2 && cfg->lane_bit_rate_mbps == 480);
    assert(cfg->bus_id == 0 && cfg->phy_clk_src == 0);
    ++allocations;
    bus = true;
    *handle = &bus;
    return ESP_OK;
}
static esp_err_t esp_lcd_new_panel_io_dbi(void *handle, const esp_lcd_dbi_io_config_t *cfg, esp_lcd_panel_io_handle_t *out)
{
    assert(bus && !io && handle == &bus);
    assert(cfg->virtual_channel == 0 && cfg->lcd_cmd_bits == 8 && cfg->lcd_param_bits == 8);
    io = true;
    *out = &io;
    return ESP_OK;
}
static esp_err_t esp_lcd_panel_io_del(void *handle)
{
    assert(handle == &io && bus && io && !panel);
    io = false;
    return ESP_OK;
}
static esp_err_t esp_lcd_del_dsi_bus(void *handle)
{
    assert(handle == &bus && bus && !io && !panel);
    bus = false;
    return ESP_OK;
}

#ifdef PANEL86_LCD_AUTODETECT
static bool bounded_io;
static void panel86_lcd_bound_st7703_io(void *handle)
{
    assert(handle == &io && bus && io && !panel);
    bounded_io = true;
}
typedef enum { LCD_COLOR_FMT_RGB565, LCD_COLOR_FMT_RGB888 } lcd_color_format_t;
static const panel86_lcd_sample_t st = {.dcs = {0x38, 0x21, 0x1f}, .jd_hi_status = ESP_FAIL, .jd_lo_status = ESP_FAIL};
static const panel86_lcd_sample_t jd = {.dcs = {0x93, 0x65, 0x04}, .jd = {0x93, 0x65}};
static panel86_lcd_sample_t replies[3];
static void report_warning(const char *fmt, ...)
{
    char message[150];
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);
    warning |= strstr(message, "unconfirmed") != NULL;
}
static esp_err_t panel86_lcd_probe_once(panel86_lcd_sample_t *sample)
{
    assert(bus && io && !panel && probes < 3 && allocations == probes + 1);
    *sample = replies[probes++];
    return sample->reset_release_status ? sample->reset_release_status : sample->dcs_status;
}
static esp_err_t panel86_new_jd9365da(void *bus_handle, void *io_handle, lcd_color_format_t fmt, uint8_t fbs, void **out)
{
    assert(bus_handle == &bus && io_handle == &io && bus && io && !panel);
    assert(fmt == LCD_COLOR_FMT_RGB565 && fbs == CONFIG_BSP_LCD_DPI_BUFFER_NUMS);
    assert(!bounded_io);
    ++selected_jd;
    panel = true;
    *out = &panel;
    return ESP_OK;
}
#endif
static esp_err_t new_st7703(void *bus_handle, void *io_handle, void **out)
{
    assert(bus_handle == &bus && io_handle == &io && bus && io && !panel);
#ifdef PANEL86_LCD_AUTODETECT
    assert(bounded_io);
    bounded_io = false;
#endif
    ++selected_st;
    panel = true;
    *out = &panel;
    return ESP_OK;
}
static esp_err_t esp_lcd_panel_reset(void *handle)
{
    assert(handle == &panel && panel && !resets && !inits);
    ++resets;
    if (fail_reset)
        return ESP_ERR_TIMEOUT;
    return ESP_OK;
}
static esp_err_t esp_lcd_panel_init(void *handle)
{
    assert(handle == &panel && panel && resets == 1);
    ++inits;
    return ESP_OK;
}
static esp_err_t esp_lcd_panel_del(void *handle)
{
    assert(handle == &panel && panel);
    if (fail_delete)
        return ESP_FAIL;
    panel = false;
    return ESP_OK;
}

/* The upstream BSP entry point reserves a currently unused config parameter. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "firmware.inc"
#pragma GCC diagnostic pop

static void boot(int expected_probes, bool expect_jd, bool expect_warning)
{
    allocations = probes = selected_jd = selected_st = resets = inits = 0;
    warning = false;
    bsp_lcd_handles_t handles = {0};
    assert(bsp_display_new_with_handles(NULL, &handles) == ESP_OK);
    assert(probes == expected_probes && allocations == probes + 1);
    assert(selected_jd == expect_jd && selected_st == !expect_jd && warning == expect_warning);
    assert(inits == 1 && resets == 1 && handles.panel == &panel && handles.io == &io && handles.mipi_dsi_bus == &bus);
    assert(esp_lcd_panel_del(handles.panel) == ESP_OK && esp_lcd_panel_io_del(handles.io) == ESP_OK);
    assert(esp_lcd_del_dsi_bus(handles.mipi_dsi_bus) == ESP_OK);
}

int main(void)
{
#ifdef PANEL86_LCD_AUTODETECT
    replies[0] = replies[1] = replies[2] = jd;
    boot(3, true, false);
    /* A completed ID read must not permit a new bus claim after reset-pin cleanup failed. */
    replies[0].reset_release_status = ESP_FAIL;
    allocations = probes = selected_jd = selected_st = 0;
    bsp_lcd_handles_t handles = {0};
    assert(bsp_display_new_with_handles(NULL, &handles) == ESP_FAIL);
    assert(allocations == 1 && probes == 1 && !bus && !io && !panel);
    assert(selected_st == 0 && selected_jd == 0 && !handles.panel);
    replies[0] = jd;
    /* Failed child deletion must retain the borrowed DBI and bus through retries. */
    fail_reset = fail_delete = true;
    allocations = probes = resets = inits = 0;
    assert(bsp_display_new_with_handles(NULL, &handles) == ESP_FAIL && bus && io && panel);
    assert(probes == 3 && allocations == 4 && !handles.panel);
    assert(bsp_display_new_with_handles(NULL, &handles) == ESP_FAIL && allocations == 4);
    fail_reset = fail_delete = false;
    boot(3, true, false);
    replies[1] = st;
    boot(3, false, true);
    replies[0] = replies[2] = st;
    boot(3, false, false);
    replies[2].dcs_status = ESP_ERR_TIMEOUT;
    boot(3, false, true);
    memset(replies, 0, sizeof(replies));
    boot(3, false, true);
#else
    boot(0, false, false);
#endif
    return 0;
}
