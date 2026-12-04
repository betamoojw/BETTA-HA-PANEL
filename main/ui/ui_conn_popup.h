/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * The top bar opens separate network, Home Assistant and MQTT cards. Each refreshes every two seconds while open.
 * Open cards from the LVGL task. The runtime task collects network diagnostics outside the display lock.
 */
/** @file
 * @brief Present network, Home Assistant, and MQTT diagnostics from top-bar connectivity controls.
 */
#pragma once

#include <stdbool.h>
#if defined(BETTA_PANEL10_CAMERA_DIAG)
#  include "lvgl.h"
bool ui_conn_popup_is_network(const lv_obj_t *overlay);
#endif

/** @brief Sample requested network diagnostics from the runtime task outside the display lock. */
void ui_conn_popup_process_network(void);
void ui_conn_popup_show_network(void);
void ui_conn_popup_show_ha(void);
void ui_conn_popup_show_mqtt(void);
/* Home Assistant state shown in the services card; ui_pages_set_topbar_status() passes it on. */
void ui_conn_popup_set_api_status(bool connected, bool initial_sync_done);
