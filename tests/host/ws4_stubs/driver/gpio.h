/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once
#include "esp_err.h"
enum { GPIO_NUM_16 = 16, GPIO_MODE_INPUT, GPIO_MODE_OUTPUT };
esp_err_t gpio_set_direction(int, int);
esp_err_t gpio_set_level(int, int);
