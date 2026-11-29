/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Reuse the HA task's HTTP handle and reclaim idle transport allocations on constrained boards.
 */
#pragma once
#include "esp_http_client.h"
#include <stdbool.h>
#include <stdint.h>

/** @brief HA-task-owned HTTP session; public HTTP/API callbacks do not release it. */
typedef struct
{
    esp_http_client_handle_t handle;
    char base_url[256];
    char cert_common_name[128];
    int64_t idle_since_ms;
    bool idle;
} ha_http_session_t;

/** @brief Reuse a matching HTTP handle or replace it for the supplied endpoint.
 * @pre Input strings must not alias the session's endpoint storage.
 * @return ESP_OK with a handle, or an invalid input, size, or allocation error.
 */
esp_err_t ha_http_session_ensure(ha_http_session_t *session, const char *base_url, const char *cert_common_name);
/** @brief Release the SDK handle and clear the session.
 * @pre No HTTP work uses the handle. External teardown must stop the owner first.
 */
void ha_http_session_reset(ha_http_session_t *session, const char *reason);
/** @brief On S3, release an idle handle under memory pressure or after its idle timeout.
 * @pre Only the HA task calls this at a loop boundary, after synchronous requests return.
 * @param session Shared HTTP session.
 * @param now_ms Current monotonic time in milliseconds.
 * @note P4 keeps its reuse policy; this call has no effect there.
 */
void ha_http_session_idle(ha_http_session_t *session, int64_t now_ms);
