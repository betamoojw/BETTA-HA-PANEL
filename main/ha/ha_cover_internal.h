/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Private transport and decoder contracts for the cover worker.
 */
#pragma once

#include "ha/ha_cover_fetcher.h"
#include "soc/soc_caps.h"

typedef struct
{
    uint8_t *buf;
    size_t len;
    size_t cap;
    bool truncated;
} cover_http_sink_t;

/** @brief Allocate zeroed request storage, preferring PSRAM. */
void *cover_heap_calloc(size_t count, size_t size);

/** @brief Classify the URL for logging without exposing credentials. */
const char *cover_url_kind(const char *url);

/** @brief Download one image. The caller owns the sink buffer even on failure. */
esp_err_t cover_download(const char *url, cover_http_sink_t *sink, uint32_t epoch);

/** @brief Identify download failures eligible for another attempt. */
bool cover_download_error_is_retryable(esp_err_t err);

/** @brief Check the eight-byte PNG signature. */
bool cover_is_png(const uint8_t *buf, size_t len);

/** @brief Decode a bounded PNG into an owned LVGL image. */
bool cover_decode_png(const uint8_t *png, size_t len, int target_w, int target_h, ha_cover_result_t *out);

/** @brief Strip optional JPEG segments in place and return the resulting length. */
size_t cover_jpeg_sanitize(uint8_t *buf, size_t len);

/** @brief Decode one native JPEG frame while holding the shared decoder lock. */
bool cover_decode_native_jpeg(const uint8_t *jpg, size_t len, int target_w, int target_h, ha_cover_result_t *out);

#if SOC_JPEG_DECODE_SUPPORTED
/** @brief Create the shared P4 decoder before starting the worker. */
esp_err_t cover_jpeg_engine_init(void);

/** @brief Report JPEG frame parameters for decoder diagnostics. */
void cover_log_jpeg_sof(const uint8_t *buf, size_t len);
#endif
