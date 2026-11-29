/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Persist graph history by widget identity and prune it only for a valid saved layout.
 */
#pragma once
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "cJSON.h"
/** @brief Fill a NUL-terminated history name component, replacing non-filename characters. */
void graph_history_store_id(const char *id, char *out, size_t capacity);
/** @brief Remove history files no longer referenced by the saved layout.
 * @pre Hold flash_gate. Supply a successfully parsed saved layout.
 * @return ESP_OK on success or when the directory is absent.
 */
esp_err_t graph_history_store_cleanup(const char *directory, const cJSON *layout);
/** @brief Atomically save a still-referenced graph history within the filesystem quota.
 * @pre Hold flash_gate; filesystem capacity and usage are expressed in bytes.
 * @return ESP_ERR_NOT_FOUND for a stale path, ESP_ERR_NO_MEM for a storage quota failure,
 *         ESP_OK when committed, or the input or I/O error.
 */
esp_err_t graph_history_store_save(const char *directory, const char *path, const cJSON *layout, const void *data, size_t length,
                                   size_t fs_total, size_t fs_used);

/** @brief Request cleanup without blocking, including when the saved layout contains no graphs. */
void w_graph_request_history_cleanup(void);
