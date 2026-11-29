/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Schedule Recorder history fetching for visible graph widgets.
 *
 * The shared history queue can replace a pending request, so the widget
 * feed allows one outstanding request and times it out if no answer arrives.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** @brief Number of widget slots the history feed can track. */
#define HISTORY_FEED_MAX 8
/** @brief Minimum time since a successful fetch before refreshing a visible widget, in milliseconds. */
#define HISTORY_FEED_REFRESH_MS (15LL * 60LL * 1000LL)
/** @brief Minimum time since the recorded attempt before retrying, in milliseconds. */
#define HISTORY_FEED_RETRY_MS (30LL * 1000LL)
/** @brief Age in milliseconds at which an unanswered request is released. */
#define HISTORY_FEED_TIMEOUT_MS (45LL * 1000LL)

/** @brief Visibility and request timestamps for one graph slot, in monotonic milliseconds. */
typedef struct
{
    bool used;           /**< This slot is assigned to a history widget. */
    bool visible;        /**< The assigned widget's page is on screen. */
    int64_t last_ok_ms;  /**< Last successful fetch, or zero if none. */
    int64_t last_try_ms; /**< Last attempt, or zero if none. */
} history_feed_slot_t;

/** @brief One outstanding request and the time it started. */
typedef struct
{
    int inflight;              /**< Slot index, or -1 when no request is pending. */
    int64_t inflight_since_ms; /**< Monotonic milliseconds when the outstanding request began. */
} history_feed_state_t;

/** @brief Slot indices for the caller's timeout and scheduling actions. */
typedef struct
{
    int timed_out; /**< Slot whose timeout the caller must record, or -1 for none. */
    int next;      /**< Slot to request now, or -1 if none is due. */
} history_feed_decision_t;

/** @brief Start with no outstanding request. */
void history_feed_state_init(history_feed_state_t *state);
/** @brief Evaluate timeouts and choose the least recently fetched eligible visible slot.
 *
 * Does not modify the slots or state. The caller records any timeout and
 * starts the returned request. Ties in last successful fetch time go to
 * the lower slot index.
 *
 * @param slots Borrowed array of history widget slots.
 * @param count Number of entries in slots.
 * @param state Read-only status of the outstanding request, if any.
 * @param now_ms Current time in the same monotonic milliseconds as the stored timestamps.
 * @return Slot indices for a timeout and the next request, each -1 when absent.
 */
history_feed_decision_t history_feed_decide(const history_feed_slot_t *slots, int count, const history_feed_state_t *state, int64_t now_ms);
