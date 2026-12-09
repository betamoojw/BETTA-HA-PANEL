/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Offline SDK boundary for the production settings and MQTT identity paths. */
#include "esp_err.h"
#include "settings/device_identity.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum
{
    WIFI_IF_STA = 0,
    ESP_MAC_WIFI_STA = 0,
    ESP_ERR_WIFI_NOT_INIT = 0x3001
};

typedef struct
{
    bool present, has_lease;
    uint8_t mac[6];
    esp_err_t error;
} esp_netif_t;

typedef struct
{
    struct
    {
        uint32_t addr;
    } ip;
} esp_netif_ip_info_t;

static esp_netif_t eth = {.mac = {2, 0, 0, 0, 0xab, 0xcd}};
static esp_netif_t sta = {.mac = {2, 0, 0, 0, 0x12, 0x34}};
static bool s_wifi_driver_initialized, busy, locked;
static unsigned rpc, local_reads, netif_reads;
static esp_err_t radio_error, efuse_error = ESP_FAIL;
static char s_mac_str[18];

static esp_netif_t *eth_mgr_netif(void)
{
    return eth.present && eth.has_lease ? &eth : NULL;
}

static bool wifi_mgr_is_connected(void)
{
    return sta.present && sta.has_lease;
}

static bool esp_netif_is_netif_up(esp_netif_t *netif)
{
    return netif->has_lease;
}

static esp_err_t esp_netif_get_ip_info(esp_netif_t *netif, esp_netif_ip_info_t *info)
{
    info->ip.addr = netif->has_lease ? 1U : 0U;
    return ESP_OK;
}

static esp_netif_t *esp_netif_get_handle_from_ifkey(const char *key)
{
    assert(strcmp(key, "WIFI_STA_DEF") == 0 || strcmp(key, "ETH_DEF") == 0);
    esp_netif_t *netif = strcmp(key, "ETH_DEF") == 0 ? &eth : &sta;
    return netif->present ? netif : NULL;
}

static esp_err_t esp_netif_get_mac(esp_netif_t *netif, uint8_t mac[6])
{
    netif_reads++;
    memcpy(mac, netif->mac, 6);
    return netif->error;
}

static bool wifi_mgr_api_lock(uint32_t timeout_ms)
{
    assert(timeout_ms == 0 && !locked);
    locked = !busy;
    return locked;
}

static void wifi_mgr_api_unlock(void)
{
    assert(locked);
    locked = false;
}

static esp_err_t esp_wifi_get_mac(int type, uint8_t mac[6])
{
    assert(s_wifi_driver_initialized && locked && type == WIFI_IF_STA);
    rpc++;
    memcpy(mac, sta.mac, 6);
    return radio_error;
}

/* The IDF table has type 0 only on a native Wi-Fi SoC. */
esp_err_t esp_read_mac(uint8_t mac[6], int type)
{
    assert(type == ESP_MAC_WIFI_STA);
    local_reads++;
    memcpy(mac, sta.mac, 6);
    return efuse_error;
}

/* The production room setter uses the IDF libc strlcpy. */
static size_t host_strlcpy(char *out, const char *in, size_t size)
{
    return (size_t) snprintf(out, size, "%s", in);
}

#define strlcpy host_strlcpy
#include "firmware.inc"
#include "settings/device_identity.c"

static void expect_ids(const char *id, const char *connection)
{
    char settings_id[40], mqtt_id[40];
    device_identity_effective_id(settings_id, sizeof(settings_id));
    mqtt_mgr_get_device_id(mqtt_id, sizeof(mqtt_id));
    assert(strcmp(settings_id, id) == 0 && strcmp(mqtt_id, id) == 0);
    assert(strcmp(s_mac_str, connection) == 0 && !locked);
}

int main(void)
{
    char id[40];
    device_identity_set_room("Test room");
    device_identity_effective_id(id, sizeof(id));
    assert(strcmp(id, "betta_ha_panel_test_room") == 0 && !netif_reads && !rpc && !local_reads);
    device_identity_set_room("");

#if CONFIG_APP_ETHERNET_IP101
    eth.present = eth.has_lease = true;
    assert(net_mgr_active_netif() == &eth && !s_wifi_driver_initialized);
    expect_ids("panel-ABCD", "02:00:00:00:ab:cd");
    assert(!rpc && !local_reads);
    eth.has_lease = false;
    assert(net_mgr_active_netif() == NULL);
    expect_ids("panel-ABCD", "02:00:00:00:ab:cd");
    eth.has_lease = true;
    eth.error = ESP_FAIL;
    expect_ids("panel-0000", "");
    eth.error = ESP_OK;
    uint8_t saved[6];
    memcpy(saved, eth.mac, 6);
    memset(eth.mac, 0, 6);
    expect_ids("panel-0000", "");
    memset(eth.mac, 0xff, 6);
    expect_ids("panel-0000", "");
    memcpy(eth.mac, saved, 6);
    expect_ids("panel-ABCD", "02:00:00:00:ab:cd");
#endif

    /* A provisioned STA keeps its established ID when the cable is removed or restored. */
    sta.present = sta.has_lease = s_wifi_driver_initialized = true;
    expect_ids("panel-1234", "02:00:00:00:12:34");
    eth.has_lease = false;
    assert(net_mgr_active_netif() == &sta);
    expect_ids("panel-1234", "02:00:00:00:12:34");
#if CONFIG_APP_ETHERNET_IP101
    eth.has_lease = true;
    assert(net_mgr_active_netif() == &eth);
#endif
    expect_ids("panel-1234", "02:00:00:00:12:34");
    assert(!rpc && !local_reads);
    eth.present = false;

    /* In setup AP the radio can supply its STA address without a station netif. */
    sta.present = false;
    assert(net_mgr_active_netif() == NULL);
    expect_ids("panel-1234", "02:00:00:00:12:34");
    assert(rpc == 2);
    busy = true;
    expect_ids("panel-0000", "");
    assert(rpc == 2);
    busy = false;
    radio_error = ESP_FAIL;
    expect_ids("panel-0000", "");
    assert(rpc == 4);
    s_wifi_driver_initialized = false;
    efuse_error = ESP_OK;
#if SOC_WIFI_SUPPORTED
    expect_ids("panel-1234", "02:00:00:00:12:34");
    assert(local_reads == 6);
#else
    expect_ids("panel-0000", "");
    assert(!local_reads);
#endif
    assert(rpc == 4);
    return 0;
}
