/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Embed the build's OTA capability record and recognize audited legacy images.
 */
#include "util/ota_capabilities.h"

#include <string.h>

#include "sdkconfig.h"

_Static_assert(sizeof(ota_capability_record_t) == 8, "OTA capability record ABI");

const ota_capability_record_t betta_ota_capability_record __attribute__((section(".rodata_custom_desc"))) = {.magic = OTA_CAP_MAGIC,
                                                                                                             .profile = OTA_CAP_FORMAT_V1
#if CONFIG_APP_ETHERNET_IP101
                                                                                                                        | OTA_CAP_ETHERNET
#endif
#if CONFIG_APP_FEATURE_AMBIENT_CAMERA
                                                                                                                        | OTA_CAP_SENSING
#  if CONFIG_APP_PANEL_VARIANT_10INCH_1280
                                                                                                                        | OTA_CAP_CAMERA
#  endif
#endif
#if CONFIG_APP_REMOTE_DISPLAY
                                                                                                                        | OTA_CAP_LIVE
#endif
#if CONFIG_APP_FEATURE_VOICE_ASSISTANT
                                                                                                                        | OTA_CAP_VOICE
#endif
};

uint32_t ota_legacy_profile(const char *project, const char *version, const char *release_digest)
{
    if (strcmp(version, "v0.9.2") != 0 || release_digest == NULL)
    {
        return 0;
    }

    /* Maintainer's v0.9.2 release at 28893a1. Project, tag or filename alone cannot identify a legacy build. */
    static const struct
    {
        const char *project;
        const char *digest;
        uint32_t capabilities;
    } legacy[] = {
        {"betta-ha-panel", "4568823374ba44b3179a8b8c7dace649859fe963ffa552250a336b3eb49cc93b", 0},
        {"betta-ha-panel-10.1", "67040140cfd4f10abe4179bd7034e0b82e454111ddd0faeef3dac373d10a6bb3", OTA_CAP_SENSING},
        {"betta-ha-panel-jc", "81b5daf85b50d89331138a33c9999e963bb061cbe76f85858ba7e9d4dd2f03fc", OTA_CAP_SENSING},
        {"betta-ha-panel-jc-v2", "17fa6e3ec2ead109ed9f64ac1bfd5a4e8ec223d621b666a61c61b4f8fd1a35e1", OTA_CAP_SENSING},
        {"betta-ha-panel-tab5", "a7e02f0e99dfd5ddff9ff2d30b9d481b108a746d408821a93e7f040889bad85c", OTA_CAP_SENSING},
    };

    for (unsigned i = 0; i < sizeof(legacy) / sizeof(legacy[0]); ++i)
    {
        if (strcmp(project, legacy[i].project) == 0 && strcmp(release_digest, legacy[i].digest) == 0)
        {
            return OTA_CAP_FORMAT_V1 | legacy[i].capabilities;
        }
    }
    return 0;
}
