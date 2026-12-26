/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 */
/** @file
 * @brief Guition boot emblem in native display format, shared with OTA.
 */
#include "lvgl.h"

extern const uint8_t _binary_SMART86OS_Betta_s3_rgb565_start[];

const lv_image_dsc_t SMART86OS_Betta = {
    .header.magic = LV_IMAGE_HEADER_MAGIC,
    .header.cf = LV_COLOR_FORMAT_RGB565,
    .header.w = 160,
    .header.h = 148,
    .header.stride = 160 * 2,
    .data_size = 160 * 148 * 2,
    .data = _binary_SMART86OS_Betta_s3_rgb565_start,
};
