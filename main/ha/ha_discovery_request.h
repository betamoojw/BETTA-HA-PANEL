/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Fetch one bounded template discovery page using the HA task's HTTP session.
 */
#pragma once
#include "esp_http_client.h"
#include "cJSON.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct
{
    esp_http_client_handle_t client;
    const char *url, *token, *host, *domain, *search;
    uint16_t offset, page_size;
    esp_err_t (*open)(esp_http_client_handle_t, int, const char *);
    void (*auth_status)(int, bool);
} ha_discovery_request_t;

/** @brief Fetch one bounded template discovery page using the HA task's existing HTTP client.
 * @param request Borrowed request and callbacks, valid for the duration of the synchronous fetch.
 * @param[out] out Required destination for the returned JSON, cleared on entry.
 * @return ESP_OK with caller-owned JSON, or an allocation, HTTP, or response error.
 */
esp_err_t ha_discovery_request_page(const ha_discovery_request_t *request, cJSON **out);
/** @return Zero-initialized memory, preferring PSRAM; on S3 no internal-memory fallback is used. */
void *ha_discovery_calloc(size_t count, size_t size);
