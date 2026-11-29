/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Queue alarm panel requests and route bounded replies to their current numeric owner.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cJSON.h"
#include "esp_err.h"

/** @brief Allocate a numeric owner for a UI mailbox without retaining a widget pointer.
 * @pre Call on the serialized UI path.
 * @return A nonzero owner, or zero when no mailbox or worker is available.
 */
uint32_t ha_alarm_panel_open(void);
/** @brief Release the mailbox and discard work or replies that still refer to the owner. */
void ha_alarm_panel_close(uint32_t owner);
/** @brief Invalidate queued work and late replies without undoing an already sent action. */
void ha_alarm_panel_cancel(uint32_t owner);
/** @brief Queue a single worker request for the owner without retrying service actions.
 * @param owner Registered mailbox owner.
 * @param command Command tree; ownership transfers on every path.
 * @param history Whether to reduce the reply as event history.
 * @return ESP_OK when queued or an error when the mailbox or queue is unavailable.
 */
esp_err_t ha_alarm_panel_submit(uint32_t owner, cJSON *command, bool history);
/** @brief Consume a ready or timed-out result; release any returned reply with cJSON_Delete(). */
bool ha_alarm_panel_poll(uint32_t owner, bool *success, bool *history, cJSON **reply);
