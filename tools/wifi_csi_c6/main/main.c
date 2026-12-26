/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Optional ESP-Hosted C6 CSI relay for the camera-free P4 panels.
 */
#include "wifi_csi_peer.h"

#include "csi_filter.h"
#include "eh_cp_feat_peer_data.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include <string.h>

#if !CONFIG_IDF_TARGET_ESP32C6 || !CONFIG_ESP_WIFI_CSI_ENABLED || !CONFIG_ESP_HOSTED_CP_FEAT_PEER_DATA
#  error "The CSI relay requires ESP32-C6, Wi-Fi CSI and ESP-Hosted peer data."
#endif

static QueueHandle_t s_commands;
static QueueHandle_t s_frames;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
/* Only the control task writes the session. The Wi-Fi task updates the
 * sampling window under this lock without calling back into the driver. */
static csi_filter_t s_filter;

static void receive_command(uint32_t id, const uint8_t *data, size_t len, void *ctx)
{
    (void) ctx;
    if (id != WIFI_CSI_COMMAND_ID || !data || len != sizeof(wifi_csi_command_t))
    {
        return;
    }
    wifi_csi_command_t cmd;
    memcpy(&cmd, data, sizeof(cmd));
    if (cmd.version == WIFI_CSI_PROTOCOL && cmd.session && cmd.enabled <= 1)
    {
        xQueueOverwrite(s_commands, &cmd);
    }
}

static void receive_csi(void *ctx, wifi_csi_info_t *info)
{
    (void) ctx;
    wifi_csi_frame_t frame;
    if (!info || !info->buf || info->len < sizeof(frame.iq) || info->rx_ctrl.rx_state)
    {
        return;
    }
    const int64_t now = esp_timer_get_time();
    const unsigned source = ((unsigned) info->rx_ctrl.cur_bb_format << 16) | info->len;
    portENTER_CRITICAL(&s_lock);
    const uint8_t session = csi_filter_accept(&s_filter, info->mac, source, now) ? s_filter.session : 0;
    portEXIT_CRITICAL(&s_lock);
    if (!session)
    {
        return;
    }
    frame.command = (wifi_csi_command_t) {WIFI_CSI_PROTOCOL, session, 1};
    memcpy(frame.mac, info->mac, sizeof(frame.mac));
    memcpy(frame.iq, info->buf, sizeof(frame.iq));
    /* The host always skips the first word. Never send invalid bytes. */
    if (info->first_word_invalid)
    {
        memset(frame.iq, 0, 4);
    }
    xQueueOverwrite(s_frames, &frame);
}

static void stop_sampling(void)
{
    if (s_filter.session)
    {
        portENTER_CRITICAL(&s_lock);
        s_filter = (csi_filter_t) {0};
        portEXIT_CRITICAL(&s_lock);
        (void) esp_wifi_set_csi(false);
        (void) esp_wifi_set_csi_rx_cb(NULL, NULL);
    }
}

static bool start_sampling(uint8_t session)
{
    if (session == s_filter.session)
    {
        return true;
    }
    stop_sampling();
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK)
    {
        return false;
    }
    const wifi_csi_config_t config = {.enable = 1,
                                      .acquire_csi_legacy = 1,
                                      .acquire_csi_ht20 = 1,
                                      .acquire_csi_ht40 = 1,
                                      .acquire_csi_su = 1};
    if (esp_wifi_set_csi_config(&config) != ESP_OK || esp_wifi_set_csi_rx_cb(receive_csi, NULL) != ESP_OK)
    {
        return false;
    }
    if (esp_wifi_set_csi(true) != ESP_OK)
    {
        (void) esp_wifi_set_csi_rx_cb(NULL, NULL);
        return false;
    }
    portENTER_CRITICAL(&s_lock);
    memcpy(s_filter.bssid, ap.bssid, sizeof(s_filter.bssid));
    s_filter.session = session;
    portEXIT_CRITICAL(&s_lock);
    return true;
}

void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_ERR_INVALID_STATE)
    {
        ESP_ERROR_CHECK(err);
    }
    s_commands = xQueueCreate(1, sizeof(wifi_csi_command_t));
    s_frames = xQueueCreate(1, sizeof(wifi_csi_frame_t));
    /* Hosted initializes peer data on a separate task. app_main may run
     * before the registration mutex exists, especially on a cold boot. */
    err = ESP_ERR_NO_MEM;
    if (s_commands && s_frames)
    {
        do
        {
            err = eh_cp_feat_peer_data_register_callback(WIFI_CSI_COMMAND_ID, receive_command, NULL);
            if (err == ESP_ERR_INVALID_STATE)
            {
                vTaskDelay(pdMS_TO_TICKS(250));
            }
        } while (err == ESP_ERR_INVALID_STATE);
    }
    if (err != ESP_OK)
    {
        if (s_commands)
        {
            vQueueDelete(s_commands);
        }
        if (s_frames)
        {
            vQueueDelete(s_frames);
        }
        return; /* Keep the adapter available for ordinary connectivity. */
    }

    int64_t deadline = 0;
    for (;;)
    {
        wifi_csi_command_t cmd;
        if (xQueueReceive(s_commands, &cmd, s_filter.session ? pdMS_TO_TICKS(50) : portMAX_DELAY) == pdTRUE)
        {
            if (!cmd.enabled)
            {
                stop_sampling();
            }
            else if (!start_sampling(cmd.session))
            {
                continue;
            }
            deadline = esp_timer_get_time() + WIFI_CSI_LEASE_MS * 1000LL;
            (void) eh_cp_feat_peer_data_send(WIFI_CSI_REPLY_ID, (const uint8_t *) &cmd, sizeof(cmd));
        }
        if (esp_timer_get_time() >= deadline)
        {
            stop_sampling();
        }
        wifi_csi_frame_t frame;
        if (s_filter.session && xQueueReceive(s_frames, &frame, 0) == pdTRUE && frame.command.session == s_filter.session)
        {
            (void) eh_cp_feat_peer_data_send(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame, sizeof(frame));
        }
    }
}
