/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Synchronized camera settings snapshots and persistence.
 */
#pragma once
#include "camera/camera_config.h"
#include "esp_err.h"
/** @brief Load camera settings at startup without creating or replacing the file.
 *
 * Repeated calls are no-ops once the mutex exists, including after a file-load error.
 *
 * @pre Mount LittleFS and initialize the store before starting camera readers.
 * @return ESP_OK for valid saved settings or a missing file. An invalid or unreadable file reports failure and is retained.
 */
esp_err_t camera_store_init(void);

/** @brief Copy settings, including credentials, under a bounded mutex wait.
 * @param[out] out Caller-owned snapshot; use redacted serialization before exporting it.
 * @return True when a snapshot was copied; false leaves out unchanged.
 */
bool camera_store_get(camera_settings_t *out);

/** @brief Copy built-in settings for runtime use with unsupported policies disabled, without reading flash.
 * @param[out] out Caller-owned snapshot, unchanged if the settings cannot be read.
 * @return True when the local settings were copied.
 */
bool camera_store_local(camera_config_t *out);

/** @brief Look up a saved source by exact ID. A match does not imply that it is enabled.
 * @param id Saved source ID; the built-in camera is not in this list.
 * @param[out] out Caller-owned source snapshot, which can include credentials.
 * @return True on a match. If no match is copied, out is unchanged.
 */
bool camera_store_source(const char *id, camera_source_t *out);
/** @brief Classify a registered camera without copying secrets. Unknown or busy sources fail closed. */
bool camera_store_uses_ha(const char *id);

/** @brief Persist a validated update before publishing the new settings.
 * @pre Call outside the display lock; the operation can wait for storage.
 * @param root Borrowed JSON update.
 * @return ESP_OK on persistence and publication. On failure, live settings and generation are unchanged.
 */
esp_err_t camera_store_update(const cJSON *root);

/** @return Generation of the live settings, advanced on every successful write, even if values are unchanged. */
uint32_t camera_store_generation(void);

/** @brief Read the output policy without blocking the display.
 * @return ESP_OK if enabled, ESP_ERR_TIMEOUT for a busy store, ESP_ERR_INVALID_STATE otherwise.
 */
esp_err_t camera_store_output_status(const char *id);

/** @return True only on a successful, affirmative policy read. */
static inline bool camera_store_output_allowed(const char *id)
{
    return camera_store_output_status(id) == ESP_OK;
}
