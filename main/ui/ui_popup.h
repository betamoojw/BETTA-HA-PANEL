/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Create themed native dialog surfaces and readable labels with shared close-button geometry.
 */
#pragma once

#include "lvgl.h"
#include "ui/theme/ui_typography.h"

/** @brief Create an opaque parent-owned dialog card with readable inherited text.
 * @pre Call with display ownership.
 * @note The caller supplies size, position, padding, and scrolling policy.
 */
lv_obj_t *ui_popup_card_create(lv_obj_t *parent);
#ifdef BETTA_SIMULATOR
/* Simulator-only marker for the native popup contract audit. */
#  define UI_POPUP_CARD_FLAG_INDEX 3
#endif

typedef enum
{
    UI_POPUP_LABEL_TITLE,
    UI_POPUP_LABEL_BODY,
    UI_POPUP_LABEL_CAPTION,
    UI_POPUP_LABEL_HINT,
    UI_POPUP_LABEL_VALUE,
} ui_popup_label_role_t;

/** @brief Create a label whose semantic role sets both font and color.
 *
 * The dialog supplies position and width. Warnings and accent values may
 * override the text color explicitly.
 */
lv_obj_t *ui_popup_label_create(lv_obj_t *parent, const char *text, ui_popup_label_role_t role);

/* Visual size of a popup's close button and the invisible margin that widens its touch target. */
#define UI_POPUP_CLOSE_SIZE        52
#define UI_POPUP_CLOSE_EXTRA_TOUCH 10

/** @brief Create the standard round close button, with extra touch area beyond its visual bounds.
 * @param parent Parent card that owns the button.
 * @param bg Surface color before applying the style.
 * @param cb Click handler provided by the caller.
 * @param user_data Borrowed context passed through to the click handler.
 * @return The parent-owned button for the caller to align.
 */
lv_obj_t *ui_popup_close_button(lv_obj_t *parent, lv_color_t bg, lv_event_cb_t cb, void *user_data);

/** @brief Apply the shared contrast frame and inherited text color to an existing dialog.
 * @pre Apply any other card border settings first. New dialogs use ui_popup_card_create().
 */
void ui_popup_style_frame(lv_obj_t *card);
