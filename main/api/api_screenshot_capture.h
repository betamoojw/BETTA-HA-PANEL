/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Shared banded screenshot buffer and capture interface.
 */
#pragma once

#include "lvgl.h"

#include <stdbool.h>
#include <stddef.h>
#define SCREENSHOT_BAND_ROWS     32U                                               /**< Maximum rows per captured band. */
#define SCREENSHOT_MAX_DIMENSION 4096U                                             /**< Maximum capture width or height, in pixels. */
#define SCREENSHOT_MAX_BANDS     (SCREENSHOT_MAX_DIMENSION / SCREENSHOT_BAND_ROWS) /**< Frame band pointer capacity. */

/** @brief Owned PSRAM bands containing a lossless BGR888 frame. */
typedef struct
{
    uint32_t width,                       /**< Captured width in pixels. */
        height,                           /**< Captured height in pixels. */
        count,                            /**< Number of bands in a successful frame. */
        band_rows;                        /**< Standard band height of this frame. */
    uint8_t *bands[SCREENSHOT_MAX_BANDS]; /**< Top-to-bottom bands; the final band can be short. */
    struct screenshot_packed *packed;     /**< Optional compact storage and one aligned decode buffer. */
} screenshot_frame_t;

/** @brief Storage policy for a single capture attempt. */
typedef enum
{
    SCREENSHOT_RAW,     /**< BMP streams immutable rows directly. */
    SCREENSHOT_AUTO,    /**< Pack under memory pressure when LZ4 is available. */
    SCREENSHOT_COMPACT, /**< JPEG allocation retry using smaller, packed MCU-aligned bands. */
} screenshot_mode_t;

/** @brief Only allocation failures permit a compact retry. */
typedef enum
{
    SCREENSHOT_OK,
    SCREENSHOT_BUSY,
    SCREENSHOT_NO_MEMORY,
    SCREENSHOT_FAILED,
} screenshot_result_t;

/** @brief Capture an immutable BGR888 frame in separate PSRAM bands.
 * @param format Format label used in capture diagnostics.
 * @param[out] frame Destination frame; release a successful capture with screenshot_frame_free().
 * @param mode Storage policy. Compact requires internal LZ4.
 * @return SCREENSHOT_OK for a complete frame. Failures release all partial allocations.
 */
screenshot_result_t api_screenshot_capture(const char *format, screenshot_frame_t *frame, screenshot_mode_t mode);
/** @return Borrowed aligned BGR888 band until the next read or release, or NULL on unpack failure.
 * @pre The caller supplies a captured frame and a band index below its count.
 */
const uint8_t *screenshot_frame_band(const screenshot_frame_t *frame, uint32_t index);
/** @brief Release the frame's owned bands. */
void screenshot_frame_free(screenshot_frame_t *frame);
