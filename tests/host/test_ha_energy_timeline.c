/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Run one worker pass at a time. Change the registration while the Recorder request is in flight. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "freertos/semphr.h"
#include "ha_json_fault.h"

#if defined(_WIN32) && !defined(gmtime_r)
#define gmtime_r(t, out) (gmtime_s((out), (t)) == 0 ? (out) : NULL)
#endif
static bool fail_task, fail_work;
#define xTaskCreateWithCaps(fn, name, stack, arg, priority, handle, caps) \
    ((void)(fn), fail_task ? pdFALSE : (*(handle) = (void *)1, pdPASS))
#include "ha/ha_energy_timeline.c"

static bool unlocked = true, reply, fail_reply, mutex_live;
static uint32_t epoch = 1;
static unsigned sends, cancels;
static void *late_token;
static const ha_energy_timeline_config_t old_config = {.stat_id = {"sensor.old"}};
static const ha_energy_timeline_config_t new_config = {.stat_id = {"sensor.new"}};
static enum { NORMAL, REPLACE, CHANGE, REPEAT, SILENT, SEND_FAILED, BUSY, SWITCH } action;

int64_t esp_timer_get_time(void) { return 1000000; }
bool ha_client_active(void) { return true; }
uint32_t ha_client_epoch(void) { return epoch; }
bool ha_client_is_connected(void) { return true; }
bool ha_auth_state_blocked(void) { return false; }
void host_log(const char *level, const char *tag, const char *fmt, ...) { (void)level; (void)tag; (void)fmt; }
const char *esp_err_to_name(esp_err_t e) { (void)e; return "test"; }
size_t host_strlcpy(char *dst, const char *src, size_t n) {
    assert(strlen(src) < n);
    strcpy(dst, src);
    return strlen(src);
}
static int live_blocks;
void *heap_caps_calloc(size_t n, size_t size, uint32_t caps) {
    (void)caps;
    if (fail_work && size == sizeof(*s_work)) return NULL;
    void *p = calloc(n, size);
    assert(p);
    live_blocks++;
    return p;
}
void heap_caps_free(void *p) { assert(p && live_blocks > 0); live_blocks--; free(p); }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { assert(!mutex_live); mutex_live = true; return &unlocked; }
SemaphoreHandle_t xSemaphoreCreateBinary(void) { return fail_reply ? NULL : &reply; }
void vSemaphoreDelete(SemaphoreHandle_t sem) { assert(mutex_live && sem == &unlocked); mutex_live = false; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t sem, TickType_t ticks) {
    bool *available = sem;
    if (!*available) {
        assert(sem == &reply && ticks == pdMS_TO_TICKS(HA_REQUEST_TIMEOUT_MS));
        return pdFALSE;
    }
    *available = false;
    return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t sem) {
    bool *available = sem;
    assert(!*available);
    *available = true;
    return pdTRUE;
}
void vTaskDelay(TickType_t ticks) {
    assert(action == BUSY && ticks == ET_GATE_POLL_MS);
    assert(ha_energy_timeline_register("b", &new_config) == ESP_OK);
    action = NORMAL;
}
void ha_client_cancel_pending_response(ha_client_response_cb_t cb, void *user) {
    assert(cb == reply_cb && user == late_token);
    cancels++;
}
esp_err_t ha_client_send_command_for_epoch(cJSON *cmd, ha_client_response_cb_t cb, void *user, uint32_t original) {
    assert(unlocked && original == epoch);
    sends++;
    const char *id = cJSON_GetStringValue(cJSON_GetArrayItem(cJSON_GetObjectItem(cmd, "statistic_ids"), 0));
    assert(id && strcmp(id, s_request_stat_id) == 0);
    assert(cJSON_IsString(cJSON_GetObjectItem(cmd, "type")));
    assert(cJSON_IsString(cJSON_GetObjectItem(cmd, "start_time")));
    assert(cJSON_IsString(cJSON_GetObjectItem(cmd, "end_time")));
    assert(cJSON_IsString(cJSON_GetObjectItem(cmd, "period")));
    assert(cJSON_IsString(cJSON_GetArrayItem(cJSON_GetObjectItem(cmd, "types"), 0)));
    assert(cJSON_IsString(cJSON_GetObjectItem(cJSON_GetObjectItem(cmd, "units"), "energy")));
    cJSON_Delete(cmd);
    switch (action) {
        case REPLACE:
            ha_energy_timeline_unregister("a");
            assert(ha_energy_timeline_register("b", &new_config) == ESP_OK);
            break;
        case CHANGE:
            assert(ha_energy_timeline_register("b", &old_config) == ESP_OK);
            cb(false, NULL, user);
            return ESP_OK;
        case REPEAT:
            assert(ha_energy_timeline_register("b", &old_config) == ESP_OK);
            break;
        case SILENT:
            late_token = user;
            return ESP_OK;
        case SEND_FAILED:
            cb(false, NULL, user);
            return ESP_FAIL;
        case BUSY:
            return ESP_ERR_INVALID_STATE;
        case SWITCH:
            epoch += 2;
            break;
        case NORMAL:
            break;
    }
    if (late_token) {
        cb(false, NULL, late_token);
        assert(!reply);
        late_token = NULL;
    }
    cJSON *result = cJSON_CreateObject(), *point = cJSON_CreateObject();
    cJSON_AddNumberToObject(point, "start", s_work->window_start);
    cJSON_AddNumberToObject(point, "change", strcmp(s_request_stat_id, "sensor.old") == 0 ? 42 : 7);
    cJSON_AddItemToArray(cJSON_AddArrayToObject(result, s_request_stat_id), point);
    cb(true, result, user);
    cJSON_Delete(result);
    return ESP_OK;
}

static void check_fetch(ha_energy_timeline_state_t state, float kwh, int next, unsigned failures) {
    unsigned before = sends;
    fetch_widget(0, epoch);
    assert(unlocked && !reply && sends == before + 1);
    ha_energy_timeline_snapshot_t snap;
    assert(ha_energy_timeline_get("b", &snap));
    assert(snap.state == state && snap.series.kwh[ET_CH_GRID_IMPORT][0] == kwh);
    assert(s_slots[0].next_fetch_s == next && s_slots[0].failures == failures);
}

int main(void) {
    fail_reply = true;
    assert(ha_energy_timeline_register("a", &old_config) == ESP_ERR_NO_MEM);
    assert(!mutex_live && !s_mutex && !s_reply);
    fail_reply = false;
    fail_work = true;
    assert(ha_energy_timeline_register("a", &old_config) == ESP_ERR_NO_MEM);
    assert(!s_work && !s_task && !s_slots[0].used && !live_blocks && unlocked);
    fail_work = false;
    fail_task = true;
    assert(ha_energy_timeline_register("a", &old_config) == ESP_ERR_NO_MEM);
    assert(!s_work && !s_task && !s_slots[0].used && !live_blocks && unlocked);
    fail_task = false;
    assert(ha_energy_timeline_register("a", &old_config) == ESP_OK);
    s_slots[0].ha_epoch = epoch;
    action = SEND_FAILED; /* No JSON allocations in the fake response. */
    for (int nth = 1; ; nth++) {
        ha_json_fail_at(nth);
        fetch_widget(0, epoch);
        assert(unlocked && !reply);
        if (!ha_json_faulted()) {
            assert(sends == 1);
            printf("Energy timeline: %d allocation failures blocked before send\n", nth - 1);
            break;
        }
        assert(!sends);
    }
    action = REPLACE; /* Reusing a slot must not publish the first widget's result. */
    check_fetch(HA_ET_LOADING, 0, 0, 0);
    action = NORMAL;
    check_fetch(HA_ET_READY, 7, 1 + ET_REFRESH_S, 0);
    action = CHANGE; /* Same widget, new source: clear the old data and discard its failure. */
    check_fetch(HA_ET_LOADING, 0, 0, 0);
    action = REPEAT; /* Unchanged registration must accept the reply. */
    check_fetch(HA_ET_READY, 42, 1 + ET_REFRESH_S, 0);
    action = SILENT;
    check_fetch(HA_ET_READY, 42, 1 + ET_RETRY_S, 1);
    assert(cancels == 1);
    action = NORMAL;
    check_fetch(HA_ET_READY, 42, 1 + ET_REFRESH_S, 0);
    action = SEND_FAILED; /* Drain the synchronous callback's wakeup before another send. */
    check_fetch(HA_ET_READY, 42, 1 + ET_RETRY_S, 1);
    action = BUSY; /* Rebinding during gate cooldown cancels the retry. */
    check_fetch(HA_ET_LOADING, 0, 0, 0);
    const ha_energy_timeline_config_t two_channels = {.stat_id = {"sensor.old", "sensor.export"}};
    ha_energy_timeline_unregister("b");
    assert(ha_energy_timeline_register("a", &two_channels) == ESP_OK);
    action = REPLACE; /* The second statistic must not be requested for a superseded binding. */
    check_fetch(HA_ET_LOADING, 0, 0, 0);
    action = SWITCH;
    fetch_widget(0, epoch);
    assert(!reply && s_slots[0].next_fetch_s == 0 && s_slots[0].snap->state == HA_ET_LOADING);
    ha_energy_timeline_unregister("b");
    heap_caps_free(s_slots[0].snap);
    heap_caps_free(s_work);
    assert(!live_blocks);
    puts("Energy timeline: registration changes, stale callbacks, gate retry and HA epoch passed");
    return 0;
}
