/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 */
/** @file
 * @brief Adapt the ESP WebSocket transport to Home Assistant client events and text sends.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef enum
{
    HA_WS_EVENT_CONNECTED = 0,
    HA_WS_EVENT_DISCONNECTED,
    HA_WS_EVENT_TEXT,
    HA_WS_EVENT_ERROR,
    HA_WS_EVENT_CLOSED,
} ha_ws_event_type_t;

/** @brief One transport event; text can be a fragment of a larger frame. */
typedef struct
{
    ha_ws_event_type_t type;
    const char *data; /**< Borrowed bytes, not necessarily NUL-terminated. */
    int data_len;     /**< Bytes available in this fragment. */
    bool fin;
    uint8_t op_code;
    int payload_len;    /**< Total payload length reported by the transport, in bytes. */
    int payload_offset; /**< Offset of data within that payload, in bytes. */
    esp_err_t tls_esp_err;
    int tls_stack_err;
    int tls_cert_flags;
    int ws_handshake_status_code;
    int sock_errno;
    int close_status_code; /* CLOSED only: 0 without a status, 1006 for an abnormal close. */
} ha_ws_event_t;

/** @brief Process a transport event; neither the event nor its data may be retained. */
typedef void (*ha_ws_event_cb_t)(const ha_ws_event_t *event, void *user_ctx);

typedef struct
{
    const char *uri;
    ha_ws_event_cb_t event_cb;
    void *user_ctx;
    bool (*allowed)(void); /**< Optional admission recheck after DNS resolution. */
} ha_ws_config_t;

/** @brief Start the singleton transport, copying the URI and borrowing the callback context. */
esp_err_t ha_ws_start(const ha_ws_config_t *cfg);
/** @brief Stop and destroy the transport before releasing its callback context. */
void ha_ws_stop(void);
bool ha_ws_is_connected(void);
bool ha_ws_is_running(void);
/** @brief Send borrowed NUL-terminated text with a bounded transport wait.
 * @return ESP_OK when the transport accepts bytes, not confirmation of a server result.
 */
esp_err_t ha_ws_send_text(const char *text);
/** @brief Copy the last resolved host and IPv4 strings without performing a lookup.
 * @return False when either buffer is unusable or the cache has no host/address pair.
 */
bool ha_ws_get_cached_resolved_ipv4(char *host_out, size_t host_out_sz, char *ip_out, size_t ip_out_sz);
