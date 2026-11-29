/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Manage page and popup animations without snapshots, preserving object lifetime through deferred close.
 *
 * Use only from the UI task or while holding the display lock.
 */
#pragma once
#include "lvgl.h"
#include <stdbool.h>

/** @brief Set whether subsequent transitions animate, without allocating a second display buffer. */
void ui_transition_configure(bool enabled);
void ui_transition_page_enter(lv_obj_t *page);
void ui_transition_finish(void);
void ui_transition_fade_in(lv_obj_t *view);
/** @brief Block pointer input while closing and retain the view until deletion.
 * @note Owner teardown must still delete synchronously before freeing its context.
 */
void ui_transition_close(lv_obj_t *view);
/** @brief Defer deletion even with animations off, so the current event handler may finish. */
void ui_transition_close_async(lv_obj_t *view);
/** @brief Hide a reusable view without deleting it, so fade-in can reopen it. */
void ui_transition_hide(lv_obj_t *view);
bool ui_transition_is_closing(const lv_obj_t *view);
