/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Build time of this firmware ("Sep 20 2026 10:42:11"). The CMake target app_touch_build_stamp
 * touches this file before every build so that it is recompiled each time; the date in
 * ESP-IDF's application descriptor only changes when the project configuration does.
 */
/** @file
 * @brief Compiler build time and panel-date formatting for diagnostics.
 *
 * The build target touches this translation unit so incremental builds can
 * refresh the stamp without recompiling other sources.
 */
#include "build_stamp.h"
#include "util/panel_date.h"

#include <stdio.h>
#include <string.h>

const char app_build_stamp[] = __DATE__ " " __TIME__;

#ifdef APP_S3_CONFIG_SHA256
/** Link-time configuration identity checked against the release build directory. */
const char app_s3_config_stamp[] = "BETTA-S3-CONFIG:" APP_S3_CONFIG_SHA256;
#endif

void app_build_stamp_format(char *out, size_t out_len)
{
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    char month[4] = {0};
    int day = 0;
    int year = 0;
    int hour = 0;
    int minute = 0;
    const char *found = NULL;
    if (sscanf(app_build_stamp, "%3s %d %d %d:%d", month, &day, &year, &hour, &minute) == 5 && strlen(month) == 3)
    {
        found = strstr(months, month);
    }
    if (found == NULL)
    {
        snprintf(out, out_len, "%s", app_build_stamp);
        return;
    }
    char date[16];
    panel_date_format(date, sizeof(date), year, (int) ((found - months) / 3) + 1, day, PANEL_DATE_FULL);
    snprintf(out, out_len, "%s %02d:%02d", date, hour, minute);
}
