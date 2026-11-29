/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Pure scheduling policy for the optional automatic firmware update.
 *
 * The scheduler supplies measured conditions and performs any install itself.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief 03:00 local time, inclusive, in minutes since midnight. */
#define AUTO_UPDATE_WINDOW_START_MIN 180
/** @brief 04:00 local time, exclusive, in minutes since midnight. */
#define AUTO_UPDATE_WINDOW_END_MIN 240
/** @brief Required idle time since panel or editor activity, in seconds. */
#define AUTO_UPDATE_IDLE_MIN_S 600
/** @brief Minimum Wi-Fi RSSI in dBm when there is no usable wired connection. */
#define AUTO_UPDATE_MIN_RSSI_DBM (-75)
/** @brief Minimum total free internal heap for a TLS download, in bytes. */
#define AUTO_UPDATE_MIN_FREE_INTERNAL (120U * 1024U)
/** @brief Minimum contiguous free internal block, independent of the total free heap. */
#define AUTO_UPDATE_MIN_LARGEST_INTERNAL (60U * 1024U)
/** @brief Minimum available PSRAM for the download, in bytes. */
#define AUTO_UPDATE_MIN_FREE_PSRAM (4U * 1024U * 1024U)

/** @brief Scheduler outcomes, including the storage outcome supplied by the caller. */
typedef enum
{
    AUTO_UPDATE_GO = 0,               /**< The measured conditions allow an attempt. */
    AUTO_UPDATE_WAIT_DISABLED,        /**< Automatic installation is disabled. */
    AUTO_UPDATE_WAIT_BUSY,            /**< Another update is in progress. */
    AUTO_UPDATE_WAIT_SAFE_MODE,       /**< This boot is using the built-in safe layout. */
    AUTO_UPDATE_WAIT_NO_UPDATE,       /**< The update check found no newer release. */
    AUTO_UPDATE_WAIT_BLOCKED_VERSION, /**< This release already rolled back. */
    AUTO_UPDATE_WAIT_TRIED_TODAY,     /**< An attempt was already recorded today. */
    AUTO_UPDATE_WAIT_NO_SHA256,       /**< The download has no digest to check. */
    AUTO_UPDATE_WAIT_NO_ROLLBACK,     /**< The bootloader cannot roll back a bad image. */
    AUTO_UPDATE_WAIT_TIME_UNKNOWN,    /**< The clock is not set. */
    AUTO_UPDATE_WAIT_OUTSIDE_WINDOW,  /**< The local time is outside the install window. */
    AUTO_UPDATE_WAIT_START_MINUTE,    /**< The panel's assigned minute has not arrived. */
    AUTO_UPDATE_WAIT_ACTIVITY,        /**< There was recent panel or editor activity. */
    AUTO_UPDATE_WAIT_WIFI,            /**< No usable wired connection or strong enough Wi-Fi link. */
    AUTO_UPDATE_WAIT_STORAGE,         /**< The scheduler could not persist its attempt state. */
    AUTO_UPDATE_WAIT_MEMORY           /**< Not enough free memory for the download. */
} auto_update_decision_t;

/** @brief Snapshot of update, activity, network, and heap conditions.
 *
 * Heap sizes are in bytes; release tags are borrowed for the decision.
 */
typedef struct
{
    bool enabled;             /**< The "Install updates automatically" setting. */
    bool update_available;    /**< The update check found a newer release after applying the prerelease preference. */
    bool sha256_known;        /**< A download digest is available for that release. */
    bool bootloader_rollback; /**< The bootloader in flash supports rollback. */
    bool tried_today;         /**< An attempt was already recorded on this local calendar day. */
    bool busy;                /**< Another OTA operation is active or the running image is still pending verification. */
    bool safe_mode;           /**< This boot selected the built-in layout after a crash loop. */
    bool time_valid;          /**< The wall clock is set and local_minute_of_day can be used. */
    int local_minute_of_day;  /**< 0 through 1439 in the panel's time zone. */
    int start_offset_min;     /**< Daily start offset from auto_update_start_offset_min(). */
    int64_t idle_s;           /**< Seconds since the last touch or editor request. */
    bool wifi_connected;      /**< The panel has a station connection. */
    bool ethernet_connected;  /**< Skip the Wi-Fi checks when Ethernet is the active connection. */
    int rssi_dbm;             /**< Station signal strength, checked only on the Wi-Fi path. */
    size_t free_internal;     /**< Total available internal heap. */
    size_t largest_internal;  /**< Largest single available internal heap block. */
    size_t free_psram;        /**< Total available PSRAM. */
    const char *release_tag;  /**< Exact candidate release tag, or NULL to skip the blocked-tag comparison. */
    const char *blocked_tag;  /**< Release to skip after rollback, or NULL or empty when no tag is blocked. */
} auto_update_input_t;

/** @brief Evaluate the current snapshot without modifying or persisting it.
 * @return The first unmet condition, or AUTO_UPDATE_GO. A NULL snapshot is disabled.
 * @note AUTO_UPDATE_GO does not start an update. The scheduler records the
 *       attempt durably before starting installation.
 */
auto_update_decision_t auto_update_decide(const auto_update_input_t *in);

/** @return A stable status name for logs and `/api/ota/status`, such as `wait_activity`. */
const char *auto_update_decision_name(auto_update_decision_t decision);

/** @brief Spread attempts across the local install window without a random seed.
 * @param device_salt Stable per-device input supplied by the scheduler.
 * @param day_number Day number in the panel's local calendar.
 * @return A deterministic offset from 0 through 59 minutes into the window.
 */
int auto_update_start_offset_min(uint32_t device_salt, int32_t day_number);
