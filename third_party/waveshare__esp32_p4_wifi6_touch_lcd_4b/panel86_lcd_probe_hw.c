/*
 * SPDX-FileCopyrightText: 2026 Waveshare
 * SPDX-License-Identifier: Apache-2.0
 *
 * Adapted from the 4B factory BSP's bsp_panel_probe.c at 6453df39.
 * This board has one DSI host on VC 0 and a dedicated active-low LCD
 * reset on GPIO27. Run only before starting video or registering LVGL.
 */
#include "panel86_lcd_probe_hw.h"

#include "driver/gpio.h"
#include "esp_lcd_panel_io_interface.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/mipi_dsi_ll.h"

#define PROBE_TIMEOUT_US 100000
#define PANEL86_LCD_RESET_PIN GPIO_NUM_27

static const char *const TAG = "panel86_probe";

static esp_err_t send_header(dsi_host_dev_t *host, mipi_dsi_data_type_t type,
                             uint8_t high, uint8_t low, int64_t deadline)
{
    while (mipi_dsi_host_ll_gen_is_cmd_fifo_full(host)) {
        if (esp_timer_get_time() >= deadline) {
            return ESP_ERR_TIMEOUT;
        }
        vTaskDelay(1);
    }
    if (esp_timer_get_time() >= deadline) {
        return ESP_ERR_TIMEOUT;
    }
    mipi_dsi_host_ll_gen_set_packet_header(host, 0, type, high, low);
    return ESP_OK;
}

/* IDF 6.1.1 bounds the RX wait, but its transmit path still spins on a
 * full command FIFO. Use one wall-clock deadline for the whole transaction. */
static esp_err_t read_register(dsi_host_dev_t *host, uint8_t command, uint8_t *bytes, size_t size)
{
    const int64_t deadline = esp_timer_get_time() + PROBE_TIMEOUT_US;
    while (!mipi_dsi_host_ll_gen_is_read_fifo_empty(host)) {
        (void)mipi_dsi_host_ll_gen_read_payload_fifo(host);
        if (esp_timer_get_time() >= deadline) {
            return ESP_ERR_TIMEOUT;
        }
    }
    esp_err_t ret = send_header(host, MIPI_DSI_DT_SET_MAXIMUM_RETURN_PKT, (uint8_t)(size >> 8), (uint8_t)size, deadline);
    if (ret != ESP_OK) {
        return ret;
    }
    mipi_dsi_host_ll_enable_video_mode(host, false);
    mipi_dsi_host_ll_enable_bta(host, true);
    mipi_dsi_host_ll_gen_set_rx_vcid(host, 0);
    ret = send_header(host, MIPI_DSI_DT_DCS_READ_0, 0, command, deadline);
    if (ret != ESP_OK) {
        goto done;
    }
    while (mipi_dsi_host_ll_gen_is_read_cmd_busy(host) || mipi_dsi_host_ll_gen_is_read_fifo_empty(host)) {
        if (esp_timer_get_time() >= deadline || mipi_dsi_host_ll_is_lp_rx_timeout(host)) {
            ret = ESP_ERR_TIMEOUT;
            goto done;
        }
        vTaskDelay(1);
    }
    if (esp_timer_get_time() >= deadline || mipi_dsi_host_ll_is_lp_rx_timeout(host)) {
        ret = ESP_ERR_TIMEOUT;
        goto done;
    }
    size_t copied = 0;
    while (copied < size && !mipi_dsi_host_ll_gen_is_read_fifo_empty(host)) {
        const uint32_t word = mipi_dsi_host_ll_gen_read_payload_fifo(host);
        for (unsigned shift = 0; shift < 32 && copied < size; shift += 8) {
            bytes[copied++] = (uint8_t)(word >> shift);
        }
        if (esp_timer_get_time() >= deadline) {
            ret = ESP_ERR_TIMEOUT;
            goto done;
        }
    }
    if (copied != size || !mipi_dsi_host_ll_gen_is_read_fifo_empty(host)) {
        ret = ESP_ERR_INVALID_RESPONSE;
    }
done:
    mipi_dsi_host_ll_enable_bta(host, false);
    return ret;
}

static esp_err_t set_reset_level(int level, int duration_ms)
{
    esp_err_t ret = gpio_set_level(PANEL86_LCD_RESET_PIN, level);
    if (ret == ESP_OK) {
        /* pdMS_TO_TICKS(5) can be zero. Observe the minimum pulse width even
         * with a low tick rate or a tick immediately after switching level. */
        const int64_t deadline = esp_timer_get_time() + duration_ms * 1000;
        while (esp_timer_get_time() < deadline) {
            vTaskDelay(1);
        }
    }
    return ret;
}

esp_err_t panel86_lcd_reset(bool *owned)
{
    if (!*owned) {
        const gpio_config_t config = {
            .pin_bit_mask = 1ULL << PANEL86_LCD_RESET_PIN,
            .mode = GPIO_MODE_OUTPUT,
        };
        esp_err_t ret = gpio_config(&config);
        if (ret != ESP_OK) {
            return ret;
        }
        *owned = true;
    }
    esp_err_t ret = set_reset_level(1, 5);
    if (ret == ESP_OK) {
        ret = set_reset_level(0, 10);
    }
    if (ret == ESP_OK) {
        ret = set_reset_level(1, 120);
    }
    return ret;
}

esp_err_t panel86_lcd_release_reset(bool *owned)
{
    if (!*owned) {
        return ESP_OK;
    }
    /* IDF6 leaves the active-low reset pulled high and revokes the pin. */
    esp_err_t ret = gpio_reset_pin(PANEL86_LCD_RESET_PIN);
    if (ret == ESP_OK) {
        *owned = false;
    }
    return ret;
}

esp_err_t panel86_lcd_write_dcs(uint8_t command, const uint8_t *value)
{
    return send_header(MIPI_DSI_LL_GET_HOST(0), value ? MIPI_DSI_DT_DCS_SHORT_WRITE_1 : MIPI_DSI_DT_DCS_SHORT_WRITE_0,
                       value ? *value : 0, command, esp_timer_get_time() + PROBE_TIMEOUT_US);
}

static esp_err_t st7703_read(esp_lcd_panel_io_t *io, int command, void *data, size_t size)
{
    (void)io;
    if (command < 0 || command > UINT8_MAX || !data || !size || size > UINT16_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    return read_register(MIPI_DSI_LL_GET_HOST(0), (uint8_t)command, data, size);
}

static esp_err_t st7703_write(esp_lcd_panel_io_t *io, int command, const void *data, size_t size)
{
    (void)io;
    if (command < 0 || command > UINT8_MAX || (size && !data) || size >= UINT16_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    const uint8_t *params = data;
    if (size < 2) {
        return panel86_lcd_write_dcs((uint8_t)command, size ? params : NULL);
    }
    dsi_host_dev_t *host = MIPI_DSI_LL_GET_HOST(0);
    const int64_t deadline = esp_timer_get_time() + PROBE_TIMEOUT_US;
    const size_t total = size + 1; /* DCS command followed by its parameters. */
    for (size_t pos = 0; pos < total;) {
        uint32_t word = 0;
        for (unsigned shift = 0; shift < 32 && pos < total; shift += 8, ++pos) {
            const uint8_t byte = pos == 0 ? (uint8_t)command : params[pos - 1];
            word |= (uint32_t)byte << shift;
        }
        while (mipi_dsi_host_ll_gen_is_write_fifo_full(host)) {
            if (esp_timer_get_time() >= deadline) {
                return ESP_ERR_TIMEOUT;
            }
            vTaskDelay(1);
        }
        if (esp_timer_get_time() >= deadline) {
            return ESP_ERR_TIMEOUT;
        }
        mipi_dsi_host_ll_gen_write_payload_fifo(host, word);
    }
    return send_header(host, MIPI_DSI_DT_DCS_LONG_WRITE, (uint8_t)(total >> 8), (uint8_t)total, deadline);
}

void panel86_lcd_bound_st7703_io(esp_lcd_panel_io_t *io)
{
    io->rx_param = st7703_read;
    io->tx_param = st7703_write;
}

static esp_err_t read_ids(panel86_lcd_sample_t *sample)
{
    dsi_host_dev_t *host = MIPI_DSI_LL_GET_HOST(0);
    sample->dcs_status = read_register(host, 0x04, sample->dcs, sizeof(sample->dcs));
    ESP_LOGI(TAG, "DCS 04 [%02X %02X %02X] (%s)", sample->dcs[0], sample->dcs[1],
             sample->dcs[2], esp_err_to_name(sample->dcs_status));
    if (sample->dcs_status != ESP_OK || panel86_lcd_sample_id(sample) == PANEL86_LCD_ST7703) {
        return sample->dcs_status;
    }

    /* JD9365DA GET_ID_VERSION is on page 1. These volatile page selection
     * commands do not program OTP. Reset the panel before the next probe/init. */
    static const uint8_t unlock[][2] = {{0xe0, 0x00}, {0xe1, 0x93}, {0xe2, 0x65}, {0xe3, 0xf8}, {0xe0, 0x01}};
    for (size_t i = 0; i < sizeof(unlock) / sizeof(unlock[0]); ++i) {
        esp_err_t ret = panel86_lcd_write_dcs(unlock[i][0], &unlock[i][1]);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "JD page select %02X=%02X failed (%s)", unlock[i][0], unlock[i][1], esp_err_to_name(ret));
            return ret;
        }
    }
    sample->jd_hi_status = read_register(host, 0x8d, &sample->jd[0], 1);
    if (sample->jd_hi_status == ESP_OK) {
        sample->jd_lo_status = read_register(host, 0x8e, &sample->jd[1], 1);
    }
    ESP_LOGI(TAG, "JD page 1: 8D [%02X] (%s), 8E [%02X] (%s)", sample->jd[0],
             esp_err_to_name(sample->jd_hi_status), sample->jd[1], esp_err_to_name(sample->jd_lo_status));
    return sample->jd_hi_status == ESP_OK ? sample->jd_lo_status : sample->jd_hi_status;
}

esp_err_t panel86_lcd_probe_once(panel86_lcd_sample_t *sample)
{
    if (!sample) {
        return ESP_ERR_INVALID_ARG;
    }
    *sample = (panel86_lcd_sample_t){
        .dcs_status = ESP_ERR_NOT_FINISHED,
        .jd_hi_status = ESP_ERR_NOT_FINISHED,
        .jd_lo_status = ESP_ERR_NOT_FINISHED,
    };
    /* Only the board's startup probe uses this owner. If revoking the pin
     * fails, keep ownership until it can be released before the next claim. */
    static bool reset_owned;
    sample->reset_release_status = panel86_lcd_release_reset(&reset_owned);
    if (sample->reset_release_status != ESP_OK) {
        ESP_LOGE(TAG, "Previous LCD reset GPIO release failed (%s)", esp_err_to_name(sample->reset_release_status));
        return sample->reset_release_status;
    }
    esp_err_t ret = panel86_lcd_reset(&reset_owned);
    if (ret == ESP_OK) {
        ret = read_ids(sample);
    } else {
        ESP_LOGE(TAG, "LCD reset failed (%s)", esp_err_to_name(ret));
    }
    sample->reset_release_status = panel86_lcd_release_reset(&reset_owned);
    if (sample->reset_release_status != ESP_OK) {
        ESP_LOGE(TAG, "LCD reset GPIO release failed (%s)", esp_err_to_name(sample->reset_release_status));
        return sample->reset_release_status;
    }
    return ret;
}
