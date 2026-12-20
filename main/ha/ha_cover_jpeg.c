/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Native JPEG decoding with the P4 hardware engine or ROM TJpgDec.
 */

#include "ha/cover_jpeg.h"
#include "ha_cover_internal.h"
#include "ha_cover_scaler.h"

#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

/* JPEG backend selection ---------------------------------------------------
 * - ESP32-P4 has a hardware JPEG codec. We use the IDF `driver/jpeg_decode`
 *   API for fast zero-copy RGB565 output.
 * - Any other target falls back to the ROM-resident
 *   TJpgDec software decoder. It is single-threaded, runs at low priority on
 *   core 1, and outputs RGB888 which we convert to RGB565 in the output
 *   callback. Sufficient for ~1 cover/sec at typical HA sizes. */
#if SOC_JPEG_DECODE_SUPPORTED
#  include "driver/jpeg_decode.h"
#else
#  include "rom/tjpgd.h"
#endif

#define TAG "ha_cover"

#if SOC_JPEG_DECODE_SUPPORTED
static jpeg_decoder_handle_t s_decoder = NULL;

esp_err_t cover_jpeg_engine_init(void)
{
    jpeg_decode_engine_cfg_t eng = {
        .intr_priority = 0,
        .timeout_ms = 2000,
    };
    if (jpeg_new_decoder_engine(&eng, &s_decoder) != ESP_OK)
    {
        ESP_LOGE(TAG, "jpeg_new_decoder_engine failed");
        return ESP_FAIL;
    }
    return ESP_OK;
}

static const char *cover_jpeg_sof_name(uint8_t marker)
{
    switch (marker)
    {
        case 0xC0:
            return "SOF0 baseline";
        case 0xC1:
            return "SOF1 extended sequential";
        case 0xC2:
            return "SOF2 progressive";
        case 0xC3:
            return "SOF3 lossless";
        case 0xC5:
            return "SOF5 differential sequential";
        case 0xC6:
            return "SOF6 differential progressive";
        case 0xC7:
            return "SOF7 differential lossless";
        case 0xC9:
            return "SOF9 arithmetic sequential";
        case 0xCA:
            return "SOF10 arithmetic progressive";
        case 0xCB:
            return "SOF11 arithmetic lossless";
        case 0xCD:
            return "SOF13 arithmetic differential sequential";
        case 0xCE:
            return "SOF14 arithmetic differential progressive";
        case 0xCF:
            return "SOF15 arithmetic differential lossless";
        default:
            return "SOF unknown";
    }
}

void cover_log_jpeg_sof(const uint8_t *buf, size_t len)
{
    uint8_t marker = 0;
    uint16_t width = 0;
    uint16_t height = 0;
    uint8_t components = 0;
    if (cover_jpeg_find_sof(buf, len, &marker, &width, &height, &components))
    {
        ESP_LOGI(TAG, "jpeg SOF marker: 0x%02x (%s) %ux%u components=%u", (unsigned) marker, cover_jpeg_sof_name(marker), (unsigned) width,
                 (unsigned) height, (unsigned) components);
    }
    else
    {
        ESP_LOGW(TAG, "jpeg SOF marker not found");
    }
}
#endif

/* Sanitize a JPEG bitstream in-place by removing unreliable optional segments
 * (COM=0xFFFE and APPn with n>=2) before the SOF marker. Some HA media sources
 * (Spotify proxy) emit COM segments with a declared length that exceeds the
 * remaining bytes, which the ESP32-P4 HW decoder rejects with "COM marker
 * data underflow". Stripping them keeps all image data intact.
 *
 * Returns the new length. Operates only between SOI and the first SOF. */
size_t cover_jpeg_sanitize(uint8_t *buf, size_t len)
{
    if (len < 4 || buf[0] != 0xFF || buf[1] != 0xD8)
    {
        return len;
    }
    size_t rp = 2; /* read pointer, after SOI */
    size_t wp = 2; /* write pointer */
    while (rp + 3 < len)
    {
        if (buf[rp] != 0xFF)
        {
            /* Not a marker boundary — bail out, copy remainder verbatim. */
            break;
        }
        uint8_t m = buf[rp + 1];
        /* Fill bytes: 0xFF 0xFF ... */
        if (m == 0xFF)
        {
            buf[wp++] = 0xFF;
            rp++;
            continue;
        }
        /* Markers without payload: SOI/EOI/RSTn/TEM */
        if (m == 0xD8 || m == 0xD9 || (m >= 0xD0 && m <= 0xD7) || m == 0x01)
        {
            if (wp != rp)
            {
                buf[wp] = 0xFF;
                buf[wp + 1] = m;
            }
            wp += 2;
            rp += 2;
            continue;
        }
        /* SOF / SOS / DQT / DHT / DRI / JFIF(APP0) / Exif(APP1): keep.
         * COM (0xFE) and APPn with n>=2: drop. */
        if (rp + 4 > len)
        {
            break;
        }
        uint16_t seg_len = ((uint16_t) buf[rp + 2] << 8) | buf[rp + 3];
        if (seg_len < 2 || rp + 2 + seg_len > len)
        {
            /* Malformed length — keep from here onwards verbatim so decoder
             * can still reach SOS if possible. */
            break;
        }
        bool drop = (m == 0xFE) || (m >= 0xE2 && m <= 0xEF);
        if (m == 0xDA /* SOS */)
        {
            /* After SOS comes compressed entropy data; stop filtering. */
            size_t remain = len - rp;
            if (wp != rp)
            {
                memmove(buf + wp, buf + rp, remain);
            }
            return wp + remain;
        }
        if (drop)
        {
            rp += 2 + seg_len;
        }
        else
        {
            size_t seg_total = 2 + seg_len;
            if (wp != rp)
            {
                memmove(buf + wp, buf + rp, seg_total);
            }
            wp += seg_total;
            rp += seg_total;
        }
    }
    /* Copy any remaining bytes verbatim. */
    size_t remain = len - rp;
    if (remain > 0)
    {
        if (wp != rp)
        {
            memmove(buf + wp, buf + rp, remain);
        }
        wp += remain;
    }
    return wp;
}

#if SOC_JPEG_DECODE_SUPPORTED
/* Shrink a decoded RGB565 picture to the requested size with an area average. The hardware JPEG decoder always
 * delivers the full source resolution, which LVGL would otherwise scale down on every redraw (and with
 * nearest-neighbour artefacts for large ratios); a 640 px cover shown at 200 px also drops from ~800 KB to ~80 KB.
 * Pictures that are not larger than the target, or where memory is short, stay as decoded. */
static void cover_shrink_rgb565_to_target(ha_cover_result_t *result, int target_w, int target_h)
{
    if (result == NULL || result->image.data == NULL || result->image.header.cf != LV_COLOR_FORMAT_RGB565 || target_w <= 0 || target_h <= 0)
    {
        return;
    }
    const uint32_t src_w = result->image.header.w;
    const uint32_t src_h = result->image.header.h;
    uint32_t out_w = 0;
    uint32_t out_h = 0;
    cover_pick_output_size(src_w, src_h, target_w, target_h, &out_w, &out_h);
    if (out_w == 0 || out_h == 0 || (out_w >= src_w && out_h >= src_h))
    {
        return;
    }
    const size_t out_size = (size_t) out_w * out_h * 2U;
    uint16_t *dst = (uint16_t *) heap_caps_malloc(out_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    cover_scaler_t scaler;
    if (dst == NULL || !cover_scaler_begin(&scaler, src_w, src_h, out_w, out_h))
    {
        heap_caps_free(dst);
        return;
    }
    const uint32_t src_stride = result->image.header.stride / 2U;
    const uint16_t *src = (const uint16_t *) result->image.data;
    for (uint32_t y = 0; y < src_h; y++)
    {
        if (cover_box_add_rgb565_row(&scaler.box, src + (size_t) y * src_stride))
        {
            const uint32_t dy = cover_box_ready_row(&scaler.box);
            cover_box_take_rgb565_row(&scaler.box, dst + (size_t) dy * out_w, NULL);
        }
    }
    cover_scaler_end(&scaler);
    heap_caps_free((void *) result->image.data);
    result->image.data = (const uint8_t *) dst;
    result->image.data_size = (uint32_t) out_size;
    result->image.header.w = out_w;
    result->image.header.h = out_h;
    result->image.header.stride = out_w * 2U;
}

bool cover_decode_native_jpeg(const uint8_t *jpg, size_t len, int target_w, int target_h, ha_cover_result_t *out)
{
    jpeg_decode_picture_info_t pic = {0};
    if (jpeg_decoder_get_info(jpg, len, &pic) != ESP_OK)
    {
        ESP_LOGW(TAG, "jpeg header parse failed");
        return false;
    }
    ESP_LOGD(TAG, "jpeg info: src=%ux%u sample=%u", (unsigned) pic.width, (unsigned) pic.height, (unsigned) pic.sample_method);
    if (pic.width == 0 || pic.height == 0)
    {
        ESP_LOGW(TAG, "jpeg header has zero dimensions");
        cover_log_jpeg_sof(jpg, len);
        return false;
    }

    /* Decoder output dimensions must be a multiple of 16. The HW decoder does
     * not downscale: the output always has the source resolution (rounded up
     * to 16). We therefore allocate based on the actual picture size and only
     * reject images that would exceed a sane PSRAM budget. */
    uint32_t out_w = (pic.width + 15U) & ~15U;
    uint32_t out_h = (pic.height + 15U) & ~15U;

    /* Hard cap ~4 MB RGB565 (≈1440x1440). HA album art is typically ≤ 640²
     * which is ~0.8 MB. */
    const uint32_t MAX_PIXELS = 1440U * 1440U;
    if ((uint32_t) out_w * out_h > MAX_PIXELS)
    {
        ESP_LOGW(TAG, "jpeg %ux%u exceeds decode cap, skipping", (unsigned) pic.width, (unsigned) pic.height);
        return false;
    }

    size_t rgb_size = (size_t) out_w * out_h * 2; /* RGB565 */
    jpeg_decode_memory_alloc_cfg_t mem_cfg = {
        .buffer_direction = JPEG_DEC_ALLOC_OUTPUT_BUFFER,
    };
    size_t allocated = 0;
    uint8_t *rgb = jpeg_alloc_decoder_mem(rgb_size, &mem_cfg, &allocated);
    if (rgb == NULL)
    {
        ESP_LOGW(TAG, "jpeg alloc output %u failed", (unsigned) rgb_size);
        return false;
    }

    /* LVGL 9 with LV_COLOR_FORMAT_RGB565 reads native little-endian 16-bit
     * words with R in the high 5 bits. The HW JPEG decoder writes the RGB
     * components MSB first when ELEMENT_ORDER_BGR is selected, which matches
     * LVGL's memory layout. Using RGB order here produces swapped colors
     * that look grainy/miscolored. */
    jpeg_decode_cfg_t dcfg = {
        .output_format = JPEG_DECODE_OUT_FORMAT_RGB565,
        .rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR,
        .conv_std = JPEG_YUV_RGB_CONV_STD_BT601,
    };
    uint32_t produced = 0;
    esp_err_t err = jpeg_decoder_process(s_decoder, &dcfg, jpg, len, rgb, allocated, &produced);
    if (err != ESP_OK || produced == 0)
    {
        ESP_LOGW(TAG, "jpeg decode failed: %s", esp_err_to_name(err));
        heap_caps_free(rgb);
        return false;
    }

    out->image.header.magic = LV_IMAGE_HEADER_MAGIC;
    out->image.header.cf = LV_COLOR_FORMAT_RGB565;
    out->image.header.flags = 0;
    /* The decoder fills whole 16 x 16 blocks: the buffer is out_w x out_h, the picture only pic.width x pic.height.
     * Report the picture size and keep the buffer width as the stride, so the padding is never shown. */
    out->image.header.w = (uint32_t) pic.width;
    out->image.header.h = (uint32_t) pic.height;
    out->image.header.stride = (uint32_t) (out_w * 2);
    out->image.data_size = produced;
    out->image.data = rgb;
    out->source_w = pic.width;
    out->source_h = pic.height;

    /* Dominant color: coarse bucket histogram over a downsampled grid. */
    const int STEP = 8;
    uint32_t r_acc = 0, g_acc = 0, b_acc = 0, n = 0;
    const uint16_t *px = (const uint16_t *) rgb;
    for (uint32_t y = 0; y < pic.height; y += STEP)
    {
        for (uint32_t x = 0; x < pic.width; x += STEP)
        {
            uint16_t v = px[y * out_w + x];
            uint8_t r = (v >> 11) & 0x1F;
            uint8_t g = (v >> 5) & 0x3F;
            uint8_t b = v & 0x1F;
            /* Skip near-black and near-white pixels that would bias the mean
             * towards grey when the cover has a bold border. */
            int lum = r + g / 2 + b; /* rough luminance in 5-bit scale */
            if (lum < 4 || lum > 50)
            {
                continue;
            }
            r_acc += r;
            g_acc += g;
            b_acc += b;
            n++;
        }
    }
    uint32_t r8, g8, b8;
    if (n > 0)
    {
        r8 = (r_acc / n) * 255U / 31U;
        g8 = (g_acc / n) * 255U / 63U;
        b8 = (b_acc / n) * 255U / 31U;
    }
    else
    {
        r8 = 0x4D;
        g8 = 0xA3;
        b8 = 0xFF;
    }
    out->dominant_rgb = (r8 << 16) | (g8 << 8) | b8;
    cover_shrink_rgb565_to_target(out, target_w, target_h);
    out->valid = true;
    return true;
}

#else  /* !SOC_JPEG_DECODE_SUPPORTED — software path via ROM TJpgDec */

/* TJpgDec session state. The decoder is created on demand for each cover
 * because TJpgDec is not designed for reuse across images. */
typedef struct
{
    /* Input */
    const uint8_t *src;
    size_t src_len;
    size_t src_pos;
    /* Output */
    uint8_t *rgb565; /* destination RGB565 buffer (LVGL native) */
    uint32_t out_w;  /* output buffer width  in pixels */
    uint32_t out_h;  /* output buffer height in pixels */
    /* Stats for dominant-color computation */
    uint32_t r_acc, g_acc, b_acc, n_acc;
} cover_sw_ctx_t;

static UINT cover_sw_in(JDEC *jd, BYTE *buf, UINT nb)
{
    cover_sw_ctx_t *ctx = (cover_sw_ctx_t *) jd->device;
    size_t remain = ctx->src_len - ctx->src_pos;
    if ((size_t) nb > remain)
    {
        nb = (UINT) remain;
    }
    if (buf != NULL && nb > 0)
    {
        memcpy(buf, ctx->src + ctx->src_pos, nb);
    }
    ctx->src_pos += nb;
    return nb;
}

/* TJpgDec ROM build outputs RGB888 (3 bytes/pixel). We convert each row to
 * RGB565 (LVGL native, little-endian) directly into the destination buffer. */
static UINT cover_sw_out(JDEC *jd, void *bitmap, JRECT *rect)
{
    cover_sw_ctx_t *ctx = (cover_sw_ctx_t *) jd->device;
    const uint8_t *src = (const uint8_t *) bitmap;
    const uint32_t rect_w = (uint32_t) (rect->right - rect->left + 1);
    const uint32_t rect_h = (uint32_t) (rect->bottom - rect->top + 1);

    for (uint32_t row = 0; row < rect_h; ++row)
    {
        const uint32_t y = (uint32_t) rect->top + row;
        if (y >= ctx->out_h)
        {
            break;
        }
        uint16_t *dst_row = (uint16_t *) (ctx->rgb565 + (size_t) y * ctx->out_w * 2);
        const uint8_t *src_row = src + (size_t) row * rect_w * 3;
        for (uint32_t col = 0; col < rect_w; ++col)
        {
            const uint32_t x = (uint32_t) rect->left + col;
            if (x >= ctx->out_w)
            {
                break;
            }
            uint8_t r = src_row[col * 3 + 0];
            uint8_t g = src_row[col * 3 + 1];
            uint8_t b = src_row[col * 3 + 2];
            dst_row[x] = (uint16_t) (((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
            /* Sample every 8th pixel for the dominant-color histogram, with
             * the same near-black/near-white skip the HW path uses. */
            if (((x & 7U) == 0U) && ((y & 7U) == 0U))
            {
                int lum = (r >> 3) + ((g >> 2) >> 1) + (b >> 3);
                if (lum >= 4 && lum <= 50)
                {
                    ctx->r_acc += r;
                    ctx->g_acc += g;
                    ctx->b_acc += b;
                    ctx->n_acc += 1;
                }
            }
        }
    }
    return 1; /* continue */
}

static uint8_t cover_sw_pick_scale(uint32_t src_w, uint32_t src_h, int target_w, int target_h)
{
    if (target_w <= 0 || target_h <= 0)
    {
        return 0;
    }
    /* TJpgDec supports 0=1/1, 1=1/2, 2=1/4, 3=1/8 */
    for (uint8_t s = 3; s > 0; --s)
    {
        uint32_t sw = src_w >> s;
        uint32_t sh = src_h >> s;
        if (sw >= (uint32_t) target_w && sh >= (uint32_t) target_h)
        {
            return s;
        }
    }
    return 0;
}

bool cover_decode_native_jpeg(const uint8_t *jpg, size_t len, int target_w, int target_h, ha_cover_result_t *out)
{
    /* TJpgDec needs a scratch "pool" of ~3.5 KiB for its work tables. */
    enum
    {
        TJPGD_POOL_SZ = 3800
    };

    void *pool = NULL;
    if (pool == NULL)
    {
        pool = heap_caps_malloc(TJPGD_POOL_SZ, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    }
    if (pool == NULL)
    {
        ESP_LOGW(TAG, "tjpgd pool alloc failed");
        return false;
    }

    cover_sw_ctx_t ctx = {0};
    ctx.src = jpg;
    ctx.src_len = len;

    JDEC jd;
    JRESULT jr = jd_prepare(&jd, cover_sw_in, pool, TJPGD_POOL_SZ, &ctx);
    if (jr != JDR_OK)
    {
        ESP_LOGW(TAG, "tjpgd jd_prepare failed: %d", (int) jr);
        heap_caps_free(pool);
        return false;
    }
    if (jd.width == 0 || jd.height == 0)
    {
        heap_caps_free(pool);
        return false;
    }

    uint8_t scale = cover_sw_pick_scale(jd.width, jd.height, target_w, target_h);
    uint32_t out_w = (uint32_t) jd.width >> scale;
    uint32_t out_h = (uint32_t) jd.height >> scale;
    if (out_w == 0 || out_h == 0)
    {
        heap_caps_free(pool);
        return false;
    }

    /* Hard cap ~4 MB RGB565 (≈1440x1440). */
    const uint32_t MAX_PIXELS = 1440U * 1440U;
    if ((uint32_t) out_w * out_h > MAX_PIXELS)
    {
        ESP_LOGW(TAG, "jpeg %ux%u (scale 1/%u) exceeds decode cap, skipping", (unsigned) jd.width, (unsigned) jd.height, 1U << scale);
        heap_caps_free(pool);
        return false;
    }

    size_t rgb_size = (size_t) out_w * out_h * 2;
    uint8_t *rgb = heap_caps_malloc(rgb_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (rgb == NULL)
    {
        rgb = heap_caps_malloc(rgb_size, MALLOC_CAP_8BIT);
    }
    if (rgb == NULL)
    {
        ESP_LOGW(TAG, "tjpgd alloc output %u failed", (unsigned) rgb_size);
        heap_caps_free(pool);
        return false;
    }
    ctx.rgb565 = rgb;
    ctx.out_w = out_w;
    ctx.out_h = out_h;

    int64_t t0 = esp_timer_get_time();
    jr = jd_decomp(&jd, cover_sw_out, scale);
    heap_caps_free(pool);
    if (jr != JDR_OK)
    {
        ESP_LOGW(TAG, "tjpgd decode failed: %d", (int) jr);
        heap_caps_free(rgb);
        return false;
    }
    ESP_LOGD(TAG, "sw jpeg decoded %ux%u (scale 1/%u) in %lld ms", (unsigned) out_w, (unsigned) out_h, 1U << scale,
             (long long) ((esp_timer_get_time() - t0) / 1000));

    out->image.header.magic = LV_IMAGE_HEADER_MAGIC;
    out->image.header.cf = LV_COLOR_FORMAT_RGB565;
    out->image.header.flags = 0;
    out->image.header.w = out_w;
    out->image.header.h = out_h;
    out->image.header.stride = out_w * 2;
    out->image.data_size = (uint32_t) rgb_size;
    out->image.data = rgb;
    out->source_w = jd.width;
    out->source_h = jd.height;

    if (ctx.n_acc > 0)
    {
        out->dominant_rgb = ((ctx.r_acc / ctx.n_acc) << 16) | ((ctx.g_acc / ctx.n_acc) << 8) | (ctx.b_acc / ctx.n_acc);
    }
    else
    {
        out->dominant_rgb = (0x4DU << 16) | (0xA3U << 8) | 0xFFU;
    }
    out->valid = true;
    return true;
}
#endif /* SOC_JPEG_DECODE_SUPPORTED */
