/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Deterministic SDK events for the production ETH-2RO station, AP and dashboard handoff. */
#include "esp_err.h"
#include <assert.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CONFIG_APP_PANEL_86_ETH_2RO         1
#define CONFIG_APP_ETHERNET_IP101           1
#define CONFIG_ESP_HOSTED                   1
#define ESP_ERR_WIFI_NOT_INIT               123
#define ESP_ERROR_CHECK_WITHOUT_ABORT(call) assert((call) == ESP_OK)
#define ESP_RETURN_ON_ERROR(call, ...) \
    do                                 \
    {                                  \
        esp_err_t e = (call);          \
        if (e != ESP_OK)               \
            return e;                  \
    } while (0)
#define ESP_LOGI(tag, ...)                \
    do                                    \
    {                                     \
        if (0)                            \
            fprintf(stderr, __VA_ARGS__); \
    } while (0)
#define ESP_LOGW   ESP_LOGI
#define ESP_LOGE   ESP_LOGI
#define IPSTR      "%u"
#define IP2STR(ip) ((ip)->addr)
typedef int esp_event_base_t, esp_eth_handle_t, wifi_mode_t;

enum
{
    ETH_EVENT,
    IP_EVENT,
    WIFI_EVENT,
    ETHERNET_EVENT_CONNECTED,
    ETHERNET_EVENT_DISCONNECTED,
    ETHERNET_EVENT_STOP,
    IP_EVENT_ETH_GOT_IP,
    IP_EVENT_ETH_LOST_IP,
    IP_EVENT_STA_GOT_IP,
    IP_EVENT_STA_LOST_IP,
    WIFI_EVENT_SCAN_DONE,
    WIFI_EVENT_STA_START,
    WIFI_EVENT_STA_STOP,
    WIFI_EVENT_STA_DISCONNECTED
};

enum
{
    ETH_LINK_BIT = 1,
    ETH_IP_BIT = 2,
    WIFI_CONNECTED_BIT = 1,
    WIFI_FAIL_BIT = 2,
    WIFI_STA_STARTED_BIT = 4,
    WIFI_SCAN_DONE_BIT = 8
};

enum
{
    WIFI_MODE_NULL,
    WIFI_MODE_STA,
    WIFI_MODE_AP,
    WIFI_MODE_APSTA,
    WIFI_IF_AP,
    WIFI_AUTH_WPA2_PSK,
    WIFI_AUTH_OPEN
};

enum
{
    APP_WIFI_SSID_MAX_LEN = 33,
    APP_SETUP_AP_CHANNEL = 1,
    APP_SETUP_AP_MAX_CONNECTIONS = 4
};

typedef struct
{
    struct
    {
        unsigned addr;
    } ip;
} esp_netif_ip_info_t;

typedef struct
{
    bool up;
    esp_netif_ip_info_t ip;
} esp_netif_t;

typedef struct
{
    esp_netif_t *esp_netif;
    esp_netif_ip_info_t ip_info;
} ip_event_got_ip_t;

typedef struct
{
    int status;
} wifi_event_sta_scan_done_t;

typedef struct
{
    int reason;
} wifi_event_sta_disconnected_t;

typedef struct
{
    char *ssid, *password, *country_code;
    unsigned channel, max_connection;
} wifi_mgr_ap_config_t;

typedef struct
{
    struct
    {
        char ssid[33], password[65];
        int ssid_len, channel, max_connection, authmode;

        struct
        {
            bool capable, required;
        } pmf_cfg;
    } ap;
} wifi_config_t;

typedef struct
{
    unsigned generation;
} runtime_settings_t;

static esp_netif_t eth, sta, ap, *s_netif = &eth, *s_wifi_ap_netif, *default_route;
static esp_eth_handle_t s_driver = 1;

typedef enum
{
    ETH_SPEED_10M,
    ETH_SPEED_100M
} eth_speed_t;

typedef enum
{
    ETH_DUPLEX_HALF,
    ETH_DUPLEX_FULL
} eth_duplex_t;

enum
{
    ETH_CMD_G_SPEED = 1,
    ETH_CMD_G_DUPLEX_MODE
};

static int failed_ioctl;
static eth_speed_t negotiated_speed = ETH_SPEED_100M;
static eth_duplex_t negotiated_duplex = ETH_DUPLEX_FULL;

static esp_err_t esp_eth_ioctl(esp_eth_handle_t driver, int cmd, void *value)
{
    assert(driver == s_driver);
    if (cmd == failed_ioctl)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (cmd == ETH_CMD_G_SPEED)
    {
        *(eth_speed_t *) value = negotiated_speed;
    }
    else
    {
        assert(cmd == ETH_CMD_G_DUPLEX_MODE);
        *(eth_duplex_t *) value = negotiated_duplex;
    }
    return ESP_OK;
}
static unsigned eth_bits, wifi_bits, *s_events = &eth_bits, *s_wifi_event_group = &wifi_bits;
static bool s_started = true, s_setup_ap_active, s_wifi_connected, s_cached_sta_cfg_valid;
static int s_wifi_scan_last_status, s_wifi_max_retries = 3, s_diag_last_disconnect_reason, s_diag_disconnect_count;
static unsigned s_diag_reconnect_attempts, s_diag_last_disconnect_uptime_ms, s_last_recover_disc_conn_ms, s_last_recover_stop_start_ms;
static bool s_c6_update_deferred, lock_busy, locked, drop_on_lock, grant_during_start, fail_alloc;
static void *s_reconnect_timer;
static char s_setup_ap_password[65], s_setup_ap_ssid[33];
static wifi_mode_t radio_mode = WIFI_MODE_STA;
static esp_err_t mode_result, settings_result;
static runtime_settings_t s_runtime_settings;
static unsigned delay_count, dashboards, updates, prepared, shown_generation;

static void wifi_event_handler(void *, esp_event_base_t, int32_t, void *);

static void lease(void)
{
    sta.up = true;
    sta.ip.ip.addr = 1;
    ip_event_got_ip_t e = {&sta, sta.ip};
    wifi_event_handler(NULL, IP_EVENT, IP_EVENT_STA_GOT_IP, &e);
}

static void down(int event)
{
    sta.up = false;
    wifi_event_handler(NULL, event == IP_EVENT_STA_LOST_IP ? IP_EVENT : WIFI_EVENT, event, NULL);
}

#define xEventGroupSetBits(group, bits)   (*(group) |= (bits))
#define xEventGroupClearBits(group, bits) (*(group) &= ~(bits))
#define xEventGroupGetBits(group)         (*(group))
#define esp_netif_get_default_netif()     default_route

static esp_err_t esp_netif_set_default_netif(esp_netif_t *p)
{
    default_route = p;
    return ESP_OK;
}

static esp_netif_t *esp_netif_get_handle_from_ifkey(const char *key)
{
    assert(!strcmp(key, "WIFI_STA_DEF"));
    return &sta;
}

#define esp_netif_is_netif_up(p) ((p)->up)

static esp_err_t esp_netif_get_ip_info(esp_netif_t *p, esp_netif_ip_info_t *info)
{
    *info = p->ip;
    return ESP_OK;
}

#define wifi_mgr_is_connected()                    s_wifi_connected
#define esp_err_to_name(e)                         "test error"
#define esp_timer_is_active(timer)                 false
#define esp_timer_stop(timer)                      0
#define esp_timer_get_time()                       0
#define wifi_mgr_reason_to_str(n)                  "test"
static unsigned handoff_connects;
static bool wifi_mgr_request_connect(bool force, const char *why)
{
    if (!strcmp(why, "wired handoff"))
    {
        assert(force && locked && !s_wifi_connected && s_cached_sta_cfg_valid);
        ++handoff_connects;
    }
    return true;
}
#define wifi_mgr_diag_persist(write)               ((void) 0)
#define wifi_mgr_schedule_reconnect(reason, count) ((int64_t) 0)
#define c6_memory_allow(allowed)                   ((void) (allowed))
#define wifi_mgr_reset_reconnect_state()           ((void) 0)
#define wifi_mgr_ensure_stack_initialized()        ESP_OK
#define wifi_mgr_set_country_code_from_input(code) ((void) 0)
#define esp_netif_create_default_wifi_ap()         (&ap)
#define wifi_mgr_apply_country_code()              0

static size_t copy_text(char *dst, const char *src, size_t cap)
{
    size_t n = strlen(src);
    assert(n < cap);
    memcpy(dst, src, n + 1);
    return n;
}

#define strlcpy                                     copy_text
#define strnlen(s, cap)                             strlen(s)
#define wifi_mgr_build_default_setup_ssid(dst, cap) copy_text(dst, "panel", cap)
#define wifi_mgr_generate_setup_password(dst, cap)  copy_text(dst, "generated", cap)
#define wifi_mgr_copy_field(dst, cap, src)          copy_text(dst, src, cap)

static void wifi_mgr_set_setup_ap_state(bool on, const char *ssid)
{
    s_setup_ap_active = on;
    copy_text(s_setup_ap_ssid, ssid ? ssid : "", sizeof(s_setup_ap_ssid));
    if (!on)
    {
        s_setup_ap_password[0] = 0;
    }
}

static esp_err_t esp_wifi_set_mode(wifi_mode_t mode)
{
    if (mode_result == ESP_OK)
    {
        radio_mode = mode;
    }
    return mode_result;
}

static esp_err_t esp_wifi_get_mode(wifi_mode_t *mode)
{
    assert(locked);
    *mode = radio_mode;
    return ESP_OK;
}

static esp_err_t esp_wifi_set_config(int idx, const wifi_config_t *cfg)
{
    assert(idx == WIFI_IF_AP && cfg->ap.authmode == WIFI_AUTH_WPA2_PSK);
    return ESP_OK;
}

static esp_err_t esp_wifi_start(void)
{
    if (grant_during_start)
    {
        lease();
    }
    return ESP_OK;
}

static bool wifi_mgr_api_lock(unsigned ms)
{
    assert(!locked && ms == 2000);
    if (drop_on_lock)
    {
        down(WIFI_EVENT_STA_DISCONNECTED);
    }
    return locked = !lock_busy;
}

static void wifi_mgr_api_unlock(void)
{
    assert(locked);
    locked = false;
}

#define wifi_mgr_is_setup_ap_active() s_setup_ap_active

static void *ui_calloc_prefer_psram(size_t n, size_t cap)
{
    return fail_alloc ? NULL : calloc(n, cap);
}

static esp_err_t runtime_settings_load(runtime_settings_t *s)
{
    s->generation = settings_result == ESP_OK ? 2 : 0;
    return settings_result;
}

#define ui_remote_display_prepare_dashboard() ((void) ++prepared)
#define app_start_update_checks()             ((void) ++updates)
#define runtime_settings_has_ha(s)            ((s)->generation != 0)

static void app_start_dashboard(bool ha)
{
    assert(ha);
    shown_generation = s_runtime_settings.generation;
    ++dashboards;
}

#define pdMS_TO_TICKS(ms) (ms)

static void vTaskDelay(unsigned ms)
{
    assert(++delay_count <= 3);
    if (ms == 500)
    {
        lease();
        lock_busy = true;
    }
    else
    {
        assert(ms == 2000 && dashboards == 1 && s_setup_ap_active);
        lock_busy = false;
    }
}

#include "firmware.inc"

int main(void)
{
    grant_during_start = true;
    assert(wifi_mgr_start_setup_ap(NULL) == ESP_OK && s_setup_ap_active);
    assert(net_mgr_active_netif() == &sta && (wifi_bits & WIFI_CONNECTED_BIT) && default_route == &sta);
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
    eth_event(NULL, IP_EVENT, IP_EVENT_ETH_GOT_IP, &wired);
    eth_event(NULL, ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, &s_driver);
    eth_mgr_link_mode(&speed, &full);
    assert(speed == 0 && !full);
    eth_event(NULL, IP_EVENT, IP_EVENT_ETH_GOT_IP, &wired); /* stale event cannot revive the cable */
    assert(!eth_mgr_has_ip() && default_route == &sta);
    int losses[] = {IP_EVENT_STA_LOST_IP, WIFI_EVENT_STA_DISCONNECTED, WIFI_EVENT_STA_STOP};
    for (unsigned i = 0; i < 3; i++)
    {
        down(losses[i]);
        assert(!net_mgr_is_connected() && !(wifi_bits & WIFI_CONNECTED_BIT));
        lease();
        assert(net_mgr_active_netif() == &sta && (wifi_bits & WIFI_CONNECTED_BIT));
    }
    lock_busy = true;
    assert(wifi_mgr_stop_setup_ap() == ESP_ERR_TIMEOUT && !locked);
    lock_busy = false;
    drop_on_lock = true;
    assert(wifi_mgr_stop_setup_ap() == ESP_ERR_INVALID_STATE && s_setup_ap_active && !locked);
    drop_on_lock = false;
    lease();
    mode_result = ESP_ERR_INVALID_STATE;
    assert(wifi_mgr_stop_setup_ap() == ESP_ERR_INVALID_STATE && radio_mode == WIFI_MODE_APSTA);
    assert(!locked && s_setup_ap_active && s_setup_ap_password[0]);
    mode_result = ESP_OK;
    assert(wifi_mgr_stop_setup_ap() == ESP_OK && radio_mode == WIFI_MODE_STA && !s_setup_ap_active && !s_setup_ap_password[0]);
    for (unsigned i = 0; i < 3; i++)
    {
        grant_during_start = false;
        assert(wifi_mgr_start_setup_ap(NULL) == ESP_OK);
        down(WIFI_EVENT_STA_STOP);
        s_runtime_settings.generation = 1;
        fail_alloc = i == 2;
        settings_result = i == 1 ? ESP_FAIL : ESP_OK;
        dashboards = updates = prepared = delay_count = 0;
        app_finish_panel86_provisioning();
        assert(!s_setup_ap_active && net_mgr_is_connected() && delay_count == 2);
        assert(dashboards == 1 && updates == 1 && prepared == 1 && shown_generation == (i == 0 ? 2U : 1U));
    }
    /* A late cable alone brings up the dashboard. Only a configured station
     * is asked to associate in the background for a future fallback. */
    for (unsigned saved = 0; saved < 2; ++saved)
    {
        assert(wifi_mgr_start_setup_ap(NULL) == ESP_OK);
        down(WIFI_EVENT_STA_STOP);
        s_cached_sta_cfg_valid = saved != 0;
        eth_event(NULL, ETH_EVENT, ETHERNET_EVENT_CONNECTED, &s_driver);
        eth_event(NULL, IP_EVENT, IP_EVENT_ETH_GOT_IP, &wired);
        fail_alloc = false;
        settings_result = ESP_OK;
        dashboards = delay_count = 0;
        app_finish_panel86_provisioning();
        assert(dashboards == 1 && !delay_count && !s_setup_ap_active && default_route == &eth);
        assert(handoff_connects == saved);
        eth_event(NULL, ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, &s_driver);
        assert(!net_mgr_is_connected());
    }
    lease();
    assert(net_mgr_active_netif() == &sta && default_route == &sta);
    puts("ETH-2RO: leases, actual route, AP handoff/retries and boot settings passed");
    return 0;
}
