/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Resize decoded covers and prepare row-based scaling buffers.
 */

#include "ha_cover_scaler.h"
#include "esp_heap_caps.h"
#include <string.h>

/* Camera snapshots come in at full resolution (often 1536x1080). Averaging k x k
 * blocks (k = largest integer keeping the result at least as big as the target)
 * keeps the buffer and LVGL's scaling cost small. RGB565 only. */
void cover_downscale_rgb565(ha_cover_result_t *result, int target_w, int target_h)
{
    if (result == NULL || !result->valid || result->image.data == NULL || result->image.header.cf != LV_COLOR_FORMAT_RGB565 ||
        target_w <= 0 || target_h <= 0)
    {
        return;
    }
    const uint32_t sw = result->image.header.w;
    const uint32_t sh = result->image.header.h;
    uint32_t k = LV_MIN(sw / (uint32_t) target_w, sh / (uint32_t) target_h);
    if (k < 2)
    {
        return;
    }
    if (k > 8)
    {
        k = 8;
    }
    const uint32_t dw = sw / k;
    const uint32_t dh = sh / k;
    uint16_t *dst = (uint16_t *) heap_caps_malloc((size_t) dw * dh * 2U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (dst == NULL)
    {
        return;
    }
    const uint16_t *src = (const uint16_t *) result->image.data;
    const uint32_t src_stride = result->image.header.stride / 2U;
    const uint32_t area = k * k;
    for (uint32_t y = 0; y < dh; y++)
    {
        for (uint32_t x = 0; x < dw; x++)
        {
            uint32_t r = 0, g = 0, b = 0;
            for (uint32_t j = 0; j < k; j++)
            {
                const uint16_t *row = src + (size_t) (y * k + j) * src_stride + x * k;
                for (uint32_t i = 0; i < k; i++)
                {
                    const uint16_t p = row[i];
                    r += (p >> 11) & 0x1F;
                    g += (p >> 5) & 0x3F;
                    b += p & 0x1F;
                }
            }
            dst[y * dw + x] = (uint16_t) (((r / area) << 11) | ((g / area) << 5) | (b / area));
        }
    }
    heap_caps_free((void *) result->image.data);
    result->image.data = (const uint8_t *) dst;
    result->image.data_size = dw * dh * 2U;
    result->image.header.w = dw;
    result->image.header.h = dh;
    result->image.header.stride = dw * 2U;
}

void cover_scaler_end(cover_scaler_t *s)
{
    if (s == NULL)
    {
        return;
    }
    heap_caps_free(s->sum);
    heap_caps_free(s->cnt);
    s->sum = NULL;
    s->cnt = NULL;
}

bool cover_scaler_begin(cover_scaler_t *s, uint32_t src_w, uint32_t src_h, uint32_t out_w, uint32_t out_h)
{
    if (s == NULL)
    {
        return false;
    }
    memset(s, 0, sizeof(*s));
    s->sum = (uint32_t *) heap_caps_malloc(cover_box_sum_bytes(out_w), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s->sum == NULL)
    {
        s->sum = (uint32_t *) heap_caps_malloc(cover_box_sum_bytes(out_w), MALLOC_CAP_8BIT);
    }
    s->cnt = (uint16_t *) heap_caps_malloc(cover_box_colcnt_bytes(out_w), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s->cnt == NULL)
    {
        s->cnt = (uint16_t *) heap_caps_malloc(cover_box_colcnt_bytes(out_w), MALLOC_CAP_8BIT);
    }
    if (s->sum == NULL || s->cnt == NULL || !cover_box_init(&s->box, src_w, src_h, out_w, out_h, s->sum, s->cnt))
    {
        cover_scaler_end(s);
        return false;
    }
    return true;
}

void cover_pick_output_size(uint32_t src_w, uint32_t src_h, int target_w, int target_h, uint32_t *out_w, uint32_t *out_h)
{
    if (out_w == NULL || out_h == NULL || src_w == 0 || src_h == 0)
    {
        return;
    }

    if (target_w <= 0 || target_h <= 0)
    {
        *out_w = src_w;
        *out_h = src_h;
        return;
    }

    uint32_t dst_w = (uint32_t) target_w;
    uint32_t dst_h = (uint32_t) (((uint64_t) src_h * dst_w) / src_w);
    if (dst_h == 0)
    {
        dst_h = 1;
    }

    if (dst_h > (uint32_t) target_h)
    {
        dst_h = (uint32_t) target_h;
        dst_w = (uint32_t) (((uint64_t) src_w * dst_h) / src_h);
        if (dst_w == 0)
        {
            dst_w = 1;
        }
    }

    if (dst_w > src_w)
    {
        dst_w = src_w;
    }
    if (dst_h > src_h)
    {
        dst_h = src_h;
    }

    *out_w = dst_w > 0 ? dst_w : 1;
    *out_h = dst_h > 0 ? dst_h : 1;
}
