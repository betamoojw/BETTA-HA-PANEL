/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Optional features implemented by the current firmware and board drivers.
 */
#pragma once
#include "settings/runtime_settings.h"
#include <stdbool.h>

typedef struct cJSON cJSON;

/** @brief Compiled driver support, independent of the current connection or CSI lease.
 * No call probes a peripheral, starts a task or reads user settings.
 */
typedef struct
{
    bool wifi;                 /**< Native or hosted Wi-Fi station driver. */
    bool wifi_ap;              /**< AP mode through a native or remote Wi-Fi driver. */
    bool wifi_csi;             /**< CSI display wake supported by the station driver on this camera-free board. */
    bool ethernet;             /**< IP101 Ethernet driver, independently of cable and DHCP. */
    bool hosted_c6;            /**< ESP-Hosted coprocessor transport and diagnostics. */
    bool rotation;             /**< Manual display orientation. */
    bool auto_rotation;        /**< IMU-driven display orientation. */
    bool sound;                /**< Local notification chime output. */
    bool voice_assistant;      /**< Voice service, microphone capture and wake-word implementation. */
    bool local_camera;         /**< Built-in JPEG and MJPEG output. */
    bool ambient_camera;       /**< Ambient luma and presence sensing. */
    bool remote_display;       /**< Compiled live display and pointer transport. */
    unsigned relay_count;      /**< Local relay channels addressable through the hardware API. */
    unsigned rs485_port_count; /**< Raw RS485 ports addressable through the hardware API. */
} device_capabilities_t;

/** @return Build and driver capabilities, including counts for board-specific routes. */
device_capabilities_t device_capabilities_get(void);

/** @brief Append the complete discovery manifest, returning false on allocation failure. */
bool device_capabilities_add_json(cJSON *root);

/** @return A diagnostic for the first changed unsupported field group, or NULL for a portable update.
 * Older clients echo disabled fields when saving common display settings.
 */
const char *device_capabilities_settings_error(const runtime_settings_t *previous, const runtime_settings_t *next);

/** @return True if a proposed layout introduces a built-in camera binding. Previous may be NULL.
 * Saved external sources and Home Assistant entities are portable on every board.
 */
bool device_layout_adds_local_camera(const cJSON *proposed, const cJSON *previous);
