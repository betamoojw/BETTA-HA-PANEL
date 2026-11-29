/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Persist the active theme selection and custom palettes separately from their UI application.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#include "app_config.h"
#include "ui/theme/theme_palette.h"

#ifdef __cplusplus
extern "C"
{
#endif

#ifndef APP_MAX_CUSTOM_THEMES
#  define APP_MAX_CUSTOM_THEMES 16
#endif

#ifndef APP_THEME_MAX_JSON_LEN
#  define APP_THEME_MAX_JSON_LEN 4096
#endif

/** @brief Ensure the theme directory exists; palette application belongs to the display-owned UI path. */
esp_err_t theme_store_init(void);

/** @brief Persist the active theme ID for the next boot. */
esp_err_t theme_store_set_active_id(const char *id);
/** @brief Read a copy of the persisted theme without accessing LVGL state. */
esp_err_t theme_store_load_active(theme_entry_t *out);

/** @brief Load a custom theme into the caller's entry.
 * @return ESP_ERR_NOT_FOUND for a built-in or missing ID.
 */
esp_err_t theme_store_load_custom(const char *id, theme_entry_t *out_entry);

/** @brief Save or replace a custom theme without changing the active palette.
 * @pre The entry has a nonempty ID that does not collide with a built-in preset.
 */
esp_err_t theme_store_save_custom(const theme_entry_t *entry);

/** @brief Delete a custom theme; built-in presets cannot be removed. */
esp_err_t theme_store_delete_custom(const char *id);

/** @brief Write up to max_ids custom theme identifiers to the caller's array. */
esp_err_t theme_store_list_custom(char (*out_ids)[APP_MAX_THEME_ID_LEN], size_t max_ids, size_t *out_count);

#ifdef __cplusplus
}
#endif
