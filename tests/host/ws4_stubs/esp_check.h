/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once
#define ESP_RETURN_ON_ERROR(expr, ...) do { esp_err_t rc = (expr); if (rc != ESP_OK) return rc; } while (0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGE(...) ((void)0)
