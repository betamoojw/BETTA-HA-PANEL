/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Seven daily-consumption bars (Water, Gas, Solar of the Energy page), shared by the history popup and the Energy
 * page's right-hand detail view. The caller owns the body container and the status label.
 */
/** @file
 * @brief Draw daily consumption bars shared by history popups and the Energy detail panel.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"

#include "ha/ha_history_week.h"

typedef struct
{
    lv_obj_t *body;   /* container the bars are drawn into; cleaned on every update */
    lv_obj_t *status; /* one line of text above it: the title, a hint or an error */
    uint32_t color;   /* 0xRRGGBB of the bars */
    bool production;  /* solar yield; otherwise cumulative consumption */
} ui_days_view_t;

/** @brief Replace the view with bars or the message appropriate to an empty or failed result.
 * @pre Call with display ownership; the view's LVGL objects remain caller-owned.
 */
void ui_days_view_show(const ui_days_view_t *view, const ha_history_days_t *result);

/** @brief Copy up to two complete UTF-8 characters of the localized weekday name. */
void ui_days_weekday_short(int wday, char *out, size_t out_len);

#ifdef BETTA_SIMULATOR
/** @return Caller-owned synthetic week with a missing day and an incomplete current day. Free with free(). */
ha_history_days_t *ui_days_view_simulated(bool cubic_metres);
#endif
