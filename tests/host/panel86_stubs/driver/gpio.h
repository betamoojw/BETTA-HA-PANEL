/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
#pragma once
#include "esp_err.h"
#include <stdint.h>
typedef enum { GPIO_NUM_32 = 32, GPIO_NUM_46 = 46, GPIO_NUM_47, GPIO_NUM_48 } gpio_num_t;
enum { GPIO_MODE_OUTPUT = 2 };
/** GPIO fields consumed by the board's relay initialization. */
typedef struct {
    uint64_t pin_bit_mask; /**< Set of physical pins to configure. */
    int mode;              /**< Requested pin direction. */
} gpio_config_t;
esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level);
esp_err_t gpio_config(const gpio_config_t *config);
