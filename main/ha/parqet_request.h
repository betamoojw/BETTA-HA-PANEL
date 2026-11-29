/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Asks the Parqet Companion integration for the figures of one interval (WebSocket command parqet/get_performance, see
 * parqet_performance.h) for the parqet_portfolio widget. One request runs at a time over the shared WebSocket helper; the others wait. An
 * answer is kept for five minutes, so several tiles of one portfolio and a page revisit cost one request. All functions run on the LVGL
 * task.
 */
/** @file
 * @brief Schedule Parqet interval requests through the shared WebSocket request gate.
 */
#pragma once

#include "esp_err.h"
#include "ha/parqet_performance.h"

/** @brief Deliver a borrowed performance snapshot valid only during the callback.
 * @note ESP_FAIL denotes a refused command, ESP_ERR_TIMEOUT a missing reply,
 *       and ESP_ERR_INVALID_RESPONSE a reply without figures.
 */
typedef void (*parqet_perf_cb_t)(void *user, esp_err_t status, const parqet_perf_t *perf);

/** @brief Request performance for an integration interval such as `1d` or `ytd`.
 * @note A cached answer invokes cb before return. Only one request per user
 *       and interval waits at a time.
 */
esp_err_t parqet_request_perf(const char *entry_id, const char *portfolio_id, const char *interval, void *user, parqet_perf_cb_t cb);
/** @brief Forget the user's pending callbacks before destroying the borrowed context. */
void parqet_request_cancel(void *user);
