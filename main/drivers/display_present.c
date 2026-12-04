/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
#include "drivers/display_present.h"
#include <stdatomic.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#if defined(BETTA_PANEL10_CAMERA_DIAG)
#  include "drivers/panel10_camera_diag.h"
_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "DPI timing needs lock-free ISR counters");
#endif

struct display_present {
    esp_lcd_panel_handle_t panel;
    uint16_t width, height;
    uint16_t *front, *back;
    SemaphoreHandle_t completed;
    atomic_uint frame_seq;
    unsigned submitted;
    int64_t deadline;
    display_rect_t dirty;
    bool pending, dirty_valid;
    bool failed;
#if defined(BETTA_PANEL10_CAMERA_DIAG)
    int64_t last_complete_us, next_sample_us;
    atomic_uint period_us, unusual_count, ready;
    uint32_t unusual_end_us, unusual_period_us;
#endif
};

#if defined(BETTA_PANEL10_CAMERA_DIAG)
/* JD9365's programmed 880 x 1326 clocks at 80 MHz imply ~14.6 ms.
 * Observe DMA callback spacing only. No DSI status or optical feedback. */
static void IRAM_ATTR trace_complete(display_present_t *ctx)
{
    if (!panel10_diag_active())
    {
        if (ctx->last_complete_us >= 0)
        {
            ctx->last_complete_us = -1;
            atomic_store(&ctx->period_us, UINT32_MAX);
            atomic_store(&ctx->unusual_count, 0);
            /* Drop unread data (1), never release a slot held by the reader (2). */
            unsigned unread = 1;
            atomic_compare_exchange_strong(&ctx->ready, &unread, 0);
        }
        return;
    }
    const int64_t now = esp_timer_get_time();
    const int64_t prev = ctx->last_complete_us;
    ctx->last_complete_us = now;
    if (prev < 0)
    {
        return;
    }
    const unsigned period = now - prev > INT32_MAX ? INT32_MAX : (unsigned) (now - prev);
    atomic_store_explicit(&ctx->period_us, period, memory_order_relaxed);
    if (period < 8000 || period > 25000)
    {
        atomic_fetch_add_explicit(&ctx->unusual_count, 1, memory_order_relaxed);
        /* One ISR writer, one UI reader. Preserve the first outlier until
         * a submit reads it, counting any others without blocking the ISR. */
        if (!atomic_load_explicit(&ctx->ready, memory_order_acquire))
        {
            ctx->unusual_end_us = (uint32_t) now;
            ctx->unusual_period_us = period;
            atomic_store_explicit(&ctx->ready, 1, memory_order_release);
        }
    }
}

/* Read native RGB565 at 64 cell centers immediately before the page flip.
 * Approximate BT.709 luma (weights / 256) with a 2/3 threshold for pale
 * and cyan washes. Only the count leaves this function. */
static unsigned bright_samples(const display_present_t *ctx)
{
    unsigned count = 0;
    for (unsigned y = 0; y < 8; ++y)
    {
        const size_t row = ((2 * y + 1) * ctx->height / 16) * ctx->width;
        for (unsigned x = 0; x < 8; ++x)
        {
            const uint16_t pixel = ctx->back[row + (2 * x + 1) * ctx->width / 16];
            const unsigned r = pixel >> 11, g = (pixel >> 5) & 63, b = pixel & 31;
            const unsigned luma = (54 * r + 19 * b) * 63 + 183 * g * 31;
            count += luma >= 256 * 31 * 63 * 2 / 3;
        }
    }
    return count;
}

static void trace_submit(display_present_t *ctx, int bright)
{
    if (bright < 0)
    {
        ctx->next_sample_us = 0;
        return;
    }
    panel10_diag_mark("dpi_submit", ctx->submitted, bright);
    unsigned unread = 1;
    if (atomic_compare_exchange_strong(&ctx->ready, &unread, 2))
    {
        panel10_diag_mark("dpi_interval", ctx->unusual_end_us, ctx->unusual_period_us);
        atomic_store_explicit(&ctx->ready, 0, memory_order_release);
    }
    const int64_t now = esp_timer_get_time();
    const unsigned period = atomic_load_explicit(&ctx->period_us, memory_order_relaxed);
    if (period != UINT32_MAX && now >= ctx->next_sample_us)
    {
        panel10_diag_mark("dpi_sample", period, atomic_load_explicit(&ctx->unusual_count, memory_order_relaxed));
        ctx->next_sample_us = now + 1000000;
    }
}
#endif

static bool IRAM_ATTR frame_complete(esp_lcd_panel_handle_t panel,
                                     esp_lcd_dpi_panel_event_data_t *event, void *user)
{
    (void)panel;
    (void)event;
    display_present_t *ctx = user;
#if defined(BETTA_PANEL10_CAMERA_DIAG)
    trace_complete(ctx);
#endif
    atomic_fetch_add_explicit(&ctx->frame_seq, 1, memory_order_release);
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(ctx->completed, &woken);
    return woken == pdTRUE;
}

display_present_t *display_present_create(esp_lcd_panel_handle_t panel,
                                          uint16_t width, uint16_t height)
{
    if (!panel || !width || !height) return NULL;
    display_present_t *ctx = heap_caps_calloc(1, sizeof(*ctx), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!ctx) return NULL;
    ctx->panel = panel;
    ctx->width = width;
    ctx->height = height;
    atomic_init(&ctx->frame_seq, 0);
#if defined(BETTA_PANEL10_CAMERA_DIAG)
    ctx->last_complete_us = -1;
    atomic_init(&ctx->period_us, UINT32_MAX);
    atomic_init(&ctx->unusual_count, 0);
    atomic_init(&ctx->ready, 0);
#endif
    /* IDF initializes the DPI driver on framebuffer zero. The adapter has not
     * started yet, so no application drawing or buffer switch can precede us. */
    void *front = NULL, *back = NULL;
    if (esp_lcd_dpi_panel_get_frame_buffer(panel, 2, &front, &back) != ESP_OK ||
            !front || !back || front == back) goto fail;
    ctx->front = front;
    ctx->back = back;
    ctx->completed = xSemaphoreCreateBinary();
    if (!ctx->completed) goto fail;
    memcpy(ctx->back, ctx->front, (size_t)width * height * sizeof(uint16_t));
    /* DPI is already scanning, but no owner has installed callbacks. Set the
     * context while callbacks are null before publishing the ISR function. */
    const esp_lcd_dpi_panel_event_callbacks_t none = {0};
    if (esp_lcd_dpi_panel_register_event_callbacks(panel, &none, ctx) != ESP_OK) goto fail;
    const esp_lcd_dpi_panel_event_callbacks_t callbacks = {.on_frame_buf_complete = frame_complete};
    if (esp_lcd_dpi_panel_register_event_callbacks(panel, &callbacks, ctx) != ESP_OK) goto fail;
    return ctx;
fail:
    if (ctx->completed) vSemaphoreDelete(ctx->completed);
    heap_caps_free(ctx);
    return NULL;
}

static esp_err_t acquire_back_buffer(display_present_t *ctx)
{
    if (!ctx->pending) return ESP_OK;
    /* A callback racing the submission may belong to the previous frame.
     * Require two later DMA frame completions before reusing the old front.
     * Wait on the next write, allowing the UI lock to be released after submit.
     * Semaphore tokens are wakeups only; the sequence rejects stale tokens. */
    while ((unsigned)(atomic_load_explicit(&ctx->frame_seq, memory_order_acquire) - ctx->submitted) < 2U) {
        const int64_t left_us = ctx->deadline - esp_timer_get_time();
        if (left_us <= 0)
        {
            ctx->failed = true;
#if defined(BETTA_PANEL10_CAMERA_DIAG)
            panel10_diag_mark("dpi_timeout", ctx->submitted, atomic_load_explicit(&ctx->frame_seq, memory_order_relaxed));
#endif
            return ESP_ERR_TIMEOUT;
        }
        xSemaphoreTake(ctx->completed, pdMS_TO_TICKS((left_us + 999) / 1000));
    }
    uint16_t *old_front = ctx->front;
    ctx->front = ctx->back;
    ctx->back = old_front;
    /* Both buffers began equal. Repair only the preceding frame's changed
     * bounds, instead of copying 2 MiB for a clock tick or tiny indicator. */
    const size_t bytes = (size_t)(ctx->dirty.x2 - ctx->dirty.x1) * sizeof(uint16_t);
    for (int y = ctx->dirty.y1; y < ctx->dirty.y2; ++y) {
        const size_t offset = (size_t)y * ctx->width + ctx->dirty.x1;
        memcpy(ctx->back + offset, ctx->front + offset, bytes);
    }
    ctx->pending = ctx->dirty_valid = false;
    return ESP_OK;
}

esp_err_t display_present_write(display_present_t *ctx, display_rect_t area,
                                const void *pixels, bool last)
{
    if (!ctx || !pixels) return ESP_ERR_INVALID_ARG;
    if (ctx->failed) return ESP_ERR_INVALID_STATE;
    if (area.x1 < 0 || area.y1 < 0 || area.x2 > ctx->width || area.y2 > ctx->height ||
            area.x2 <= area.x1 || area.y2 <= area.y1) return ESP_ERR_INVALID_ARG;
    esp_err_t err = acquire_back_buffer(ctx);
    if (err != ESP_OK) return err;
    const uint16_t *src = pixels;
    const size_t row_pixels = area.x2 - area.x1;
    for (int y = area.y1; y < area.y2; ++y) {
        memcpy(ctx->back + (size_t)y * ctx->width + area.x1, src, row_pixels * sizeof(uint16_t));
        src += row_pixels;
    }
    if (!ctx->dirty_valid) ctx->dirty = area;
    else {
        if (area.x1 < ctx->dirty.x1) ctx->dirty.x1 = area.x1;
        if (area.y1 < ctx->dirty.y1) ctx->dirty.y1 = area.y1;
        if (area.x2 > ctx->dirty.x2) ctx->dirty.x2 = area.x2;
        if (area.y2 > ctx->dirty.y2) ctx->dirty.y2 = area.y2;
    }
    ctx->dirty_valid = true;
    if (!last) return ESP_OK;

#if defined(BETTA_PANEL10_CAMERA_DIAG)
    const int bright = panel10_diag_active() ? (int) bright_samples(ctx) : -1;
#endif
    /* A framebuffer pointer selects IDF's cache-writeback + page-flip path;
     * no DMA2D copy can overwrite the buffer currently being scanned out. */
    err = esp_lcd_panel_draw_bitmap(ctx->panel, 0, 0, ctx->width, ctx->height, ctx->back);
    if (err != ESP_OK)
    {
        ctx->failed = true;
#if defined(BETTA_PANEL10_CAMERA_DIAG)
        panel10_diag_mark("dpi_error", atomic_load_explicit(&ctx->frame_seq, memory_order_relaxed), err);
#endif
        return err;
    }
    ctx->submitted = atomic_load_explicit(&ctx->frame_seq, memory_order_acquire);
    ctx->deadline = esp_timer_get_time() + 1000000;
    ctx->pending = true;
#if defined(BETTA_PANEL10_CAMERA_DIAG)
    trace_submit(ctx, bright);
#endif
    return ESP_OK;
}
