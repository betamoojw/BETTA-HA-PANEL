/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Display-locked LVGL frame capture and BMP screenshot responses.
 */
#include "api/api_routes.h"
#include "api/api_screenshot_capture.h"
#include "api/screenshot_region.h"

#include <inttypes.h>
#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "drivers/display_init.h"
#include "lvgl.h"
#if LV_USE_SNAPSHOT
/* Use LVGL 9.6's own cover test, also used by its snapshot/refresh paths. */
#  include "src/core/lv_refr_private.h"
#endif
#include "util/log_tags.h"
#if LV_USE_LZ4_INTERNAL
#  include "src/libs/lz4/lz4.h"
#endif

#define SCREENSHOT_LOCK_TIMEOUT_MS 1500U

static void set_common_headers(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

static esp_err_t send_text_error(httpd_req_t *req, const char *status, const char *message)
{
    set_common_headers(req);
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, message);
}

static void write_u16_le(uint8_t *dst, uint16_t value)
{
    dst[0] = (uint8_t) (value & 0xffU);
    dst[1] = (uint8_t) ((value >> 8) & 0xffU);
}

static void write_u32_le(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t) (value & 0xffU);
    dst[1] = (uint8_t) ((value >> 8) & 0xffU);
    dst[2] = (uint8_t) ((value >> 16) & 0xffU);
    dst[3] = (uint8_t) ((value >> 24) & 0xffU);
}

#if LV_USE_LZ4_INTERNAL
/* The ordinary path keeps raw bands. When those would exhaust PSRAM, pack
 * independent LZ4 bands in a bounded pool. Keep metadata and LZ4 state off
 * the HTTP stack. The ARGB overlay scratch doubles as compression output. */
struct screenshot_packed
{
    uint8_t *blocks[SCREENSHOT_MAX_BANDS];
    int lengths[SCREENSHOT_MAX_BANDS];
    uint8_t *rgb;
    void *state;
    unsigned count, current;
    size_t used, block_size;
};

#  if LV_USE_SNAPSHOT
#    define PACKED_BUDGET  (1024U * 1024U)
#    define CAPTURE_MARGIN (128U * 1024U)

static bool packed_allocate(screenshot_frame_t *frame, size_t block_size, unsigned frame_caps)
{
    const unsigned caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    struct screenshot_packed *p = heap_caps_malloc(sizeof(*p), caps);
    if (!p)
    {
        return false;
    }
    memset(p, 0, sizeof(*p));
    frame->packed = p;
    p->block_size = block_size;
    p->rgb = heap_caps_aligned_alloc(16, block_size / 4U * 3U, frame_caps);
    p->state = heap_caps_aligned_alloc(16, LZ4_sizeofState(), caps);
    if (!p->rgb || !p->state)
    {
        return false;
    }
    size_t available = heap_caps_get_free_size(caps);
    if (available <= block_size + CAPTURE_MARGIN)
    {
        return false;
    }
    available -= block_size + CAPTURE_MARGIN; /* Overlay scratch and room for LVGL. */
    if (available > PACKED_BUDGET)
    {
        available = PACKED_BUDGET;
    }
    while (p->count < frame->count && available >= block_size)
    {
        p->blocks[p->count] = heap_caps_malloc(block_size, caps);
        if (!p->blocks[p->count])
        {
            return false;
        }
        p->count++;
        available -= block_size;
    }
    return p->count != 0;
}

static bool pack_band(screenshot_frame_t *frame, unsigned band, size_t size, uint8_t *scratch)
{
    struct screenshot_packed *p = frame->packed;
    int n = LZ4_compress_fast_extState(p->state, (const char *) p->rgb, (char *) scratch, (int) size, (int) p->block_size, 1);
    if (n <= 0 || (size_t) n > p->block_size)
    {
        return false;
    }
    if ((size_t) n > p->block_size - p->used)
    {
        if (++p->current == p->count)
        {
            return false;
        }
        p->used = 0;
    }
    frame->bands[band] = p->blocks[p->current] + p->used;
    memcpy(frame->bands[band], scratch, (size_t) n);
    p->lengths[band] = n;
    p->used += (size_t) n;
    return true;
}
#  endif
#endif

const uint8_t *screenshot_frame_band(const screenshot_frame_t *frame, uint32_t index)
{
#if LV_USE_LZ4_INTERNAL
    const struct screenshot_packed *p = frame->packed;
    if (p)
    {
        uint32_t rows = frame->height - index * frame->band_rows;
        if (rows > frame->band_rows)
        {
            rows = frame->band_rows;
        }
        int size = (int) (frame->width * rows * 3U);
        int decoded = LZ4_decompress_safe((const char *) frame->bands[index], (char *) p->rgb, p->lengths[index], size);
        return decoded == size ? p->rgb : NULL;
    }
#endif
    return frame->bands[index];
}

void screenshot_frame_free(screenshot_frame_t *frame)
{
#if LV_USE_LZ4_INTERNAL
    struct screenshot_packed *p = frame->packed;
    if (p)
    {
        while (p->count)
        {
            heap_caps_free(p->blocks[--p->count]);
        }
        heap_caps_free(p->rgb);
        heap_caps_free(p->state);
        heap_caps_free(p);
        memset(frame, 0, sizeof(*frame));
        return;
    }
#endif
    for (unsigned i = 0; i < frame->count; i++)
    {
        heap_caps_free(frame->bands[i]);
        frame->bands[i] = NULL;
    }
    frame->count = 0;
}

#if LV_USE_SNAPSHOT
/** @details
 * Allocate bands outside the display lock, then recheck geometry and capture
 * all bands under one lock acquisition. Encoding and network transfer use
 * only the completed frame and do not hold the display lock.
 */
screenshot_result_t api_screenshot_capture(const char *format, screenshot_frame_t *frame, screenshot_mode_t mode)
{
    *frame = (screenshot_frame_t) {0};
    screenshot_result_t result = SCREENSHOT_FAILED;
    const unsigned caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT;
    const char *stage = "display.lock";
    unsigned band = 0;
    int64_t started = esp_timer_get_time(), acquired = 0, wait_us = 0, hold_us = 0;
    bool locked = false, ok = false;
    uint8_t *workspace = NULL;
    lv_display_t *display = NULL;
    size_t free_psram, largest;
    if (!display_lock(SCREENSHOT_LOCK_TIMEOUT_MS))
    {
        result = SCREENSHOT_BUSY;
        goto finish;
    }
    acquired = esp_timer_get_time();
    wait_us = acquired - started;
    locked = true;
    stage = "display.geometry";
    display = lv_display_get_default();
    if (!display)
        goto finish;
    int32_t width = lv_display_get_horizontal_resolution(display);
    int32_t height = lv_display_get_vertical_resolution(display);
    if (width <= 0 || height <= 0 || (uint32_t) width > SCREENSHOT_MAX_DIMENSION || (uint32_t) height > SCREENSHOT_MAX_DIMENSION)
        goto finish;
    frame->width = (uint32_t) width;
    frame->height = (uint32_t) height;
    /* Allocate outside the display lock. Geometry is revalidated before any
     * rendering, and all bands are captured under one subsequent lock. */
    hold_us += esp_timer_get_time() - acquired;
    display_unlock();
    locked = false;
    /* The fixed pointer table also bounds a compact frame. Keep 32 rows
     * for taller displays so the retry never grows the HTTP stack. */
    frame->band_rows = mode == SCREENSHOT_COMPACT && frame->height <= SCREENSHOT_MAX_BANDS * 16U ? 16U : SCREENSHOT_BAND_ROWS;
    frame->count = (frame->height + frame->band_rows - 1) / frame->band_rows;
    stage = "frame.allocate";
    result = SCREENSHOT_NO_MEMORY;
    unsigned frame_caps = caps;
#  if CONFIG_SPIRAM_ENC_EXEMPT
    /* The JPEG DMA codec cannot read encrypted PSRAM. */
    frame_caps = MALLOC_CAP_SPIRAM_NO_ENC | MALLOC_CAP_8BIT;
#  endif
    uint32_t rows = frame->height < frame->band_rows ? frame->height : frame->band_rows;
    size_t needed = (size_t) frame->width * rows * 4U;
#  if LV_USE_LZ4_INTERNAL
    size_t raw = (size_t) frame->width * frame->height * 3U;
    if (mode == SCREENSHOT_COMPACT ||
        (mode == SCREENSHOT_AUTO && raw > PACKED_BUDGET && heap_caps_get_free_size(caps) < raw + needed + CAPTURE_MARGIN))
    {
        stage = "packed.allocate";
        if (!packed_allocate(frame, needed, frame_caps))
        {
            goto finish;
        }
    }
#  else
    if (mode == SCREENSHOT_COMPACT)
    {
        result = SCREENSHOT_FAILED;
        goto finish;
    }
#  endif
    for (band = 0; !frame->packed && band < frame->count; band++)
    {
        rows = frame->height - band * frame->band_rows;
        if (rows > frame->band_rows)
        {
            rows = frame->band_rows;
        }
        /* Hardware JPEG input must be DMA-aligned, including short last bands. */
        frame->bands[band] = heap_caps_aligned_alloc(16, (size_t) frame->width * rows * 3U, frame_caps);
        if (!frame->bands[band])
            goto finish;
    }
    stage = "top.allocate";
    workspace = heap_caps_malloc(needed, caps);
    if (!workspace)
        goto finish;
    result = SCREENSHOT_FAILED;
    stage = "display.lock";
    started = esp_timer_get_time();
    if (!display_lock(SCREENSHOT_LOCK_TIMEOUT_MS))
    {
        result = SCREENSHOT_BUSY;
        goto finish;
    }
    acquired = esp_timer_get_time();
    wait_us += acquired - started;
    locked = true;
    stage = "display.geometry";
    if (display != lv_display_get_default() || frame->width != (uint32_t) lv_display_get_horizontal_resolution(display) ||
        frame->height != (uint32_t) lv_display_get_vertical_resolution(display))
        goto finish;
    lv_obj_t *top = lv_layer_top(), *screen = lv_screen_active();
    lv_obj_update_layout(top);
    lv_obj_update_layout(screen);
    const lv_area_t full = {0, 0, (int32_t) frame->width - 1, (int32_t) frame->height - 1};
    const bool cover = lv_refr_get_top_obj(&full, top) != NULL;
    for (band = 0; band < frame->count; band++)
    {
        uint32_t y = band * frame->band_rows;
        rows = frame->height - y;
        if (rows > frame->band_rows)
        {
            rows = frame->band_rows;
        }
        lv_area_t area = {0, (int32_t) y, (int32_t) frame->width - 1, (int32_t) (y + rows) - 1};
        size_t pixels = (size_t) frame->width * rows;
        uint8_t *rgb = frame->bands[band];
#  if LV_USE_LZ4_INTERNAL
        if (frame->packed)
        {
            rgb = frame->packed->rgb;
        }
#  endif
        if (cover)
        {
            stage = "cover.render";
            if (!screenshot_render_region(top, LV_COLOR_FORMAT_RGB888, &area, rgb, pixels * 3U))
                goto finish;
        }
        else
        {
            stage = "top.render";
            if (!screenshot_render_region(top, LV_COLOR_FORMAT_ARGB8888, &area, workspace, pixels * 4U))
                goto finish;
            stage = "screen.render";
            if (!screenshot_render_region(screen, LV_COLOR_FORMAT_RGB888, &area, rgb, pixels * 3U))
                goto finish;
            for (size_t p = 0; p < pixels; p++)
            {
                uint32_t a = workspace[p * 4U + 3U];
                if (!a)
                    continue;
                for (unsigned c = 0; c < 3; c++)
                    rgb[p * 3U + c] = (uint8_t) ((workspace[p * 4U + c] * a + rgb[p * 3U + c] * (255U - a)) / 255U);
            }
        }
#  if LV_USE_LZ4_INTERNAL
        if (frame->packed)
        {
            stage = "frame.pack";
            if (!pack_band(frame, band, pixels * 3U, workspace))
            {
                goto finish;
            }
        }
#  endif
    }
    ok = true;
    stage = frame->packed ? "complete.packed" : "complete";
finish:
    if (result == SCREENSHOT_BUSY)
    {
        wait_us += esp_timer_get_time() - started;
    }
    /* Keep failure evidence before releasing owned memory. These are samples,
     * not an atomic reservation or a whole-device peak. */
    free_psram = heap_caps_get_free_size(caps);
    largest = heap_caps_get_largest_free_block(caps);
    if (locked)
    {
        hold_us += esp_timer_get_time() - acquired;
        display_unlock();
    }
    ESP_LOGI(TAG_HTTP,
             "Screenshot %s capture=%s stage=%s band=%u size=%" PRIu32 "x%" PRIu32 " psram_free=%zu psram_largest=%zu wait_us=%" PRId64
             " hold_us=%" PRId64,
             format, ok ? "ok" : "failed", stage, band, frame->width, frame->height, free_psram, largest, wait_us, hold_us);
    heap_caps_free(workspace);
    if (!ok)
        screenshot_frame_free(frame);
#  if LV_USE_LZ4_INTERNAL
    else if (frame->packed)
    {
        struct screenshot_packed *p = frame->packed;
        heap_caps_free(p->state);
        p->state = NULL;
        while (p->count > p->current + 1)
        {
            heap_caps_free(p->blocks[--p->count]);
        }
    }
#  endif
    return ok ? SCREENSHOT_OK : result;
}
#endif

/** @brief Stream captured BGR rows in bottom-up BMP order with four-byte row alignment. */
esp_err_t api_screenshot_bmp_get_handler(httpd_req_t *req)
{
#if !LV_USE_SNAPSHOT
    return send_text_error(req, "501 Not Implemented", "LVGL snapshot support is disabled");
#else
    screenshot_frame_t frame;
    screenshot_result_t result = api_screenshot_capture("BMP", &frame, SCREENSHOT_RAW);
    if (result != SCREENSHOT_OK)
    {
        bool busy = result == SCREENSHOT_BUSY;
        return send_text_error(req, busy ? "503 Service Unavailable" : "500 Internal Server Error",
                               busy ? "Display is busy" : "Failed to capture screenshot");
    }
    const uint32_t row_bytes = frame.width * 3U;
    const uint32_t stride = (row_bytes + 3U) & ~3U;
    uint8_t header[54] = {'B', 'M'};
    write_u32_le(header + 2, 54U + stride * frame.height);
    write_u32_le(header + 10, 54);
    write_u32_le(header + 14, 40);
    write_u32_le(header + 18, frame.width);
    write_u32_le(header + 22, frame.height);
    write_u16_le(header + 26, 1);
    write_u16_le(header + 28, 24);
    write_u32_le(header + 34, stride * frame.height);
    write_u32_le(header + 38, 2835);
    write_u32_le(header + 42, 2835);
    set_common_headers(req);
    httpd_resp_set_type(req, "image/bmp");
    esp_err_t err = httpd_resp_send_chunk(req, (const char *) header, sizeof(header));
    static const char padding[3] = {0};
    for (uint32_t y = frame.height; y && err == ESP_OK; y--)
    {
        const uint8_t *row = frame.bands[(y - 1) / SCREENSHOT_BAND_ROWS] + ((y - 1) % SCREENSHOT_BAND_ROWS) * row_bytes;
        err = httpd_resp_send_chunk(req, (const char *) row, row_bytes);
        if (err == ESP_OK && stride != row_bytes)
            err = httpd_resp_send_chunk(req, padding, stride - row_bytes);
    }
    if (err == ESP_OK)
        err = httpd_resp_send_chunk(req, NULL, 0);
    screenshot_frame_free(&frame);
    return err;
#endif
}
