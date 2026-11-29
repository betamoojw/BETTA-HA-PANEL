/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Never get the panel banned by Home Assistant: HA's http.ban counts every rejected token as a
 * failed login and bans the address after a few. The first rejection from any path (the
 * WebSocket's auth_invalid, an HTTP 401 or 403, a WebSocket handshake 401/403) blocks every
 * further request that carries the token until an explicit reconnect or panel restart. Changed
 * tokens or addresses in Settings take effect on restart. There is no timed retry: each would be one more
 * failed login.
 *
 * One exception: a 401 on POST /api/template while the WebSocket is authenticated means the
 * token works but its user is no administrator. That only turns the template entity discovery
 * off; the rest of the client keeps running.
 *
 * Pure C with no locking: rejection flags are single words written once per transition; retry
 * request/cooldown access is serialized by the caller. A late rejection reader may let one more
 * request through.
 */
/** @file
 * @brief Track credential rejection, discovery permission, and explicit reconnect cooldowns.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    HA_AUTH_OK = 0,
    HA_AUTH_TOKEN_REJECTED, /* auth_invalid or HTTP 401: wrong, expired or revoked token */
    HA_AUTH_FORBIDDEN,      /* HTTP 403: most likely an IP ban in Home Assistant */
} ha_auth_block_t;

/* Back to the start state (boot, and host tests). */
void ha_auth_state_reset(void);
/** @return True when an explicit retry can be requested at monotonic now_ms.
 *
 * The caller serializes retry check, request, take, and begin operations.
 */
bool ha_auth_state_retry_available(int64_t now_ms);
/** @brief Queue a user-requested retry subject to the monotonic cooldown. */
bool ha_auth_state_request_retry(int64_t now_ms);
/** @return Whether a queued retry was consumed; the rejection is not yet cleared. */
bool ha_auth_state_take_retry(void);
/** @brief Clear the old rejection after stopping the previous transport. */
void ha_auth_state_begin_retry(void);
/* The WebSocket's auth_invalid message. True when this blocks the client now (log it once). */
bool ha_auth_state_report_ws_auth_invalid(void);
/** @brief Interpret a Home Assistant HTTP or WebSocket handshake status.
 * @param status Only 401 and 403 can change the rejection state.
 * @param template_request Whether the request used the template discovery endpoint.
 * @param ws_authenticated Whether the same credentials already passed WebSocket authentication.
 * @return True only for a state change. A template 401 during an authenticated
 *         session disables discovery without blocking the token.
 */
bool ha_auth_state_report_http(int status, bool template_request, bool ws_authenticated);
/** @brief Consider an image failure only if that request carried the panel's Home Assistant token.
 * @return True only for a state change. Standalone signed URLs cannot block the panel's credentials.
 */
bool ha_auth_state_report_image_fetch(int status, bool panel_token_sent);
/* True while no request carrying the token may be sent. */
bool ha_auth_state_blocked(void);
ha_auth_block_t ha_auth_state_reason(void);
/* True when the template entity discovery must not be requested (blocked, or not admin). */
bool ha_auth_state_template_disabled(void);
/* Short English id for logs and the device API: "ok", "token_rejected", "forbidden", and
 * "not_admin" while only the template discovery is off. */
const char *ha_auth_state_name(void);
