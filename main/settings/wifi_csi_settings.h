/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Persisted Wi-Fi CSI display wake preferences, independent of station availability.
 */
#pragma once

#include <stdbool.h>

typedef struct cJSON cJSON;

/** @brief Keep tuning and the night preference when the detector or Wi-Fi is disabled. */
typedef struct
{
    bool enabled;     /**< Wake on confirmed movement and maintain activity while present. */
    bool night_wake;  /**< Also allow display wake during the configured night schedule. */
    int sensitivity;  /**< Movement sensitivity from 1 (low) to 10 (high). */
    int hold_seconds; /**< Presence hold after the last confirmed movement, 5 to 300 seconds. */
} wifi_csi_settings_t;

/** @return Opt-in defaults for new installations and older settings files. */
static inline wifi_csi_settings_t wifi_csi_settings_defaults(void)
{
    return (wifi_csi_settings_t) {.sensitivity = 5, .hold_seconds = 30};
}

/** @return Whether both snapshots have the same persisted preferences. */
static inline bool wifi_csi_settings_equal(const wifi_csi_settings_t *a, const wifi_csi_settings_t *b)
{
    return a->enabled == b->enabled && a->night_wake == b->night_wake && a->sensitivity == b->sensitivity &&
           a->hold_seconds == b->hold_seconds;
}

/** @brief Merge a partial wifi_csi object. An absent object leaves all preferences unchanged.
 * @return False for invalid types or ranges, without applying any of the changes.
 */
bool wifi_csi_settings_parse(const cJSON *object, wifi_csi_settings_t *settings);

/** @brief Append the wifi_csi object to the settings document. Discard the document on failure. */
bool wifi_csi_settings_write(cJSON *root, const wifi_csi_settings_t *settings);
