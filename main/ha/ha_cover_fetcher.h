/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Global, single-worker cover-art fetcher.
 *
 * Consumers submit a target size + HA `entity_picture` proxy path and receive
 * an LVGL-ready image buffer (RGB565 for JPEG, RGB565A8 for PNG) plus a
 * derived dominant color via a callback on the LVGL thread. HTTP/TLS traffic
 * always yields to the HA WS client and the heavy-TLS gate
 * (see ha_client_heavy_gate_is_busy()).
 */
/** @file
 * @brief Fetch and decode still images for LVGL within shared transport and memory limits.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C"
{
#endif

typedef struct
{
    lv_image_dsc_t image;  /* LVGL-ready pixel buffer owned by the callback */
    uint32_t dominant_rgb; /* 0xRRGGBB of the most prominent cover color (0 if unavailable) */
    uint32_t source_w;     /* Original source image width before any downscale */
    uint32_t source_h;     /* Original source image height before any downscale */
    bool valid;            /* true if fetch+decode/prepare succeeded      */
} ha_cover_result_t;

/** @brief Receive the result on the LVGL task.
 *
 * The descriptor is borrowed only until return. The callback owns the
 * pixel buffer and must release it with ha_cover_result_release(), or
 * copy the descriptor and release its buffer later.
 */
typedef void (*ha_cover_cb_t)(void *user, const ha_cover_result_t *result);

/* Public API */
esp_err_t ha_cover_fetcher_init(void);

/** @brief Queue a still image, superseding older requests for the same consumer.
 * @param entity_picture Raw HA proxy URL or absolute URL, copied into the request.
 * @param target_w Target width hint in pixels.
 * @param target_h Target height hint in pixels.
 * @param cb Receiver on the LVGL task.
 * @param user Borrowed context; keep it alive until delivery or cancel the request first.
 * @return ESP_OK when queued, not when decoded.
 */
esp_err_t ha_cover_fetcher_request(const char *entity_picture, int target_w, int target_h, ha_cover_cb_t cb, void *user);

/** @brief Mark matching requests cancelled so pending delivery is suppressed.
 * @note Safe from any task, including widget destruction on the LVGL task.
 */
void ha_cover_fetcher_cancel(void *user);
/* On HA disconnect, discard camera URLs queued before the next state refresh. */
void ha_cover_fetcher_cancel_cameras(void);

/** @brief Free the owned pixel buffer and invalidate the descriptor. */
void ha_cover_result_release(ha_cover_result_t *result);

/** @brief Decode baseline JPEG using the same serialized decoder as the still-image worker.
 * @pre Call from a worker without the display lock.
 * @param jpeg Borrowed encoded bytes.
 * @param length Encoded byte count.
 * @param width Target width in pixels.
 * @param height Target height in pixels.
 * @param[out] out Caller-owned descriptor; release the pixel buffer on success.
 * @return True when a frame is available.
 */
bool ha_cover_fetcher_decode_jpeg(const uint8_t *jpeg, size_t length, int width, int height, ha_cover_result_t *out);

#ifdef __cplusplus
}
#endif
