/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Area averaging and output sizing for cover images.
 */
#pragma once

#include "ha/ha_cover_fetcher.h"
#include "util/cover_scale.h"

/* Area-average downscaler (util/cover_scale.c) with its two work buffers. Returns false when the sizes are not a
 * plain shrink or memory is short; callers then keep their nearest-neighbour fallback. */
typedef struct
{
    cover_box_t box;
    uint32_t *sum;
    uint16_t *cnt;
} cover_scaler_t;

/** @brief Reserve row accumulators for shrinking, or return false for nearest-neighbour fallback. */
bool cover_scaler_begin(cover_scaler_t *s, uint32_t src_w, uint32_t src_h, uint32_t out_w, uint32_t out_h);

/** @brief Release both row accumulators, including after partial allocation. */
void cover_scaler_end(cover_scaler_t *s);

/** @brief Choose dimensions for an aspect-preserving shrink. */
void cover_pick_output_size(uint32_t src_w, uint32_t src_h, int target_w, int target_h, uint32_t *out_w, uint32_t *out_h);

/** @brief Replace a large RGB565 image only after its smaller copy is ready. */
void cover_downscale_rgb565(ha_cover_result_t *result, int target_w, int target_h);
