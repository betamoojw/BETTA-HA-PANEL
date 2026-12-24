/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Coordinate inactivity overlays, backlight states, and transient brightness tests.
 */
#pragma once

#include <stdbool.h>

/** @brief Report activity from any task.
 * @return True while the saver owns the display; wait for its overlay to be removed before raising the backlight.
 */
bool ui_display_protection_note_activity(void);
/* UI task only. Release the saver without switching to full brightness. */
bool ui_display_protection_prepare_alarm(void);
bool ui_display_protection_is_active(void);
/** @return Atomic brightness override in percent, or -1 for normal backlight policy. */
int ui_display_brightness_test_percent(void);

/** @brief Initialize display protection with the display lock held. */
bool ui_display_protection_init(void);
/** @brief Reload display protection under the display lock.
 * @return False when storage was unavailable; the current policy remains in effect.
 */
bool ui_display_protection_reload(void);
/** @brief Refresh an existing overlay after a theme, appearance, font, or language rebuild. */
bool ui_display_protection_refresh_appearance(void);
void ui_display_protection_poll(void);
bool ui_display_protection_is_off(void);
bool ui_display_protection_is_pages(void);
/** @brief Start a temporary brightness test under the display lock.
 * @return False when the test cannot start.
 */
bool ui_display_brightness_test_start(int percent, int kind);
/** @brief Adjust an active test without extending its deadline.
 * @pre The caller holds the display lock.
 * @return False when the test is unavailable or has expired.
 */
bool ui_display_brightness_test_update(int percent);
void ui_display_brightness_test_stop(void);
int ui_display_brightness_test_remaining_seconds(void);
const char *ui_display_brightness_test_kind(void);
