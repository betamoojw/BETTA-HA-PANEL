/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Interface-specific diagnostics for the native connectivity control.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    NETWORK_WIFI_DOWN,
    NETWORK_WIFI_STA,
    NETWORK_WIFI_AP,
    NETWORK_ETH_DOWN,
    NETWORK_ETH_WAIT_IP,
    NETWORK_ETH_READY,
} network_link_t;

typedef struct
{
    network_link_t link;
    char ip[16], netmask[16], gateway[16], mac[18];
    char ssid[33], bssid[18], phy[32];
    uint8_t channel;
    int8_t rssi;
    bool have_signal;
    int speed_mbps;
    bool full_duplex;
} network_info_t;

/** @return The interface represented by the network chip, including setup and link-only states. */
network_link_t network_display_link(void);

static inline bool network_link_is_ethernet(network_link_t link)
{
    return link == NETWORK_ETH_READY || link == NETWORK_ETH_WAIT_IP || link == NETWORK_ETH_DOWN;
}

/** @brief Collect one interface's addresses and link details. Call outside the display lock. */
void network_info_read(network_info_t *out);
