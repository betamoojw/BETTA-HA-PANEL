/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
/** @file
 * @brief Publish the latest decoded camera frame without retaining UI objects on the worker.
 */
#pragma once
#include "ha/ha_cover_fetcher.h"

typedef struct ha_camera_stream ha_camera_stream_t;

typedef enum
{
    HA_CAMERA_CONNECTING,
    HA_CAMERA_LIVE,
    HA_CAMERA_WAITING,
    HA_CAMERA_UNSUPPORTED,
    HA_CAMERA_FAILED
} ha_camera_stream_status_t;

/** @brief Start a camera worker and return its consumer reference.
 *
 * At most two workers run. Saved sources use their own credentials, and
 * workers never retain a consumer pointer or touch LVGL. Start, take, and
 * stop may be called with the display lock held.
 *
 * @param entity_id HA camera entity or saved snapshot source identifier.
 * @param width Requested width in pixels.
 * @param height Requested height in pixels.
 * @return A consumer handle to stop, or NULL if the source cannot be started.
 */
ha_camera_stream_t *ha_camera_stream_start(const char *entity_id, int width, int height);
/** @brief Take the latest decoded frame without waiting for the worker.
 *
 * On success the caller owns the frame and releases it with
 * ha_cover_result_release(). A valid call updates status even without a frame.
 */
bool ha_camera_stream_take(ha_camera_stream_t *stream, ha_cover_result_t *out, ha_camera_stream_status_t *status);
/** @brief Cancel the stream and consume the caller's reference without waiting for HTTP to finish. */
void ha_camera_stream_stop(ha_camera_stream_t *stream);
