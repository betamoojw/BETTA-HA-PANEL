/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Shared PNG chunk and scanline helpers.
 */
#pragma once

#include "ha/ha_cover_fetcher.h"

/** @brief Collect compressed IDAT data for the streaming decoder. */
bool cover_png_collect_idat(const uint8_t *png, size_t len, uint8_t **out_idat, size_t *out_len);

/** @brief Free a PNG buffer with the matching allocator. */
void cover_png_free_decoded(void *ptr);

/** @brief Decode filtered rows without allocating the full source bitmap. */
bool cover_decode_png_streamed(const uint8_t *png, size_t len, uint32_t src_w, uint32_t src_h, uint32_t source_bpp,
                               const uint8_t *palette_rgb, const uint8_t *palette_alpha, uint32_t palette_entries, int target_w,
                               int target_h, ha_cover_result_t *out);

static inline bool cover_png_is_transparent_bg(uint8_t red, uint8_t green, uint8_t blue)
{
    return red <= 2U && green <= 2U && blue <= 2U;
}
