/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * The top bar opens separate network, Home Assistant, MQTT and KNX cards. Each refreshes every two seconds while open.
 * Open cards from the LVGL task. The runtime task collects network diagnostics outside the display lock.
 */
/** @file
 * @brief Present network, HA, MQTT and KNX diagnostics from top-bar controls.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** @brief Sample requested network diagnostics from the runtime task outside the display lock. */
void ui_conn_popup_process_network(void);
void ui_conn_popup_show_network(void);
void ui_conn_popup_show_ha(void);
/** @brief Close a service card left open across a change of its enable preference. */
void ui_conn_popup_dismiss_stale(void);
/** @brief Show the KNX card if the pressed chip still belongs to the enabled session. */
void ui_conn_popup_show_knx(uint32_t session);
void ui_conn_popup_show_mqtt(void);
/* Home Assistant state shown in the services card; ui_pages_set_topbar_status() passes it on. */
void ui_conn_popup_set_api_status(bool connected, bool initial_sync_done);
