/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Select comparable training fields from the station's associated access point.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct
{
    uint8_t session;
    uint8_t bssid[6];
    int64_t last_us;
    unsigned format;
} csi_filter_t;

/* C6 lacks forced LLTF. A format change needs a gap longer than the host
 * baseline. SoftAP clients must not consume a slot or select the format. */
static inline bool csi_filter_accept(csi_filter_t *filter, const uint8_t mac[6], unsigned format, int64_t now)
{
    if (!filter->session || memcmp(filter->bssid, mac, sizeof(filter->bssid)))
    {
        return false;
    }
    const int64_t gap = now - filter->last_us;
    if (filter->format && (gap < 50000 || (format != filter->format && gap < 5000000)))
    {
        return false;
    }
    filter->last_us = now;
    filter->format = format;
    return true;
}
