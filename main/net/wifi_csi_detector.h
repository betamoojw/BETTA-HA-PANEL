/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Hardware-independent channel changes and recent motion estimate.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/** @brief Bytes in the training field submitted by each radio. */
#define CSI_LLTF_BYTES 128
/** @brief Usable IQ pairs. */
#define CSI_TONES 48
/** @brief Maximum gap between usable frames. */
#define CSI_STALE_MS 2000U

/** @brief Frames required before a wake is allowed. */
#define CSI_WARMUP 24

/** @brief Per-association channel history owned by the network worker. */
typedef struct
{
    float reference[CSI_TONES]; /**< Smoothed, normalized channel magnitudes. */
    float previous[CSI_TONES];  /**< Last profile for detecting continued movement. */
    float noise;                /**< Estimated quiet-room score. */
    uint32_t last_ms;           /**< Time of last usable sample. */
    uint32_t reading_ms;        /**< Last advance of the slow window, including quiet readings. */
    uint32_t change_ms;         /**< Last independent profile change, excluding quiet readings. */
    uint32_t motion_ms;         /**< Time of last confirmed movement. */
    uint32_t gap_resets;        /**< Warm-up restarts due to gaps, never due to a user changing settings. */
    uint8_t samples;            /**< Warm-up count saturated at CSI_WARMUP. */
    uint8_t votes;              /**< Five most recent movement votes. */
    uint8_t slow_votes;         /**< Independent changes across sparse readings or bursts. */
    uint8_t score;              /**< Latest profile distance in percent. */
    uint8_t threshold;          /**< Minimum distance from reference. */
    bool confirmed;             /**< Presence interval started. */
} wifi_csi_detector_t;

/** @brief Local status exposed to the settings page. */
typedef enum
{
    CSI_OFF,         /**< Disabled. */
    CSI_WAITING,     /**< Waiting for traffic. */
    CSI_CALIBRATING, /**< Learning a new baseline. */
    CSI_IDLE,        /**< No recent motion. */
    CSI_MOTION,      /**< Movement in the last second. */
    CSI_PRESENT,     /**< Presence hold active. */
    CSI_ERROR        /**< Radio capture failed. */
} wifi_csi_state_t;

/** @return False for a training field too weak to use, without floating point on the radio task. */
bool wifi_csi_has_signal(const int8_t iq[CSI_LLTF_BYTES]);
/** @return True when the supplied profile actually advanced the detector. */
bool wifi_csi_sample(wifi_csi_detector_t *d, const int8_t iq[CSI_LLTF_BYTES], uint32_t now_ms, int sensitivity);
/** @brief Expire stale samples and presence even when no more callbacks arrive. */
wifi_csi_state_t wifi_csi_state(wifi_csi_detector_t *d, uint32_t now_ms, int hold_seconds);
/** @return True while confirmed activity can renew the display idle timer. */
bool wifi_csi_activity(wifi_csi_state_t state, bool night, bool night_wake, bool preview);
