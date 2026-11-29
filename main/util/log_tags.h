/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 */
/** @file
 * @brief Shared subsystem tags used by firmware log producers.
 */
#pragma once

/** @brief Application startup, reboot history and crash summaries. */
#define TAG_APP "app"
/** @brief Wi-Fi setup, connection changes and network watchdog messages. */
#define TAG_WIFI "wifi_mgr"
/** @brief Clock synchronization and timezone setup. */
#define TAG_TIME "time_sync"
/** @brief HTTP server lifecycle and request diagnostics. */
#define TAG_HTTP "http_server"
/** @brief Loading, storing and applying layout data. */
#define TAG_LAYOUT "layout"
/** @brief Home Assistant client and connection lifecycle. */
#define TAG_HA_CLIENT "ha_client"
/** @brief Home Assistant WebSocket transport diagnostics. */
#define TAG_HA_WS "ha_ws"
/** @brief Home Assistant entity model and state cache. */
#define TAG_HA_MODEL "ha_model"
/** @brief MQTT connection and message handling. */
#define TAG_MQTT "mqtt_mgr"
/** @brief UI runtime, widget events and heartbeat recovery. */
#define TAG_UI "ui_runtime"
/** @brief Panel display initialization and rendering transport. */
#define TAG_DISPLAY "display"
/** @brief Touch controller initialization and input diagnostics. */
#define TAG_TOUCH "touch"
