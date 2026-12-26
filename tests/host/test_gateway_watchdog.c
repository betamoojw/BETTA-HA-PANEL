/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the stock non-CSI watchdog branch with an asynchronous ping double. */
#include <assert.h>
#include <stdio.h>
#include "esp_err.h"
#include "net/wifi_csi.h"
#include "util/net_watchdog.h"

_Static_assert(!APP_WIFI_CSI, "The stock adapter must use the IDF ping session");

typedef void *esp_ping_handle_t;
typedef struct {
    unsigned count, interval_ms, timeout_ms, data_size, task_stack_size;
    uint32_t target_addr;
} esp_ping_config_t;
typedef struct {
    void (*on_ping_success)(esp_ping_handle_t, void *);
    void (*on_ping_end)(esp_ping_handle_t, void *);
} esp_ping_callbacks_t;
#define ESP_PING_DEFAULT_CONFIG() {0}
#define ip_addr_set_ip4_u32(addr, ip) (*(addr) = (ip))
#define pdMS_TO_TICKS(ms) (ms)

static esp_ping_callbacks_t events;
static unsigned elapsed, starts, releases;
static bool have_route, fail_create, running, answer, stalled;

static bool net_mgr_get_gateway(uint32_t *address)
{
    *address = 42;
    return have_route;
}

static esp_err_t esp_ping_new_session(const esp_ping_config_t *config, const esp_ping_callbacks_t *callbacks,
                                      esp_ping_handle_t *session)
{
    assert(have_route && !running && starts == releases && config->target_addr == 42);
    assert(config->count == 2 && config->interval_ms == 500 && config->timeout_ms == 2000);
    assert(config->data_size == 16 && config->task_stack_size == 3072);
    if (fail_create) return ESP_FAIL;
    events = *callbacks;
    *session = &events;
    return ESP_OK;
}

static esp_err_t esp_ping_start(esp_ping_handle_t session)
{
    assert(session == &events && !running);
    running = true;
    elapsed = 0;
    ++starts;
    return ESP_OK;
}

static void vTaskDelay(unsigned ms)
{
    assert(running && ms == 100);
    elapsed += ms;
    assert(elapsed <= 10000);
    if (answer && elapsed == 100) events.on_ping_success(&events, NULL);
    if (!stalled && elapsed == 500) events.on_ping_end(&events, NULL);
}

static esp_err_t esp_ping_stop(esp_ping_handle_t session)
{
    assert(session == &events && running);
    running = false;
    return ESP_OK;
}

static esp_err_t esp_ping_delete_session(esp_ping_handle_t session)
{
    assert(session == &events && !running && starts == releases + 1);
    ++releases;
    return ESP_OK;
}

#include "gateway_watchdog.inc"

int main(void)
{
    ping_gateway();
    assert(s_ping_result == -1 && !starts);
    have_route = fail_create = true;
    ping_gateway();
    assert(s_ping_result == -1 && !starts);

    fail_create = false;
    ping_gateway();
    assert(s_ping_result == 0 && !s_ping_ever_ok && elapsed == 500);
    answer = true;
    ping_gateway();
    assert(s_ping_result == 1 && s_ping_ever_ok && elapsed == 500);
    answer = false;
    stalled = true;
    ping_gateway();
    assert(s_ping_result == 0 && s_ping_ever_ok && elapsed == 10000);
    stalled = false;
    answer = true;
    ping_gateway();
    assert(s_ping_result == 1 && elapsed == 500 && releases == 4 && !running);
    assert(s_last_ping_s < 0 && s_last_decision == NET_WD_OK && s_http_result == -1);
    puts("Stock gateway watchdog session cleanup, timeout and recovery passed");
    return 0;
}
