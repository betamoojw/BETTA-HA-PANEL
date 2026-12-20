/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Validate PNG metadata and select streamed or full-image decoding.
 */

#include "ha_cover_internal.h"
#include "ha_cover_png_internal.h"
#include "ha_cover_scaler.h"
#include "util/cover_guard.h"

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#if LV_USE_LODEPNG
#  include "../../managed_components/lvgl__lvgl/src/libs/lodepng/lodepng.h"
#endif

#define TAG "ha_cover"

#define COVER_PNG_STREAM_MAX_PIXELS (3000U * 3000U) /* rows are decoded one at a time */
#define COVER_PNG_FULL_MAX_PIXELS   (1440U * 1440U) /* lodepng holds the whole image, as the JPEG paths' cap */

bool cover_is_png(const uint8_t *buf, size_t len)
{
    static const uint8_t magic[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    return buf != NULL && len >= sizeof(magic) && memcmp(buf, magic, sizeof(magic)) == 0;
}

static uint32_t cover_png_read_be32(const uint8_t *buf)
{
    return ((uint32_t) buf[0] << 24) | ((uint32_t) buf[1] << 16) | ((uint32_t) buf[2] << 8) | (uint32_t) buf[3];
}

static bool cover_png_get_header(const uint8_t *buf, size_t len, uint32_t *out_w, uint32_t *out_h, uint8_t *out_bit_depth,
                                 uint8_t *out_color_type, uint8_t *out_interlace)
{
    if (!cover_is_png(buf, len) || out_w == NULL || out_h == NULL || len < 29)
    {
        return false;
    }

    if (memcmp(buf + 12, "IHDR", 4) != 0)
    {
        return false;
    }

    *out_w = cover_png_read_be32(buf + 16);
    *out_h = cover_png_read_be32(buf + 20);
    if (out_bit_depth != NULL)
    {
        *out_bit_depth = buf[24];
    }
    if (out_color_type != NULL)
    {
        *out_color_type = buf[25];
    }
    if (out_interlace != NULL)
    {
        *out_interlace = buf[28];
    }
    return *out_w > 0 && *out_h > 0;
}

void cover_png_free_decoded(void *ptr)
{
    if (ptr == NULL)
    {
        return;
    }
#if defined(CONFIG_SPIRAM)
    heap_caps_free(ptr);
#else
    lv_free(ptr);
#endif
}

bool cover_png_collect_idat(const uint8_t *png, size_t len, uint8_t **out_idat, size_t *out_len)
{
    if (png == NULL || out_idat == NULL || out_len == NULL || !cover_is_png(png, len))
    {
        return false;
    }

    uint8_t *idat = NULL;
    size_t idat_len = 0;
    size_t pos = 8;
    while (pos + 12 <= len)
    {
        uint32_t chunk_len = cover_png_read_be32(png + pos);
        if (!cover_png_chunk_fits(pos, len, chunk_len))
        {
            cover_png_free_decoded(idat);
            return false;
        }
        size_t chunk_total = (size_t) chunk_len + 12U;

        const uint8_t *chunk_type = png + pos + 4;
        const uint8_t *chunk_data = png + pos + 8;
        if (memcmp(chunk_type, "IDAT", 4) == 0)
        {
            size_t new_len = idat_len + chunk_len;
            uint8_t *grown = heap_caps_realloc(idat, new_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (grown == NULL)
            {
                cover_png_free_decoded(idat);
                return false;
            }
            idat = grown;
            memcpy(idat + idat_len, chunk_data, chunk_len);
            idat_len = new_len;
        }
        else if (memcmp(chunk_type, "IEND", 4) == 0)
        {
            break;
        }

        pos += chunk_total;
    }

    if (idat == NULL || idat_len == 0)
    {
        cover_png_free_decoded(idat);
        return false;
    }

    *out_idat = idat;
    *out_len = idat_len;
    return true;
}

static bool cover_png_read_palette(const uint8_t *png, size_t len, uint8_t *palette_rgb, uint8_t *palette_alpha, uint32_t *out_entries)
{
    if (png == NULL || palette_rgb == NULL || palette_alpha == NULL || out_entries == NULL || !cover_is_png(png, len))
    {
        return false;
    }

    memset(palette_rgb, 0, 256U * 3U);
    memset(palette_alpha, 0xFF, 256U);
    *out_entries = 0;

    size_t pos = 8;
    while (pos + 12 <= len)
    {
        uint32_t chunk_len = cover_png_read_be32(png + pos);
        if (!cover_png_chunk_fits(pos, len, chunk_len))
        {
            return false;
        }
        size_t chunk_total = (size_t) chunk_len + 12U;

        const uint8_t *chunk_type = png + pos + 4;
        const uint8_t *chunk_data = png + pos + 8;
        if (memcmp(chunk_type, "PLTE", 4) == 0)
        {
            if (chunk_len == 0 || (chunk_len % 3U) != 0)
            {
                return false;
            }
            uint32_t entries = chunk_len / 3U;
            if (entries > 256U)
            {
                entries = 256U;
            }
            memcpy(palette_rgb, chunk_data, (size_t) entries * 3U);
            *out_entries = entries;
        }
        else if (memcmp(chunk_type, "tRNS", 4) == 0)
        {
            uint32_t entries = chunk_len;
            if (entries > 256U)
            {
                entries = 256U;
            }
            memcpy(palette_alpha, chunk_data, entries);
        }
        else if (memcmp(chunk_type, "IDAT", 4) == 0 || memcmp(chunk_type, "IEND", 4) == 0)
        {
            break;
        }

        pos += chunk_total;
    }

    return *out_entries > 0;
}

static uint32_t cover_png_source_bpp_for_type(uint8_t color_type)
{
    if (color_type == 3U)
    {
        return 1U; /* indexed color, 8-bit palette index */
    }
    if (color_type == 2U)
    {
        return 3U; /* RGB8 */
    }
    if (color_type == 6U)
    {
        return 4U; /* RGBA8 */
    }
    return 0;
}

#if LV_USE_LODEPNG
/* Full-decode fallback via lodepng for PNGs the streamed scanline path cannot
 * handle (grayscale, 16-bit, interlaced). Materializes the whole RGB24 image
 * in RAM, so it is only used for these rarer formats. */
static void cover_scale_rgb24_to_rgb565a8_nearest(const uint8_t *src_rgb, uint32_t src_w, uint32_t src_h, uint8_t *dst_color,
                                                  uint8_t *dst_alpha, uint32_t dst_w, uint32_t dst_h, uint32_t color_stride,
                                                  uint32_t alpha_stride)
{
    if (src_rgb == NULL || dst_color == NULL || dst_alpha == NULL || src_w == 0 || src_h == 0 || dst_w == 0 || dst_h == 0)
    {
        return;
    }

    for (uint32_t y = 0; y < dst_h; y++)
    {
        uint32_t src_y = (uint32_t) (((uint64_t) y * src_h) / dst_h);
        if (src_y >= src_h)
        {
            src_y = src_h - 1U;
        }
        const uint8_t *src_row = src_rgb + ((size_t) src_y * src_w * 3U);
        uint8_t *dst_color_row = dst_color + ((size_t) y * color_stride);
        uint8_t *dst_alpha_row = dst_alpha + ((size_t) y * alpha_stride);
        for (uint32_t x = 0; x < dst_w; x++)
        {
            uint32_t src_x = (uint32_t) (((uint64_t) x * src_w) / dst_w);
            if (src_x >= src_w)
            {
                src_x = src_w - 1U;
            }
            const uint8_t *px = src_row + (src_x * 3U);
            uint8_t red = px[0];
            uint8_t green = px[1];
            uint8_t blue = px[2];
            uint16_t rgb565 = (uint16_t) (((uint16_t) (red & 0xF8U) << 8) | ((uint16_t) (green & 0xFCU) << 3) | ((uint16_t) blue >> 3));

            dst_color_row[x * 2U] = (uint8_t) (rgb565 & 0xFFU);
            dst_color_row[x * 2U + 1U] = (uint8_t) (rgb565 >> 8);
            dst_alpha_row[x] = cover_png_is_transparent_bg(red, green, blue) ? 0U : 0xFFU;
        }
    }
}

static uint32_t cover_dominant_from_rgb24(const uint8_t *buf, uint32_t w, uint32_t h)
{
    if (buf == NULL || w == 0 || h == 0)
    {
        return 0;
    }

    uint64_t r_acc = 0;
    uint64_t g_acc = 0;
    uint64_t b_acc = 0;
    uint32_t samples = 0;
    uint32_t step_x = w > 96 ? w / 48U : 2U;
    uint32_t step_y = h > 96 ? h / 48U : 2U;
    if (step_x == 0)
    {
        step_x = 1;
    }
    if (step_y == 0)
    {
        step_y = 1;
    }

    for (uint32_t y = 0; y < h; y += step_y)
    {
        for (uint32_t x = 0; x < w; x += step_x)
        {
            const uint8_t *px = buf + (((size_t) y * w + x) * 3U);
            uint8_t red = px[0];
            uint8_t green = px[1];
            uint8_t blue = px[2];
            if (cover_png_is_transparent_bg(red, green, blue))
            {
                continue;
            }

            uint16_t lum = (uint16_t) red + (uint16_t) green + (uint16_t) blue;
            if (lum < 18 || lum > 720)
            {
                continue;
            }

            r_acc += red;
            g_acc += green;
            b_acc += blue;
            samples++;
        }
    }

    if (samples == 0)
    {
        return 0;
    }

    return (((uint32_t) (r_acc / samples)) << 16) | (((uint32_t) (g_acc / samples)) << 8) | ((uint32_t) (b_acc / samples));
}

static bool cover_decode_png_lodepng(const uint8_t *png, size_t len, int target_w, int target_h, ha_cover_result_t *out)
{
    uint8_t *decoded = NULL;
    unsigned decoded_w = 0;
    unsigned decoded_h = 0;
    unsigned err = lodepng_decode24(&decoded, &decoded_w, &decoded_h, png, len);
    if (err != 0 || decoded == NULL || decoded_w == 0 || decoded_h == 0)
    {
        if (decoded != NULL)
        {
            cover_png_free_decoded(decoded);
        }
        ESP_LOGW(TAG, "png decode failed: %u (%s)", err, lodepng_error_text(err));
        return false;
    }

    uint32_t out_w = 0;
    uint32_t out_h = 0;
    cover_pick_output_size(decoded_w, decoded_h, target_w, target_h, &out_w, &out_h);
    uint32_t color_stride = lv_draw_buf_width_to_stride(out_w, LV_COLOR_FORMAT_RGB565A8);
    uint32_t alpha_stride = color_stride / 2U;
    size_t out_size = (size_t) color_stride * out_h + (size_t) alpha_stride * out_h;
    uint8_t *rgb565a8 = heap_caps_malloc(out_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (rgb565a8 == NULL)
    {
        cover_png_free_decoded(decoded);
        ESP_LOGW(TAG, "png alloc %u bytes failed", (unsigned) out_size);
        return false;
    }
    memset(rgb565a8, 0, out_size);

    uint8_t *alpha_plane = rgb565a8 + ((size_t) color_stride * out_h);
    cover_scaler_t scaler;
    uint8_t *rgba_row = (size_t) decoded_w <= SIZE_MAX / 4U
                            ? (uint8_t *) heap_caps_malloc((size_t) decoded_w * 4U, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
                            : NULL;
    if (rgba_row != NULL && cover_scaler_begin(&scaler, decoded_w, decoded_h, out_w, out_h))
    {
        for (uint32_t y = 0; y < decoded_h; y++)
        {
            const uint8_t *row = decoded + (size_t) y * decoded_w * 3U;
            for (uint32_t x = 0; x < decoded_w; x++)
            {
                const uint8_t *px = row + (size_t) x * 3U;
                rgba_row[(size_t) x * 4U] = px[0];
                rgba_row[(size_t) x * 4U + 1U] = px[1];
                rgba_row[(size_t) x * 4U + 2U] = px[2];
                rgba_row[(size_t) x * 4U + 3U] = cover_png_is_transparent_bg(px[0], px[1], px[2]) ? 0U : 0xFFU;
            }
            if (cover_box_add_rgba_row(&scaler.box, rgba_row))
            {
                const uint32_t dy = cover_box_ready_row(&scaler.box);
                cover_box_take_rgb565_row(&scaler.box, (uint16_t *) (rgb565a8 + (size_t) dy * color_stride),
                                          alpha_plane + (size_t) dy * alpha_stride);
            }
        }
        cover_scaler_end(&scaler);
    }
    else
    {
        cover_scale_rgb24_to_rgb565a8_nearest(decoded, decoded_w, decoded_h, rgb565a8, alpha_plane, out_w, out_h, color_stride,
                                              alpha_stride);
    }
    heap_caps_free(rgba_row);

    out->image.header.magic = LV_IMAGE_HEADER_MAGIC;
    out->image.header.cf = LV_COLOR_FORMAT_RGB565A8;
    out->image.header.flags = 0;
    out->image.header.w = out_w;
    out->image.header.h = out_h;
    out->image.header.stride = color_stride;
    out->image.data_size = out_size;
    out->image.data = rgb565a8;
    out->source_w = decoded_w;
    out->source_h = decoded_h;
    out->dominant_rgb = cover_dominant_from_rgb24(decoded, decoded_w, decoded_h);
    cover_png_free_decoded(decoded);
    out->valid = true;
    return true;
}
#endif /* LV_USE_LODEPNG */

bool cover_decode_png(const uint8_t *png, size_t len, int target_w, int target_h, ha_cover_result_t *out)
{
    if (png == NULL || len == 0 || out == NULL)
    {
        return false;
    }

    uint32_t src_w = 0;
    uint32_t src_h = 0;
    uint8_t bit_depth = 0;
    uint8_t color_type = 0;
    uint8_t interlace = 0;
    if (!cover_png_get_header(png, len, &src_w, &src_h, &bit_depth, &color_type, &interlace))
    {
        ESP_LOGW(TAG, "png header parse failed");
        return false;
    }

    uint32_t source_bpp = cover_png_source_bpp_for_type(color_type);
    /* The streamed path needs only a few rows of memory, but a small file can inflate to a huge image (1 MiB of
     * deflate expands about 1000-fold): cap the pixel count so one cover cannot hold the worker for seconds. */
    const bool streamable = bit_depth == 8U && interlace == 0U && source_bpp > 0;
    if (!cover_image_size_ok(src_w, src_h, streamable ? COVER_PNG_STREAM_MAX_PIXELS : COVER_PNG_FULL_MAX_PIXELS))
    {
        ESP_LOGW(TAG, "png %ux%u exceeds the %s decode cap, skipping", (unsigned) src_w, (unsigned) src_h,
                 streamable ? "streamed" : "full-image");
        return false;
    }
    if (bit_depth == 8U && interlace == 0U && source_bpp > 0)
    {
        uint8_t palette_rgb[256U * 3U];
        uint8_t palette_alpha[256U];
        uint32_t palette_entries = 0;
        const uint8_t *palette_rgb_ptr = NULL;
        const uint8_t *palette_alpha_ptr = NULL;
        if (color_type == 3U)
        {
            if (!cover_png_read_palette(png, len, palette_rgb, palette_alpha, &palette_entries))
            {
                ESP_LOGW(TAG, "png palette parse failed");
                return false;
            }
            palette_rgb_ptr = palette_rgb;
            palette_alpha_ptr = palette_alpha;
        }
        return cover_decode_png_streamed(png, len, src_w, src_h, source_bpp, palette_rgb_ptr, palette_alpha_ptr, palette_entries, target_w,
                                         target_h, out);
    }

#if LV_USE_LODEPNG
    ESP_LOGI(TAG, "png %ux%u depth=%u type=%u interlace=%u not streamable, using lodepng fallback", (unsigned) src_w, (unsigned) src_h,
             (unsigned) bit_depth, (unsigned) color_type, (unsigned) interlace);
    return cover_decode_png_lodepng(png, len, target_w, target_h, out);
#else
    ESP_LOGW(TAG, "unsupported png cover format: %ux%u depth=%u type=%u interlace=%u", (unsigned) src_w, (unsigned) src_h,
             (unsigned) bit_depth, (unsigned) color_type, (unsigned) interlace);
    return false;
#endif
}
