/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Run the production pre-video probe against a deterministic GPIO, clock and DSI FIFO. */
#include "esp_err.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define ESP_ERR_NOT_FINISHED 0x10c
#define GPIO_NUM_27          27
#define GPIO_MODE_OUTPUT     2
#define MIPI_DSI_LL_GET_HOST(port) ((port) == 0 ? &dsi : NULL)
#define ESP_LOGI(tag, ...) do { (void)(tag); if (0) fprintf(stderr, __VA_ARGS__); } while (0)
#define ESP_LOGE ESP_LOGI
#define ESP_LOGW ESP_LOGI
typedef enum { MIPI_DSI_DT_SET_MAXIMUM_RETURN_PKT, MIPI_DSI_DT_DCS_READ_0, MIPI_DSI_DT_DCS_SHORT_WRITE_0,
               MIPI_DSI_DT_DCS_SHORT_WRITE_1, MIPI_DSI_DT_DCS_LONG_WRITE }
    mipi_dsi_data_type_t;
typedef struct esp_lcd_panel_io_t esp_lcd_panel_io_t;
struct esp_lcd_panel_io_t
{
    esp_err_t (*rx_param)(esp_lcd_panel_io_t *, int, void *, size_t);
    esp_err_t (*tx_param)(esp_lcd_panel_io_t *, int, const void *, size_t);
};
typedef struct { uint64_t pin_bit_mask; int mode; } gpio_config_t;
typedef struct { bool bta; int words; uint8_t command, max_size; } dsi_host_dev_t;
enum fault
{
    NONE,
    RESET_FAIL,
    LEVEL_FAIL_1,
    LEVEL_FAIL_2,
    LEVEL_FAIL_3,
    RELEASE_FAIL,
    TX_FULL,
    TX_FULL_AFTER_BTA,
    PAYLOAD_FULL,
    PAYLOAD_STALL,
    RX_BUSY,
    RX_EMPTY,
    LP_TIMEOUT,
    LP_TIMEOUT_WITH_DATA,
    STALE_FIFO,
    EXTRA_WORD,
    JD_PAGE_FULL,
    JD_HI_TIMEOUT,
    JD_LO_TIMEOUT
};
static enum fault fault;
static bool jd_panel;
static bool gpio_owned;
static int gpio_claims, gpio_releases;
static dsi_host_dev_t dsi;
static int64_t now, reset_times[3];
static size_t levels, reads, writes;
static uint32_t payload[2];
static size_t payload_count, packet_bytes;
static uint8_t commands[3], page_writes[5][2];

static int64_t esp_timer_get_time(void) { return now += 100; }
static void vTaskDelay(int ticks) { assert(ticks == 1); now += 1000; }
static esp_err_t gpio_config(const gpio_config_t *cfg)
{
    assert(cfg->pin_bit_mask == (1ULL << GPIO_NUM_27) && cfg->mode == GPIO_MODE_OUTPUT && !gpio_owned);
    ++gpio_claims;
    gpio_owned = fault != RESET_FAIL;
    return gpio_owned ? ESP_OK : ESP_FAIL;
}
static esp_err_t gpio_reset_pin(int pin)
{
    assert(pin == GPIO_NUM_27 && gpio_owned);
    ++gpio_releases;
    gpio_owned = fault == RELEASE_FAIL;
    return gpio_owned ? ESP_FAIL : ESP_OK;
}
static esp_err_t gpio_set_level(int pin, int level)
{
    const int expected[] = {1, 0, 1};
    size_t index = levels++ % 3;
    assert(pin == GPIO_NUM_27 && gpio_owned && level == expected[index]);
    if ((int)fault == LEVEL_FAIL_1 + (int)index)
        return ESP_FAIL;
    reset_times[index] = now;
    return ESP_OK;
}
static bool mipi_dsi_host_ll_gen_is_cmd_fifo_full(dsi_host_dev_t *host)
{
    return fault == TX_FULL || (fault == TX_FULL_AFTER_BTA && host->bta)
        || (fault == JD_PAGE_FULL && writes == 2);
}
static bool mipi_dsi_host_ll_gen_is_read_fifo_empty(dsi_host_dev_t *host)
{
    return fault != STALE_FIFO && host->words == 0;
}
static bool mipi_dsi_host_ll_gen_is_write_fifo_full(dsi_host_dev_t *host)
{
    assert(host == &dsi && !host->bta);
    return fault == PAYLOAD_FULL || (fault == PAYLOAD_STALL && payload_count == 1);
}
static void mipi_dsi_host_ll_gen_write_payload_fifo(dsi_host_dev_t *host, uint32_t word)
{
    assert(host == &dsi && payload_count < 2);
    payload[payload_count++] = word;
}
static bool mipi_dsi_host_ll_gen_is_read_cmd_busy(dsi_host_dev_t *host)
{
    assert(host->bta);
    return fault == RX_BUSY;
}
static bool mipi_dsi_host_ll_is_lp_rx_timeout(dsi_host_dev_t *host)
{
    assert(host->bta);
    return fault == LP_TIMEOUT || fault == LP_TIMEOUT_WITH_DATA ||
           (fault == JD_HI_TIMEOUT && host->command == 0x8d) ||
           (fault == JD_LO_TIMEOUT && host->command == 0x8e);
}
static void mipi_dsi_host_ll_enable_video_mode(dsi_host_dev_t *host, bool enable)
{
    assert(host == &dsi && !enable);
}
static void mipi_dsi_host_ll_enable_bta(dsi_host_dev_t *host, bool enabled)
{
    assert(host->bta != enabled);
    host->bta = enabled;
}
static void mipi_dsi_host_ll_gen_set_rx_vcid(dsi_host_dev_t *host, int vc)
{
    assert(host->bta && vc == 0);
}
static void mipi_dsi_host_ll_gen_set_packet_header(dsi_host_dev_t *host, int vc, mipi_dsi_data_type_t type,
                                                   uint8_t high, uint8_t low)
{
    assert(vc == 0);
    if (type == MIPI_DSI_DT_SET_MAXIMUM_RETURN_PKT)
    {
        assert(!host->bta && high == 0);
        host->max_size = low;
    }
    else if (type == MIPI_DSI_DT_DCS_READ_0)
    {
        assert(reads < 3 && high == 0 && host->bta);
        assert(host->max_size == (low == 0x04 ? 3 : 1));
        commands[reads++] = host->command = low;
        if (fault != RX_EMPTY && fault != LP_TIMEOUT)
            host->words = fault == EXTRA_WORD ? 2 : 1;
    }
    else if (type == MIPI_DSI_DT_DCS_LONG_WRITE)
    {
        assert(!host->bta && !packet_bytes);
        packet_bytes = ((size_t)high << 8) | low;
    }
    else if (type == MIPI_DSI_DT_DCS_SHORT_WRITE_0)
    {
        assert(!host->bta && low == 0x28 && high == 0);
        host->command = low;
    }
    else
    {
        assert(type == MIPI_DSI_DT_DCS_SHORT_WRITE_1 && !host->bta && writes < 5);
        page_writes[writes][0] = low;
        page_writes[writes++][1] = high;
    }
}
static uint32_t mipi_dsi_host_ll_gen_read_payload_fifo(dsi_host_dev_t *host)
{
    if (fault == STALE_FIFO)
        return 0xaaaaaaaa;
    assert(host->words > 0);
    --host->words;
    if (host->command == 0x04)
        return jd_panel ? 0 : 0x001f2138;
    assert(jd_panel && (host->command == 0x8d || host->command == 0x8e));
    return host->command == 0x8d ? 0x93 : 0x65;
}

#include "../../third_party/waveshare__esp32_p4_wifi6_touch_lcd_4b/panel86_lcd_probe_hw.c"

static esp_err_t attempt(bool jd, enum fault injected, panel86_lcd_sample_t *sample)
{
    dsi = (dsi_host_dev_t){0}; /* Caller allocates a fresh DSI host for each attempt. */
    now = 0;
    gpio_claims = gpio_releases = 0;
    levels = reads = writes = 0;
    jd_panel = jd;
    fault = injected;
    esp_err_t ret = panel86_lcd_probe_once(sample);
    assert(!dsi.bta && now <= 250000 && gpio_claims == 1);
    assert(gpio_owned == (injected == RELEASE_FAIL) && gpio_releases == (injected != RESET_FAIL));
    if (injected >= LEVEL_FAIL_1 && injected <= LEVEL_FAIL_3)
    {
        assert(levels == 1u + (size_t)(injected - LEVEL_FAIL_1) && reads == 0 && writes == 0);
        assert(sample->dcs_status == ESP_ERR_NOT_FINISHED && ret == ESP_FAIL);
    }
    else if (injected != RESET_FAIL)
    {
        assert(levels == 3 && reset_times[1] - reset_times[0] >= 5000);
        assert(reset_times[2] - reset_times[1] >= 10000 && now - reset_times[2] >= 120000);
    }
    return ret;
}

static void test_reset_ownership(void)
{
    bool owned = false;
    fault = NONE;
    levels = gpio_claims = gpio_releases = 0;
    assert(panel86_lcd_reset(&owned) == ESP_OK && owned && gpio_claims == 1 && gpio_owned);
    assert(panel86_lcd_reset(&owned) == ESP_OK && owned && gpio_claims == 1 && levels == 6);
    fault = RELEASE_FAIL;
    assert(panel86_lcd_release_reset(&owned) == ESP_FAIL && owned && gpio_owned);
    fault = NONE;
    assert(panel86_lcd_release_reset(&owned) == ESP_OK && !owned && !gpio_owned && gpio_releases == 2);
    assert(panel86_lcd_release_reset(&owned) == ESP_OK && gpio_releases == 2);
}

static void test_st7703_io(void)
{
    esp_lcd_panel_io_t io = {0};
    panel86_lcd_bound_st7703_io(&io);
    uint8_t id[3] = {0};
    jd_panel = false;
    reads = writes = 0;
    fault = NONE;
    assert(io.rx_param(&io, 0x04, id, sizeof(id)) == ESP_OK && !memcmp(id, "\x38\x21\x1f", sizeof(id)));
    fault = RX_BUSY;
    assert(io.rx_param(&io, 0x04, id, sizeof(id)) == ESP_ERR_TIMEOUT && !dsi.bta);
    assert(io.rx_param(&io, 0x04, id, 0) == ESP_ERR_INVALID_ARG);
    assert(io.tx_param(&io, 0x28, NULL, 1) == ESP_ERR_INVALID_ARG);
    const uint8_t params[] = {0xf1, 0x12, 0x83, 0x04, 0x05};
    const enum fault stalls[] = {NONE, PAYLOAD_FULL, PAYLOAD_STALL, TX_FULL};
    const unsigned word_counts[] = {2, 0, 1, 2};
    for (unsigned i = 0; i < sizeof(stalls) / sizeof(stalls[0]); ++i)
    {
        now = 0;
        fault = stalls[i];
        payload_count = packet_bytes = 0;
        assert(io.tx_param(&io, 0xb9, params, sizeof(params)) == (fault == NONE ? ESP_OK : ESP_ERR_TIMEOUT));
        assert(payload_count == word_counts[i] && packet_bytes == (fault == NONE ? 6u : 0u));
        if (payload_count)
            assert(payload[0] == 0x8312f1b9);
        if (payload_count == 2)
            assert(payload[1] == 0x00000504);
        assert(now <= PROBE_TIMEOUT_US + 1200);
    }
}

int main(void)
{
    const enum fault stalls[] = {TX_FULL, TX_FULL_AFTER_BTA, RX_BUSY, RX_EMPTY, LP_TIMEOUT, LP_TIMEOUT_WITH_DATA,
                                 STALE_FIFO};
    const uint8_t jd_commands[] = {0x04, 0x8d, 0x8e};
    const uint8_t unlock[][2] = {{0xe0, 0x00}, {0xe1, 0x93}, {0xe2, 0x65}, {0xe3, 0xf8}, {0xe0, 0x01}};
    panel86_lcd_sample_t sample;
    test_reset_ownership();
    assert(panel86_lcd_probe_once(NULL) == ESP_ERR_INVALID_ARG);
    assert(attempt(false, NONE, &sample) == ESP_OK);
    assert(reads == 1 && commands[0] == 0x04 && writes == 0 && panel86_lcd_sample_id(&sample) == PANEL86_LCD_ST7703);
    assert(sample.jd_hi_status == ESP_ERR_NOT_FINISHED && sample.jd_lo_status == ESP_ERR_NOT_FINISHED);
    for (size_t i = 0; i < sizeof(stalls) / sizeof(stalls[0]); ++i)
    {
        assert(attempt(false, stalls[i], &sample) == ESP_ERR_TIMEOUT);
        assert(sample.dcs_status == ESP_ERR_TIMEOUT && panel86_lcd_sample_id(&sample) == PANEL86_LCD_UNKNOWN);
    }
    assert(attempt(false, EXTRA_WORD, &sample) == ESP_ERR_INVALID_RESPONSE);
    assert(panel86_lcd_sample_id(&sample) == PANEL86_LCD_UNKNOWN);
    assert(attempt(true, JD_PAGE_FULL, &sample) == ESP_ERR_TIMEOUT);
    assert(writes == 2 && reads == 1 && panel86_lcd_sample_id(&sample) == PANEL86_LCD_UNKNOWN);
    assert(attempt(true, JD_HI_TIMEOUT, &sample) == ESP_ERR_TIMEOUT);
    assert(reads == 2 && sample.jd_hi_status == ESP_ERR_TIMEOUT && sample.jd_lo_status == ESP_ERR_NOT_FINISHED);
    assert(attempt(true, JD_LO_TIMEOUT, &sample) == ESP_ERR_TIMEOUT);
    assert(reads == 3 && sample.jd_hi_status == ESP_OK && sample.jd_lo_status == ESP_ERR_TIMEOUT);
    assert(attempt(true, RESET_FAIL, &sample) == ESP_FAIL);
    assert(levels == 0 && reads == 0 && writes == 0 && sample.dcs_status == ESP_ERR_NOT_FINISHED);
    for (int f = LEVEL_FAIL_1; f <= LEVEL_FAIL_3; ++f)
        assert(attempt(true, (enum fault)f, &sample) == ESP_FAIL);
    assert(attempt(true, NONE, &sample) == ESP_OK);
    assert(reads == 3 && writes == 5 && panel86_lcd_sample_id(&sample) == PANEL86_LCD_JD9365DA);
    assert(!memcmp(commands, jd_commands, sizeof(jd_commands)) && !memcmp(page_writes, unlock, sizeof(unlock)));
    assert(panel86_lcd_write_dcs(0x28, NULL) == ESP_OK && dsi.command == 0x28);
    fault = TX_FULL;
    assert(panel86_lcd_write_dcs(0x29, NULL) == ESP_ERR_TIMEOUT && dsi.command == 0x28);
    test_st7703_io();
    assert(attempt(false, RELEASE_FAIL, &sample) == ESP_FAIL && sample.dcs_status == ESP_OK);
    assert(sample.reset_release_status == ESP_FAIL && panel86_lcd_sample_id(&sample) == PANEL86_LCD_UNKNOWN);
    /* A failed release stays owned; retry the release before claiming the pin again. */
    assert(panel86_lcd_probe_once(&sample) == ESP_FAIL && sample.dcs_status == ESP_ERR_NOT_FINISHED);
    assert(gpio_owned && gpio_claims == 1 && gpio_releases == 2 && reads == 1);
    fault = NONE;
    assert(panel86_lcd_probe_once(&sample) == ESP_OK && panel86_lcd_sample_id(&sample) == PANEL86_LCD_ST7703);
    assert(!gpio_owned && gpio_claims == 2 && gpio_releases == 4 && reads == 2);
    return 0;
}
