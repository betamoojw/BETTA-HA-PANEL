/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Control row of the room card (layout option "room_controls"): one control per device type for all entities of that type on the
 * card -- lights and switches as a tap-to-toggle pill, covers as a status pill with an up and a down button. The row sits at the
 * bottom of the card, only when the card has the room for it; decisions are in util/room_extra.c (host tested).
 */
/** @file
 * @brief Group room actions by device type and choose services from current usable members.
 */
#pragma once

#include <stdbool.h>

#include "lvgl.h"

#include "app_config.h"

typedef struct room_controls room_controls_t;

/** @brief Build a row for the lights, switches, and covers among the supplied entities.
 * @return Row handle, or NULL if there are no applicable entities or it cannot be created.
 */
room_controls_t *room_controls_create(lv_obj_t *card, const char ids[][APP_MAX_ENTITY_ID_LEN], int count);
void room_controls_destroy(room_controls_t *controls);
/** @brief Read current member states before updating labels, colors, and availability. */
void room_controls_refresh(room_controls_t *controls);
/** @brief Place the row relative to its bottom edge using the card's available dimensions.
 * @return Height used in pixels, or zero when the row is hidden because it does not fit.
 */
lv_coord_t room_controls_layout(room_controls_t *controls, lv_coord_t card_w, lv_coord_t pad, lv_coord_t bottom_y, lv_coord_t max_h);
bool room_controls_has_lights(const room_controls_t *controls);
bool room_controls_has_covers(const room_controls_t *controls);
bool room_controls_shown(const room_controls_t *controls);
