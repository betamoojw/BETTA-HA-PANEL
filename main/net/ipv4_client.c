/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#include "net/ipv4_client.h"

#include <string.h>

#include "esp_check.h"
#include "esp_netif_net_stack.h"
#include "lwip/def.h"
#include "lwip/dns.h"
#include "lwip/netif.h"

static const char *TAG = "ipv4_client";

#if !CONFIG_ESP_NETIF_SET_DNS_PER_DEFAULT_NETIF
#  error Network profiles require DNS servers per default netif
#endif

static esp_err_t clear_interface_dns(void *arg)
{
    struct netif *netif = esp_netif_get_netif_impl(arg);
    if (!netif)
    {
        return ESP_ERR_ESP_NETIF_IF_NOT_READY;
    }
    /* esp_netif_set_dns_info rejects empty addresses. Use the same hook as DHCP
     * to replace the per-interface IPv4 slots without changing another netif. */
    dns_setserver_with_netif(netif, ESP_NETIF_DNS_MAIN, IP_ADDR_ANY);
    dns_setserver_with_netif(netif, ESP_NETIF_DNS_BACKUP, IP_ADDR_ANY);
    return ESP_OK;
}

esp_err_t ipv4_client_apply(esp_netif_t *netif, const ipv4_profile_t *profile)
{
    esp_err_t err = esp_netif_dhcpc_stop(netif);
    if (err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED)
    {
        ESP_RETURN_ON_ERROR(err, TAG, "stop DHCP client");
    }
    esp_netif_ip_info_t info = {0};
    if (profile->static_ip)
    {
        info.ip.addr = lwip_htonl(profile->address);
        info.netmask.addr = lwip_htonl(profile->netmask);
        info.gw.addr = lwip_htonl(profile->gateway);
    }
    ESP_RETURN_ON_ERROR(esp_netif_set_ip_info(netif, &info), TAG, "set IPv4 address");
    const esp_netif_ip_info_t empty = {0};
    ESP_RETURN_ON_ERROR(esp_netif_set_old_ip_info(netif, &empty), TAG, "reset previous IPv4 address");
    ESP_RETURN_ON_ERROR(esp_netif_tcpip_exec(clear_interface_dns, netif), TAG, "clear client DNS");
    if (!profile->static_ip)
    {
        err = esp_netif_dhcpc_start(netif);
        return err == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED ? ESP_OK : err;
    }
    const uint32_t addresses[] = {profile->dns1, profile->dns2};
    for (unsigned i = 0; i < sizeof(addresses) / sizeof(*addresses); ++i)
    {
        if (addresses[i])
        {
            esp_netif_dns_info_t dns = {.ip = {.type = ESP_IPADDR_TYPE_V4, .u_addr.ip4.addr = lwip_htonl(addresses[i])}};
            ESP_RETURN_ON_ERROR(esp_netif_set_dns_info(netif, i == 0 ? ESP_NETIF_DNS_MAIN : ESP_NETIF_DNS_BACKUP, &dns), TAG,
                                "set static DNS");
        }
    }
    return ESP_OK;
}

void ipv4_client_forget_lease(esp_netif_t *netif)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_tcpip_exec(clear_interface_dns, netif));
}

/* Only accessed on the TCP/IP thread, like lwIP's global resolver table. */
static esp_netif_t *dns_owner;

#if CONFIG_APP_PANEL_86_ETH_2RO && CONFIG_LWIP_HOOK_DNS_EXT_RESOLVE_CUSTOM
/** @brief Keep new lookups on the active uplink while the standby DHCP client starts. */
int lwip_hook_dns_external_resolve(const char *name, ip_addr_t *addr, dns_found_callback found, void *arg, u8_t type, err_t *err)
{
    (void) name;
    (void) addr;
    (void) found;
    (void) arg;
    (void) type;
    (void) err;
    for (unsigned i = 0; i < DNS_MAX_SERVERS; ++i)
    {
        if (!ip_addr_isany_val(*dns_getserver(i)))
        {
            return 0;
        }
    }
    /* IDF clears global DNS before the STA_CONNECTED handler can restore it.
     * Never replay a previous lease or change the route from the resolver. */
    if (dns_owner && dns_owner == esp_netif_get_default_netif() && netif_default && netif_default == esp_netif_get_netif_impl(dns_owner) &&
        netif_is_up(netif_default) && netif_is_link_up(netif_default) && !ip4_addr_isany_val(*netif_ip4_addr(netif_default)))
    {
        for (esp_netif_dns_type_t i = ESP_NETIF_DNS_MAIN; i <= ESP_NETIF_DNS_BACKUP; ++i)
        {
            esp_netif_dns_info_t dns = {0};
            if (esp_netif_get_dns_info(dns_owner, i, &dns) == ESP_OK && !ESP_IP_IS_ANY(dns.ip))
            {
                (void) esp_netif_set_dns_info(NULL, i, &dns);
            }
        }
    }
    return 0; /* lwIP still handles the query, its cache and its callback. */
}
#endif

static esp_err_t select_route(void *arg)
{
    static esp_netif_dns_info_t applied_dns[2];
    esp_netif_t *netif = arg;
    if (!netif)
    {
        if (netif_default || dns_owner)
        {
            /* esp_netif_set_default_netif does not accept NULL in IDF 6.1.1. */
            netif_set_default(NULL);
            for (unsigned i = 0; i < DNS_MAX_SERVERS; ++i)
            {
                dns_setserver(i, NULL);
            }
            dns_clear_cache();
            dns_owner = NULL;
        }
        return ESP_OK;
    }
    const bool route_changed = netif != esp_netif_get_default_netif() || netif_default != esp_netif_get_netif_impl(netif);
    bool sync = route_changed;
    esp_netif_dns_info_t expected[2] = {0};
    for (esp_netif_dns_type_t i = ESP_NETIF_DNS_MAIN; i <= ESP_NETIF_DNS_BACKUP; ++i)
    {
        ESP_RETURN_ON_ERROR(esp_netif_get_dns_info(netif, i, &expected[i]), TAG, "read interface DNS");
        if (!sync)
        {
            esp_netif_dns_info_t current = {0};
            ESP_RETURN_ON_ERROR(esp_netif_get_dns_info(NULL, i, &current), TAG, "read global DNS");
            sync = memcmp(&expected[i].ip, &current.ip, sizeof(current.ip)) != 0;
        }
    }
    if (sync)
    {
        ESP_RETURN_ON_ERROR(esp_netif_set_default_netif(netif), TAG, "select network route");
    }
    /* Starting DHCP on a standby interface clears global DNS. Restoring the
     * same servers must not cancel in-flight lookups via dns_clear_cache(). */
    if (route_changed || netif != dns_owner || memcmp(expected, applied_dns, sizeof(expected)))
    {
        if (dns_owner || sync)
        {
            dns_clear_cache();
        }
        dns_owner = netif;
        memcpy(applied_dns, expected, sizeof(expected));
    }
    return ESP_OK;
}

void ipv4_client_sync_route(esp_netif_t *netif)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_tcpip_exec(select_route, netif));
}
