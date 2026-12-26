/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Deterministic S3 radio and display doubles for the network worker. */
#pragma once
/** @cond TEST_DOUBLES */
#include <assert.h>
#include <stdlib.h>

#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
static bool fail_psram;
static unsigned allocation_attempts, allocated;
static void *heap_caps_calloc(size_t count, size_t bytes, unsigned caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) && !allocated);
    ++allocation_attempts;
    if (fail_psram) return NULL;
    ++allocated;
    return calloc(count, bytes);
}
static void heap_caps_free(void *p)
{
    assert(p && allocated == 1);
    --allocated;
    free(p);
}

#define ESP_ERR_WIFI_NOT_STARTED 10
#define ESP_ERR_WIFI_NOT_INIT 11
typedef struct { bool lltf_en, htltf_en, stbc_htltf2_en, channel_filter_en, dump_ack_en; } wifi_csi_config_t;
typedef struct {
    uint8_t mac[6], dmac[6], *hdr;
    int8_t *buf;
    uint16_t len;
    struct { unsigned rx_state, sig_len; } rx_ctrl;
} wifi_csi_info_t;
static bool online, radio, busy, night, preview, fail_radio;
static int wakes;
static int brightness = 15;
static bool deferred_wake;
static void (*receive)(void *, wifi_csi_info_t *);
static bool wifi_mgr_is_connected(void) { return online; }
static bool wifi_mgr_csi_lock(void) { return !busy; }
static void wifi_mgr_csi_unlock(void) { assert(!busy); }
static bool night_mode_active(void) { return night; }
static int ui_display_brightness_test_percent(void) { return preview ? 0 : -1; }
static int display_get_brightness_percent(void) { return brightness; }
static void display_note_activity(void) { ++wakes; brightness = 100; }
static void ui_display_protection_wake_motion(void) { display_note_activity(); }
#define WIFI_IF_STA 1
static bool ack_enabled;
static esp_err_t esp_wifi_get_mac(int iface, uint8_t mac[6])
{
    assert(iface == WIFI_IF_STA);
    memset(mac, 2, 6);
    return ESP_OK;
}
static esp_err_t esp_wifi_set_csi_config(const wifi_csi_config_t *config)
{
    ack_enabled = config->dump_ack_en;
    assert(config->lltf_en && (!ack_enabled || (config->htltf_en && config->stbc_htltf2_en && config->channel_filter_en)));
    return fail_radio ? ESP_FAIL : ESP_OK;
}
static esp_err_t esp_wifi_set_csi_rx_cb(void (*cb)(void *, wifi_csi_info_t *), void *ctx)
{
    assert(!ctx);
    receive = cb;
    return ESP_OK;
}
static esp_err_t esp_wifi_set_csi(bool enable) { radio = enable; return ESP_OK; }
/** @endcond */
#include "wifi_csi_probe_platform.h"
