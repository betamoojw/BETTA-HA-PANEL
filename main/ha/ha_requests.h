/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Single outstanding large HA WebSocket response. The client mutex protects all transitions.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cJSON.h"

/** @brief Borrowed result, valid only during delivery. A registered send may fail synchronously.
 * Callbacks run outside the client mutex. Do not reenter the client or use LVGL without display ownership.
 */
typedef void (*ha_client_response_cb_t)(bool success, cJSON *result_payload, void *user);

/** @brief Owner of the serialized response slot. */
typedef enum
{
    HA_REQUEST_NONE,         /**< Free slot or no match. */
    HA_REQUEST_COMMAND,      /**< Generic callback registration. */
    HA_REQUEST_WEATHER,      /**< Layout forecast bootstrap. */
    HA_REQUEST_ENERGY_CONFIG, /**< Check loaded components before requesting Energy. */
    HA_REQUEST_ENERGY_PREFS, /**< Configured energy sources. */
    HA_REQUEST_ENERGY_STATS, /**< One batch of statistics. */
} ha_request_kind_t;

/** @brief Terminal outcome used to update diagnostics. */
typedef enum
{
    HA_RESULT_OK,          /**< HA reported success. */
    HA_RESULT_REJECTED,    /**< Result without a positive success flag. */
    HA_RESULT_SEND_FAILED, /**< Serialization or transport failed. */
    HA_RESULT_TIMEOUT,     /**< Deadline elapsed before completion. */
    HA_RESULT_OPTIONAL,    /**< Discovery or optional data unavailable, no change to shared health. */
    HA_RESULT_CANCELLED,   /**< Owner retired or session ended. */
} ha_request_result_t;

/** @brief Detachable registration. The result JSON never lives in this record. */
typedef struct
{
    ha_request_kind_t kind;
    uint32_t id;
    uint32_t epoch;
    ha_client_response_cb_t cb;
    void *user;
} ha_request_t;

/** @brief Request outcomes since HA was enabled. Recovery counts transitions to healthy. */
typedef struct
{
    uint32_t timeouts;
    uint32_t rejected;
    uint32_t send_failures;
    uint32_t recoveries;
    bool degraded;
    ha_request_result_t last_failure;
    ha_request_kind_t failed_request;
    int64_t last_success_ms;
} ha_request_health_t;

/** @brief State protected by the HA client mutex. All times use the monotonic clock. */
typedef struct
{
    ha_request_t pending;
    int64_t started_ms;
    int64_t cooldown_until_ms;
    ha_request_health_t health;
} ha_requests_t;

/** @brief Shared reply budget for the worker and synchronous consumers. */
#define HA_REQUEST_TIMEOUT_MS 20000
/** @brief Leave a gap for the TLS receive path after completion. */
#define HA_WS_HEAVY_MIN_GAP_MS 400

/** @brief Test all admission constraints and reserve before releasing the caller's lock. */
bool ha_requests_begin(ha_requests_t *state, ha_request_t request, int64_t now_ms, bool discovery_busy, int64_t pressure_until_ms);
/** @brief Detach exactly once. Only the winner receives a nonempty request to dispatch after unlocking. */
ha_request_t ha_requests_finish(ha_requests_t *state, uint32_t epoch, uint32_t id, ha_request_result_t result, int64_t now_ms);
/** @brief Called by the existing worker even when no new command is waiting. */
ha_request_t ha_requests_expire(ha_requests_t *state, int64_t now_ms);
/** @brief Remove only the matching consumer's registration, without dispatch. */
void ha_requests_cancel(ha_requests_t *state, ha_client_response_cb_t cb, void *user, int64_t now_ms);
/** @brief Stable request category for diagnostics without entity or user data. */
const char *ha_request_kind_name(ha_request_kind_t kind);
/** @brief Sanitized failure class without the server's error payload. */
const char *ha_request_failure_name(ha_request_result_t result);
