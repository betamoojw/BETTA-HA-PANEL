/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Single-threaded radio boundary for the LVGL clock fixture. Measurements
 * enter through wifi_csi_receive. No sockets, timers or physical radio. */
#pragma once

#include <assert.h>
#include "drivers/display_init.h"
#include "esp_heap_caps.h"
#include "lvgl.h"
#include "settings/night_mode.h"
#include "ui/ui_display_protection.h"

typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(lock) assert(++*(lock) == 1)
#define portEXIT_CRITICAL(lock) assert(--*(lock) == 0)
static int64_t esp_timer_get_time(void) { return (int64_t)lv_tick_get() * 1000; }
static bool wifi_mgr_is_connected(void) { return true; }
static bool wifi_mgr_csi_lock(void) { return true; }
static void wifi_mgr_csi_unlock(void) {}

#define ESP_ERR_WIFI_NOT_STARTED 10
#define ESP_ERR_WIFI_NOT_INIT 11
#define WIFI_IF_STA 1
typedef struct { bool lltf_en, htltf_en, stbc_htltf2_en, channel_filter_en, dump_ack_en; } wifi_csi_config_t;
typedef struct {
    uint8_t mac[6], dmac[6], *hdr;
    int8_t *buf;
    uint16_t len;
    struct { unsigned rx_state, sig_len; } rx_ctrl;
} wifi_csi_info_t;
static esp_err_t esp_wifi_get_mac(int iface, uint8_t mac[6]) { return ESP_FAIL; }
static esp_err_t esp_wifi_set_csi_config(const wifi_csi_config_t *config) { return ESP_OK; }
static esp_err_t esp_wifi_set_csi_rx_cb(void (*cb)(void *, wifi_csi_info_t *), void *ctx) { return ESP_OK; }
static esp_err_t esp_wifi_set_csi(bool enable) { return ESP_OK; }
