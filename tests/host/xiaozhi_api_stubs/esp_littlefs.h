/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once
#include <stddef.h>
#include "esp_err.h"
esp_err_t esp_littlefs_info(const char *label, size_t *total, size_t *used);
