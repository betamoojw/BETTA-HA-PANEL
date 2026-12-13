/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once
void trace_test_log(const char *format, ...);
#define ESP_LOGI(tag, ...) trace_test_log(__VA_ARGS__)
#define ESP_LOGW(tag, ...) trace_test_log(__VA_ARGS__)
