/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#pragma once
#include <stdint.h>
#define ESP_APP_DESC_MAGIC_WORD 0xabcd5432U
/* Preserve the IDF descriptor offsets when testing actual ESP image prefixes. */
typedef struct {
    uint32_t magic_word, secure_version, reserved[2];
    char version[32], project_name[32];
    uint8_t remaining[176];
} esp_app_desc_t;
const esp_app_desc_t *esp_app_get_description(void);
