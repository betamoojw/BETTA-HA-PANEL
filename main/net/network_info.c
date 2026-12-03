/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Collect addresses from the displayed interface and diagnostics from its own driver.
 */
#include "net/network_info.h"
#include "net/eth_mgr.h"
#include "net/net_mgr.h"
#include "net/wifi_mgr.h"
#include <stdio.h>
#include <string.h>

network_link_t network_display_link(void)
{
    esp_netif_t *active = net_mgr_active_netif();
    if (active)
    {
        return active == esp_netif_get_handle_from_ifkey("WIFI_STA_DEF") ? NETWORK_WIFI_STA : NETWORK_ETH_READY;
    }
    if (wifi_mgr_is_setup_ap_active())
    {
        return NETWORK_WIFI_AP;
    }
    if (eth_mgr_is_active())
    {
        return eth_mgr_link_up() ? NETWORK_ETH_WAIT_IP : NETWORK_ETH_DOWN;
    }
    return NETWORK_WIFI_DOWN;
}

static void format_mac(const uint8_t mac[6], char out[18])
{
    if (memcmp(mac, (uint8_t[6]) {0}, 6) != 0)
    {
        snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
}

void network_info_read(network_info_t *out)
{
    *out = (network_info_t) {.link = network_display_link()};
    bool wired = network_link_is_ethernet(out->link);
    const char *key = wired ? "ETH_DEF" : (out->link == NETWORK_WIFI_AP ? "WIFI_AP_DEF" : "WIFI_STA_DEF");
    esp_netif_t *netif = esp_netif_get_handle_from_ifkey(key);
    uint8_t mac[6];
    if (netif && esp_netif_get_mac(netif, mac) == ESP_OK)
    {
        format_mac(mac, out->mac);
    }
    esp_netif_ip_info_t ip;
    bool addressed = out->link == NETWORK_ETH_READY || out->link == NETWORK_WIFI_STA || out->link == NETWORK_WIFI_AP;
    if (addressed && netif && esp_netif_is_netif_up(netif) && esp_netif_get_ip_info(netif, &ip) == ESP_OK && ip.ip.addr)
    {
        esp_ip4addr_ntoa(&ip.ip, out->ip, sizeof(out->ip));
        if (ip.netmask.addr)
        {
            esp_ip4addr_ntoa(&ip.netmask, out->netmask, sizeof(out->netmask));
        }
        if (ip.gw.addr)
        {
            esp_ip4addr_ntoa(&ip.gw, out->gateway, sizeof(out->gateway));
        }
    }
    if (wired)
    {
        strcpy(out->phy, "IP101 (RMII)");
        eth_mgr_link_mode(&out->speed_mbps, &out->full_duplex);
    }
    else if (out->link == NETWORK_WIFI_STA)
    {
        wifi_mgr_sta_ap_info_t ap;
        if (wifi_mgr_get_sta_link(&ap, out->phy, sizeof(out->phy)) == ESP_OK)
        {
            snprintf(out->ssid, sizeof(out->ssid), "%s", ap.ssid);
            format_mac(ap.bssid, out->bssid);
            out->channel = ap.channel;
            out->rssi = ap.rssi;
            out->have_signal = true;
        }
    }
    else if (out->link == NETWORK_WIFI_AP)
    {
        snprintf(out->ssid, sizeof(out->ssid), "%s", wifi_mgr_get_setup_ap_ssid());
        wifi_mgr_get_setup_link(&out->channel, out->phy, sizeof(out->phy));
    }
}
