/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Present one replaceable notification overlay with action, dismissal, and remembered-message handling.
 */
#pragma once

#include <stdbool.h>

#include "app_events.h"

/** @brief Wake the display and create or update the top-layer notification.
 * @pre The caller holds the display lock.
 * @param notification Ownership transfers and the allocation is freed before return.
 */
void ui_notification_popup_show(app_notification_t *notification);

/** @brief Dismiss the overlay if present.
 * @pre The caller holds the display lock.
 */
void ui_notification_popup_dismiss(void);

bool ui_notification_popup_is_active(void);

/** @brief Replay the last remembered notification without a sound or action button.
 * @pre The caller holds the display lock.
 * @return False when there is no remembered notification to replay.
 */
bool ui_notification_popup_show_last(void);
