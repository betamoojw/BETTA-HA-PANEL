/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Station gateway probing scheduled by the network worker on the TCP/IP thread.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** @brief Probe counters since the current association or settings change. */
typedef struct
{
    uint32_t sent;     /**< Echo requests accepted by lwIP. */
    uint32_t replies;  /**< Unique gateway replies within the two-second window. */
    uint32_t failures; /**< Rejected callbacks, setup errors or sustained send failures. */
    uint32_t sessions; /**< Successful station-bound ICMP endpoint opens. */
} wifi_csi_probe_stats_t;

/** @brief Schedule route reconciliation and publish the latest completed counters. */
void wifi_csi_probe_update(bool capture, uint32_t epoch, wifi_csi_probe_stats_t *stats);
/** @brief Wait for a notification or 500 ms, servicing probes in the idle intervals. */
void wifi_csi_probe_wait(void);
