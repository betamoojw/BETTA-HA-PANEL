/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * What the real top bar and navigation (main/ui/ui_pages.c) ask of the network and settings layers, answered
 * with a connected, healthy panel so the simulator's frame is the firmware's own.
 */
#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "net/mqtt_mgr.h"
#include "host_adapters.h"
#include "net/update_check.h"
#include "net/wifi_mgr.h"
#include "settings/runtime_settings.h"
#include "ha/ha_client.h"

const esp_app_desc_t *esp_app_get_description(void)
{
    static const esp_app_desc_t desc = {.version = "v0.9.0", .project_name = "betta-widget-sim",
                                        .date = "", .time = ""};
    return &desc;
}

/* The fixture frame's "mqtt": true shows the MQTT chip and fills its popup (simulator_frame.c). */
bool g_sim_mqtt = false;
bool mqtt_mgr_is_started(void) { return g_sim_mqtt; }
bool mqtt_mgr_is_connected(void) { return g_sim_mqtt; }
const char *mqtt_mgr_device_id(void) { return g_sim_mqtt ? "betta-panel-3f2a" : ""; }
bool update_check_available_version(char *out, size_t out_len) { if (out_len > 0) out[0] = '\0'; return false; }

static uint32_t s_knx_session;
static bool s_knx_info_busy;
static knx_service_info_t s_knx_info = {
    .configuration_valid = true, .state = "running", .media_type = "knx_ip", .multicast_address = "239.1.2.3",
    .udp_port = 48001, .transport_mode = "routing", .interface_identifier = "Test interface", .physical_address = "1.2.31",
};
bool knx_service_enabled(void) { return (s_knx_session & 1U) != 0; }
uint32_t knx_service_enable_session(void) { return s_knx_session; }
void sim_knx_set_enabled(bool enabled) { if (enabled != knx_service_enabled()) ++s_knx_session; }
bool knx_service_try_info(knx_service_info_t *out)
{
    if (!out || s_knx_info_busy) return false;
    *out = s_knx_info;
    out->enable_session = s_knx_session;
    out->enabled = knx_service_enabled();
    return true;
}
void sim_knx_set_info(const knx_service_info_t *info)
{
    s_knx_info_busy = !info;
    if (info) s_knx_info = *info;
}

static network_link_t s_link = NETWORK_WIFI_STA;

void sim_network_set_link(network_link_t link)
{
    s_link = link;
}

network_link_t network_display_link(void)
{
    return s_link;
}

bool wifi_mgr_is_connected(void)
{
    return s_link == NETWORK_WIFI_STA;
}

bool wifi_mgr_is_setup_ap_active(void)
{
    return s_link == NETWORK_WIFI_AP;
}

const char *wifi_mgr_get_setup_ap_ssid(void)
{
    return wifi_mgr_is_setup_ap_active() ? "Demo setup" : "";
}

const char *wifi_mgr_get_setup_ap_password(void)
{
    return wifi_mgr_is_setup_ap_active() ? "demo-only" : "";
}

void network_info_read(network_info_t *out)
{
    *out = (network_info_t) {.link = s_link};
    if (network_link_is_ethernet(s_link))
    {
        strcpy(out->mac, "02:00:00:00:00:02");
        strcpy(out->phy, "IP101 (RMII)");
        if (s_link != NETWORK_ETH_DOWN)
        {
            out->speed_mbps = 100;
            out->full_duplex = true;
        }
        if (s_link == NETWORK_ETH_READY)
        {
            strcpy(out->ip, "198.51.100.20");
            strcpy(out->gateway, "198.51.100.1");
        }
    }
    else if (s_link == NETWORK_WIFI_STA)
    {
        strcpy(out->ip, "192.0.2.10");
        strcpy(out->gateway, "192.0.2.1");
        strcpy(out->mac, "02:00:00:00:00:01");
        strcpy(out->ssid, "Demo home");
        strcpy(out->bssid, "02:00:00:00:00:09");
        strcpy(out->phy, "802.11n (HT20)");
        out->channel = 6;
        out->rssi = -68;
        out->have_signal = true;
    }
    else if (s_link == NETWORK_WIFI_AP)
    {
        strcpy(out->ip, "192.168.4.1");
        strcpy(out->gateway, "192.168.4.1");
        strcpy(out->mac, "02:00:00:00:00:03");
        strcpy(out->ssid, "Demo setup");
        strcpy(out->phy, "802.11 b g n");
        out->channel = 1;
    }
    if (out->ip[0])
    {
        strcpy(out->netmask, "255.255.255.0");
    }
}
esp_err_t wifi_mgr_get_sta_ip(char *out, size_t out_len) { snprintf(out, out_len, "192.0.2.10"); return ESP_OK; }
esp_err_t wifi_mgr_get_ap_ip(char *out, size_t out_len) { snprintf(out, out_len, "192.168.4.1"); return ESP_OK; }
esp_err_t wifi_mgr_get_sta_ap_info(wifi_mgr_sta_ap_info_t *out)
{
    memset(out, 0, sizeof(*out));
    snprintf(out->ssid, sizeof(out->ssid), "Demo home");
    out->rssi = -68;
    out->channel = 6;
    return ESP_OK;
}
esp_err_t wifi_mgr_try_get_sta_rssi(int8_t *out) { *out = -55; return ESP_OK; }
void wifi_mgr_get_diag(wifi_mgr_diag_t *out) { memset(out, 0, sizeof(*out)); }
const char *wifi_mgr_reason_to_str(uint8_t reason) { (void)reason; return ""; }

static const char *s_ha_url, *s_broker;
static bool s_settings_busy;

void sim_popup_settings(const char *ha_url, const char *broker, bool busy)
{
    s_ha_url = ha_url;
    s_broker = broker;
    s_settings_busy = busy;
}

esp_err_t runtime_settings_load(runtime_settings_t *out)
{
    memset(out, 0, sizeof(*out));
    if (s_settings_busy) return ESP_ERR_TIMEOUT;
    /* Public demo hosts for the connectivity popups. */
    snprintf(out->ha_ws_url, sizeof(out->ha_ws_url), "%s", s_ha_url ? s_ha_url : "ws://homeassistant.local:8123/api/websocket");
    out->ha_enabled = ha_client_enabled();
    if (ha_client_active()) strcpy(out->ha_access_token, "fixture");
    out->mqtt_enabled = g_sim_mqtt;
    if (g_sim_mqtt) {
        snprintf(out->mqtt_broker_host, sizeof(out->mqtt_broker_host), "%s", s_broker ? s_broker : "mqtt.local");
        out->mqtt_broker_port = 1883;
    }
    return ESP_OK;
}
