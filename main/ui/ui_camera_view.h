/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
/** @file
 * @brief Own LVGL camera feed views and suspend their transports when the views are no longer visible.
 *
 * Use from the LVGL task or while holding the display lock. Network
 * workers never retain pointers to these LVGL objects.
 */
#pragma once
#include "lvgl.h"

/** @brief Create a parent-owned camera feed with its own image buffers.
 * @note Feed work stops on hide, overlays, sleep, and deletion. Dimensions are in pixels.
 */
lv_obj_t *ui_camera_feed_create(lv_obj_t *parent, const char *entity_id, int width, int height);
/** @brief Open the shared full-screen camera view and notify the owner when it closes. */
lv_obj_t *ui_camera_view_open(const char *entity_id, const char *title, void (*closed)(void *), void *user);
