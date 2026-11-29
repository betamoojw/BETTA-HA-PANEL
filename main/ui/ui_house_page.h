/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Arrange generated room cards by floor without retaining the temporary layout definitions.
 */
#pragma once

#include <stdbool.h>

#include "cJSON.h"
#include "lvgl.h"

#include "ui/ui_widget_factory.h"

/** @brief Create a room card under the supplied parent.
 * @note The positioned definition is scratch memory valid only during this callback.
 * @return True if the card was created.
 */
typedef bool (*ui_house_room_cb_t)(const ui_widget_def_t *def, lv_obj_t *parent, void *user);

/** @brief Lay out floor headings and a grid of room cards inside the caller's page.
 * @pre Call with display ownership. Card definitions passed to create_room are temporary.
 */
void ui_house_page_build(const cJSON *page, lv_obj_t *page_container, ui_house_room_cb_t create_room, void *user);
