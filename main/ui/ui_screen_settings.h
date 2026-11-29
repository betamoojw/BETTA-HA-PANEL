/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Present native screen settings while handing persistent changes off to the settings service.
 */
#pragma once
#include "lvgl.h"
/** @brief Open screen settings; the active screen owns the overlay and timer.
 * @pre The display lock is held.
 */
void ui_screen_settings_open(void);
lv_obj_t *ui_screen_settings_root(void);
