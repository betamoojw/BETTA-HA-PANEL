/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Fetch Recorder history on a worker and deliver a reduced snapshot to the LVGL task.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "ha/ha_history_reduce.h"

/** @brief Receive a Recorder result on the LVGL task.
 *
 * The callback owns the snapshot and releases it with ha_history_snapshot_free().
 * The generation identifies stale responses without a widget pointer.
 */
typedef void (*ha_history_cb_t)(uint32_t generation, ha_history_snapshot_t *snapshot, esp_err_t status);

/** @brief Queue a Recorder request without waiting for space.
 * @param entity_id Entity ID copied into the request.
 * @param numeric Select numeric buckets instead of discrete state events.
 * @param generation Caller-supplied generation returned in the completion.
 * @param callback Receiver on the LVGL task.
 * @return ESP_OK when queued, ESP_ERR_TIMEOUT if full, or an input or allocation error.
 */
esp_err_t ha_history_request(const char *entity_id, bool numeric, uint32_t generation, ha_history_cb_t callback);
/** @brief Request numeric history since local midnight, including 23- and 25-hour days. */
esp_err_t ha_history_request_today(const char *entity_id, uint32_t generation, ha_history_cb_t callback);
void ha_history_snapshot_free(ha_history_snapshot_t *snapshot);
