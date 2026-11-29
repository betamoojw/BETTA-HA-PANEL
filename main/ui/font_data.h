/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Publish immutable font bytes, inflating supported faces once per boot on packed builds.
 */
#pragma once

typedef enum
{
    UI_TTF_POPPINS,
    UI_TTF_BOLD,
    UI_TTF_MDI,
    UI_TTF_EMOJI,
    UI_TTF_CJK,
    UI_TTF_COUNT
} ui_ttf_id_t;

#if defined(APP_TTF_COMPRESSED) && APP_TTF_COMPRESSED
/** @brief Decode and publish the immutable face on its first successful request.
 * @pre Call from the UI task or with the display lock held.
 * @param id Built-in face to load.
 * @param[out] size Required destination for byte length, zero when unavailable.
 * @return Borrowed immutable data valid until reboot, or NULL when decoding fails.
 */
const unsigned char *ui_font_data(ui_ttf_id_t id, unsigned int *size);
#else
#  include <stddef.h>
#  include "ui/fonts/ttf_data.h"

/** @return Borrowed immutable face data and its byte size, or NULL with size zero for an unknown face. */
static inline const unsigned char *ui_font_data(ui_ttf_id_t id, unsigned int *size)
{
    switch (id)
    {
        case UI_TTF_POPPINS:
            *size = ttf_poppins_size;
            return ttf_poppins_data;
        case UI_TTF_BOLD:
            *size = ttf_poppins_bold_size;
            return ttf_poppins_bold_data;
        case UI_TTF_MDI:
            *size = ttf_mdi_size;
            return ttf_mdi_data;
        case UI_TTF_EMOJI:
            *size = ttf_emoji_size;
            return ttf_emoji_data;
        case UI_TTF_CJK:
            *size = ttf_cjk_size;
            return ttf_cjk_data;
        default:
            *size = 0;
            return NULL;
    }
}
#endif
