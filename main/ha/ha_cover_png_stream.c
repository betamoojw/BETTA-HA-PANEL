/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Inflate, unfilter and scale PNG scanlines into LVGL pixels.
 */

#include "ha_cover_png_internal.h"
#include "ha_cover_scaler.h"

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "miniz.h"

#define TAG "ha_cover"

static uint8_t cover_png_paeth(uint8_t a, uint8_t b, uint8_t c)
{
    int p = (int) a + (int) b - (int) c;
    int pa = abs(p - (int) a);
    int pb = abs(p - (int) b);
    int pc = abs(p - (int) c);
    if (pa <= pb && pa <= pc)
    {
        return a;
    }
    if (pb <= pc)
    {
        return b;
    }
    return c;
}

static bool cover_unfilter_png_row(uint8_t *dst, const uint8_t *src, const uint8_t *prev, size_t rowbytes, uint8_t filter, size_t bytewidth)
{
    if (dst == NULL || src == NULL || rowbytes == 0)
    {
        return false;
    }
    if (bytewidth == 0)
    {
        return false;
    }

    switch (filter)
    {
        case 0:
            memcpy(dst, src, rowbytes);
            return true;
        case 1:
            for (size_t i = 0; i < rowbytes; i++)
            {
                uint8_t left = i >= bytewidth ? dst[i - bytewidth] : 0U;
                dst[i] = (uint8_t) (src[i] + left);
            }
            return true;
        case 2:
            for (size_t i = 0; i < rowbytes; i++)
            {
                uint8_t up = prev != NULL ? prev[i] : 0U;
                dst[i] = (uint8_t) (src[i] + up);
            }
            return true;
        case 3:
            for (size_t i = 0; i < rowbytes; i++)
            {
                uint8_t left = i >= bytewidth ? dst[i - bytewidth] : 0U;
                uint8_t up = prev != NULL ? prev[i] : 0U;
                dst[i] = (uint8_t) (src[i] + (uint8_t) (((uint16_t) left + (uint16_t) up) / 2U));
            }
            return true;
        case 4:
            for (size_t i = 0; i < rowbytes; i++)
            {
                uint8_t left = i >= bytewidth ? dst[i - bytewidth] : 0U;
                uint8_t up = prev != NULL ? prev[i] : 0U;
                uint8_t up_left = (prev != NULL && i >= bytewidth) ? prev[i - bytewidth] : 0U;
                dst[i] = (uint8_t) (src[i] + cover_png_paeth(left, up, up_left));
            }
            return true;
        default:
            return false;
    }
}

static void cover_scale_png_row_to_rgb565a8(const uint8_t *src_row, uint32_t src_w, uint32_t source_bpp, const uint8_t *palette_rgb,
                                            const uint8_t *palette_alpha, uint32_t palette_entries, uint8_t *dst_color_row,
                                            uint8_t *dst_alpha_row, uint32_t dst_w)
{
    if (src_row == NULL || dst_color_row == NULL || dst_alpha_row == NULL || src_w == 0 || dst_w == 0 ||
        (source_bpp != 1U && source_bpp != 3U && source_bpp != 4U))
    {
        return;
    }
    if (source_bpp == 1U && (palette_rgb == NULL || palette_alpha == NULL || palette_entries == 0))
    {
        return;
    }

    for (uint32_t x = 0; x < dst_w; x++)
    {
        uint32_t src_x = (uint32_t) (((uint64_t) x * src_w) / dst_w);
        if (src_x >= src_w)
        {
            src_x = src_w - 1U;
        }
        const uint8_t *px = src_row + ((size_t) src_x * source_bpp);
        uint8_t red = 0;
        uint8_t green = 0;
        uint8_t blue = 0;
        uint8_t alpha = 0;
        if (source_bpp == 1U)
        {
            uint8_t index = px[0];
            if (index < palette_entries)
            {
                const uint8_t *pal = palette_rgb + ((size_t) index * 3U);
                red = pal[0];
                green = pal[1];
                blue = pal[2];
                alpha = palette_alpha[index];
            }
        }
        else
        {
            red = px[0];
            green = px[1];
            blue = px[2];
            alpha = source_bpp == 4U ? px[3] : (cover_png_is_transparent_bg(red, green, blue) ? 0U : 0xFFU);
        }
        uint16_t rgb565 = (uint16_t) (((uint16_t) (red & 0xF8U) << 8) | ((uint16_t) (green & 0xFCU) << 3) | ((uint16_t) blue >> 3));
        dst_color_row[x * 2U] = (uint8_t) (rgb565 & 0xFFU);
        dst_color_row[x * 2U + 1U] = (uint8_t) (rgb565 >> 8);
        dst_alpha_row[x] = alpha;
    }
}

/* One decoded PNG row as RGBA8, with the same palette, bounds and transparent-background rules as
 * cover_scale_png_row_to_rgb565a8(). */
static void cover_png_row_to_rgba(const uint8_t *src_row, uint32_t src_w, uint32_t source_bpp, const uint8_t *palette_rgb,
                                  const uint8_t *palette_alpha, uint32_t palette_entries, uint8_t *rgba)
{
    for (uint32_t x = 0; x < src_w; x++)
    {
        const uint8_t *px = src_row + ((size_t) x * source_bpp);
        uint8_t *o = rgba + ((size_t) x * 4U);
        if (source_bpp == 1U)
        {
            const uint8_t index = px[0];
            if (index < palette_entries)
            {
                const uint8_t *pal = palette_rgb + ((size_t) index * 3U);
                o[0] = pal[0];
                o[1] = pal[1];
                o[2] = pal[2];
                o[3] = palette_alpha[index];
            }
            else
            {
                o[0] = o[1] = o[2] = o[3] = 0;
            }
        }
        else
        {
            o[0] = px[0];
            o[1] = px[1];
            o[2] = px[2];
            o[3] = source_bpp == 4U ? px[3] : (cover_png_is_transparent_bg(px[0], px[1], px[2]) ? 0U : 0xFFU);
        }
    }
}

typedef struct
{
    uint32_t src_w;
    uint32_t src_h;
    uint32_t source_bpp;
    const uint8_t *palette_rgb;
    const uint8_t *palette_alpha;
    uint32_t palette_entries;
    uint32_t out_w;
    uint32_t out_h;
    uint32_t color_stride;
    uint32_t alpha_stride;
    uint32_t next_dst_y;
    uint32_t src_y;
    uint32_t step_x;
    uint32_t step_y;
    uint32_t samples;
    uint64_t r_acc;
    uint64_t g_acc;
    uint64_t b_acc;
    uint8_t *line;
    size_t line_size;
    size_t line_len;
    uint8_t *prev_row;
    uint8_t *curr_row;
    uint8_t *rgb565a8;
    uint8_t *alpha_plane;
    cover_scaler_t *scaler; /* area average when set, else nearest-neighbour rows */
    uint8_t *rgba_row;      /* src_w * 4 scratch row for the scaler */
    size_t rowbytes;
    size_t expected_size;
    size_t emitted;
    bool failed;
} cover_png_stream_ctx_t;

static void cover_accumulate_dominant_png_row(const uint8_t *row, uint32_t src_w, uint32_t src_y, uint32_t source_bpp,
                                              const uint8_t *palette_rgb, const uint8_t *palette_alpha, uint32_t palette_entries,
                                              uint32_t step_x, uint32_t step_y, uint64_t *r_acc, uint64_t *g_acc, uint64_t *b_acc,
                                              uint32_t *samples)
{
    if (row == NULL || src_w == 0 || (source_bpp != 1U && source_bpp != 3U && source_bpp != 4U) || r_acc == NULL || g_acc == NULL ||
        b_acc == NULL || samples == NULL)
    {
        return;
    }
    if (source_bpp == 1U && (palette_rgb == NULL || palette_alpha == NULL || palette_entries == 0))
    {
        return;
    }
    if (step_y == 0 || (src_y % step_y) != 0)
    {
        return;
    }

    for (uint32_t x = 0; x < src_w; x += step_x)
    {
        const uint8_t *px = row + ((size_t) x * source_bpp);
        uint8_t red = 0;
        uint8_t green = 0;
        uint8_t blue = 0;
        uint8_t alpha = 0;
        if (source_bpp == 1U)
        {
            uint8_t index = px[0];
            if (index >= palette_entries)
            {
                continue;
            }
            const uint8_t *pal = palette_rgb + ((size_t) index * 3U);
            red = pal[0];
            green = pal[1];
            blue = pal[2];
            alpha = palette_alpha[index];
        }
        else
        {
            red = px[0];
            green = px[1];
            blue = px[2];
            alpha = source_bpp == 4U ? px[3] : (cover_png_is_transparent_bg(red, green, blue) ? 0U : 0xFFU);
        }
        if (alpha < 24U)
        {
            continue;
        }

        uint16_t lum = (uint16_t) red + (uint16_t) green + (uint16_t) blue;
        if (lum < 18U || lum > 720U)
        {
            continue;
        }

        *r_acc += red;
        *g_acc += green;
        *b_acc += blue;
        (*samples)++;
    }
}

static bool cover_png_process_streamed_row(cover_png_stream_ctx_t *ctx)
{
    if (ctx == NULL || ctx->line == NULL || ctx->curr_row == NULL || ctx->src_y >= ctx->src_h ||
        (ctx->source_bpp != 1U && ctx->source_bpp != 3U && ctx->source_bpp != 4U))
    {
        return false;
    }

    if (!cover_unfilter_png_row(ctx->curr_row, ctx->line + 1U, ctx->src_y > 0 ? ctx->prev_row : NULL, ctx->rowbytes, ctx->line[0],
                                ctx->source_bpp))
    {
        ESP_LOGW(TAG, "png unsupported filter %u", ctx->line[0]);
        return false;
    }

    cover_accumulate_dominant_png_row(ctx->curr_row, ctx->src_w, ctx->src_y, ctx->source_bpp, ctx->palette_rgb, ctx->palette_alpha,
                                      ctx->palette_entries, ctx->step_x, ctx->step_y, &ctx->r_acc, &ctx->g_acc, &ctx->b_acc, &ctx->samples);

    if (ctx->scaler != NULL && ctx->rgba_row != NULL)
    {
        cover_png_row_to_rgba(ctx->curr_row, ctx->src_w, ctx->source_bpp, ctx->palette_rgb, ctx->palette_alpha, ctx->palette_entries,
                              ctx->rgba_row);
        if (cover_box_add_rgba_row(&ctx->scaler->box, ctx->rgba_row))
        {
            const uint32_t dy = cover_box_ready_row(&ctx->scaler->box);
            cover_box_take_rgb565_row(&ctx->scaler->box,
                                      (uint16_t *) (ctx->rgb565a8 + ((size_t) dy * ctx->color_stride)),
                                      ctx->alpha_plane + ((size_t) dy * ctx->alpha_stride));
            ctx->next_dst_y = dy + 1U;
        }
    }
    while (ctx->scaler == NULL && ctx->next_dst_y < ctx->out_h &&
           (uint32_t) (((uint64_t) ctx->next_dst_y * ctx->src_h) / ctx->out_h) == ctx->src_y)
    {
        uint8_t *dst_color_row = ctx->rgb565a8 + ((size_t) ctx->next_dst_y * ctx->color_stride);
        uint8_t *dst_alpha_row = ctx->alpha_plane + ((size_t) ctx->next_dst_y * ctx->alpha_stride);
        cover_scale_png_row_to_rgb565a8(ctx->curr_row, ctx->src_w, ctx->source_bpp, ctx->palette_rgb, ctx->palette_alpha,
                                        ctx->palette_entries, dst_color_row, dst_alpha_row, ctx->out_w);
        ctx->next_dst_y++;
    }

    uint8_t *swap = ctx->prev_row;
    ctx->prev_row = ctx->curr_row;
    ctx->curr_row = swap;
    ctx->src_y++;
    ctx->line_len = 0;
    return true;
}

static int cover_png_inflate_cb(const void *buf, int len, void *user)
{
    cover_png_stream_ctx_t *ctx = (cover_png_stream_ctx_t *) user;
    if (ctx == NULL || buf == NULL || len < 0 || ctx->line == NULL)
    {
        return 0;
    }

    const uint8_t *src = (const uint8_t *) buf;
    size_t remaining = (size_t) len;
    while (remaining > 0)
    {
        if (ctx->emitted >= ctx->expected_size)
        {
            ctx->failed = true;
            return 0;
        }

        size_t line_space = ctx->line_size - ctx->line_len;
        size_t expected_left = ctx->expected_size - ctx->emitted;
        size_t take = remaining;
        if (take > line_space)
        {
            take = line_space;
        }
        if (take > expected_left)
        {
            take = expected_left;
        }
        if (take == 0)
        {
            ctx->failed = true;
            return 0;
        }

        memcpy(ctx->line + ctx->line_len, src, take);
        ctx->line_len += take;
        ctx->emitted += take;
        src += take;
        remaining -= take;

        if (ctx->line_len == ctx->line_size)
        {
            if (!cover_png_process_streamed_row(ctx))
            {
                ctx->failed = true;
                return 0;
            }
        }
    }

    return 1;
}

static bool cover_png_inflate_stream_lowlevel(const uint8_t *idat, size_t idat_len, cover_png_stream_ctx_t *stream, size_t *consumed_out,
                                              tinfl_status *status_out)
{
    if (idat == NULL || idat_len == 0 || stream == NULL)
    {
        if (consumed_out != NULL)
        {
            *consumed_out = 0;
        }
        if (status_out != NULL)
        {
            *status_out = TINFL_STATUS_BAD_PARAM;
        }
        return false;
    }

    tinfl_decompressor *decomp =
        (tinfl_decompressor *) heap_caps_calloc(1, sizeof(tinfl_decompressor), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *dict = (uint8_t *) heap_caps_malloc(TINFL_LZ_DICT_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (decomp == NULL)
    {
        decomp = (tinfl_decompressor *) heap_caps_calloc(1, sizeof(tinfl_decompressor), MALLOC_CAP_8BIT);
    }
    if (dict == NULL)
    {
        dict = (uint8_t *) heap_caps_malloc(TINFL_LZ_DICT_SIZE, MALLOC_CAP_8BIT);
    }
    if (decomp == NULL || dict == NULL)
    {
        ESP_LOGW(TAG, "png inflate alloc failed: decomp=%p dict=%p psram_free=%u psram_largest=%u", decomp, dict,
                 (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        heap_caps_free(decomp);
        heap_caps_free(dict);
        if (consumed_out != NULL)
        {
            *consumed_out = 0;
        }
        if (status_out != NULL)
        {
            *status_out = TINFL_STATUS_BAD_PARAM;
        }
        return false;
    }

    tinfl_init(decomp);
    size_t in_ofs = 0;
    size_t dict_ofs = 0;
    tinfl_status status = TINFL_STATUS_FAILED;
    bool ok = false;

    for (;;)
    {
        size_t in_size = idat_len - in_ofs;
        size_t out_size = (size_t) TINFL_LZ_DICT_SIZE - dict_ofs;
        status = tinfl_decompress(decomp, idat + in_ofs, &in_size, dict, dict + dict_ofs, &out_size, TINFL_FLAG_PARSE_ZLIB_HEADER);
        in_ofs += in_size;

        if (out_size > 0)
        {
            if (!cover_png_inflate_cb(dict + dict_ofs, (int) out_size, stream))
            {
                status = TINFL_STATUS_FAILED;
                break;
            }
            dict_ofs = (dict_ofs + out_size) & ((size_t) TINFL_LZ_DICT_SIZE - 1U);
        }

        if (status == TINFL_STATUS_DONE)
        {
            ok = true;
            break;
        }
        if (status < TINFL_STATUS_DONE)
        {
            break;
        }
        if (status == TINFL_STATUS_NEEDS_MORE_INPUT && in_ofs >= idat_len)
        {
            status = TINFL_STATUS_FAILED;
            break;
        }
        if (in_size == 0 && out_size == 0)
        {
            status = TINFL_STATUS_FAILED;
            break;
        }
    }

    if (consumed_out != NULL)
    {
        *consumed_out = in_ofs;
    }
    if (status_out != NULL)
    {
        *status_out = status;
    }
    heap_caps_free(decomp);
    heap_caps_free(dict);
    return ok;
}

bool cover_decode_png_streamed(const uint8_t *png, size_t len, uint32_t src_w, uint32_t src_h, uint32_t source_bpp,
                               const uint8_t *palette_rgb, const uint8_t *palette_alpha, uint32_t palette_entries, int target_w,
                               int target_h, ha_cover_result_t *out)
{
    if (png == NULL || len == 0 || src_w == 0 || src_h == 0 || (source_bpp != 1U && source_bpp != 3U && source_bpp != 4U) || out == NULL)
    {
        return false;
    }
    if (source_bpp == 1U && (palette_rgb == NULL || palette_alpha == NULL || palette_entries == 0))
    {
        return false;
    }

    bool ok = false;
    uint8_t *idat = NULL;
    uint8_t *prev_row = NULL;
    uint8_t *curr_row = NULL;
    uint8_t *line = NULL;
    uint8_t *rgb565a8 = NULL;
    uint8_t *rgba_row = NULL;
    cover_scaler_t scaler = {0};
    bool scaler_ready = false;
    size_t idat_len = 0;
    if ((size_t) src_w > (SIZE_MAX - 1U) / source_bpp || ((size_t) src_w * source_bpp + 1U) > SIZE_MAX / (size_t) src_h)
    {
        ESP_LOGW(TAG, "png stream size overflow");
        goto cleanup;
    }

    size_t rowbytes = (size_t) src_w * source_bpp;
    size_t expected_size = (rowbytes + 1U) * src_h;
    uint32_t out_w = 0;
    uint32_t out_h = 0;
    uint32_t color_stride = 0;
    uint32_t alpha_stride = 0;
    uint64_t r_acc = 0;
    uint64_t g_acc = 0;
    uint64_t b_acc = 0;
    uint32_t samples = 0;
    uint32_t step_x = src_w > 96 ? src_w / 48U : 2U;
    uint32_t step_y = src_h > 96 ? src_h / 48U : 2U;
    if (step_x == 0)
    {
        step_x = 1;
    }
    if (step_y == 0)
    {
        step_y = 1;
    }

    if (!cover_png_collect_idat(png, len, &idat, &idat_len))
    {
        ESP_LOGW(TAG, "png IDAT collect failed");
        goto cleanup;
    }

    line = heap_caps_malloc(rowbytes + 1U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    prev_row = heap_caps_malloc(rowbytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    curr_row = heap_caps_malloc(rowbytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (line == NULL || prev_row == NULL || curr_row == NULL)
    {
        ESP_LOGW(TAG, "png row alloc failed: row=%u line=%u psram_free=%u psram_largest=%u", (unsigned) rowbytes,
                 (unsigned) (rowbytes + 1U), (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        goto cleanup;
    }
    memset(prev_row, 0, rowbytes);
    memset(curr_row, 0, rowbytes);
    memset(line, 0, rowbytes + 1U);

    cover_pick_output_size(src_w, src_h, target_w, target_h, &out_w, &out_h);
    color_stride = lv_draw_buf_width_to_stride(out_w, LV_COLOR_FORMAT_RGB565A8);
    alpha_stride = color_stride / 2U;
    if (out_w == 0 || out_h == 0 || color_stride == 0 || alpha_stride == 0 || (size_t) color_stride > SIZE_MAX / (size_t) out_h ||
        (size_t) alpha_stride > SIZE_MAX / (size_t) out_h ||
        ((size_t) color_stride * (size_t) out_h) > SIZE_MAX - ((size_t) alpha_stride * (size_t) out_h))
    {
        ESP_LOGW(TAG, "png output size overflow");
        goto cleanup;
    }
    size_t out_size = (size_t) color_stride * (size_t) out_h + (size_t) alpha_stride * (size_t) out_h;
    rgb565a8 = heap_caps_malloc(out_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (rgb565a8 == NULL)
    {
        ESP_LOGW(TAG, "png alloc %u bytes failed", (unsigned) out_size);
        goto cleanup;
    }
    memset(rgb565a8, 0, out_size);

    uint8_t *alpha_plane = rgb565a8 + ((size_t) color_stride * out_h);
    if ((size_t) src_w <= SIZE_MAX / 4U)
    {
        rgba_row = heap_caps_malloc((size_t) src_w * 4U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    scaler_ready = rgba_row != NULL && cover_scaler_begin(&scaler, src_w, src_h, out_w, out_h);
    cover_png_stream_ctx_t stream = {
        .src_w = src_w,
        .src_h = src_h,
        .source_bpp = source_bpp,
        .palette_rgb = palette_rgb,
        .palette_alpha = palette_alpha,
        .palette_entries = palette_entries,
        .out_w = out_w,
        .out_h = out_h,
        .color_stride = color_stride,
        .alpha_stride = alpha_stride,
        .step_x = step_x,
        .step_y = step_y,
        .line = line,
        .line_size = rowbytes + 1U,
        .prev_row = prev_row,
        .curr_row = curr_row,
        .rgb565a8 = rgb565a8,
        .alpha_plane = alpha_plane,
        .scaler = scaler_ready ? &scaler : NULL,
        .rgba_row = rgba_row,
        .rowbytes = rowbytes,
        .expected_size = expected_size,
    };

    ESP_LOGD(TAG, "png stream: scaler=%d src=%ux%u bpp=%u palette=%u out=%ux%u idat=%u raw=%u", scaler_ready ? 1 : 0, (unsigned) src_w,
             (unsigned) src_h, (unsigned) source_bpp, (unsigned) palette_entries, (unsigned) out_w, (unsigned) out_h, (unsigned) idat_len,
             (unsigned) expected_size);

    size_t consumed = 0;
    tinfl_status inflate_status = TINFL_STATUS_FAILED;
    bool inflate_ok = cover_png_inflate_stream_lowlevel(idat, idat_len, &stream, &consumed, &inflate_status);
    if (!inflate_ok || stream.failed || stream.emitted != expected_size || stream.src_y != src_h || stream.line_len != 0)
    {
        ESP_LOGW(TAG,
                 "png zlib stream failed: ok=%d status=%d failed=%d consumed=%u/%u emitted=%u/%u row=%u/%u line=%u psram_free=%u "
                 "psram_largest=%u",
                 inflate_ok ? 1 : 0, (int) inflate_status, (int) stream.failed, (unsigned) consumed, (unsigned) idat_len,
                 (unsigned) stream.emitted, (unsigned) expected_size, (unsigned) stream.src_y, (unsigned) src_h, (unsigned) stream.line_len,
                 (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        goto cleanup;
    }

    while (stream.next_dst_y < out_h)
    {
        uint8_t *dst_color_row = rgb565a8 + ((size_t) stream.next_dst_y * color_stride);
        uint8_t *dst_alpha_row = alpha_plane + ((size_t) stream.next_dst_y * alpha_stride);
        cover_scale_png_row_to_rgb565a8(stream.prev_row, src_w, source_bpp, palette_rgb, palette_alpha, palette_entries, dst_color_row,
                                        dst_alpha_row, out_w);
        stream.next_dst_y++;
    }

    out->image.header.magic = LV_IMAGE_HEADER_MAGIC;
    out->image.header.cf = LV_COLOR_FORMAT_RGB565A8;
    out->image.header.flags = 0;
    out->image.header.w = out_w;
    out->image.header.h = out_h;
    out->image.header.stride = color_stride;
    out->image.data_size = (size_t) color_stride * out_h + (size_t) alpha_stride * out_h;
    out->image.data = rgb565a8;
    out->source_w = src_w;
    out->source_h = src_h;
    samples = stream.samples;
    r_acc = stream.r_acc;
    g_acc = stream.g_acc;
    b_acc = stream.b_acc;
    out->dominant_rgb =
        samples > 0 ? ((((uint32_t) (r_acc / samples)) << 16) | (((uint32_t) (g_acc / samples)) << 8) | ((uint32_t) (b_acc / samples))) : 0;
    out->valid = true;
    rgb565a8 = NULL;
    ok = true;

cleanup:
    cover_png_free_decoded(idat);
    cover_png_free_decoded(line);
    cover_png_free_decoded(prev_row);
    cover_png_free_decoded(curr_row);
    cover_png_free_decoded(rgb565a8);
    heap_caps_free(rgba_row);
    cover_scaler_end(&scaler);
    return ok;
}
