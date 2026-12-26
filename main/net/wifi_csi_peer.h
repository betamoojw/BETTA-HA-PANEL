/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief CSI control and frame contract shared by the P4 and its optional C6 firmware.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** @brief P4 to C6. One command acts as a renewable sampling lease. */
#define WIFI_CSI_COMMAND_ID 0x43534901U
/** @brief C6 to P4. A command echo acknowledges the lease. A frame includes that echo. */
#define WIFI_CSI_REPLY_ID 0x43534902U
/** @brief Reject incompatible radio replies. */
#define WIFI_CSI_PROTOCOL 1U
/** @brief The radio stops capture when the host stops renewing. */
#define WIFI_CSI_LEASE_MS 9000U

/** @brief Only byte-sized fields. Session changes when the station or sampling state changes. */
typedef struct
{
    uint8_t version; /**< Protocol version. */
    uint8_t session; /**< Nonzero session identifier. */
    uint8_t enabled; /**< One to request samples, zero to probe or stop. */
} wifi_csi_command_t;

/** @brief One fixed-format training field, without packet headers or payload. */
typedef struct
{
    wifi_csi_command_t command; /**< Echo of active request. */
    uint8_t mac[6];             /**< Transmitting AP address. */
    int8_t iq[128];             /**< Training-field IQ pairs. */
} wifi_csi_frame_t;

/** @return True while a compatible C6 has a live discovery or sampling lease. */
bool wifi_csi_peer_available(void);
/** @return True once the C6 confirms capture for this station and session. */
bool wifi_csi_peer_sampling(void);
/** @brief Invalidate the previous session even if roaming finishes between worker ticks. */
void wifi_csi_peer_reset(void);
/** @brief Publish the latest requested state without blocking the network service. */
void wifi_csi_peer_tick(bool connected, bool enable);
/** @brief Dispatch at most one pending request on the low-priority C6 worker. */
void wifi_csi_peer_service(void);
