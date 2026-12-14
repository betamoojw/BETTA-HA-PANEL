/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WS4_SDA 15
#define WS4_SCL 7

/** Prepare the ST7701 and GT911 before the RGB peripheral takes its pins. */
esp_err_t ws4_control_init(void);

/** Detected wiring revision, or NULL until control initialization succeeds. V2 and V3 share the same wiring. */
const char *ws4_board_revision(void);

/** Hold the latest brightness request until the first synchronous splash refresh. */
bool ws4_defer_backlight(int percent);
/** End the startup hold and return the level to apply through the normal brightness policy. */
int ws4_release_backlight(void);

/** V1-V3 lack hardware PWM. Latch software brightness on the LVGL task. */
int ws4_pixel_percent(void);
void ws4_dim_rgb565(uint16_t *dst, const uint16_t *src, size_t count, unsigned percent);
