/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct cJSON cJSON;
#include "net/network_service.h"
#include "../../main/net/wifi_mgr.h"
#include "device_capabilities.h"

typedef enum
{
    TRIAL_IDLE, TRIAL_PENDING, TRIAL_APPLYING, TRIAL_AWAITING, TRIAL_COMMITTING, TRIAL_CONFIRMED, TRIAL_ROLLBACK, TRIAL_ROLLED_BACK, TRIAL_FAILED
} trial_state_t;

typedef enum { PROFILE_BOOT, PROFILE_TRIAL, PROFILE_ROLLBACK, PROFILE_RETRY } profile_mode_t;

static const int64_t APPLY_DELAY_US = 400000;
static trial_state_t s_state;
static network_trial_t s_trial;
static esp_err_t s_trial_error, fail_apply;
static int64_t s_start_at, s_rollback_at, s_deadline, clock_us;
static uint32_t s_response_id, start_reply, cancel_reply;
static bool s_sta_expected, s_eth_enabled, s_ap_always, locked;
static bool cancel_during_apply;
static int64_t apply_time;
static const int s_lock = 1, s_worker = 1;
static uint32_t addresses[3];
static unsigned applied;
static uint32_t live_address, wired_address;
static bool live_ofdm, legacy_ap, reject_ofdm;
static unsigned station_starts, boot_waits;
static esp_err_t s_sta_error;
static int64_t s_ap_retry_at;
static struct {
    const char *ssid, *password, *country, *bssid;
    ipv4_profile_t sta, eth;
} s_config;

#define APP_WIFI_CSI_NATIVE 1
#define CONFIG_APP_ETHERNET_IP101 1
#define APP_NETWORK_AP 1
#define DRIVER_RETRY_US 60000000
#define portMAX_DELAY 0
#define ESP_LOGE(...) ((void) 0)
#define ESP_LOGW(...) ((void) 0)
#define xSemaphoreTake(m, t) (assert(m && !locked), locked = true)
#define xSemaphoreGive(m) (assert(m && locked), locked = false)
#define xTaskNotifyGive(t) assert(t)
#define lwip_htonl(n) (n)
static int64_t esp_timer_get_time(void) { return clock_us; }
static uint32_t interface_address(unsigned mask) { return addresses[mask == NETWORK_CHANGE_STA ? 0 : mask == NETWORK_CHANGE_ETH ? 1 : 2]; }
static bool station_expected(const runtime_settings_t *settings);
static void adopt_profiles(const runtime_settings_t *settings)
{
    assert(!locked);
    ++applied;
    clock_us += apply_time;
    /* The worker loads both profiles, including the unchanged side of a handoff. */
    s_sta_expected = station_expected(settings);
    s_eth_enabled = settings->ethernet_ipv4.enabled;
    s_ap_always = settings->wifi_ap_always;
    s_config.ssid = settings->wifi_ssid;
    s_config.sta = settings->wifi_ipv4;
    s_config.eth = settings->ethernet_ipv4;
}
static esp_err_t eth_mgr_configure(const ipv4_profile_t *profile) { wired_address = profile->address; return ESP_OK; }
static bool eth_mgr_has_ip(void) { return false; }
static esp_err_t eth_mgr_wait_for_ip(unsigned timeout) { assert(timeout); return ESP_OK; }
static bool net_mgr_is_connected(void) { return true; }
static void net_mgr_sync_default_route(void) {}
static esp_err_t configure_ap(bool reconfigure) { (void)reconfigure; return ESP_OK; }
bool wifi_mgr_is_setup_ap_active(void) { return false; }
esp_err_t wifi_mgr_wait_for_ip(uint32_t timeout)
{
    assert(timeout == APP_WIFI_CONNECT_TIMEOUT_MS);
    ++boot_waits;
    return legacy_ap && live_ofdm ? ESP_ERR_TIMEOUT : ESP_OK;
}
esp_err_t wifi_mgr_init(const wifi_mgr_config_t *cfg)
{
    ++station_starts;
    live_address = cfg->ipv4.address;
    live_ofdm = cfg->csi_ofdm;
    if (reject_ofdm && live_ofdm) return ESP_FAIL;
    if (cancel_during_apply)
    {
        cancel_during_apply = false;
        assert(network_service_cancel(&cancel_reply));
    }
    if (fail_apply && live_address == 2) return fail_apply;
    return ESP_OK;
}

/* Run the real settings control handler with a deterministic task switch
 * while it builds the reply. Losing the changed route breaks this socket. */
struct cJSON { bool yes; };
typedef struct { uint32_t destination; int status; } httpd_req_t;
static cJSON json = {true};
static enum { SEND_OK, DISCONNECT, NO_OBJECT, NO_PAYLOAD } fault;
static trial_state_t reply_state;
static int64_t send_time;
static unsigned commits;
static void network_trial_step(int64_t now);
static int cJSON_GetArraySize(const cJSON *j) { assert(j); return 1; }
static bool cJSON_IsTrue(const cJSON *j) { return j && j->yes; }
static void cJSON_Delete(cJSON *j) { (void)j; }
static cJSON *cJSON_CreateObject(void) { return fault == NO_OBJECT ? NULL : &json; }
static char *cJSON_PrintUnformatted(cJSON *j) { assert(j); return fault == NO_PAYLOAD ? NULL : "reply"; }
static void cJSON_free(char *payload) { assert(payload); }
static void set_json_headers(httpd_req_t *req) { assert(req); }
static cJSON *cJSON_AddBoolToObject(cJSON *j, const char *key, bool value)
{
    assert((!strcmp(key, "ok") && value) || (!strcmp(key, "rebooting") && !value));
    return j;
}
bool network_service_add_trial(cJSON *obj, const char *key, uint32_t destination)
{
    assert(obj && !strcmp(key, "network_apply") && !destination && !locked);
    network_trial_step(clock_us);
    reply_state = s_state;
    return true;
}
static esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *response)
{
    assert(response && !locked);
    clock_us += send_time;
    network_trial_step(clock_us);
    if (req->destination == 42 && wired_address != 42)
    {
        fprintf(stderr, "Simulated send error 113: changed Ethernet route lost before cancel response\n");
        req->status = -113;
        return ESP_FAIL;
    }
    if (fault == DISCONNECT) return ESP_FAIL;
    req->status = 200;
    return ESP_OK;
}
static esp_err_t send_json_error(httpd_req_t *req, const char *status, const char *message)
{
    assert(message && !locked);
    req->status = atoi(status);
    return ESP_OK;
}
static esp_err_t httpd_resp_send_500(httpd_req_t *req) { req->status = 500; return ESP_OK; }
static uint32_t management_destination(httpd_req_t *req) { return req->destination; }
static esp_err_t commit_settings(const runtime_settings_t *settings, uint32_t revision, bool reboot, bool toggle, const char *password)
{
    assert(settings && revision == 7 && !reboot && !toggle && !password && !locked);
    ++commits;
    return ESP_OK;
}
static esp_err_t send_commit_result(httpd_req_t *req, esp_err_t err, bool reboot, bool timezone, bool confirmed)
{
    assert(err == ESP_OK && !reboot && !timezone && confirmed);
    req->status = 200;
    return ESP_OK;
}
#include "firmware.inc"

static void prepare(void)
{
    runtime_settings_t *settings = calloc(2, sizeof(*settings));
    assert(settings);
    settings[0].wifi_ipv4 = (ipv4_profile_t){.enabled = true, .static_ip = true, .address = 2};
    settings[1].wifi_ipv4 = (ipv4_profile_t){.enabled = true, .address = 1};
    strcpy(settings[0].wifi_ssid, "fixture");
    strcpy(settings[1].wifi_ssid, "fixture");
    assert(network_service_prepare((network_trial_t){.settings = settings, .changes = NETWORK_CHANGE_STA, .revision = 7},
                                   &start_reply) == ESP_OK);
}

static void start_candidate(void)
{
    network_service_release(start_reply, true);
    clock_us += APPLY_DELAY_US;
    network_trial_step(clock_us);
}

static void test_station_rate_rollback(void)
{
    for (unsigned scenario = 0; scenario < 3; ++scenario)
    {
        prepare();
        legacy_ap = scenario == 1;
        reject_ofdm = scenario == 2;
        const bool fallback = legacy_ap || reject_ofdm;
        station_starts = boot_waits = 0;
        s_trial.settings[1].wifi_csi.enabled = true;
        assert(apply_profiles(&s_trial.settings[1], NETWORK_CHANGE_STA, PROFILE_BOOT) == ESP_OK);
        assert(live_ofdm == !fallback && station_starts == 1U + fallback && boot_waits == 1U + legacy_ap);
        /* A live CSI edit may disagree with the working station rate policy. */
        s_trial.settings[1].wifi_csi.enabled = fallback;
        s_trial.settings[0].wifi_csi.enabled = true;
        start_candidate();
        assert(live_address == 2 && !live_ofdm && s_state == TRIAL_AWAITING);
        clock_us = s_deadline;
        network_trial_step(clock_us);
        assert(s_state == TRIAL_ROLLED_BACK && live_address == 1 && live_ofdm == !fallback);
        assert(station_starts == 3U + fallback && boot_waits == 1U + legacy_ap);
    }
    puts("PASS: station rollback restores pre-trial OFDM or boot fallback without another startup wait");
}

static void test_management_path(void)
{
    device_capabilities_t caps = {.wifi = true, .wifi_ap = true, .ethernet = true};
    runtime_settings_t candidate = {0};
    network_field_error_t error = network_management_error(&candidate, &caps);
    assert(!strcmp(error.code, "no_management_path") && !strcmp(error.field, "ethernet.ipv4.enabled"));
    candidate.wifi_ap_always = true;
    assert(network_management_error(&candidate, &caps).code);
    candidate.wifi_ipv4.enabled = true;
    assert(!strcmp(network_management_error(&candidate, &caps).field, "wifi.ssid"));
    strcpy(candidate.wifi_ssid, "  ");
    assert(network_management_error(&candidate, &caps).code);
    strcpy(candidate.wifi_ssid, "fixture");
    assert(!network_management_error(&candidate, &caps).code);
    candidate.wifi_ipv4.enabled = false;
    candidate.ethernet_ipv4.enabled = true;
    assert(!network_management_error(&candidate, &caps).code);
    caps.ethernet = false;
    assert(!strcmp(network_management_error(&candidate, &caps).field, "wifi.ipv4.enabled"));
    caps.wifi_ap = false;
    assert(!strcmp(network_management_error(&candidate, &caps).field, "wifi.ipv4.enabled"));
    candidate.wifi_ipv4.enabled = true;
    assert(!network_management_error(&candidate, &caps).code);

    /* AP already on. The old Ethernet address cannot confirm a transition to AP-only management. */
    prepare();
    s_trial.settings->wifi_ipv4.enabled = false;
    s_trial.changes = NETWORK_CHANGE_STA | NETWORK_CHANGE_ETH;
    s_trial.settings[0].wifi_ap_always = s_trial.settings[1].wifi_ap_always = true;
    start_candidate();
    addresses[1] = 42;
    addresses[2] = 0;
    assert(!confirmable(42));
    addresses[2] = 77;
    assert(!confirmable(42) && !confirmable(77));
    assert(network_service_cancel(&cancel_reply));
    network_service_release(cancel_reply, false);
    network_trial_step(clock_us);

    /* When dropping Ethernet, only a ready retained station can confirm. */
    prepare();
    s_trial.settings[1].ethernet_ipv4.enabled = true;
    s_trial.settings[1].wifi_ipv4 = s_trial.settings[0].wifi_ipv4;
    s_trial.settings[0].wifi_ap_always = s_trial.settings[1].wifi_ap_always = true;
    s_trial.changes = NETWORK_CHANGE_ETH;
    addresses[0] = 0;
    start_candidate();
    assert(!confirmable(42) && !confirmable(77));
    addresses[0] = 2;
    assert(confirmable(2) && !confirmable(42) && !confirmable(77));
    assert(network_service_cancel(&cancel_reply));
    network_service_release(cancel_reply, false);
    network_trial_step(clock_us);
    assert(!network_service_busy() && !s_trial.settings);

    /* As on the dual-interface panel, try Ethernet alone with a newly enabled AP.
     * An AP address cannot substitute for a missing lease. Do not confirm the trial. */
    prepare();
    s_trial.settings[0].ethernet_ipv4.enabled = s_trial.settings[1].ethernet_ipv4.enabled = true;
    s_trial.settings[0].wifi_ipv4.enabled = false;
    s_trial.settings[0].wifi_ap_always = true;
    s_trial.changes = NETWORK_CHANGE_STA | NETWORK_CHANGE_AP;
    addresses[0] = addresses[1] = 0;
    addresses[2] = 77;
    start_candidate();
    assert(!confirmable(77));
    addresses[1] = 42;
    clock_us = s_deadline - 1;
    assert(confirmable(42));
    network_trial_step(++clock_us);
    assert(s_state == TRIAL_ROLLED_BACK && s_trial_error == ESP_ERR_TIMEOUT);
    assert(s_eth_enabled && s_sta_expected && !s_ap_always && !s_trial.settings);
    puts("PASS: last uplink, blank SSID, both AP policies and dual DHCP rollback at 180 seconds");
}

static void test_trial_and_confirmation(void)
{
    network_trial_t confirmation;
    prepare();
    clock_us = 500000;
    network_trial_step(clock_us); /* HTTP has not finished; live state unchanged. */
    assert(!applied && !network_service_confirm(2, &confirmation));
    network_service_release(start_reply, false);
    assert(!network_service_busy() && !applied);

    prepare();
    start_candidate();
    assert(live_address == 2 && s_state == TRIAL_AWAITING);
    addresses[1] = 42; /* Existing Ethernet cannot confirm a trial of the station. */
    assert(!network_service_confirm(42, &confirmation));
    assert(!network_service_confirm(2, &confirmation)); /* A stored address alone is insufficient. */
    addresses[0] = 1;
    assert(!network_service_confirm(1, &confirmation)); /* A stale address from the former profile does not qualify. */
    addresses[0] = 2;
    addresses[1] = 2;
    assert(!network_service_confirm(2, &confirmation)); /* The local destination no longer identifies one interface. */
    addresses[1] = 42;
    clock_us = s_deadline;
    assert(!network_service_confirm(2, &confirmation));
    assert(!network_service_cancel(&cancel_reply));
    network_trial_step(clock_us);
    assert(live_address == 1 && s_state == TRIAL_ROLLED_BACK && s_trial_error == ESP_ERR_TIMEOUT);

    prepare();
    start_candidate();
    assert(network_service_confirm(2, &confirmation) && confirmation.revision == 7);
    network_service_finish(ESP_FAIL);
    network_trial_step(clock_us);
    assert(live_address == 1 && s_state == TRIAL_ROLLED_BACK);

    prepare();
    fail_apply = ESP_FAIL;
    start_candidate();
    assert(live_address == 1 && s_state == TRIAL_ROLLED_BACK);
    fail_apply = ESP_OK;

    prepare();
    start_candidate();
    assert(network_service_confirm(2, &confirmation));
    assert(!network_service_cancel(&cancel_reply));
    network_service_finish(ESP_OK);
    network_trial_step(s_deadline + 1);
    assert(live_address == 2 && s_state == TRIAL_CONFIRMED && !network_service_busy());
    prepare();
    const unsigned before_cancel = applied;
    assert(network_service_cancel(&cancel_reply));
    network_service_release(start_reply, true);
    network_service_release(cancel_reply, true);
    network_trial_step(clock_us);
    assert(applied == before_cancel && !network_service_busy());
}

static void start_ethernet(void)
{
    live_address = 2;
    runtime_settings_t *settings = calloc(2, sizeof(*settings));
    assert(settings);
    settings[0].wifi_ipv4.enabled = settings[1].wifi_ipv4.enabled = true;
    strcpy(settings[0].wifi_ssid, "fixture");
    strcpy(settings[1].wifi_ssid, "fixture");
    settings[0].ethernet_ipv4 = (ipv4_profile_t){.enabled = true, .static_ip = true, .address = 42};
    settings[1].ethernet_ipv4 = (ipv4_profile_t){.enabled = true};
    assert(network_service_prepare((network_trial_t){.settings = settings, .changes = NETWORK_CHANGE_ETH, .revision = 7},
                                   &start_reply) == ESP_OK);
    start_candidate();
    addresses[0] = 2;
    addresses[1] = 42;
    assert(live_address == 2 && wired_address == 42 && !confirmable(2) && confirmable(42));
}

static void test_cancel_order(void)
{
    start_ethernet();
    const unsigned before = applied;
    httpd_req_t req = {.destination = 42};
    send_time = 7000000; /* Force periodic worker activity during a slow send. */
    assert(handle_network_control(&req, &json, NULL, &json) == ESP_OK && req.status == 200);
    send_time = 0;
    assert(reply_state == TRIAL_ROLLBACK && network_service_busy());
    assert(handle_network_control(&req, &json, NULL, &json) == ESP_OK && req.status == 409);
    assert(handle_network_control(&req, &json, &json, NULL) == ESP_OK && req.status == 409 && !commits);
    clock_us += APPLY_DELAY_US - 1;
    network_trial_step(clock_us);
    assert(wired_address == 42 && applied == before);
    network_trial_step(++clock_us);
    network_trial_step(clock_us);
    assert(wired_address == 0 && live_address == 2 && applied == before + 1);
    assert(s_state == TRIAL_ROLLED_BACK && s_trial_error == ESP_OK && !s_trial.settings);

    start_ethernet();
    req.destination = 2;
    assert(handle_network_control(&req, &json, &json, NULL) == ESP_OK && req.status == 409);
    req.destination = 42;
    assert(handle_network_control(&req, &json, &json, NULL) == ESP_OK && req.status == 200 && commits == 1);
    assert(handle_network_control(&req, &json, NULL, &json) == ESP_OK && req.status == 409);
    assert(s_state == TRIAL_CONFIRMED && !s_trial.settings);
}

static void test_failed_replies(void)
{
    for (fault = DISCONNECT; fault <= NO_PAYLOAD; ++fault)
    {
        prepare();
        httpd_req_t req = {.destination = 2};
        assert(send_network_trial_reply(&req, start_reply) != ESP_OK);
        assert(s_state == TRIAL_FAILED && !s_trial.settings);
        prepare();
        start_candidate();
        assert(handle_network_control(&req, &json, NULL, &json) != ESP_OK);
        assert(req.status == (fault == DISCONNECT ? 0 : 500));
        network_trial_step(clock_us);
        assert(s_state == TRIAL_ROLLED_BACK && !s_trial.settings && live_address == 1);
    }
    fault = SEND_OK;
}

static void test_stalled_and_superseded_replies(void)
{
    prepare();
    cancel_during_apply = true;
    start_candidate();
    assert(s_state == TRIAL_ROLLBACK && !cancel_during_apply && !confirmable(2));
    clock_us += NETWORK_CANCEL_REPLY_SECONDS * 1000000LL - 1;
    network_trial_step(clock_us);
    assert(live_address == 2 && network_service_busy());
    network_trial_step(++clock_us); /* No HTTP completion at all. */
    assert(live_address == 1 && !network_service_busy());
    prepare();
    network_service_release(cancel_reply, false); /* Late completion cannot fail a new trial. */
    assert(s_state == TRIAL_PENDING && !s_start_at);
    start_candidate();
    clock_us = s_deadline - 100;
    assert(network_service_cancel(&cancel_reply));
    network_service_release(cancel_reply, true);
    network_trial_step(clock_us);
    assert(live_address == 2);
    clock_us = s_deadline;
    network_trial_step(clock_us);
    assert(live_address == 1 && !s_trial.settings);
    prepare();
    clock_us = s_deadline;
    network_trial_step(clock_us); /* Initial reply never returned. */
    network_service_release(start_reply, true);
    network_trial_step(clock_us);
    assert(live_address == 1 && s_trial_error == ESP_ERR_TIMEOUT && !network_service_busy());

    prepare();
    const int64_t deadline = s_deadline;
    assert(deadline - clock_us == 180000000LL);
    clock_us = deadline - APPLY_DELAY_US - 1;
    apply_time = 1;
    start_candidate(); /* The deadline passed during the driver call. */
    apply_time = 0;
    assert(live_address == 1 && s_trial_error == ESP_ERR_TIMEOUT && !network_service_busy());
}

int main(void)
{
    test_trial_and_confirmation();
    test_cancel_order();
    test_failed_replies();
    test_stalled_and_superseded_replies();
    test_management_path();
    test_station_rate_rollback();
    puts("PASS: dual-interface reply ordering, arbitration, disconnects, allocation failures and deadlines");
}
