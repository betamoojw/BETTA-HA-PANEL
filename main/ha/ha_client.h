/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Coordinate the Home Assistant session, layout subscriptions, model updates, and request dispatch.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "cJSON.h"

#include "app_config.h"

/** @brief Receive a command result or failure notification.
 *
 * A reply runs on the receive path. A send failure can invoke the callback
 * synchronously in the caller's task. The result tree is borrowed only for
 * the callback. Do not reenter the client or call LVGL without display ownership.
 */
typedef void (*ha_client_response_cb_t)(bool success, cJSON *result_payload, void *user);

typedef struct
{
    const char *ws_url;
    const char *access_token;
    bool rest_enabled;
} ha_client_config_t;

/** @brief Publish saved user intent without waiting for network I/O or the UI lock.
 * On first enable with credentials, the caller also calls ha_client_start().
 * The HA task owns connection teardown and subsequent resumptions.
 */
void ha_client_set_enabled(bool enabled);
bool ha_client_enabled(void);
/** @return True after the HA task has drained the previous session and adopted the current enabled choice. */
bool ha_client_active(void);
/** @return Switch revision. Auxiliary workers must discard results across a change. */
uint32_t ha_client_epoch(void);
esp_err_t ha_client_start(const ha_client_config_t *cfg);
/** @brief Request cooperative suspension. Does not block or delete a running task. */
void ha_client_stop(void);
bool ha_client_is_connected(void);
/** @brief Queue a deliberate reconnect on the HA task; safe for the UI and rate-limited. */
bool ha_client_request_reconnect(void);
bool ha_client_reconnect_available(void);
bool ha_client_is_initial_sync_done(void);
/** @brief Read UI status without waiting for the client mutex.
 * @param[out] connected Current authenticated transport status.
 * @param[out] initial_sync_done Whether the initial layout sync is complete or disabled.
 * @return True when both flags were written; false leaves them untouched.
 */
bool ha_client_try_ui_status(bool *connected, bool *initial_sync_done);
/** @brief Send a service call without waiting for a reply or resending an ambiguous failure. */
esp_err_t ha_client_call_service(const char *domain, const char *service, const char *json_service_data);
/** @brief Request service response data through ha_client_send_command_with_response().
 * @param domain Service domain.
 * @param service Service name within the domain.
 * @param target_entity_id Optional explicit entity target.
 * @param json_service_data Optional service data encoded as a JSON object.
 * @param cb Response receiver; follow the callback's threading and lifetime rules.
 * @param user Borrowed callback context.
 * @return ESP_OK when sent, or an error. Rejection before registration has no callback.
 */
esp_err_t ha_client_call_service_with_response(const char *domain,
                                               const char *service,
                                               const char *target_entity_id,
                                               const char *json_service_data,
                                               ha_client_response_cb_t cb,
                                               void *user);
/** @brief Assign an ID and send a command through the shared heavy-request gate.
 * @param command Command object without an ID. Ownership transfers on every path.
 * @param cb Receiver for a registered response; early rejection does not invoke it.
 * @param user Borrowed callback context, passed through unchanged.
 * @return ESP_OK on send, ESP_ERR_INVALID_STATE when the connection or gate
 *         is unavailable, or an argument, capacity, or transport error.
 */
esp_err_t ha_client_send_command_with_response(cJSON *command, ha_client_response_cb_t cb, void *user);
/** @brief As ha_client_send_command_with_response(), using the epoch captured when work was queued. */
esp_err_t ha_client_send_command_for_epoch(cJSON *command, ha_client_response_cb_t cb, void *user, uint32_t epoch);
/** @brief Remove pending response registrations matching user without invoking them.
 *
 * Cancel before destroying the callback context. This does not wait for a
 * callback already taken for dispatch.
 */
void ha_client_cancel_pending_responses_for_user(void *user);

/* The statistic IDs behind the sources of Home Assistant's Energy dashboard, as the client read them from
 * energy/get_prefs. Empty until the preferences are loaded or when the dashboard has no such source. */
typedef enum
{
    HA_ENERGY_RES_GRID_IMPORT = 0,
    HA_ENERGY_RES_GRID_EXPORT,
    HA_ENERGY_RES_SOLAR,
    HA_ENERGY_RES_BATTERY_DISCHARGE,
    HA_ENERGY_RES_BATTERY_CHARGE,
    HA_ENERGY_RES_GAS,
    HA_ENERGY_RES_WATER,
} ha_energy_resource_t;

size_t ha_client_energy_source_ids(ha_energy_resource_t resource, char ids[][APP_MAX_ENTITY_ID_LEN], size_t max_ids);
esp_err_t ha_client_notify_layout_updated(void);
esp_err_t ha_client_request_energy_refresh(void);
esp_err_t ha_client_get_domain_entities_json(const char *domain, const char *search, bool refresh, uint32_t generation, char **out_json);
/* Areas and floors from the Home Assistant registry only, without an entity discovery (the
 * editor's room import lists the rooms first and then reads one room's entities). */
esp_err_t ha_client_get_room_areas_json(bool refresh, char **out_json);
esp_err_t ha_client_cancel_domain_entities(const char *domain, const char *search, uint32_t generation);

/** @brief Copied endpoint and credentials for internal auxiliary Home Assistant HTTP requests.
 *
 * All fields are NUL-terminated. Do not log or publish this snapshot.
 */
typedef struct
{
    char base_url[256];         /* e.g. "https://1.2.3.4:8443" */
    char host_header[192];      /* e.g. "ha.example.com:8443" when base_url uses an IP */
    char cert_common_name[128]; /* TLS SNI/CN expected by mbedTLS bundle */
    char bearer_token[512];     /* Long-lived access token */
} ha_client_http_ctx_t;

/** @brief Copy the internal HTTP context after client initialization.
 * @return True when an HTTP endpoint could be derived and credentials are not blocked.
 *         Do not use any output fields on failure.
 */
bool ha_client_get_http_context(ha_client_http_ctx_t *out);

/** @brief Reserve a quiet window for auxiliary HTTP traffic, measured in milliseconds.
 *
 * Auxiliary HTTP users such as cover-art fetching need a short quiet window
 * where heavy HA WebSocket work does not immediately consume the same TLS /
 * internal-heap headroom.  This signal is intentionally not part of
 * ha_client_heavy_gate_is_busy() so the auxiliary user does not block itself.
 */
void ha_client_set_aux_http_pressure(bool active, int64_t hold_ms);

/** @return True while a heavy WebSocket request is active or cooling down.
 *
 * Low-priority HTTP consumers defer TLS work while this is true.
 */
bool ha_client_heavy_gate_is_busy(void);

/* Diagnostic snapshot produced by the initial-sync watchdog.  When one or
 * more entities in the current layout don't exist in Home Assistant (e.g.
 * renamed, deleted, typo), the watchdog force-completes the sync after a
 * timeout and records them here for reporting through /api/ha/diagnostics.
 *
 * `names` contains up to `HA_DIAGNOSTICS_MISSING_ENTITIES_CAP` entity IDs
 * (remaining `total - listed` names are dropped).  `updated_unix_ms` is
 * 0 until the watchdog has produced a snapshot at least once.  `total`
 * drops back to 0 once a clean sync completes (user fixed the typo). */
#define HA_DIAGNOSTICS_MISSING_ENTITIES_CAP 16

typedef struct
{
    int64_t updated_unix_ms;
    uint16_t total;  /* Total missing count (may exceed `listed`). */
    uint16_t listed; /* Number of entries actually populated in `names`. */
    char names[HA_DIAGNOSTICS_MISSING_ENTITIES_CAP][APP_MAX_ENTITY_ID_LEN];
} ha_client_diagnostics_t;

/** @brief Copy initial-sync diagnostics under the client mutex; do not hold the display lock. */
void ha_client_get_diagnostics(ha_client_diagnostics_t *out);
