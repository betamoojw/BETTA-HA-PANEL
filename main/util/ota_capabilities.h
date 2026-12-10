/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Versioned build capabilities for pre-write OTA compatibility checks.
 */
#pragma once

#include <stdint.h>

#define OTA_CAP_MAGIC     UINT32_C(0x41545442) /**< Little-endian "BTTA". */
#define OTA_CAP_FORMAT_V1 UINT32_C(0x01000000) /**< Schema in the high byte. */
#define OTA_CAP_ETHERNET  (UINT32_C(1) << 0)
#define OTA_CAP_SENSING   (UINT32_C(1) << 1)
#define OTA_CAP_CAMERA    (UINT32_C(1) << 2)
#define OTA_CAP_LIVE      (UINT32_C(1) << 3)
#define OTA_CAP_VOICE     (UINT32_C(1) << 4)
#define OTA_CAP_ALL       (OTA_CAP_ETHERNET | OTA_CAP_SENSING | OTA_CAP_CAMERA | OTA_CAP_LIVE | OTA_CAP_VOICE)

/** @brief Eight bytes immediately after the ESP-IDF application descriptor. */
typedef struct
{
    uint32_t magic;
    uint32_t profile;
} ota_capability_record_t;

extern const ota_capability_record_t betta_ota_capability_record;

/** @return Versioned profile of an audited legacy release asset, or zero if unknown.
 *
 * Pass a published digest only when it will be verified before selecting the boot partition.
 */
uint32_t ota_legacy_profile(const char *project, const char *version, const char *release_digest);
