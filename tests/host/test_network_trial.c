/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <stdlib.h>
typedef struct cJSON cJSON;
#include "net/network_service.h"

typedef enum
{
    TRIAL_IDLE, TRIAL_PENDING, TRIAL_APPLYING, TRIAL_AWAITING, TRIAL_COMMITTING, TRIAL_CONFIRMED, TRIAL_ROLLBACK, TRIAL_ROLLED_BACK, TRIAL_FAILED
} trial_state_t;

static const int64_t APPLY_DELAY_US = 400000;
static trial_state_t s_state;
static network_trial_t s_trial;
static esp_err_t s_trial_error, fail_apply;
static int64_t s_start_at, s_deadline, clock_us;
static bool s_sta_expected, s_eth_enabled, s_ap_always, locked;
static const int s_lock = 1, s_worker = 1;
static uint32_t addresses[3];
static unsigned applied;
static uint32_t live_address;

#define portMAX_DELAY 0
#define ESP_LOGE(...) ((void) 0)
#define xSemaphoreTake(m, t) (assert(m && !locked), locked = true)
#define xSemaphoreGive(m) (assert(m && locked), locked = false)
#define xTaskNotifyGive(t) assert(t)
#define lwip_htonl(n) (n)
static int64_t esp_timer_get_time(void) { return clock_us; }
static uint32_t interface_address(unsigned mask) { return addresses[mask == NETWORK_CHANGE_STA ? 0 : mask == NETWORK_CHANGE_ETH ? 1 : 2]; }
static esp_err_t apply_profiles(const runtime_settings_t *settings, unsigned changes, bool boot)
{
    assert(!boot && !locked && (changes & NETWORK_CHANGE_STA));
    ++applied;
    live_address = settings->wifi_ipv4.address;
    s_sta_expected = settings->wifi_ipv4.enabled;
    if (fail_apply && live_address == 2) return fail_apply;
    return ESP_OK;
}
#include "firmware.inc"

static void prepare(void)
{
    runtime_settings_t *settings = calloc(2, sizeof(*settings));
    assert(settings);
    settings[0].wifi_ipv4 = (ipv4_profile_t){.enabled = true, .static_ip = true, .address = 2};
    settings[1].wifi_ipv4 = (ipv4_profile_t){.enabled = true, .address = 1};
    assert(network_service_prepare((network_trial_t){.settings = settings, .changes = NETWORK_CHANGE_STA, .revision = 7}) == ESP_OK);
}

static void start_candidate(void)
{
    network_service_release(true);
    clock_us += APPLY_DELAY_US;
    network_trial_step(clock_us);
}

int main(void)
{
    network_trial_t confirmation;
    prepare();
    clock_us = 500000;
    network_trial_step(clock_us); /* HTTP has not finished; live state unchanged. */
    assert(!applied && !network_service_confirm(2, &confirmation));
    network_service_release(false);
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
    network_trial_step(clock_us);
    assert(live_address == 1 && s_state == TRIAL_ROLLED_BACK);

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
    network_service_finish(ESP_OK);
    network_trial_step(s_deadline + 1);
    assert(live_address == 2 && s_state == TRIAL_CONFIRMED && !network_service_busy());
    prepare();
    const unsigned before_cancel = applied;
    assert(network_service_cancel());
    network_trial_step(clock_us);
    assert(applied == before_cancel);
}
