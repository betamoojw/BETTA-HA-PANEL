/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Build layouts, dispatch model updates on the UI task, and reconcile missed revisions.
 */
#pragma once

#include <stdint.h>

/** @brief Resolve condition glyphs consistently in the top bar and weather saver. */
uint32_t ui_runtime_weather_icon_codepoint_for_key(const char *key);

#include "esp_err.h"

/** @brief Initialize UI buffers, base styles, pages, and the periodic refresh timer. */
esp_err_t ui_runtime_init(void);
/** @brief Parse and project a supplied layout before rebuilding the dashboard under the display lock.
 * @param layout_json Borrowed NUL-terminated layout; it is not retained.
 * @return ESP_OK after application, or the parse, allocation, or lock error.
 */
esp_err_t ui_runtime_load_layout(const char *layout_json);
/** @brief Read the saved layout, theme, and settings before acquiring display ownership.
 * @pre Do not hold the display lock across the storage reads.
 */
esp_err_t ui_runtime_reload_layout(void);
/** @brief Start the model/event consumer and enable periodic refresh after initialization. */
esp_err_t ui_runtime_start(void);
