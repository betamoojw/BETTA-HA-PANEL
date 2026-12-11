/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "net/net_mgr.h"
#include "net/eth_mgr.h"
#include "net/network_info.h"
#include "net/wifi_mgr.h"
#include "util/auto_update.h"
static esp_netif_t wifi, ethernet, setup;
static esp_netif_t *default_route;

esp_netif_t *esp_netif_get_default_netif(void)
{
    return default_route;
}

esp_err_t esp_netif_set_default_netif(esp_netif_t *netif)
{
    default_route = netif;
    return ESP_OK;
}

void ipv4_client_sync_route(esp_netif_t *netif)
{
    if (netif) (void) esp_netif_set_default_netif(netif);
}

static bool ethernet_started = true, cable, ap_active, radio_busy, drop_during_address_read;
static bool wifi_connected, wifi_up, ethernet_ready, ip_error;
static uint32_t wifi_ip = 1, ethernet_ip = 2;
bool wifi_mgr_is_connected(void) { return wifi_connected; }
bool eth_mgr_has_ip(void) { return ethernet_ready;
}

bool eth_mgr_link_up(void)
{
    return cable || ethernet_ready;
}

bool eth_mgr_is_active(void)
{
    return ethernet_started;
}

bool wifi_mgr_is_setup_ap_active(void)
{
    return ap_active;
}

const char *wifi_mgr_get_setup_ap_ssid(void)
{
    return "Setup";
}

void wifi_mgr_get_setup_link(uint8_t *channel, char *phy, size_t size)
{
    *channel = 6;
    snprintf(phy, size, "802.11 b g n");
}

esp_err_t wifi_mgr_get_sta_link(wifi_mgr_sta_ap_info_t *out, char *phy, size_t size)
{
    if (radio_busy)
    {
        return ESP_FAIL;
    }
    *out = (wifi_mgr_sta_ap_info_t) {.ssid = "Station", .bssid = {2, 0, 0, 0, 0, 9}, .channel = 11, .rssi = -60};
    snprintf(phy, size, "802.11n (HT20)");
    return ESP_OK;
}

void eth_mgr_link_mode(int *speed, bool *full)
{
    *speed = eth_mgr_link_up() ? 100 : 0;
    *full = eth_mgr_link_up();
}
esp_err_t eth_mgr_last_error(void) { return ESP_OK; }
esp_netif_t *eth_mgr_netif(void) { return ethernet_ready ? &ethernet : NULL; }
const char *esp_err_to_name(esp_err_t err) { (void)err; return "ESP_OK"; }
esp_netif_t *esp_netif_get_handle_from_ifkey(const char *key)
{
    if (!strcmp(key, "WIFI_STA_DEF"))
    {
        return &wifi;
    }
    if (!strcmp(key, "WIFI_AP_DEF"))
    {
        return &setup;
    }
    assert(!strcmp(key, "ETH_DEF"));
    return &ethernet;
}

esp_err_t esp_netif_get_mac(esp_netif_t *n, uint8_t mac[])
{
    memset(mac, 0, 6);
    mac[0] = 2;
    mac[5] = n == &wifi ? 1 : n == &ethernet ? 2 : 3;
    return ESP_OK;
}
bool esp_netif_is_netif_up(esp_netif_t *netif)
{
    return netif == &wifi ? wifi_up : netif == &setup ? ap_active : eth_mgr_link_up();
}
esp_err_t esp_netif_get_ip_info(esp_netif_t *netif, esp_netif_ip_info_t *info)
{
    assert(netif == &wifi || netif == &ethernet || netif == &setup);
    memset(info, 0, sizeof(*info));
    if (ip_error) return ESP_FAIL;
    if (netif == &ethernet && drop_during_address_read)
    {
        ethernet_ready = false;
    }
    info->ip.addr = netif == &wifi ? wifi_ip : netif == &setup ? 4 : ethernet_ip;
    info->gw.addr = netif == &setup ? 4 : netif == &ethernet ? 253 : 254;
    info->netmask.addr = 255;
    return ESP_OK;
}
char *esp_ip4addr_ntoa(const esp_ip4_addr_t *addr, char *buf, int size)
{ return snprintf(buf, size, "192.0.2.%u", addr->addr) < size ? buf : NULL;
}

static void check_network_card(void)
{
    network_info_t d;
    ethernet_ready = false;
    wifi_connected = false;
    ap_active = false;
    cable = false;
    network_info_read(&d);
    assert(d.link == NETWORK_ETH_DOWN && !d.ip[0] && !d.gateway[0] && !d.speed_mbps);
    cable = true;
    network_info_read(&d);
    assert(d.link == NETWORK_ETH_WAIT_IP && !d.ip[0] && d.speed_mbps == 100 && d.full_duplex);
    wifi_connected = wifi_up = true;
    network_info_read(&d);
    default_route = &ethernet; /* lwIP can select a high-priority netif before DHCP completes. */
    net_mgr_sync_default_route();
    assert(default_route == &wifi);
    assert(d.link == NETWORK_WIFI_STA && !strcmp(d.ip, "192.0.2.1") && !strcmp(d.gateway, "192.0.2.254"));
    assert(!strcmp(d.mac, "02:00:00:00:00:01") && !strcmp(d.bssid, "02:00:00:00:00:09"));
    assert(d.have_signal && d.rssi == -60 && d.channel == 11 && !strcmp(d.phy, "802.11n (HT20)"));
    radio_busy = true;
    network_info_read(&d);
    radio_busy = false;
    assert(d.ip[0] && !d.have_signal && !d.phy[0]);
    ethernet_ready = ap_active = true;
    network_info_read(&d);
    net_mgr_sync_default_route();
    assert(default_route == &ethernet);
    assert(d.link == NETWORK_ETH_READY && !strcmp(d.phy, "IP101 (RMII)") && !d.bssid[0]);
    assert(!strcmp(d.mac, "02:00:00:00:00:02") && !strcmp(d.gateway, "192.0.2.253") && !strcmp(d.netmask, "192.0.2.255"));
    ethernet_ready = false;
    network_info_read(&d);
    net_mgr_sync_default_route();
    assert(default_route == &wifi);
    assert(d.link == NETWORK_WIFI_STA); /* A usable station outranks the local setup AP. */
    wifi_connected = false;
    network_info_read(&d);
    assert(d.link == NETWORK_WIFI_AP && !strcmp(d.ssid, "Setup") && !strcmp(d.gateway, "192.0.2.4"));
    assert(!strcmp(d.mac, "02:00:00:00:00:03") && d.channel == 6 && !d.have_signal);
    wifi_connected = true;
    ap_active = false;
    network_info_read(&d);
    assert(d.link == NETWORK_WIFI_STA);
    ethernet_started = wifi_connected = false;
    network_info_read(&d);
    assert(d.link == NETWORK_WIFI_DOWN && !d.ip[0] && !d.bssid[0]);
}

int main(void)
{
    net_mgr_snapshot_t previous = {0}; char ip[16]; uint32_t gateway;
    assert(!net_mgr_is_connected());
    assert(!net_mgr_connection_changed(&previous));
    wifi_connected = wifi_up = true;
    assert(net_mgr_active_netif() == &wifi);
    assert(!net_mgr_connection_changed(&previous));
    assert(net_mgr_get_ip(ip, sizeof(ip)) == ESP_OK && !strcmp(ip,"192.0.2.1"));
    assert(net_mgr_get_gateway(&gateway) && gateway == 254);
    ethernet_ready = true;
    assert(net_mgr_active_netif() == &ethernet && net_mgr_uses_ethernet());
    assert(net_mgr_connection_changed(&previous));
    assert(!net_mgr_connection_changed(&previous));
    ethernet_ip = 3; assert(net_mgr_connection_changed(&previous));
    ethernet_ready = false; /* eth_mgr revokes readiness even while its DHCP lease is cached. */
    assert(net_mgr_active_netif() == &wifi && net_mgr_connection_changed(&previous));
    wifi_connected = false;
    assert(net_mgr_active_netif() == NULL && net_mgr_connection_changed(&previous));
    assert(net_mgr_get_ip(ip, sizeof(ip)) == ESP_ERR_NOT_FOUND && !ip[0]);
    wifi_connected = true; wifi_up = false; assert(!net_mgr_is_connected());
    wifi_up = true; wifi_ip = 0; assert(!net_mgr_is_connected());
    wifi_ip = 1; ip_error = true; assert(!net_mgr_is_connected());
    ip_error = false; ethernet_ready = true;
    drop_during_address_read = true;
    cJSON *root = cJSON_CreateObject(); net_mgr_add_json(root);
    drop_during_address_read = false;
    assert(!ethernet_ready);
    cJSON *network = cJSON_GetObjectItemCaseSensitive(root, "network");
    assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(network,"interface")),"ethernet"));
    assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(network,"ip")),"192.0.2.3"));
    cJSON_Delete(root);
    auto_update_input_t update = {.enabled=true, .update_available=true, .sha256_known=true,
        .bootloader_rollback=true, .time_valid=true, .local_minute_of_day=180, .idle_s=600,
        .rssi_dbm=-127, .free_internal=400000, .largest_internal=200000, .free_psram=8000000};
    assert(auto_update_decide(&update)==AUTO_UPDATE_WAIT_WIFI);
    update.ethernet_connected=true; assert(auto_update_decide(&update)==AUTO_UPDATE_GO);
    update.ethernet_connected=false; update.wifi_connected=true;
    assert(auto_update_decide(&update)==AUTO_UPDATE_WAIT_WIFI);
    update.rssi_dbm=-60; assert(auto_update_decide(&update)==AUTO_UPDATE_GO);
    check_network_card();
    puts("network selection and interface-specific diagnostics passed");
}
