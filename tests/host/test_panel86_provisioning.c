/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Deterministic SDK events for the production link states, route selection and non-rebooting handoff. */
#include "esp_err.h"
#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONFIG_APP_ETHERNET_IP101 1
#define ESP_ERROR_CHECK_WITHOUT_ABORT(call) assert((call) == ESP_OK)
#define ESP_LOGI(tag, ...) do { if (0) fprintf(stderr, __VA_ARGS__); } while (0)
#define ESP_LOGW ESP_LOGI
#define IPSTR "%u"
#define IP2STR(ip) ((ip)->addr)
typedef int esp_event_base_t, esp_eth_handle_t;
enum
{
    ETH_EVENT, IP_EVENT, WIFI_EVENT, ETHERNET_EVENT_CONNECTED, ETHERNET_EVENT_DISCONNECTED, ETHERNET_EVENT_STOP,
    IP_EVENT_ETH_GOT_IP, IP_EVENT_ETH_LOST_IP, IP_EVENT_STA_GOT_IP, IP_EVENT_STA_LOST_IP,
    WIFI_EVENT_SCAN_DONE, WIFI_EVENT_STA_START, WIFI_EVENT_STA_STOP, WIFI_EVENT_STA_DISCONNECTED, WIFI_EVENT_STA_CONNECTED,
    WIFI_EVENT_AP_START, WIFI_EVENT_AP_STOP, WIFI_EVENT_AP_STACONNECTED, WIFI_EVENT_AP_STADISCONNECTED,
};
enum
{
    ETH_LINK_BIT = 1, ETH_IP_BIT = 2, ETH_STOP_BIT = 4,
    WIFI_CONNECTED_BIT = 1, WIFI_FAIL_BIT = 2, WIFI_STA_STARTED_BIT = 4, WIFI_SCAN_DONE_BIT = 8,
    WIFI_AP_STARTED_BIT = 16, WIFI_STA_STOPPED_BIT = 32, WIFI_AP_STOPPED_BIT = 64,
};
typedef struct { struct { unsigned addr; } ip; } esp_netif_ip_info_t;
typedef struct { bool up; esp_netif_ip_info_t ip; } esp_netif_t;
typedef struct { esp_netif_t *esp_netif; esp_netif_ip_info_t ip_info; } ip_event_got_ip_t;
typedef struct { int status; } wifi_event_sta_scan_done_t;
typedef struct { int reason; } wifi_event_sta_disconnected_t;
typedef struct { unsigned generation; char wifi_ssid[33]; } runtime_settings_t;

static esp_netif_t eth, sta, ap, *s_netif = &eth, *s_wifi_sta_netif = &sta, *s_wifi_ap_netif = &ap, *default_route;
static esp_eth_handle_t s_driver = 1;
typedef enum { ETH_SPEED_10M, ETH_SPEED_100M } eth_speed_t;
typedef enum { ETH_DUPLEX_HALF, ETH_DUPLEX_FULL } eth_duplex_t;
enum { ETH_CMD_G_SPEED = 1, ETH_CMD_G_DUPLEX_MODE };
static int failed_ioctl;
static eth_speed_t negotiated_speed = ETH_SPEED_100M;
static eth_duplex_t negotiated_duplex = ETH_DUPLEX_FULL;
static esp_err_t esp_eth_ioctl(esp_eth_handle_t driver, int cmd, void *value)
{
    assert(driver == s_driver);
    if (cmd == failed_ioctl) return ESP_ERR_INVALID_STATE;
    if (cmd == ETH_CMD_G_SPEED) *(eth_speed_t *) value = negotiated_speed;
    else *(eth_duplex_t *) value = negotiated_duplex;
    return ESP_OK;
}

static unsigned eth_bits, wifi_bits, *s_events = &eth_bits, *s_wifi_event_group = &wifi_bits;
static bool s_started = true, s_static, s_wifi_connected, s_wifi_associated, s_wifi_static, s_cached_sta_cfg_valid = true;
static int s_wifi_scan_last_status, s_wifi_max_retries = 3, s_diag_last_disconnect_reason, s_diag_disconnect_count, s_ap_clients;
static unsigned s_diag_reconnect_attempts, s_diag_last_disconnect_uptime_ms, s_last_recover_disc_conn_ms, s_last_recover_stop_start_ms;
static esp_err_t s_ap_dhcp_error, settings_result;
static runtime_settings_t s_runtime_settings;
static unsigned delay_count, dashboards, updates, prepared, shown_generation;
static bool fail_alloc, late_ethernet, s_c6_update_deferred, s_ap_always;
static void wifi_event_handler(void *, esp_event_base_t, int32_t, void *);
static void eth_event(void *, esp_event_base_t, int32_t, void *);

#define xEventGroupSetBits(group, bits)   (*(group) |= (bits))
#define xEventGroupClearBits(group, bits) (*(group) &= ~(bits))
#define xEventGroupGetBits(group)         (*(group))
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED 123
#define esp_netif_dhcps_start(netif) ((void) (netif), ESP_OK)
#define wifi_mgr_is_connected() s_wifi_connected
#define wifi_mgr_is_setup_ap_active() ((wifi_bits & WIFI_AP_STARTED_BIT) != 0)
#define esp_timer_get_time() 0
#define wifi_mgr_reason_to_str(n) "test"
#define wifi_mgr_diag_persist(write) ((void) 0)
#define wifi_mgr_schedule_reconnect(reason, count) ((void) (reason), (void) (count), (int64_t) 0)
#define c6_memory_allow(allowed) ((void) (allowed))
#define wifi_mgr_reset_reconnect_state() ((void) 0)
#define esp_err_to_name(e) "test error"
#define esp_netif_is_netif_up(p) ((p)->up)
#define pdMS_TO_TICKS(n) (n)

static void ipv4_client_sync_route(esp_netif_t *active) { if (active) default_route = active; }
static void ipv4_client_forget_lease(esp_netif_t *netif) { assert(netif == &sta || netif == &eth); }
static esp_netif_t *esp_netif_get_handle_from_ifkey(const char *key) { assert(!strcmp(key, "WIFI_STA_DEF")); return &sta; }
static esp_err_t esp_netif_get_ip_info(esp_netif_t *p, esp_netif_ip_info_t *info) { *info = p->ip; return ESP_OK; }
static void lease(void)
{
    sta.up = true;
    sta.ip.ip.addr = 1;
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, NULL);
    ip_event_got_ip_t e = {&sta, sta.ip};
    wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &e);
}
static void down(int event)
{
    if (event == IP_EVENT_STA_LOST_IP) sta.ip.ip.addr = 0;
    else sta.up = false;
    wifi_event_handler(NULL, event == IP_EVENT_STA_LOST_IP ? IP_EVENT : WIFI_EVENT, event, NULL);
}
static void *ui_calloc_prefer_psram(size_t n, size_t cap) { return fail_alloc ? NULL : calloc(n, cap); }
static esp_err_t runtime_settings_load(runtime_settings_t *s) { s->generation = settings_result == ESP_OK ? 2 : 0; return settings_result; }
#define ui_remote_display_prepare_dashboard() ((void) ++prepared)
#define app_start_update_checks() ((void) ++updates)
#define runtime_settings_has_ha(s) ((s)->generation != 0)
static void app_show_wifi_setup_screen(const char *ssid) { (void) ssid; }
static esp_err_t wifi_mgr_get_ap_ip(char *ip, size_t size)
{
    snprintf(ip, size, "%s", wifi_mgr_is_setup_ap_active() ? "192.168.4.1" : "");
    return ESP_OK;
}
static size_t test_copy(char *out, const char *text, size_t size)
{
    snprintf(out, size, "%s", text);
    return strlen(text);
}
#define strlcpy test_copy
static void app_start_dashboard(bool ha) { assert(ha); shown_generation = s_runtime_settings.generation; ++dashboards; }
static void vTaskDelay(unsigned delay)
{
    assert(delay == 500 && ++delay_count == 1);
    if (late_ethernet)
    {
        eth.up = true;
        eth.ip.ip.addr = 2;
        s_static = true;
        eth_event(NULL, ETH_EVENT, ETHERNET_EVENT_CONNECTED, &s_driver);
    }
    else lease();
}

#include "firmware.inc"

int main(void)
{
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_AP_START, NULL);
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_AP_STACONNECTED, NULL);
    assert(wifi_mgr_is_setup_ap_active() && s_ap_clients == 1 && !net_mgr_is_connected());
    assert(network_service_provisioning_required() && !network_service_local_management_ready());
    s_ap_always = true;
    assert(!network_service_provisioning_required() && network_service_local_management_ready());
    s_ap_always = false;
    lease();
    assert(net_mgr_active_netif() == &sta && (wifi_bits & WIFI_CONNECTED_BIT) && default_route == &sta);
    assert(!network_service_provisioning_required());
    eth.up = true;
    eth_event(NULL, ETH_EVENT, ETHERNET_EVENT_CONNECTED, &s_driver);
    int speed;
    bool full;
    eth_mgr_link_mode(&speed, &full);
    assert(speed == 100 && full);
    negotiated_speed = ETH_SPEED_10M;
    negotiated_duplex = ETH_DUPLEX_HALF;
    eth_mgr_link_mode(&speed, &full);
    assert(speed == 10 && !full);
    failed_ioctl = ETH_CMD_G_DUPLEX_MODE;
    eth_mgr_link_mode(&speed, &full);
    assert(speed == 0 && !full);
    failed_ioctl = 0;
    assert(!eth_mgr_has_ip() && default_route == &sta);
    eth.ip.ip.addr = 2;
    ip_event_got_ip_t wired = {&eth, eth.ip};
    eth_event(NULL, IP_EVENT, IP_EVENT_ETH_GOT_IP, &wired);
    assert(net_mgr_active_netif() == &eth && default_route == &eth);
    lease();
    assert(default_route == &eth);
    eth_event(NULL, IP_EVENT, IP_EVENT_ETH_LOST_IP, &wired);
    assert(eth.up && net_mgr_active_netif() == &sta && default_route == &sta);
    eth_event(NULL, ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, &s_driver);
    eth_event(NULL, IP_EVENT, IP_EVENT_ETH_GOT_IP, &wired); /* A stale lease cannot revive an unplugged cable. */
    assert(!eth_mgr_has_ip() && default_route == &sta);
    int losses[] = {IP_EVENT_STA_LOST_IP, WIFI_EVENT_STA_DISCONNECTED, WIFI_EVENT_STA_STOP};
    for (unsigned i = 0; i < sizeof(losses) / sizeof(*losses); ++i)
    {
        down(losses[i]);
        assert(!net_mgr_is_connected() && !(wifi_bits & WIFI_CONNECTED_BIT));
        lease();
        assert(net_mgr_active_netif() == &sta && (wifi_bits & WIFI_CONNECTED_BIT));
    }
    down(WIFI_EVENT_STA_STOP);
    s_wifi_static = true;
    sta.ip.ip.addr = 7;
    sta.up = true;
    assert(!net_mgr_is_connected()); /* An IP in the netif without association is not ready. */
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, NULL);
    assert(net_mgr_active_netif() == &sta); /* No DHCP/GOT_IP event needed for static. */

    for (unsigned i = 0; i < 3; ++i)
    {
        down(WIFI_EVENT_STA_STOP);
        s_runtime_settings.generation = 1;
        late_ethernet = i == 0;
        fail_alloc = i == 2;
        settings_result = i == 1 ? ESP_FAIL : ESP_OK;
        dashboards = updates = prepared = delay_count = 0;
        app_finish_provisioning();
        assert(wifi_mgr_is_setup_ap_active() && net_mgr_is_connected() && delay_count == 1);
        assert(default_route == (late_ethernet ? &eth : &sta));
        assert(dashboards == 1 && updates == 1 && prepared == 1 && shown_generation == (i == 0 ? 2U : 1U));
        eth_event(NULL, ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, &s_driver);
    }
    wifi_event_handler(NULL, WIFI_EVENT, WIFI_EVENT_AP_STOP, NULL);
    assert(!wifi_mgr_is_setup_ap_active() && !s_ap_clients && default_route == &sta);
    puts("ETH-2RO: DHCP/static readiness, fallbacks, AP events and late service handoff passed");
}
