/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the WS4 setup allocations and the existing AP watchdog without a radio. */
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "app_events.h"
#include "esp_heap_caps.h"
#include "util/json_util.h"
#include "util/net_watchdog.h"

static unsigned psram_requests;
static bool fail_psram;

void *heap_caps_malloc(size_t size, unsigned caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    ++psram_requests;
    return fail_psram ? NULL : malloc(size);
}

BaseType_t xQueueSend(QueueHandle_t handle, const void *item, TickType_t wait)
{
    StaticQueue_t *q = handle;
    assert(!wait && q->storage && q->size == sizeof(app_event_t));
    if (q->used == q->length) return pdFALSE;
    memcpy(q->storage + q->used++ * q->size, item, q->size);
    return pdTRUE;
}

BaseType_t xQueueReceive(QueueHandle_t handle, void *item, TickType_t wait)
{
    StaticQueue_t *q = handle;
    if (!q->used || wait) return pdFALSE;
    memcpy(item, q->storage, q->size);
    memmove(q->storage, q->storage + q->size, --q->used * q->size);
    return pdTRUE;
}

int main(void)
{
    json_util_init_psram();
    for (unsigned i = 0; i < 2; ++i) {
        fail_psram = i != 0;
        psram_requests = 0;
        cJSON *root = json_util_parse("{\"wifi\":{\"configured\":false}}");
        assert(root && psram_requests > 1);
        unsigned before = psram_requests;
        char *text = json_util_print_unformatted(root);
        assert(text && !strcmp(text, "{\"wifi\":{\"configured\":false}}") && psram_requests > before);
        free(text);
        cJSON_Delete(root);
    }
    cJSON_InitHooks(NULL);

    assert(app_events_init() == ESP_OK);
    app_event_t event = {.type = EV_HA_CONNECTED}, copy;
    assert(app_events_publish(&event, 0));
    assert(app_events_init() == ESP_OK);
    event.type = EV_HA_DISCONNECTED;
    for (unsigned i = 1; i < APP_EVENT_QUEUE_LENGTH; ++i) assert(app_events_publish(&event, 0));
    assert(!app_events_publish(&event, 0));
    assert(app_events_receive(&copy, 0) && copy.type == EV_HA_CONNECTED);
    assert(app_events_publish(&event, 0));
    for (unsigned i = 0; i < APP_EVENT_QUEUE_LENGTH; ++i)
        assert(app_events_receive(&copy, 0) && copy.type == EV_HA_DISCONNECTED);
    assert(!app_events_receive(&copy, 0));

    net_wd_state_t state;
    net_wd_init(&state);
    net_wd_input_t ap = {.wifi_expected = false, .http = 0};
    assert(net_wd_step(&state, &ap, 36) == NET_WD_OK);
    ap.http = 1;
    assert(net_wd_step(&state, &ap, 70) == NET_WD_OK && state.http_fail_since < 0);
    ap.http = 0;
    assert(net_wd_step(&state, &ap, 100) == NET_WD_OK);
    assert(net_wd_step(&state, &ap, 399) == NET_WD_OK);
    assert(net_wd_step(&state, &ap, 400) == NET_WD_RESTART_HTTP);
    puts("PASS: WS4 setup JSON, PSRAM fallback, event queue and AP watchdog recovery");
    return 0;
}
