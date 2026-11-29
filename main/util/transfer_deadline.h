/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Shared idle and total deadlines for bounded transfers.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/** @brief Transfer start and last progress with limits in monotonic milliseconds. */
typedef struct
{
    int64_t started_ms, progress_ms;
    uint32_t idle_ms, total_ms;
} transfer_deadline_t;

/** @var transfer_deadline_t::started_ms
 * @brief Monotonic initialization timestamp, unchanged by later progress.
 */
/** @var transfer_deadline_t::progress_ms
 * @brief Monotonic timestamp of the most recent progress, initially started_ms.
 */
/** @var transfer_deadline_t::idle_ms
 * @brief Maximum time in milliseconds from the last progress.
 */
/** @var transfer_deadline_t::total_ms
 * @brief Maximum time in milliseconds from the original start.
 */

/** @brief Start the idle and total timers together.
 * @param[out] d Deadline state to initialize.
 * @param now_ms Monotonic timestamp in milliseconds, using the same clock as later calls.
 * @param idle_ms Maximum gap without progress, in milliseconds.
 * @param total_ms Maximum duration from the initial start, in milliseconds.
 * @note A zero duration expires immediately; it does not disable that timer.
 */
void transfer_deadline_init(transfer_deadline_t *d, int64_t now_ms, uint32_t idle_ms, uint32_t total_ms);
/** @return True when the idle or total elapsed time has reached its limit. */
bool transfer_deadline_expired(const transfer_deadline_t *d, int64_t now_ms);
/** @brief Refresh the idle timer without extending the total deadline. */
void transfer_deadline_progress(transfer_deadline_t *d, int64_t now_ms);
