/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#include "net/network_service.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/def.h"
#include "net/eth_mgr.h"
#include "net/mdns_manager.h"
#include "net/mqtt_mgr.h"
#include "net/net_mgr.h"
#include "net/network_support.h"
#include "net/time_sync.h"
#include "net/wifi_csi.h"
#include "net/wifi_csi_probe.h"
#include "net/wifi_mgr.h"

#define AP_RECOVERY_DELAY_US (10LL * 1000000)
#define DRIVER_RETRY_US      (60LL * 1000000)
#define APPLY_DELAY_US       400000

typedef enum
{
    TRIAL_IDLE,
    TRIAL_PENDING,
    TRIAL_APPLYING,
    TRIAL_AWAITING,
    TRIAL_COMMITTING,
    TRIAL_CONFIRMED,
    TRIAL_ROLLBACK,
    TRIAL_ROLLED_BACK,
    TRIAL_FAILED,
} trial_state_t;

typedef enum
{
    PROFILE_BOOT,
    PROFILE_TRIAL,
    PROFILE_ROLLBACK,
    PROFILE_RETRY,
} profile_mode_t;

static const char *TAG = "network";
static const char *const s_state_names[] = {"idle",         "pending",     "applying", "awaiting_confirmation", "applying", "confirmed",
                                            "rolling_back", "rolled_back", "failed"};
static SemaphoreHandle_t s_lock;
static TaskHandle_t s_worker;
static _Atomic trial_state_t s_state;
static network_trial_t s_trial;
static esp_err_t s_trial_error;
static uint32_t s_response_id;
static int64_t s_start_at;
static int64_t s_rollback_at;
static int64_t s_deadline;

/* The worker owns radio configuration. Readers need only small independent
 * preferences and the manager's live link state; never hand out the secrets. */
static struct
{
    char ssid[APP_WIFI_SSID_MAX_LEN];
    char password[APP_WIFI_PASSWORD_MAX_LEN];
    char country[APP_WIFI_COUNTRY_CODE_MAX_LEN];
    char bssid[APP_WIFI_BSSID_MAX_LEN];
    char ap_password[NETWORK_AP_PASSWORD_CAPACITY];
    ipv4_profile_t sta, eth;
} s_config;

static _Atomic bool s_sta_enabled, s_sta_expected, s_eth_enabled, s_sta_static, s_eth_static, s_ap_always;
static _Atomic esp_err_t s_sta_error, s_ap_error;
static int64_t s_ap_retry_at;
static char s_mdns_hostname[NETWORK_MDNS_HOSTNAME_CAPACITY];

void network_service_set_mdns(const char *hostname)
{
    if (s_lock)
    {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        strcpy(s_mdns_hostname, hostname);
        xSemaphoreGive(s_lock);
    }
}

static bool station_expected(const runtime_settings_t *settings)
{
    return APP_NETWORK_WIFI && settings->wifi_ipv4.enabled && runtime_settings_has_wifi(settings);
}

static void adopt_profiles(const runtime_settings_t *settings)
{
    s_config.sta = settings->wifi_ipv4;
    s_config.eth = settings->ethernet_ipv4;
    strlcpy(s_config.ssid, settings->wifi_ssid, sizeof(s_config.ssid));
    strlcpy(s_config.password, settings->wifi_password, sizeof(s_config.password));
    strlcpy(s_config.bssid, settings->wifi_bssid, sizeof(s_config.bssid));
    strlcpy(s_config.country, settings->wifi_country_code, sizeof(s_config.country));
    strlcpy(s_config.ap_password, settings->wifi_ap_password, sizeof(s_config.ap_password));
    s_sta_enabled = APP_NETWORK_WIFI && s_config.sta.enabled;
    s_sta_expected = station_expected(settings);
    s_eth_enabled = APP_NETWORK_ETHERNET && s_config.eth.enabled;
    s_sta_static = s_config.sta.static_ip;
    s_eth_static = s_config.eth.static_ip;
    s_ap_always = APP_NETWORK_AP && settings->wifi_ap_always;
}

static esp_err_t configure_station(profile_mode_t mode, bool csi_enabled)
{
    /* Only the network worker applies profiles after startup. Preserve the
     * last working rate choice across a trial, including a boot fallback
     * to legacy rates or a live CSI edit that did not restart the radio. */
    static bool active_ofdm, rollback_ofdm;
    if (mode == PROFILE_TRIAL)
    {
        rollback_ofdm = active_ofdm;
    }
    const bool boot = mode == PROFILE_BOOT;
    const bool prefer_ofdm = boot ? csi_enabled && APP_WIFI_WAIT_FOR_IP : mode == PROFILE_ROLLBACK && rollback_ofdm;
    wifi_mgr_config_t cfg = {
        .csi_ofdm = APP_WIFI_CSI_NATIVE && prefer_ofdm && s_sta_expected,
        .ssid = s_sta_expected ? s_config.ssid : NULL,
        .password = s_config.password,
        .country_code = s_config.country,
        .bssid = s_config.bssid,
        .ipv4 = s_config.sta,
        .max_retries = APP_WIFI_MAX_RETRIES,
    };
    for (;;)
    {
        esp_err_t err = wifi_mgr_init(&cfg);
        active_ofdm = err == ESP_OK && cfg.csi_ofdm;
        s_sta_error = err;
        bool wait = boot && s_sta_expected && APP_WIFI_WAIT_FOR_IP && !eth_mgr_has_ip();
        if (!wait)
        {
            return err;
        }
        esp_err_t ready = err == ESP_OK ? wifi_mgr_wait_for_ip(APP_WIFI_CONNECT_TIMEOUT_MS) : err;
        if (ready == ESP_OK || eth_mgr_has_ip())
        {
            return err;
        }
        if (!cfg.csi_ofdm)
        {
            ESP_LOGW(TAG, "Wi-Fi address not ready at startup: %s", esp_err_to_name(ready));
            return err;
        }
        /* Some APs require legacy basic rates. Retry once with the normal
         * station profile before entering the existing setup AP path. */
        ESP_LOGW(TAG, "CSI station unavailable, retrying with default Wi-Fi rates");
        cfg.csi_ofdm = false;
    }
}

static esp_netif_t *sta_netif(void)
{
    return esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
}

static esp_netif_t *ap_netif(void)
{
    return esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
}

static esp_netif_ip_info_t ip_info(esp_netif_t *netif)
{
    esp_netif_ip_info_t info = {0};
    if (netif && esp_netif_get_ip_info(netif, &info) != ESP_OK)
    {
        info = (esp_netif_ip_info_t) {0};
    }
    return info;
}

static uint32_t ap_address(void)
{
    esp_netif_ip_info_t sta = ip_info(wifi_mgr_is_connected() ? sta_netif() : NULL);
    esp_netif_ip_info_t eth = ip_info(eth_mgr_netif());
    uint32_t si = lwip_ntohl(sta.ip.addr), sm = lwip_ntohl(sta.netmask.addr);
    uint32_t ei = lwip_ntohl(eth.ip.addr), em = lwip_ntohl(eth.netmask.addr);
    if (!si && s_sta_expected && s_config.sta.static_ip)
    {
        si = s_config.sta.address;
        sm = s_config.sta.netmask;
    }
    if (!ei && s_eth_enabled && s_config.eth.static_ip)
    {
        ei = s_config.eth.address;
        em = s_config.eth.netmask;
    }
    uint32_t current = wifi_mgr_is_setup_ap_active() ? lwip_ntohl(ip_info(ap_netif()).ip.addr) : 0;
    if (current && (!sm || ((current ^ si) & sm & NETWORK_AP_NETMASK)) && (!em || ((current ^ ei) & em & NETWORK_AP_NETMASK)))
    {
        return current;
    }
    return network_ap_address(si, sm, ei, em);
}

static esp_err_t configure_ap(bool reconfigure)
{
    uint32_t address = ap_address();
    if (!address)
    {
        /* Leaving two interfaces with competing connected routes is not a fallback. */
        ESP_ERROR_CHECK_WITHOUT_ABORT(wifi_mgr_stop_setup_ap(true));
        return s_ap_error = ESP_ERR_INVALID_STATE;
    }
    if (!reconfigure && wifi_mgr_is_setup_ap_active())
    {
        if (address == lwip_ntohl(ip_info(ap_netif()).ip.addr))
        {
            return s_ap_error = ESP_OK;
        }
        return s_ap_error = wifi_mgr_readdress_ap(address);
    }
    const wifi_mgr_ap_config_t cfg = {
        .country_code = s_config.country,
        .password = s_config.ap_password,
        .address = address,
        .management = s_ap_always,
    };
    return s_ap_error = wifi_mgr_start_setup_ap(&cfg);
}

static esp_err_t apply_profiles(const runtime_settings_t *settings, unsigned changes, profile_mode_t mode)
{
    adopt_profiles(settings);
    esp_err_t eth = ESP_OK, sta = ESP_OK, ap = ESP_OK;
#if CONFIG_APP_ETHERNET_IP101
    if ((changes & NETWORK_CHANGE_ETH) != 0)
    {
        eth = eth_mgr_configure(&s_config.eth);
        if (mode == PROFILE_BOOT && eth == ESP_OK && s_eth_enabled)
        {
            (void) eth_mgr_wait_for_ip(2500);
        }
    }
#endif
    if (APP_NETWORK_WIFI && (changes & NETWORK_CHANGE_STA))
    {
        sta = configure_station(mode, settings->wifi_csi.enabled);
    }
    if (APP_NETWORK_AP && (s_ap_always || !net_mgr_is_connected() || wifi_mgr_is_setup_ap_active()))
    {
        ap = configure_ap((changes & NETWORK_CHANGE_AP) != 0);
        if (ap != ESP_OK)
        {
            ESP_LOGW(TAG, "Local AP unavailable: %s", esp_err_to_name(ap));
        }
    }
    net_mgr_sync_default_route();
    s_ap_retry_at = esp_timer_get_time() + (ap == ESP_OK ? 0 : DRIVER_RETRY_US);
    return eth != ESP_OK ? eth : (sta != ESP_OK ? sta : ap);
}

static uint32_t interface_address(unsigned interface)
{
    if (interface == NETWORK_CHANGE_STA)
    {
        return ip_info(wifi_mgr_is_connected() ? sta_netif() : NULL).ip.addr;
    }
    if (interface == NETWORK_CHANGE_ETH)
    {
        return ip_info(eth_mgr_netif()).ip.addr;
    }
    return ip_info(wifi_mgr_is_setup_ap_active() ? ap_netif() : NULL).ip.addr;
}

static bool confirmable(uint32_t destination)
{
    if (s_state != TRIAL_AWAITING || !destination || esp_timer_get_time() >= s_deadline)
    {
        return false;
    }
    const unsigned uplinks = (s_sta_expected ? NETWORK_CHANGE_STA : 0) | (s_eth_enabled ? NETWORK_CHANGE_ETH : 0);
    if (!uplinks)
    {
        return false;
    }
    unsigned required = s_trial.changes & uplinks, ready = 0, arrived = 0;
    /* Dropping one path must leave a usable uplink, even if the AP stays reachable. */
    if (!required && (s_trial.changes & (NETWORK_CHANGE_STA | NETWORK_CHANGE_ETH)))
    {
        required = uplinks;
    }
    if (s_ap_always)
    {
        required |= s_trial.changes & NETWORK_CHANGE_AP;
    }
    for (unsigned interface = NETWORK_CHANGE_STA; interface <= NETWORK_CHANGE_AP; interface <<= 1)
    {
        uint32_t address = interface_address(interface);
        const ipv4_profile_t *profile = interface == NETWORK_CHANGE_STA   ? &s_trial.settings->wifi_ipv4
                                        : interface == NETWORK_CHANGE_ETH ? &s_trial.settings->ethernet_ipv4
                                                                          : NULL;
        if ((required & interface) && profile && profile->static_ip && address != lwip_htonl(profile->address))
        {
            return false;
        }
        if (address)
        {
            ready |= interface;
        }
        if (address == destination)
        {
            arrived |= interface;
        }
    }
    return arrived && !(arrived & (arrived - 1)) && (ready & required) == required && (arrived & (required ? required : ready));
}

bool network_service_upstream_expected(void)
{
    return s_sta_expected || s_eth_enabled;
}

bool network_service_provisioning_required(void)
{
    return !s_ap_always && !net_mgr_is_connected();
}

bool network_service_local_management_ready(void)
{
    return s_ap_always && wifi_mgr_is_setup_ap_active();
}

static void maintain_network(void)
{
    static int64_t upstream_changed_at;
    static int64_t sta_retry_at;
    static int64_t eth_retry_at;
    static bool upstream_before;
    const int64_t now = esp_timer_get_time();
    const bool upstream = net_mgr_is_connected();
    const bool active = wifi_mgr_is_setup_ap_active();
    if (upstream != upstream_before)
    {
        upstream_changed_at = now;
        upstream_before = upstream;
    }
    net_mgr_sync_default_route();
    time_sync_refresh_route();
    mqtt_mgr_refresh_route();
    if (!network_service_busy() && s_sta_expected && s_sta_error != ESP_OK && !wifi_mgr_ap_clients() && now >= sta_retry_at)
    {
        (void) configure_station(PROFILE_RETRY, false);
        sta_retry_at = now + DRIVER_RETRY_US;
    }
    if (APP_NETWORK_ETHERNET && !network_service_busy() && s_eth_enabled && !eth_mgr_is_active() && eth_mgr_last_error() != ESP_OK &&
        now >= eth_retry_at)
    {
        esp_err_t err = eth_mgr_configure(&s_config.eth);
        if (err != ESP_OK)
        {
            ESP_LOGW(TAG, "Ethernet recovery: %s", esp_err_to_name(err));
        }
        eth_retry_at = now + DRIVER_RETRY_US;
    }
    if (!APP_NETWORK_AP || now < s_ap_retry_at)
    {
        return;
    }
    if (s_ap_always || (!upstream && (active || now - upstream_changed_at >= AP_RECOVERY_DELAY_US)))
    {
        esp_err_t err = configure_ap(false);
        if (err != ESP_OK)
        {
            ESP_LOGW(TAG, "AP recovery: %s", esp_err_to_name(err));
            s_ap_retry_at = now + DRIVER_RETRY_US;
        }
    }
    else if (active && upstream)
    {
        if (!network_service_busy() && !wifi_mgr_ap_clients() && now - upstream_changed_at >= AP_RECOVERY_DELAY_US)
        {
            esp_err_t err = wifi_mgr_stop_setup_ap(false);
            if (err != ESP_ERR_INVALID_STATE && err != ESP_ERR_TIMEOUT)
            {
                ESP_ERROR_CHECK_WITHOUT_ABORT(err);
            }
        }
        else if (ap_address() != lwip_ntohl(ip_info(ap_netif()).ip.addr))
        {
            ESP_ERROR_CHECK_WITHOUT_ABORT(configure_ap(false));
        }
    }
}

static void forget_trial(trial_state_t result)
{
    free(s_trial.settings);
    s_trial = (network_trial_t) {0};
    s_state = result;
}

static void network_trial_step(int64_t now)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_state == TRIAL_PENDING && now >= s_deadline)
    {
        s_trial_error = ESP_ERR_TIMEOUT;
        forget_trial(TRIAL_ROLLED_BACK);
    }
    if (s_state == TRIAL_PENDING && s_start_at && now >= s_start_at)
    {
        s_state = TRIAL_APPLYING;
        xSemaphoreGive(s_lock);
        esp_err_t err = apply_profiles(&s_trial.settings[0], s_trial.changes, PROFILE_TRIAL);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        now = esp_timer_get_time();
        if (s_state == TRIAL_APPLYING)
        {
            s_trial_error = err;
            s_state = err == ESP_OK ? TRIAL_AWAITING : TRIAL_ROLLBACK;
        }
    }
    if (s_state == TRIAL_AWAITING && now >= s_deadline)
    {
        s_trial_error = ESP_ERR_TIMEOUT;
        s_state = TRIAL_ROLLBACK;
    }
    if (s_state == TRIAL_ROLLBACK && (now >= s_rollback_at || now >= s_deadline))
    {
        xSemaphoreGive(s_lock);
        esp_err_t err = apply_profiles(&s_trial.settings[1], s_trial.changes, PROFILE_ROLLBACK);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        if (err != ESP_OK)
        {
            s_trial_error = err;
            ESP_LOGE(TAG, "Could not restore live interfaces: %s; saved settings are unchanged", esp_err_to_name(err));
        }
        forget_trial(err == ESP_OK ? TRIAL_ROLLED_BACK : TRIAL_FAILED);
    }
    xSemaphoreGive(s_lock);
}

static void network_worker(void *arg)
{
    (void) arg;
    for (;;)
    {
#if APP_WIFI_CSI
        wifi_csi_probe_wait();
#else
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
#endif
        network_trial_step(esp_timer_get_time());
        maintain_network();
#if APP_WIFI_CSI
        wifi_csi_tick(s_sta_expected);
#endif
        /* mDNS can wait for its responder task. Never hold the trial lock while advertising. */
        char hostname[sizeof(s_mdns_hostname)];
        xSemaphoreTake(s_lock, portMAX_DELAY);
        strcpy(hostname, s_mdns_hostname);
        xSemaphoreGive(s_lock);
        mdns_manager_sync(hostname, esp_timer_get_time());
    }
}

esp_err_t network_service_start(const runtime_settings_t *settings)
{
    if (APP_NETWORK_WIFI)
    {
        ESP_ERROR_CHECK_WITHOUT_ABORT(wifi_mgr_control_init());
    }
    esp_err_t err = apply_profiles(settings, NETWORK_CHANGE_ETH | NETWORK_CHANGE_STA | NETWORK_CHANGE_AP, PROFILE_BOOT);
    wifi_mgr_finish_boot();
    if (err != ESP_OK)
    {
        ESP_LOGW(TAG, "Initial network not fully ready: %s", esp_err_to_name(err));
    }
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock)
    {
        return ESP_ERR_NO_MEM;
    }
    network_service_set_mdns(settings->mdns_hostname);
    if (xTaskCreate(network_worker, "network", 6144, NULL, 3, &s_worker) != pdPASS)
    {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

bool network_service_busy(void)
{
    const trial_state_t state = s_state;
    return state == TRIAL_PENDING || state == TRIAL_APPLYING || state == TRIAL_AWAITING || state == TRIAL_COMMITTING ||
           state == TRIAL_ROLLBACK;
}

esp_err_t network_service_prepare(network_trial_t trial, uint32_t *response_id)
{
    if (!s_worker)
    {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (!network_service_busy())
    {
        s_trial = trial;
        s_trial_error = ESP_OK;
        s_start_at = 0;
        s_rollback_at = 0;
        s_deadline = esp_timer_get_time() + NETWORK_CONFIRM_SECONDS * 1000000LL;
        *response_id = ++s_response_id;
        s_state = TRIAL_PENDING;
        err = ESP_OK;
    }
    xSemaphoreGive(s_lock);
    return err;
}

void network_service_release(uint32_t response_id, bool response_sent)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    /* A stalled send can finish after the deadline or even during another trial. */
    if (response_id != s_response_id)
    {
        xSemaphoreGive(s_lock);
        return;
    }
    ++s_response_id;
    if (s_state == TRIAL_PENDING)
    {
        if (response_sent)
        {
            s_start_at = esp_timer_get_time() + APPLY_DELAY_US;
        }
        else
        {
            s_trial_error = ESP_FAIL;
            forget_trial(TRIAL_FAILED);
        }
    }
    else if (s_state == TRIAL_ROLLBACK)
    {
        /* Give TCP the same drain time as a start reply. A failed send still cancels. */
        const int64_t ready = response_sent ? esp_timer_get_time() + APPLY_DELAY_US : 0;
        if (ready < s_rollback_at)
        {
            s_rollback_at = ready;
        }
    }
    xSemaphoreGive(s_lock);
    xTaskNotifyGive(s_worker);
}

bool network_service_confirm(uint32_t destination, network_trial_t *trial)
{
    if (!s_worker)
    {
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool allowed = confirmable(destination);
    if (allowed)
    {
        *trial = s_trial;
        s_state = TRIAL_COMMITTING;
    }
    xSemaphoreGive(s_lock);
    return allowed;
}

void network_service_finish(esp_err_t commit_error)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (commit_error == ESP_OK)
    {
        forget_trial(TRIAL_CONFIRMED);
    }
    else
    {
        s_trial_error = commit_error;
        s_state = TRIAL_ROLLBACK;
    }
    xSemaphoreGive(s_lock);
    xTaskNotifyGive(s_worker);
}

bool network_service_cancel(uint32_t *response_id)
{
    if (!s_worker)
    {
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int64_t now = esp_timer_get_time();
    const bool active = now < s_deadline && (s_state == TRIAL_PENDING || s_state == TRIAL_APPLYING || s_state == TRIAL_AWAITING);
    if (active)
    {
        *response_id = ++s_response_id;
        if (s_state == TRIAL_PENDING)
        {
            forget_trial(TRIAL_ROLLED_BACK);
        }
        else
        {
            /* Keep the reply route up even on a periodic worker tick. If HTTP stalls,
             * the worker restores it independently at this limit or the original deadline. */
            s_rollback_at = now + NETWORK_CANCEL_REPLY_SECONDS * 1000000LL;
            s_state = TRIAL_ROLLBACK;
        }
    }
    xSemaphoreGive(s_lock);
    return active;
}

static bool add_ip(cJSON *obj, const char *key, uint32_t address)
{
    char text[16];
    network_ipv4_format(lwip_ntohl(address), text);
    return cJSON_AddStringToObject(obj, key, text) != NULL;
}

bool network_service_add_trial(cJSON *root, const char *key, uint32_t destination)
{
    uint32_t addresses[3] = {0};
    trial_state_t state = TRIAL_IDLE;
    esp_err_t error = ESP_OK;
    int64_t remaining = 0;
    bool allowed = false;
    if (s_lock)
    {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        state = s_state;
        error = s_trial_error;
        allowed = confirmable(destination);
        if (network_service_busy())
        {
            remaining = s_deadline - esp_timer_get_time();
        }
        if (state == TRIAL_PENDING && s_trial.settings)
        {
            const runtime_settings_t *s = s_trial.settings;
            addresses[0] = station_expected(s) && s->wifi_ipv4.static_ip ? lwip_htonl(s->wifi_ipv4.address) : 0;
            addresses[1] =
                APP_NETWORK_ETHERNET && s->ethernet_ipv4.enabled && s->ethernet_ipv4.static_ip ? lwip_htonl(s->ethernet_ipv4.address) : 0;
        }
        xSemaphoreGive(s_lock);
    }
    for (unsigned i = 0; i < 3; ++i)
    {
        if (!addresses[i])
        {
            addresses[i] = interface_address(1U << i);
        }
    }
    cJSON *trial = cJSON_AddObjectToObject(root, key);
    cJSON *list = trial ? cJSON_AddArrayToObject(trial, "reconnect") : NULL;
    if (!list || !cJSON_AddStringToObject(trial, "state", s_state_names[state]) ||
        !cJSON_AddNumberToObject(trial, "seconds_remaining", remaining > 0 ? (double) ((remaining + 999999) / 1000000) : 0) ||
        !cJSON_AddBoolToObject(trial, "confirmable", allowed) || !cJSON_AddStringToObject(trial, "error", esp_err_to_name(error)))
    {
        return false;
    }
    for (unsigned i = 0; i < 3; ++i)
    {
        if (addresses[i] && (i == 0 || addresses[i] != addresses[0]) && (i < 2 || addresses[i] != addresses[1]))
        {
            char text[16];
            network_ipv4_format(lwip_ntohl(addresses[i]), text);
            cJSON *item = cJSON_CreateString(text);
            if (!item || !cJSON_AddItemToArray(list, item))
            {
                cJSON_Delete(item);
                return false;
            }
        }
    }
    return true;
}

static bool add_link(cJSON *obj, bool supported, bool enabled, bool link, bool has_ip, bool static_ip, esp_err_t error, esp_netif_t *netif)
{
    if (!obj)
    {
        return false;
    }
    const char *state = !supported        ? "unsupported"
                        : !enabled        ? "disabled"
                        : error != ESP_OK ? "failed"
                        : !netif          ? "initializing"
                        : !link           ? "disconnected"
                        : !has_ip         ? "awaiting_address"
                        : static_ip       ? "static_ready"
                                          : "dhcp_ready";
    esp_netif_ip_info_t ip = ip_info(has_ip ? netif : NULL);
    esp_netif_dns_info_t dns1 = {0}, dns2 = {0};
    if (has_ip && netif)
    {
        (void) esp_netif_get_dns_info(netif, ESP_NETIF_DNS_MAIN, &dns1);
        (void) esp_netif_get_dns_info(netif, ESP_NETIF_DNS_BACKUP, &dns2);
    }
    uint8_t mac[6];
    char mac_text[18] = "";
    if (netif && esp_netif_get_mac(netif, mac) == ESP_OK)
    {
        snprintf(mac_text, sizeof(mac_text), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
    return cJSON_AddStringToObject(obj, "state", state) && cJSON_AddBoolToObject(obj, "configured_enabled", enabled) &&
           cJSON_AddBoolToObject(obj, "address_ready", has_ip) && cJSON_AddStringToObject(obj, "mode", static_ip ? "static" : "dhcp") &&
           cJSON_AddStringToObject(obj, "mac", mac_text) && add_ip(obj, "ip", ip.ip.addr) && add_ip(obj, "netmask", ip.netmask.addr) &&
           add_ip(obj, "gateway", ip.gw.addr) && add_ip(obj, "dns1", dns1.ip.type == ESP_IPADDR_TYPE_V4 ? dns1.ip.u_addr.ip4.addr : 0) &&
           add_ip(obj, "dns2", dns2.ip.type == ESP_IPADDR_TYPE_V4 ? dns2.ip.u_addr.ip4.addr : 0);
}

bool network_service_add_status(cJSON *root, uint32_t destination)
{
    net_mgr_add_json(root);
    cJSON *network = cJSON_GetObjectItemCaseSensitive(root, "network");
    if (!network)
    {
        return false;
    }
    cJSON *eth = cJSON_GetObjectItemCaseSensitive(network, "ethernet");
    cJSON *wifi = cJSON_AddObjectToObject(network, "wifi");
    cJSON *ap = cJSON_AddObjectToObject(network, "ap");
    bool associated = wifi_mgr_sta_associated();
    bool active = wifi_mgr_is_setup_ap_active();
    uint8_t channel = 0;
    if (active)
    {
        wifi_mgr_get_setup_link(&channel, NULL, 0);
    }
    int speed;
    bool duplex;
    eth_mgr_link_mode(&speed, &duplex);
    wifi_mgr_sta_ap_info_t station = {0};
    char phy[32];
    const bool station_status = associated && wifi_mgr_get_sta_link(&station, phy, sizeof(phy)) == ESP_OK;
    return add_link(eth, APP_NETWORK_ETHERNET, s_eth_enabled, eth_mgr_link_up(), eth_mgr_has_ip(), s_eth_static, eth_mgr_last_error(),
                    eth_mgr_interface()) &&
           cJSON_AddNumberToObject(eth, "speed_mbps", speed) && cJSON_AddBoolToObject(eth, "full_duplex", duplex) &&
           add_link(wifi, APP_NETWORK_WIFI, s_sta_enabled, associated, wifi_mgr_is_connected(), s_sta_static, s_sta_error, sta_netif()) &&
           cJSON_AddBoolToObject(wifi, "initialized", sta_netif() != NULL) && cJSON_AddBoolToObject(wifi, "link_up", associated) &&
           cJSON_AddBoolToObject(wifi, "has_ip", wifi_mgr_is_connected()) &&
           cJSON_AddBoolToObject(wifi, "scan_available", wifi_mgr_scan_available()) &&
           cJSON_AddBoolToObject(wifi, "provisioning_required", network_service_provisioning_required()) &&
           cJSON_AddStringToObject(wifi, "ssid", station_status ? station.ssid : "") &&
           (station_status ? cJSON_AddNumberToObject(wifi, "rssi_dbm", station.rssi) : cJSON_AddNullToObject(wifi, "rssi_dbm")) &&
           (station_status ? cJSON_AddNumberToObject(wifi, "channel", station.channel) : cJSON_AddNullToObject(wifi, "channel")) &&
           cJSON_AddStringToObject(wifi, "error", esp_err_to_name(s_sta_error)) && ap &&
           cJSON_AddStringToObject(ap, "state",
                                   !APP_NETWORK_AP ? "unsupported"
                                   : active        ? "active"
                                   : s_ap_error    ? "failed"
                                                   : "inactive") &&
           cJSON_AddBoolToObject(ap, "active", active) && cJSON_AddStringToObject(ap, "policy", s_ap_always ? "always" : "auto") &&
           cJSON_AddStringToObject(ap, "ssid", wifi_mgr_get_setup_ap_ssid()) && add_ip(ap, "ip", interface_address(NETWORK_CHANGE_AP)) &&
           cJSON_AddNumberToObject(ap, "channel", channel) && cJSON_AddNumberToObject(ap, "clients", wifi_mgr_ap_clients()) &&
           cJSON_AddStringToObject(ap, "error", esp_err_to_name(s_ap_error)) && network_service_add_trial(network, "apply", destination);
}
