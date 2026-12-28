/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Monotonic deadlines and completion accounting for the serialized heavy request path.
 */
#include "ha/ha_requests.h"

bool ha_requests_begin(ha_requests_t *state, ha_request_t request, int64_t now_ms, bool discovery_busy, int64_t pressure_until_ms)
{
    if (!request.id || state->pending.id || discovery_busy || now_ms < pressure_until_ms || now_ms < state->cooldown_until_ms)
    {
        return false;
    }
    state->pending = request;
    state->started_ms = now_ms;
    return true;
}

ha_request_t ha_requests_finish(ha_requests_t *state, uint32_t epoch, uint32_t id, ha_request_result_t result, int64_t now_ms)
{
    ha_request_t request = state->pending;
    if (!id || request.id != id || request.epoch != epoch)
    {
        return (ha_request_t) {0};
    }

    state->pending = (ha_request_t) {0};
    state->cooldown_until_ms = now_ms + HA_WS_HEAVY_MIN_GAP_MS;
    ha_request_health_t *health = &state->health;
    if (result == HA_RESULT_OK)
    {
        health->last_success_ms = now_ms;
        if (health->degraded)
        {
            health->recoveries++;
        }
        health->degraded = false;
    }
    else if (result != HA_RESULT_CANCELLED && result != HA_RESULT_OPTIONAL)
    {
        health->degraded = true;
        health->failed_request = request.kind;
        health->last_failure = result;
        health->timeouts += result == HA_RESULT_TIMEOUT;
        health->rejected += result == HA_RESULT_REJECTED;
        health->send_failures += result == HA_RESULT_SEND_FAILED;
    }
    return request;
}

static bool expired(const ha_requests_t *state, int64_t now_ms)
{
    return state->pending.id && now_ms - state->started_ms >= HA_REQUEST_TIMEOUT_MS;
}

ha_request_t ha_requests_expire(ha_requests_t *state, int64_t now_ms)
{
    if (!expired(state, now_ms))
    {
        return (ha_request_t) {0};
    }
    return ha_requests_finish(state, state->pending.epoch, state->pending.id, HA_RESULT_TIMEOUT, now_ms);
}

void ha_requests_cancel(ha_requests_t *state, ha_client_response_cb_t cb, void *user, int64_t now_ms)
{
    /* A synchronous waiter can reach the same deadline just before the worker. */
    if (cb && state->pending.cb == cb && state->pending.user == user)
    {
        ha_request_result_t result = expired(state, now_ms) ? HA_RESULT_TIMEOUT : HA_RESULT_CANCELLED;
        ha_requests_finish(state, state->pending.epoch, state->pending.id, result, now_ms);
    }
}

const char *ha_request_kind_name(ha_request_kind_t kind)
{
    switch (kind)
    {
        case HA_REQUEST_COMMAND:
            return "command";
        case HA_REQUEST_WEATHER:
            return "weather";
        case HA_REQUEST_ENERGY_CONFIG:
            return "energy_config";
        case HA_REQUEST_ENERGY_PREFS:
            return "energy_preferences";
        case HA_REQUEST_ENERGY_STATS:
            return "energy_statistics";
        default:
            return "none";
    }
}

const char *ha_request_failure_name(ha_request_result_t result)
{
    switch (result)
    {
        case HA_RESULT_TIMEOUT:
            return "timeout";
        case HA_RESULT_SEND_FAILED:
            return "send";
        case HA_RESULT_REJECTED:
            return "rejected";
        default:
            return "none";
    }
}
