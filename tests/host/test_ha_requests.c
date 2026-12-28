/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ha/ha_client.h"
#include "ha/ha_client_lifecycle.h"
#include "ha/ha_energy_model.h"
#include "ha/ha_energy_prefs.h"
#include "ha/ha_service_request.h"

#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
#define portMAX_DELAY (-1)
#define ESP_LOGW(tag, ...) record_warning(__VA_ARGS__)
#define ESP_LOGI(tag, ...) record_info(__VA_ARGS__)
#define esp_err_to_name(err) "mock error"
#define safe_copy_cstr(dst, len, src) snprintf(dst, len, "%s", src)
#define xSemaphoreGive(m) assert(pthread_mutex_unlock(m) == 0)
static int xSemaphoreTake(pthread_mutex_t *mutex, int ticks)
{
    return (ticks == portMAX_DELAY ? pthread_mutex_lock(mutex) : pthread_mutex_trylock(mutex)) == 0;
}

static char warning[192], last_payload[512];
static int unavailable_logs, energy_events;
static void record_info(const char *format, ...)
{
    if (strstr(format, "HA Energy unavailable"))
        unavailable_logs++;
}
static void record_warning(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(warning, sizeof(warning), format, args);
    va_end(args);
}

static ha_lifecycle_t s_lifecycle;
static bool s_client_started = true;
typedef struct { char *payload; int len; } ha_ws_rx_msg_t;
static ha_ws_rx_msg_t queue;
static _Atomic uint32_t s_rx_drops;
static pthread_mutex_t state_lock = PTHREAD_MUTEX_INITIALIZER, send_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t *s_send_mutex = &send_lock;
static struct
{
    pthread_mutex_t *mutex;
    ha_ws_rx_msg_t *ws_rx_queue;
    ha_requests_t requests;
    int64_t missing_entities_updated_unix_ms;
    uint16_t missing_entities_total, missing_entities_count;
    char missing_entities[HA_DIAGNOSTICS_MISSING_ENTITIES_CAP][APP_MAX_ENTITY_ID_LEN];
    bool authenticated, layout_needs_ha_energy, pending_energy_stats, pending_energy_prefs, light_discovery_inflight;
    bool layout_needs_weather_forecast, retry_weather_from_layout, rest_enabled;
    int64_t next_weather_forecast_retry_unix_ms;
    int64_t aux_http_pressure_until_unix_ms, next_energy_sync_unix_ms, ws_priority_boost_until_unix_ms;
    uint32_t next_message_id, energy_stats_batch_offset, energy_reject_delay_ms;
    ha_energy_snapshot_t energy_staging;
    ha_energy_support_t energy_support;
    uint8_t energy_stat_ref_count;
    ha_energy_stat_ref_t energy_stat_refs[HA_ENERGY_STAT_REF_MAX];
    char weather_ws_req_entity_id[APP_MAX_ENTITY_ID_LEN];
} s_client = {.mutex = &state_lock, .ws_rx_queue = &queue};

#define heap_caps_malloc(size, caps) malloc(size)
#define taskYIELD() assert(false)
static int xQueueSend(ha_ws_rx_msg_t *q, const ha_ws_rx_msg_t *msg, int wait)
{
    assert(wait == 0);
    if (q->payload)
        return 0;
    *q = *msg;
    return pdTRUE;
}

static int xQueueReceive(ha_ws_rx_msg_t *q, ha_ws_rx_msg_t *msg, int wait)
{
    assert(wait == 0);
    if (!q->payload)
        return 0;
    *msg = *q;
    q->payload = NULL;
    return pdTRUE;
}

static int received;
static void ha_client_handle_text_message(const char *text, int len)
{
    assert(len == 4 && !strcmp(text, "pong"));
    received++;
}

static int64_t now = 1000;
static int sends, successes, failures, transport_error;
static bool disconnect_on_retry;
static int64_t ha_client_now_ms(void) { return now; }
static int64_t esp_timer_get_time(void) { return now * 1000; }
static bool ha_auth_state_blocked(void) { return false; }
static bool ha_ws_is_connected(void) { return s_client.authenticated; }
static bool ha_client_format_energy_period_iso(char *start, size_t start_size, char *end, size_t end_size)
{
    snprintf(start, start_size, "2026-01-01T00:00:00Z");
    snprintf(end, end_size, "2026-01-02T00:00:00Z");
    return true;
}
static void ha_client_cancel_requests(void);
static int weather_refreshes;
static void ha_client_queue_weather_priority_sync_from_layout(int64_t now_ms)
{
    assert(pthread_mutex_trylock(&state_lock) == 0);
    xSemaphoreGive(&state_lock);
    assert(now_ms == now);
    weather_refreshes++;
}

static void vTaskDelay(int ms)
{
    now += ms;
    if (disconnect_on_retry)
    {
        ha_client_cancel_requests();
        s_client.authenticated = true;
    }
}

static int ha_ws_send_text(const char *payload)
{
    assert(payload && *payload);
    snprintf(last_payload, sizeof(last_payload), "%s", payload);
    sends++;
    return transport_error;
}

static ha_energy_snapshot_t snapshot;
static uint32_t revision;
#define ha_client_publish_event(type, data) record_energy_event()
static void record_energy_event(void)
{
    assert(pthread_mutex_trylock(&state_lock) == 0);
    xSemaphoreGive(&state_lock);
    energy_events++;
}
void ha_energy_model_update(const ha_energy_snapshot_t *model)
{
    snapshot = *model;
    revision++;
}
void ha_energy_model_reset(void) { ha_energy_model_update(&(ha_energy_snapshot_t){0}); }
bool ha_energy_model_get_snapshot(ha_energy_snapshot_t *out)
{
    *out = snapshot;
    return out->available;
}
uint32_t ha_energy_model_revision(void) { return revision; }

typedef struct { cJSON *body; } httpd_req_t;
#define httpd_resp_set_type(req, type) assert((req) && !strcmp(type, "application/json"))
#define httpd_resp_set_hdr(req, key, value) assert((req) && !strcmp(key, "Cache-Control") && !strcmp(value, "no-store"))
#define httpd_resp_send_500(req) ESP_FAIL
static esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *json)
{
    req->body = cJSON_Parse(json);
    return req->body ? ESP_OK : ESP_FAIL;
}

#include "ha_request_fixture.h"
#include "ha_json_fault.h"

static void diagnostics(bool degraded, int count, const char *failure)
{
    httpd_req_t req = {0};
    assert(api_ha_diagnostics_get_handler(&req) == ESP_OK);
    assert(cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(req.body, "missing_entities")));
    cJSON *health = cJSON_GetObjectItemCaseSensitive(req.body, "requests");
    const cJSON *status = cJSON_GetObjectItemCaseSensitive(health, "degraded");
    assert(cJSON_IsBool(status) && cJSON_IsTrue(status) == degraded);
    assert(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(health, "timeouts")) == count);
    assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(health, "last_failure")), failure));
    const cJSON *age = cJSON_GetObjectItemCaseSensitive(health, "last_success_age_ms");
    if (!ha_client_active() || !s_client.requests.health.last_success_ms)
        assert(cJSON_IsNull(age));
    else
        assert(cJSON_GetNumberValue(age) == now - s_client.requests.health.last_success_ms);
    cJSON_Delete(req.body);
}

static void reply(bool ok, cJSON *payload, void *user)
{
    /* Delivery must occur outside the state lock. A reentrant caller sees the cooldown. */
    assert(pthread_mutex_trylock(&state_lock) == 0);
    xSemaphoreGive(&state_lock);
    assert(user == (void *) 1);
    if (ok)
    {
        assert(cJSON_IsTrue(payload));
        successes++;
    }
    else
    {
        assert(!payload);
        failures++;
    }
}

static void other(bool ok, cJSON *payload, void *user)
{
    (void) ok;
    (void) payload;
    (void) user;
    assert(false);
}

static int send_type(const char *type, uint32_t epoch)
{
    cJSON *command = cJSON_CreateObject();
    assert(cJSON_AddStringToObject(command, "type", type));
    return ha_client_send_command_for_epoch(command, reply, (void *) 1, epoch);
}

static int read_history(void) { return send_type("recorder/statistics_during_period", ha_client_epoch()); }
static void tick(void) { ha_client_service_rx(); }

static void success(uint32_t id)
{
    cJSON *root = cJSON_CreateObject();
    assert(cJSON_AddBoolToObject(root, "result", true));
    ha_client_poll_requests(id, true, root, NULL);
    cJSON_Delete(root);
}

static void drop_and_recover(void)
{
    ha_client_diagnostics_t diag;
    cJSON *ping = cJSON_CreateObject();
    assert(cJSON_AddStringToObject(ping, "type", "ping"));
    for (int i = 1; i <= 100; ++i)
    {
        assert(read_history() == ESP_OK);
        uint32_t old = s_client.requests.pending.id;
        ha_client_enqueue_ws_text("lost", 4);
        ha_client_enqueue_ws_text("pong", 4);
        now += 15001;
        tick();
        ha_client_get_diagnostics(&diag);
        assert(received == i && diag.rx_drops == (unsigned) i && !queue.payload);
        assert(diag.busy_ms == 15001 && diag.last_success_age_ms == (i == 1 ? -1 : 15401));
        assert(read_history() == ESP_ERR_INVALID_STATE);
        assert(ha_client_send_json(ping) == ESP_OK);
        now += 4998;
        tick();
        assert(s_client.requests.pending.id == old);
        now++;
        tick();
        tick();
        assert(!s_client.requests.pending.id && s_client.requests.health.degraded);
        assert(failures == i && ha_client_heavy_gate_is_busy());
        ha_client_get_diagnostics(&diag);
        assert(!diag.busy_ms && diag.requests.degraded && diag.requests.timeouts == (unsigned) i);
        if (i == 1)
            diagnostics(true, 1, "timeout");
        now += 399;
        assert(read_history() == ESP_ERR_INVALID_STATE);
        now++;
        assert(!ha_client_heavy_gate_is_busy() && read_history() == ESP_OK);
        uint32_t fresh = s_client.requests.pending.id;
        success(old);
        assert(old != fresh && s_client.requests.pending.id == fresh);
        success(fresh);
        success(fresh);
        assert(successes == i && failures == i && !s_client.requests.pending.id);
        assert(!s_client.requests.health.degraded && s_client.requests.health.last_success_ms == now);
        now += 400;
    }
    cJSON_Delete(ping);
    assert(sends == 300 && s_client.requests.health.timeouts == 100 && s_client.requests.health.recoveries == 100);
    diagnostics(false, 100, "timeout");
}

static void terminal_races(void)
{
    assert(read_history() == ESP_OK);
    uint32_t id = s_client.requests.pending.id;
    assert(!pthread_mutex_lock(&state_lock));
    ha_client_cancel_pending_response(reply, (void *) 1);
    xSemaphoreGive(&state_lock);
    ha_client_cancel_pending_response(other, (void *) 1);
    ha_client_cancel_pending_response(reply, (void *) 2);
    assert(s_client.requests.pending.id == id);
    assert(!ha_requests_finish(&s_client.requests, ha_client_epoch() + 2, id, HA_RESULT_OK, now).id);
    ha_client_cancel_pending_response(reply, (void *) 1);
    success(id);
    assert(!s_client.requests.pending.id && failures == 100 && successes == 100);

    now += 400;
    assert(read_history() == ESP_OK);
    now += 20000;
    success(s_client.requests.pending.id); /* Cross the deadline during a receive batch. */
    assert(failures == 101 && s_client.requests.health.timeouts == 101);
    now += 400;
    assert(read_history() == ESP_OK);
    now += 20000;
    ha_client_cancel_pending_response(reply, (void *) 1); /* The local waiter expires first. */
    tick();
    assert(failures == 101 && s_client.requests.health.timeouts == 102);

    now += 400;
    assert(read_history() == ESP_OK);
    ha_client_poll_requests(s_client.requests.pending.id, false, NULL, NULL);
    assert(failures == 102 && s_client.requests.health.rejected == 1);
    diagnostics(true, 102, "rejected");
    assert(!strcmp(ha_request_failure_name(s_client.requests.health.last_failure), "rejected"));
    assert(!strcmp(ha_request_kind_name(s_client.requests.health.failed_request), "command"));

    now += 400;
    int before = sends;
    transport_error = ESP_FAIL;
    assert(send_type("call_service", ha_client_epoch()) == ESP_FAIL);
    assert(sends == before + 1 && failures == 103 && s_client.requests.health.send_failures == 1);
    diagnostics(true, 102, "send");
    now += 400;
    disconnect_on_retry = true;
    assert(read_history() == ESP_ERR_INVALID_STATE);
    assert(sends == before + 2 && failures == 104 && !s_client.requests.pending.id);
    disconnect_on_retry = false;
    transport_error = ESP_OK;
}

static void prepare(void) { s_client.authenticated = true; }

static void reconnect(void)
{
    now += 400;
    assert(read_history() == ESP_OK);
    uint32_t id = s_client.requests.pending.id;
    uint32_t epoch = ha_client_epoch();
    ha_lifecycle_set(&s_lifecycle, false);
    ha_lifecycle_apply(&s_lifecycle, ha_client_cancel_requests, prepare);
    assert(failures == 105 && read_history() == ESP_ERR_INVALID_STATE);
    ha_client_diagnostics_t diag;
    ha_client_get_diagnostics(&diag);
    assert(diag.last_success_age_ms == -1 && !diag.requests.timeouts);
    diagnostics(false, 0, "none");
    ha_lifecycle_set(&s_lifecycle, true);
    ha_lifecycle_apply(&s_lifecycle, ha_client_cancel_requests, prepare);
    now += 400;
    assert(send_type("history", epoch) == ESP_ERR_INVALID_STATE);
    assert(read_history() == ESP_OK);
    success(id);
    success(s_client.requests.pending.id);
    assert(failures == 105 && successes == 101);
}

static void preview_energy(void)
{
    httpd_req_t req = {0};
    assert(api_ha_energy_get_handler(&req) == ESP_OK);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(req.body, "available")) == snapshot.available);
    cJSON_Delete(req.body);
}

static uint32_t start_query(ha_request_kind_t kind, const char *type)
{
    assert(ha_client_energy_due_locked(now) == kind);
    ha_request_t req = ha_client_reserve(kind, ha_client_epoch(), NULL, NULL, NULL);
    assert(req.id && ha_client_send_energy_query_ws(req) == ESP_OK);
    cJSON *wire = cJSON_Parse(last_payload);
    assert(cJSON_GetArraySize(wire) == 2 && cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(wire, "id")) == req.id);
    assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(wire, "type")), type));
    cJSON_Delete(wire);
    return req.id;
}

static uint32_t start_preferences(void) { return start_query(HA_REQUEST_ENERGY_PREFS, "energy/get_prefs"); }
static uint32_t start_config(void) { return start_query(HA_REQUEST_ENERGY_CONFIG, "get_config"); }

static void load_preferences(void)
{
    cJSON *root = cJSON_Parse("{\"success\":true,\"result\":{\"energy_sources\":[{\"type\":\"solar\",\"stat_energy_from\":\"sensor.pv\"}]}}");
    assert(ha_client_poll_requests(start_preferences(), true, root, NULL) == HA_REQUEST_ENERGY_PREFS);
    cJSON_Delete(root);
    assert(s_client.pending_energy_stats && s_client.energy_stat_ref_count == 1);
    assert(s_client.next_energy_sync_unix_ms == now + 2000);
    now += 2000;
    ha_request_t stats = ha_client_reserve(HA_REQUEST_ENERGY_STATS, ha_client_epoch(), NULL, NULL, NULL);
    assert(stats.id && ha_client_send_energy_stats_ws(stats) == ESP_OK);
    assert(strstr(last_payload, "sensor.pv"));
    root = cJSON_Parse("{\"success\":true,\"result\":{\"sensor.pv\":[{\"change\":7}]}}");
    preview_energy();
    assert(ha_client_poll_requests(stats.id, true, root, NULL) == HA_REQUEST_ENERGY_STATS);
    preview_energy(); /* A second editor reads as the final statistics reply completes. */
    cJSON_Delete(root);
    assert(!s_client.pending_energy_prefs);
    assert(snapshot.available && snapshot.solar_kwh == 7 && snapshot.updated_unix_ms == now);
    assert(s_client.next_energy_sync_unix_ms == now + 900000 && !s_client.pending_energy_stats);
}

static void statistics_recovery(void)
{
    /* Two valid batches publish once. A broken second batch keeps the last complete reading. */
    const char *prefs = "{\"result\":{\"energy_sources\":[{\"type\":\"solar\",\"stat_energy_from\":\"sensor.pv\"},"
                        "{\"type\":\"grid\",\"stat_energy_from\":\"sensor.in\",\"stat_energy_to\":\"sensor.out\"}]}}";
    const char *result = "{\"result\":{\"sensor.pv\":[{\"change\":12}],\"sensor.in\":[{\"change\":7}],"
                         "\"sensor.out\":[{\"change\":2}]}}";
    uint32_t original = revision;
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        cJSON *root = cJSON_Parse(prefs);
        assert(ha_client_poll_requests(start_preferences(), true, root, NULL) == HA_REQUEST_ENERGY_PREFS);
        cJSON_Delete(root);
        assert(s_client.energy_stat_ref_count == 3);
        for (int batch = 0; batch < 2; ++batch)
        {
            now += batch ? 400 : 2000;
            ha_request_t req = ha_client_reserve(HA_REQUEST_ENERGY_STATS, ha_client_epoch(), NULL, NULL, NULL);
            assert(req.id && ha_client_send_energy_stats_ws(req) == ESP_OK);
            bool invalid = batch && !attempt;
            root = cJSON_Parse(invalid ? "{\"result\":null}" : result);
            ha_request_kind_t kind = ha_client_poll_requests(req.id, true, root, NULL);
            assert(kind == (invalid ? HA_REQUEST_NONE : HA_REQUEST_ENERGY_STATS));
            assert(ha_client_poll_requests(req.id, true, root, NULL) == HA_REQUEST_NONE);
            cJSON_Delete(root);
            if (!batch || invalid)
                assert(revision == original && snapshot.solar_kwh == 7);
        }
        if (!attempt)
        {
            assert(s_client.requests.health.degraded && !s_client.energy_stats_batch_offset);
            assert(!s_client.energy_staging.solar_kwh && s_client.next_energy_sync_unix_ms == now + 60000);
            now += 60000;
        }
    }
    assert(!s_client.requests.health.degraded && revision == original + 1 && snapshot.solar_kwh == 12);
    assert(snapshot.from_grid_kwh == 7 && snapshot.to_grid_kwh == 2 && snapshot.updated_unix_ms == now);
    now += 900000;
}

static void optional_energy(void)
{
    cJSON *absent = cJSON_Parse("{\"success\":true,\"result\":{\"components\":[\"recorder\",\"energy_meter\"]}}");
    cJSON *present = cJSON_Parse("{\"success\":true,\"result\":{\"components\":[\"energy\",\"recorder\"]}}");
    cJSON *unknown = cJSON_Parse("{\"success\":false,\"error\":{\"code\":\"unknown_command\"}}");
    cJSON *missing = cJSON_Parse("{\"success\":false,\"error\":{\"code\":\"not_found\"}}");
    cJSON *empty = cJSON_Parse("{\"success\":true,\"result\":{\"energy_sources\":[]}}");
    assert(absent && present && unknown && missing && empty);
    s_client.requests.health = (ha_request_health_t) {0};
    now += 400;
    assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE);
    warning[0] = '\0';
    const int before = sends;
    preview_energy();
    preview_energy();
    uint32_t id = start_config();
    preview_energy();
    assert(ha_client_poll_requests(id, true, absent, NULL) == HA_REQUEST_ENERGY_CONFIG);
    assert(!snapshot.available && !s_client.pending_energy_prefs && !s_client.pending_energy_stats);
    now += 900000;
    assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE); /* Closed preview. */
    s_client.layout_needs_ha_energy = true;
    for (unsigned i = 0; i < 6; ++i)
    {
        assert(!ha_client_reserve(HA_REQUEST_ENERGY_PREFS, ha_client_epoch(), NULL, NULL, NULL).id);
        id = start_config();
        assert(ha_client_poll_requests(id - 1, true, present, NULL) == HA_REQUEST_NONE);
        assert(ha_client_poll_requests(id, true, absent, NULL) == HA_REQUEST_ENERGY_CONFIG);
        assert(ha_client_poll_requests(id, true, present, NULL) == HA_REQUEST_NONE);
        now += 899999;
        preview_energy();
        assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE);
        now++;
    }
    assert(sends == before + 7 && unavailable_logs == 1 && energy_events == 1 && !warning[0]);
    assert(!s_client.requests.health.rejected && !s_client.requests.pending.id);
    diagnostics(false, 0, "none");

    /* Optional absence must not resolve a failure of a different command. */
    ha_request_t other = ha_client_reserve(HA_REQUEST_COMMAND, ha_client_epoch(), NULL, NULL, NULL);
    assert(other.id && ha_client_poll_requests(other.id, false, unknown, NULL) == HA_REQUEST_COMMAND);
    now += 400;
    assert(ha_client_poll_requests(start_config(), true, absent, NULL) == HA_REQUEST_ENERGY_CONFIG);
    assert(s_client.requests.health.failed_request == HA_REQUEST_COMMAND && !s_client.requests.health.recoveries);
    diagnostics(true, 0, "rejected");
    now += 900000;
    assert(ha_client_poll_requests(start_config(), true, present, NULL) == HA_REQUEST_ENERGY_CONFIG);
    now += 399;
    assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE);
    now++;
    load_preferences();
    assert(!s_client.requests.health.degraded && s_client.requests.health.recoveries == 1);

    /* A server may advertise Energy yet not implement energy/get_prefs. */
    now += 900000;
    const int64_t last_success = s_client.requests.health.last_success_ms;
    for (unsigned i = 0; i < 6; ++i)
    {
        assert(ha_client_poll_requests(start_preferences(), false, unknown, NULL) == HA_REQUEST_ENERGY_PREFS);
        assert(!s_client.energy_stat_ref_count && !snapshot.available && !s_client.pending_energy_stats);
        assert(!s_client.requests.health.degraded && s_client.requests.health.rejected == 1);
        assert(s_client.requests.health.last_success_ms == last_success && !warning[0]);
        now += 899999;
        assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE);
        now++;
    }
    assert(unavailable_logs == 2 && energy_events == 3);
    assert(ha_client_poll_requests(start_preferences(), false, missing, NULL) == HA_REQUEST_ENERGY_PREFS);
    now += 900000;
    assert(ha_client_poll_requests(start_preferences(), true, empty, NULL) == HA_REQUEST_ENERGY_PREFS);
    assert(!s_client.pending_energy_stats && !s_client.requests.health.degraded && !warning[0] && unavailable_logs == 3);
    now += 900000;
    load_preferences();
    assert(energy_events == 5);

    /* An unsupported probe, a timed-out recheck and a denied probe all leave a path to actual readings. */
    now += 900000;
    s_client.energy_support = HA_ENERGY_CHECK;
    assert(ha_client_poll_requests(start_config(), false, unknown, NULL) == HA_REQUEST_ENERGY_CONFIG);
    assert(!s_client.requests.health.degraded && !warning[0]);
    now += 400;
    load_preferences();
    now += 900000;
    s_client.energy_support = HA_ENERGY_CHECK;
    assert(ha_client_poll_requests(start_config(), true, absent, NULL) == HA_REQUEST_ENERGY_CONFIG);
    now += 900000;
    id = start_config();
    now += 20000;
    tick();
    assert(s_client.requests.health.failed_request == HA_REQUEST_ENERGY_CONFIG);
    assert(ha_client_poll_requests(id, true, absent, NULL) == HA_REQUEST_NONE);
    diagnostics(true, 1, "timeout");
    now += 60000;
    load_preferences();
    now += 900000;
    s_client.energy_support = HA_ENERGY_CHECK;
    cJSON *denied = cJSON_Parse("{\"success\":false,\"error\":{\"code\":\"unauthorized\",\"message\":\"private\"}}");
    assert(ha_client_poll_requests(start_config(), false, denied, NULL) == HA_REQUEST_ENERGY_CONFIG);
    assert(s_client.requests.health.degraded && strstr(warning, "code=unauthorized") && !strstr(warning, "private"));
    now += 400;
    load_preferences();
    now += 900000;
    statistics_recovery();
    s_client.layout_needs_ha_energy = false;
    cJSON_Delete(denied);
    cJSON_Delete(empty);
    cJSON_Delete(missing);
    cJSON_Delete(unknown);
    cJSON_Delete(present);
    cJSON_Delete(absent);
    puts("HA optional Energy: 6 checks at 900s, unsupported command, missing sources, health isolation and recovery passed");
}

static void energy_rejections(void)
{
    now += 400;
    assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE);
    preview_energy();
    preview_energy();
    uint32_t id = start_preferences();
    preview_energy();
    assert(!s_client.layout_needs_ha_energy && !s_client.pending_energy_prefs);
    cJSON *error = cJSON_Parse("{\"success\":false,\"error\":{\"code\":\"unauthorized\",\"message\":\"private\"}}");
    assert(ha_client_poll_requests(id, false, error, NULL) == HA_REQUEST_ENERGY_PREFS);
    assert(strstr(warning, "code=unauthorized, backoff=60s") && !strstr(warning, "private"));
    now += 60000;
    assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE); /* The editor closed. */
    snapshot.available = true;
    preview_energy(); /* A new preview can refresh a stale cache. */
    load_preferences();
    assert(!s_client.energy_reject_delay_ms && !s_client.layout_needs_ha_energy);
    now += 900000;
    assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE);

    s_client.layout_needs_ha_energy = true;
    const int seconds[] = {60, 120, 240, 480, 900, 900};
    int before = sends;
    uint32_t rejected = s_client.requests.health.rejected;
    for (size_t i = 0; i < sizeof(seconds) / sizeof(seconds[0]); i++)
    {
        id = start_preferences();
        now += 80;
        assert(ha_client_poll_requests(id, false, error, NULL) == HA_REQUEST_ENERGY_PREFS);
        assert(!s_client.requests.pending.id && s_client.requests.health.rejected == rejected + i + 1);
        assert(s_client.requests.health.failed_request == HA_REQUEST_ENERGY_PREFS);
        assert(ha_client_poll_requests(id, false, error, NULL) == HA_REQUEST_NONE);
        success(id);
        assert(s_client.next_energy_sync_unix_ms == now + seconds[i] * 1000);
        now = s_client.next_energy_sync_unix_ms - 1;
        preview_energy();
        assert(ha_client_energy_due_locked(now) == HA_REQUEST_NONE);
        assert(!ha_client_reserve(HA_REQUEST_ENERGY_PREFS, ha_client_epoch(), NULL, NULL, NULL).id);
        now++;
    }
    assert(sends == before + 6 && !strcmp(warning, "HA energy preferences request failed (code=unauthorized, backoff=900s)"));
    load_preferences();
    assert(!s_client.energy_reject_delay_ms && !s_client.requests.health.degraded);
    now += 900000;
    cJSON_Delete(error);
    error = cJSON_Parse("{\"success\":false,\"error\":{\"code\":\"private\"}}");
    id = start_preferences();
    assert(ha_client_poll_requests(id, false, error, NULL) == HA_REQUEST_ENERGY_PREFS);
    assert(strstr(warning, "code=other, backoff=60s") && !strstr(warning, "private"));
    cJSON_Delete(error);
    now += 400;
    ha_request_t other_request = ha_client_reserve(HA_REQUEST_COMMAND, ha_client_epoch(), NULL, NULL, NULL);
    assert(other_request.id);
    success(other_request.id);
    assert(s_client.energy_reject_delay_ms == 60000);
    now = s_client.next_energy_sync_unix_ms;
    id = start_preferences();
    assert(ha_client_poll_requests(id, false, NULL, NULL) == HA_REQUEST_ENERGY_PREFS);
    assert(strstr(warning, "code=malformed_result, backoff=60s") && !s_client.energy_reject_delay_ms);
    now += 60000;
    puts("HA energy preferences: concurrent preview at final batch, request shape, bounded backoff, redaction and recovery passed");
}

static void energy_weather(void)
{
    s_client.layout_needs_ha_energy = true;
    for (int i = 0; i < 2; i++)
    {
        now += i ? HA_ENERGY_SYNC_RETRY_MS : HA_WS_HEAVY_MIN_GAP_MS;
        s_client.pending_energy_stats = i != 0;
        s_client.energy_stats_batch_offset = 5;
        s_client.energy_staging.solar_kwh = 10;
        ha_request_kind_t kind = i ? HA_REQUEST_ENERGY_STATS : HA_REQUEST_ENERGY_PREFS;
        ha_request_t req = ha_client_reserve(kind, ha_client_epoch(), NULL, NULL, NULL);
        assert(req.id && !s_client.pending_energy_stats);
        now += 20000;
        tick();
        assert(s_client.pending_energy_prefs && s_client.next_energy_sync_unix_ms == now + 60000);
        assert(!s_client.energy_stats_batch_offset && !s_client.energy_staging.solar_kwh);
        success(req.id);
    }
    now += 400;
    s_client.layout_needs_weather_forecast = true;
    assert(ha_client_reserve(HA_REQUEST_WEATHER, ha_client_epoch(), NULL, NULL, "weather.home").id);
    now += 20000;
    tick();
    assert(!s_client.weather_ws_req_entity_id[0] && !s_client.requests.pending.id);
    now += 299999;
    tick();
    assert(!weather_refreshes);
    now++;
    tick();
    tick();
    assert(weather_refreshes == 1);
}

static void *compete(void *arg)
{
    *(int *) arg = read_history();
    return NULL;
}

static void contention(void)
{
    now += 400;
    s_client.aux_http_pressure_until_unix_ms = now + 50;
    assert(read_history() == ESP_ERR_INVALID_STATE);
    now += 50;
    s_client.light_discovery_inflight = true;
    assert(read_history() == ESP_ERR_INVALID_STATE);
    s_client.light_discovery_inflight = false;
    int first, second, before = sends;
    pthread_t a, b;
    /* Start both callers behind the same locked admission point. */
    assert(!pthread_mutex_lock(&state_lock));
    assert(!pthread_create(&a, NULL, compete, &first));
    assert(!pthread_create(&b, NULL, compete, &second));
    xSemaphoreGive(&state_lock);
    assert(!pthread_join(a, NULL) && !pthread_join(b, NULL));
    assert((first == ESP_OK && second == ESP_ERR_INVALID_STATE) || (second == ESP_OK && first == ESP_ERR_INVALID_STATE));
    assert(sends == before + 1);
    success(s_client.requests.pending.id);
    assert(!s_client.requests.pending.id && successes == 102);
}

static esp_err_t send_tracked(ha_request_kind_t kind)
{
    if (kind == HA_REQUEST_COMMAND)
        return ha_client_call_service_with_response("weather", "get_forecasts", "weather.home", "{\"type\":\"hourly\"}", reply, (void *) 1);

    s_client.pending_energy_stats = kind == HA_REQUEST_ENERGY_STATS;
    if (kind == HA_REQUEST_ENERGY_CONFIG)
        s_client.energy_support = HA_ENERGY_CHECK;
    const char *entity = kind == HA_REQUEST_WEATHER ? "weather.home" : NULL;
    ha_request_t req = ha_client_reserve(kind, ha_client_epoch(), NULL, NULL, entity);
    assert(req.id);
    esp_err_t err;
    if (entity)
        err = ha_client_send_weather_daily_forecast_ws(entity, req);
    else if (kind == HA_REQUEST_ENERGY_STATS)
        err = ha_client_send_energy_stats_ws(req);
    else
        err = ha_client_send_energy_query_ws(req);
    if (err != ESP_OK)
        ha_client_request_failed(req);
    return err;
}

static void allocation_failures(ha_request_kind_t kind)
{
    s_client.energy_stat_ref_count = 2;
    strcpy(s_client.energy_stat_refs[0].id, "sensor.grid");
    strcpy(s_client.energy_stat_refs[1].id, "sensor.battery");
    for (int fail_at = 1; ; fail_at++)
    {
        now += HA_WS_HEAVY_MIN_GAP_MS;
        if (ha_client_is_energy_request(kind) && now < s_client.next_energy_sync_unix_ms)
            now = s_client.next_energy_sync_unix_ms;
        int sent = sends, failed = failures, succeeded = successes;
        uint32_t last_id = s_client.next_message_id;
        ha_json_fail_at(fail_at);
        esp_err_t err = send_tracked(kind);
        uint32_t id = s_client.next_message_id;
        if (!ha_json_faulted())
        {
            assert(err == ESP_OK && sends == sent + 1 && s_client.requests.pending.id == id);
            char entity[APP_MAX_ENTITY_ID_LEN];
            cJSON *root = cJSON_Parse(kind == HA_REQUEST_COMMAND ? "{\"result\":true}" :
                                     "{\"result\":{\"components\":[\"energy\"],\"energy_sources\":[]}}");
            assert(root);
            assert(ha_client_poll_requests(id, true, root, entity) == kind);
            cJSON_Delete(root);
            assert(successes == succeeded + (kind == HA_REQUEST_COMMAND) && failures == failed);
            assert(!s_client.requests.pending.id);
            printf("HA %s: recovered after %d allocation failures\n", ha_request_kind_name(kind), fail_at - 1);
            return;
        }
        assert(err != ESP_OK && sends == sent && !s_client.requests.pending.id && !s_client.weather_ws_req_entity_id[0]);
        if (id != last_id)
            success(id); /* A late response cannot deliver a second callback. */
        assert(failures == failed + (kind == HA_REQUEST_COMMAND && id != last_id) && successes == succeeded);
    }
}

int main(void)
{
    ha_lifecycle_set(&s_lifecycle, true);
    ha_lifecycle_apply(&s_lifecycle, ha_client_cancel_requests, prepare);
    drop_and_recover();
    terminal_races();
    reconnect();
    optional_energy();
    energy_rejections();
    energy_weather();
    contention();
    allocation_failures(HA_REQUEST_ENERGY_CONFIG);
    allocation_failures(HA_REQUEST_ENERGY_PREFS);
    allocation_failures(HA_REQUEST_ENERGY_STATS);
    allocation_failures(HA_REQUEST_WEATHER);
    allocation_failures(HA_REQUEST_COMMAND);
    puts("HA requests: 100 drop/recovery cycles, deadlines, ownership, reconnect, energy/weather and concurrency passed");
    return 0;
}
