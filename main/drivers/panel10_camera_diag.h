/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** Start the serial writer outside the LVGL refresh path. */
void panel10_diag_init(void);
/** Single UI owner. Hold ambient brightness adjustments only during a trial. */
bool panel10_diag_hold(bool active);
bool panel10_diag_active(void);
/** Task context only. Pass string literals and numeric metadata, never frame contents. */
void panel10_diag_mark(const char *event, int32_t a, int32_t b);
