/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Gives graph widgets the Recorder history of their sensor. The History request (ha/ha_history.h) holds one waiting
 * request and a popup can take its place, so this keeps one request outstanding for all widgets, fetches only widgets
 * on a shown page, refreshes every 15 minutes and asks again when an answer is lost (util/history_feed_policy.h).
 * Everything runs on the LVGL task.
 */
/** @file
 * @brief Schedule Recorder requests for visible graph widgets and deliver the results to registered slots.
 */
#pragma once

#include "lvgl.h"

#include "ha/ha_history_reduce.h"

/** @brief Receive the newest history on the LVGL task; the borrowed snapshot expires on return. */
typedef void (*graph_history_feed_cb_t)(void *user, const ha_history_snapshot_t *snapshot);

/** @brief Register a graph for history fetching while its card is visible.
 * @param entity_id Identifier copied into the slot.
 * @param obj Borrowed card used to determine visibility.
 * @param cb Receiver for snapshots on the display-owned path.
 * @param user Context borrowed until unregister.
 * @return An opaque registration, or NULL if registration is unavailable or invalid.
 */
void *graph_history_feed_register(const char *entity_id, lv_obj_t *obj, graph_history_feed_cb_t cb, void *user);
/** @brief Remove the registration before freeing the card or callback context. */
void graph_history_feed_unregister(void *handle);
