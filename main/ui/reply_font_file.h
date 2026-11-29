/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Open the installed reply font through a private, read-only LVGL file drive.
 */
#pragma once
#include "lvgl.h"
bool ui_reply_font_available(void);
lv_font_t *ui_reply_font_create(int px);
