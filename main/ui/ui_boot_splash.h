/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 */
/** @file
 * @brief Manage the startup and provisioning overlay, including progress, status lines, and deferred dismissal.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

/** @return Localized startup text for the interface being initialized. */
const char *ui_boot_splash_network_init_text(bool ethernet);

/** @brief Show the splash, acquiring the display lock with a bounded wait.
 * @param initial_status Optional borrowed line to copy when creating a new splash.
 * @return ESP_OK for a new or already visible splash, or an error if it could not be shown.
 */
esp_err_t ui_boot_splash_show(const char *initial_status);
/** @brief Mark a persistent provisioning screen for the next LVGL timer update. */
void ui_boot_splash_set_setup(void);
/** @brief Copy a nonempty title when the splash is visible and the display lock is available. */
void ui_boot_splash_set_title(const char *title_text);
/** @brief Clear the status history of a visible splash. */
void ui_boot_splash_clear_status(void);
/** @brief Copy a nonempty line into the status history, discarding the oldest line when full. */
void ui_boot_splash_set_status(const char *status_text);
/** @brief Append a localized status line for the connected Ethernet or Wi-Fi upstream. */
void ui_boot_splash_set_network_connected(bool ethernet);
/** @brief Set alignment and horizontal offset in pixels; an invalid width keeps the current width. */
void ui_boot_splash_set_status_layout(bool centered, uint16_t width, int16_t x_offset);
/** @brief Change only the horizontal offset, in pixels. */
void ui_boot_splash_set_status_x_offset(int16_t x_offset);
/** @brief Switch to manual progress, clamped to 100%, without disabling deferred dismissal. */
void ui_boot_splash_set_progress(uint8_t progress_percent);
/* Switches to the setup layout: a QR code for payload with hint below it, between title and status lines; emblem and
 * progress bar are hidden. The payload contains the setup password and is never logged. */
void ui_boot_splash_set_wifi_qr(const char *payload, const char *hint);
/** @brief Request dismissal on the LVGL task, allowing the minimum show time to elapse. */
void ui_boot_splash_request_hide(void);
/** @brief Attempt synchronous dismissal without holding the display lock during the minimum-show wait.
 * @note If the display lock remains busy, dismissal is left to the splash timer.
 */
void ui_boot_splash_hide(void);
