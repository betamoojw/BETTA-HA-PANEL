/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <string.h>
#include "esp_err.h"
#include "settings/network_settings.h"

#define TAG "ipv4_client"
#define ESP_ERR_ESP_NETIF_IF_NOT_READY 31
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED 32
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED 33
#define ESP_NETIF_DNS_MAIN 0
#define ESP_NETIF_DNS_BACKUP 1
#define ESP_IPADDR_TYPE_V4 0
#define DNS_MAX_SERVERS 3
#define ESP_RETURN_ON_ERROR(call, ...) do { esp_err_t result_ = (call); if (result_ != ESP_OK) return result_; } while (0)
#define ESP_ERROR_CHECK_WITHOUT_ABORT(call) assert((call) == ESP_OK)

typedef struct { uint32_t addr; } ipv4_address_t;
typedef struct { int type; union { ipv4_address_t ip4; } u_addr; } ip_addr_t;
typedef struct { ip_addr_t ip; } esp_netif_dns_info_t;
typedef struct { ipv4_address_t ip, netmask, gw; } esp_netif_ip_info_t;
typedef int esp_netif_dns_type_t;
typedef struct netif
{
    bool dhcp_running;
    esp_netif_ip_info_t info, old_info;
    ip_addr_t dns[DNS_MAX_SERVERS];
} esp_netif_t;
static struct netif sta, eth, *netif_default, *idf_default;
static ip_addr_t global_dns[DNS_MAX_SERVERS];
static const ip_addr_t any;
static bool in_tcpip;
static bool lookup_pending;
static esp_err_t stop_failure;
#define IP_ADDR_ANY (&any)
#define lwip_htonl(n) (n)
#define esp_netif_get_netif_impl(n) (n)
#define esp_netif_get_default_netif() idf_default

static void netif_set_default(struct netif *n) { assert(in_tcpip); netif_default = n; }
static esp_err_t esp_netif_set_default_netif(esp_netif_t *n)
{
    assert(in_tcpip && n);
    memcpy(global_dns, n->dns, sizeof(global_dns));
    netif_set_default(n);
    idf_default = n;
    return ESP_OK;
}

static esp_err_t esp_netif_tcpip_exec(esp_err_t (*fn)(void *), void *ctx)
{
    assert(!in_tcpip);
    in_tcpip = true;
    esp_err_t err = fn(ctx);
    in_tcpip = false;
    return err;
}

static void dns_setserver_with_netif(esp_netif_t *n, int i, const ip_addr_t *dns) { n->dns[i] = *dns; }
static void dns_setserver(int i, const ip_addr_t *dns) { global_dns[i] = dns ? *dns : any; }
static void dns_clear_cache(void)
{
    assert(in_tcpip);
    /* lwIP calls pending DNS callbacks with NULL when clearing the table. */
    lookup_pending = false;
}
static esp_err_t esp_netif_set_dns_info(esp_netif_t *n, int i, const esp_netif_dns_info_t *dns)
{
    assert(dns->ip.u_addr.ip4.addr);
    dns_setserver_with_netif(n, i, &dns->ip);
    if (n == idf_default) dns_setserver(i, &dns->ip);
    return ESP_OK;
}
static esp_err_t esp_netif_get_dns_info(esp_netif_t *n, int i, esp_netif_dns_info_t *dns)
{
    dns->ip = n ? n->dns[i] : global_dns[i];
    return ESP_OK;
}

static esp_err_t esp_netif_set_ip_info(esp_netif_t *n, const esp_netif_ip_info_t *info)
{
    assert(!n->dhcp_running);
    n->info = *info;
    memset(global_dns, 0, sizeof(global_dns)); /* IDF resets the active DNS when setting client IP. */
    return ESP_OK;
}
static esp_err_t esp_netif_set_old_ip_info(esp_netif_t *n, const esp_netif_ip_info_t *info) { n->old_info = *info; return ESP_OK; }
static esp_err_t esp_netif_dhcpc_stop(esp_netif_t *n)
{
    if (stop_failure) return stop_failure;
    if (!n->dhcp_running) return ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED;
    n->dhcp_running = false;
    return ESP_OK;
}
static esp_err_t esp_netif_dhcpc_start(esp_netif_t *n)
{
    assert(!n->info.ip.addr && !n->old_info.ip.addr && !n->dns[0].u_addr.ip4.addr && !n->dns[1].u_addr.ip4.addr);
    n->dhcp_running = true;
    memset(global_dns, 0, sizeof(global_dns));
    return ESP_OK;
}
#include "firmware.inc"

int main(void)
{
    const ipv4_profile_t station = {.enabled = true, .static_ip = true, .address = 0xc000020a,
                                    .netmask = 0xffffff00, .dns1 = 0x01010101, .dns2 = 0x08080808};
    const ipv4_profile_t dhcp = {.enabled = true};
    sta.dhcp_running = true;
    assert(ipv4_client_apply(&sta, &station) == ESP_OK);
    assert(!sta.dhcp_running && sta.info.ip.addr == station.address && !sta.info.gw.addr);
    ipv4_client_sync_route(&sta);
    assert(netif_default == &sta && global_dns[0].u_addr.ip4.addr == station.dns1);
    assert(ipv4_client_apply(&eth, &dhcp) == ESP_OK);
    dns_setserver_with_netif(&eth, 0, &(ip_addr_t) {.u_addr.ip4.addr = 0x09090909}); /* background lease */
    ipv4_client_sync_route(&sta);
    assert(netif_default == &sta && global_dns[1].u_addr.ip4.addr == station.dns2);
    ipv4_client_sync_route(&eth);
    assert(global_dns[0].u_addr.ip4.addr == 0x09090909 && !global_dns[1].u_addr.ip4.addr);
    ipv4_client_forget_lease(&eth);
    ipv4_client_sync_route(&sta);
    assert(!eth.dns[0].u_addr.ip4.addr && global_dns[0].u_addr.ip4.addr == station.dns1);
    stop_failure = ESP_FAIL;
    assert(ipv4_client_apply(&sta, &dhcp) == ESP_FAIL && sta.info.ip.addr == station.address);
    stop_failure = ESP_OK;
    assert(ipv4_client_apply(&sta, &dhcp) == ESP_OK);
    assert(sta.dhcp_running && !sta.info.ip.addr && !sta.dns[0].u_addr.ip4.addr && !sta.dns[1].u_addr.ip4.addr);
    ipv4_client_sync_route(NULL);
    assert(!netif_default && !global_dns[0].u_addr.ip4.addr);
    dns_setserver_with_netif(&sta, 0, &(ip_addr_t) {.u_addr.ip4.addr = 0xc0000235});
    ipv4_client_sync_route(&sta);
    assert(netif_default == &sta && global_dns[0].u_addr.ip4.addr == 0xc0000235);

    /* Ethernet gets its lease first. Starting STA DHCP clears global DNS
     * even while SNTP is resolving its server over Ethernet. */
    eth.dns[0].u_addr.ip4.addr = 0xc0000235;
    eth.dns[1].u_addr.ip4.addr = 0xc0000236;
    ipv4_client_sync_route(&eth);
    lookup_pending = true;
    assert(ipv4_client_apply(&sta, &dhcp) == ESP_OK);
    assert(!global_dns[0].u_addr.ip4.addr && !global_dns[1].u_addr.ip4.addr);
    ipv4_client_sync_route(&eth);
    assert(netif_default == &eth && !memcmp(global_dns, eth.dns, sizeof(global_dns)));
    assert(lookup_pending);
    memcpy(sta.dns, eth.dns, sizeof(sta.dns));
    ipv4_client_sync_route(&eth);
    assert(lookup_pending);

    /* A real handover invalidates queries even with identical DNS. */
    ipv4_client_sync_route(&sta);
    assert(!lookup_pending);
    /* The SDK can update the default or its servers before our callback. */
    lookup_pending = true;
    idf_default = netif_default = &eth;
    ipv4_client_sync_route(&eth);
    assert(!lookup_pending);
    lookup_pending = true;
    eth.dns[0].u_addr.ip4.addr++;
    global_dns[0] = eth.dns[0];
    ipv4_client_sync_route(&eth);
    assert(!lookup_pending);
    ipv4_client_sync_route(&sta);
    lookup_pending = true;
    sta.dns[1].u_addr.ip4.addr++;
    ipv4_client_sync_route(&sta);
    assert(!lookup_pending && global_dns[1].u_addr.ip4.addr == sta.dns[1].u_addr.ip4.addr);
    lookup_pending = true;
    dns_setserver(0, NULL);
    dns_setserver(1, NULL);
    sta.dns[0].u_addr.ip4.addr++;
    ipv4_client_sync_route(&sta);
    assert(!lookup_pending && global_dns[0].u_addr.ip4.addr == sta.dns[0].u_addr.ip4.addr);
    lookup_pending = true;
    netif_default = NULL; /* lwIP has already removed the default route. */
    ipv4_client_sync_route(NULL);
    assert(!lookup_pending && !netif_default && !global_dns[0].u_addr.ip4.addr && !global_dns[1].u_addr.ip4.addr);
}
