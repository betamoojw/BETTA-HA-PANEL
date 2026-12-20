/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Fetch and decode still images for LVGL within shared transport and memory limits.
 */

#include "camera/camera_store.h"
#include "ha/cover_jpeg.h"
#include "ha/ha_request_epoch.h"
#include "ha_cover_internal.h"
#include "ha_cover_scaler.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "app_config.h"

#include "util/cover_guard.h"

#if SOC_JPEG_DECODE_SUPPORTED
#  define STBI_ONLY_JPEG
#  define STBI_NO_STDIO
#  define STBI_NO_LINEAR
#  define STBI_NO_HDR
#  define STBI_NO_THREAD_LOCALS
#  define STBIDEF             static
#  define STBI_MALLOC(sz)     heap_caps_malloc((sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#  define STBI_REALLOC(p, sz) heap_caps_realloc((p), (sz), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#  define STBI_FREE(p)        heap_caps_free(p)
/* Software JPEG fallback: stb_image by Sean Barrett and contributors
 * (public domain / MIT, dual-licensed), taken from the copy bundled with the
 * LVGL managed component -- not vendored in this repository. */
#  define STB_IMAGE_IMPLEMENTATION
#  include "../../managed_components/lvgl__lvgl/src/libs/gltf/stb_image/stb_image.h"
#endif

#include "drivers/display_init.h"
#include "ha/cover_request_lifetime.h"
#include "ha/ha_auth_state.h"
#include "ha/ha_client.h"

#define TAG "ha_cover"

#define COVER_Q_DEPTH                         4
#define COVER_DISPATCH_LOCK_MS                2000
#define COVER_GATE_POLL_MS                    120
#define COVER_MIN_W                           16
#define COVER_MIN_H                           16
#define COVER_HTTP_WAIT_LOG_MS                5000
#define COVER_HTTP_MIN_INTERNAL_FREE_BYTES    (14U * 1024U)
#define COVER_HTTP_MIN_INTERNAL_LARGEST_BYTES (8U * 1024U)
#define COVER_HTTP_PRESSURE_HOLD_MS           1000
#define COVER_HTTP_MAX_ATTEMPTS               3
#define COVER_HTTP_RETRY_DELAY_MS             1000

typedef struct
{
    char url[512]; /* proxy path or absolute URL */
    int target_w;
    int target_h;
    ha_cover_cb_t cb;
    void *user;
    cover_request_lifetime_t *lifetime;
} cover_req_t;

typedef struct
{
    ha_cover_result_t result;
    ha_cover_cb_t cb;
    void *user;
    cover_request_lifetime_t *lifetime;
} cover_dispatch_t;

static QueueHandle_t s_queue = NULL;
static TaskHandle_t s_task = NULL;
static SemaphoreHandle_t s_lock = NULL;
static SemaphoreHandle_t s_decode_lock = NULL;
static cover_request_lifetime_t *s_requests; /* guarded by s_lock */

static void cover_dispatch_on_lvgl(void *data);

void *cover_heap_calloc(size_t count, size_t size)
{
#if defined(CONFIG_SPIRAM)
    void *ptr = heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr != NULL)
    {
        return ptr;
    }
#endif
    return heap_caps_calloc(count, size, MALLOC_CAP_8BIT);
}

static bool cover_request_cancelled(cover_request_lifetime_t *lifetime)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool cancelled = lifetime->cancelled;
    xSemaphoreGive(s_lock);
    return cancelled || (lifetime->ha_epoch && !ha_request_current(lifetime->ha_epoch));
}

static void cover_request_finish(cover_request_lifetime_t *lifetime)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cover_request_lifetime_remove(&s_requests, lifetime);
    xSemaphoreGive(s_lock);
    heap_caps_free(lifetime);
}

static bool cover_wait_until_http_ready(cover_request_lifetime_t *lifetime)
{
    int64_t last_log_ms = 0;
    for (;;)
    {
        if (cover_request_cancelled(lifetime) || ha_auth_state_blocked())
        {
            ha_client_set_aux_http_pressure(false, 0);
            return false;
        }
        ha_client_set_aux_http_pressure(true, COVER_HTTP_PRESSURE_HOLD_MS);
        bool connected = ha_client_is_connected();
        bool heavy_busy = ha_client_heavy_gate_is_busy();
        size_t free_internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        size_t largest_internal = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        bool heap_ok = (free_internal >= COVER_HTTP_MIN_INTERNAL_FREE_BYTES) && (largest_internal >= COVER_HTTP_MIN_INTERNAL_LARGEST_BYTES);

        if (connected && !heavy_busy && heap_ok)
        {
            return true;
        }

        int64_t now_ms = esp_timer_get_time() / 1000;
        if ((now_ms - last_log_ms) >= COVER_HTTP_WAIT_LOG_MS)
        {
            last_log_ms = now_ms;
            ESP_LOGI(TAG,
                     "Cover HTTP waiting: connected=%d heavy=%d free_internal=%u largest=%u",
                     connected ? 1 : 0,
                     heavy_busy ? 1 : 0,
                     (unsigned) free_internal,
                     (unsigned) largest_internal);
        }

        vTaskDelay(pdMS_TO_TICKS(COVER_GATE_POLL_MS));
        bool cancel_now = cover_request_cancelled(lifetime);
        if (cancel_now)
        {
            ha_client_set_aux_http_pressure(false, 0);
            return false;
        }
    }
}

static bool cover_delay_or_cancel(cover_request_lifetime_t *lifetime, uint32_t delay_ms)
{
    uint32_t elapsed_ms = 0;
    while (elapsed_ms < delay_ms)
    {
        uint32_t step_ms = delay_ms - elapsed_ms;
        if (step_ms > COVER_GATE_POLL_MS)
        {
            step_ms = COVER_GATE_POLL_MS;
        }
        vTaskDelay(pdMS_TO_TICKS(step_ms));
        elapsed_ms += step_ms;

        bool cancel_now = cover_request_cancelled(lifetime);
        if (cancel_now)
        {
            return false;
        }
    }
    return true;
}

static const char *cover_guess_format(const uint8_t *buf, size_t len)
{
    if (cover_is_png(buf, len))
    {
        return "png";
    }
    if (buf != NULL && len >= 2 && buf[0] == 0xFF && buf[1] == 0xD8)
    {
        return "jpeg";
    }
    if (buf != NULL && len >= 12 && memcmp(buf, "RIFF", 4) == 0 && memcmp(buf + 8, "WEBP", 4) == 0)
    {
        return "webp";
    }
    if (buf != NULL && len >= 6 && (memcmp(buf, "GIF87a", 6) == 0 || memcmp(buf, "GIF89a", 6) == 0))
    {
        return "gif";
    }
    return "unknown";
}

#if SOC_JPEG_DECODE_SUPPORTED
static bool cover_decode_stb_jpeg(const uint8_t *jpg, size_t len, int target_w, int target_h, ha_cover_result_t *out)
{
    if (jpg == NULL || out == NULL || len == 0 || len > INT32_MAX)
    {
        return false;
    }

    int info_w = 0;
    int info_h = 0;
    int info_comp = 0;
    if (!stbi_info_from_memory(jpg, (int) len, &info_w, &info_h, &info_comp))
    {
        ESP_LOGW(TAG, "stb jpeg info failed: %s", stbi_failure_reason());
        return false;
    }
    if (info_w <= 0 || info_h <= 0)
    {
        ESP_LOGW(TAG, "stb jpeg invalid dimensions: %dx%d", info_w, info_h);
        return false;
    }

    const uint32_t MAX_PIXELS = 1440U * 1440U;
    if ((uint32_t) info_w * (uint32_t) info_h > MAX_PIXELS)
    {
        ESP_LOGW(TAG, "stb jpeg %dx%d exceeds decode cap, skipping", info_w, info_h);
        return false;
    }

    int src_w = 0;
    int src_h = 0;
    int src_comp = 0;
    int64_t t0 = esp_timer_get_time();
    uint8_t *rgb24 = stbi_load_from_memory(jpg, (int) len, &src_w, &src_h, &src_comp, 3);
    if (rgb24 == NULL)
    {
        cover_log_jpeg_sof(jpg, len);
        ESP_LOGW(TAG, "stb jpeg decode failed: %s (PSRAM after decode: free=%u largest=%u)", stbi_failure_reason(),
                 (unsigned) heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
                 (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        return false;
    }
    if (src_w <= 0 || src_h <= 0)
    {
        ESP_LOGW(TAG, "stb jpeg decoded invalid dimensions: %dx%d", src_w, src_h);
        stbi_image_free(rgb24);
        return false;
    }

    uint32_t out_w = 0;
    uint32_t out_h = 0;
    cover_pick_output_size((uint32_t) src_w, (uint32_t) src_h, target_w, target_h, &out_w, &out_h);
    if (out_w == 0 || out_h == 0)
    {
        stbi_image_free(rgb24);
        return false;
    }

    size_t rgb_size = (size_t) out_w * out_h * 2U;
    uint8_t *rgb565 = (uint8_t *) heap_caps_malloc(rgb_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (rgb565 == NULL)
    {
        rgb565 = (uint8_t *) heap_caps_malloc(rgb_size, MALLOC_CAP_8BIT);
    }
    if (rgb565 == NULL)
    {
        ESP_LOGW(TAG, "stb jpeg alloc output %u failed", (unsigned) rgb_size);
        stbi_image_free(rgb24);
        return false;
    }

    uint32_t r_acc = 0;
    uint32_t g_acc = 0;
    uint32_t b_acc = 0;
    uint32_t n_acc = 0;
    uint16_t *dst = (uint16_t *) rgb565;
    cover_scaler_t scaler;
    if (cover_scaler_begin(&scaler, (uint32_t) src_w, (uint32_t) src_h, out_w, out_h))
    {
        for (int y = 0; y < src_h; y++)
        {
            if (cover_box_add_rgb24_row(&scaler.box, rgb24 + (size_t) y * (uint32_t) src_w * 3U))
            {
                const uint32_t dy = cover_box_ready_row(&scaler.box);
                cover_box_take_rgb565_row(&scaler.box, dst + (size_t) dy * out_w, NULL);
            }
        }
        cover_scaler_end(&scaler);
    }
    else
    {
        for (uint32_t y = 0; y < out_h; y++)
        {
            uint32_t sy = (uint32_t) (((uint64_t) y * (uint32_t) src_h) / out_h);
            const uint8_t *src_row = rgb24 + (size_t) sy * (uint32_t) src_w * 3U;
            for (uint32_t x = 0; x < out_w; x++)
            {
                uint32_t sx = (uint32_t) (((uint64_t) x * (uint32_t) src_w) / out_w);
                const uint8_t *px = src_row + (size_t) sx * 3U;
                dst[(size_t) y * out_w + x] = (uint16_t) (((px[0] & 0xF8) << 8) | ((px[1] & 0xFC) << 3) | (px[2] >> 3));
            }
        }
    }
    /* Dominant colour from a coarse grid of the source, independent of the scaler. */
    for (int y = 0; y < src_h; y += 8)
    {
        const uint8_t *src_row = rgb24 + (size_t) y * (uint32_t) src_w * 3U;
        for (int x = 0; x < src_w; x += 8)
        {
            const uint8_t *px = src_row + (size_t) x * 3U;
            const uint8_t r = px[0];
            const uint8_t g = px[1];
            const uint8_t b = px[2];
            const int lum = (r >> 3) + ((g >> 2) >> 1) + (b >> 3);
            if (lum >= 4 && lum <= 50)
            {
                r_acc += r;
                g_acc += g;
                b_acc += b;
                n_acc++;
            }
        }
    }
    stbi_image_free(rgb24);

    ESP_LOGD(TAG, "stb jpeg decoded %dx%d comp=%d -> %ux%u in %lld ms", src_w, src_h, src_comp, (unsigned) out_w, (unsigned) out_h,
             (long long) ((esp_timer_get_time() - t0) / 1000));

    out->image.header.magic = LV_IMAGE_HEADER_MAGIC;
    out->image.header.cf = LV_COLOR_FORMAT_RGB565;
    out->image.header.flags = 0;
    out->image.header.w = out_w;
    out->image.header.h = out_h;
    out->image.header.stride = out_w * 2U;
    out->image.data_size = (uint32_t) rgb_size;
    out->image.data = rgb565;
    out->source_w = (uint32_t) src_w;
    out->source_h = (uint32_t) src_h;
    out->dominant_rgb =
        n_acc > 0 ? (((r_acc / n_acc) << 16) | ((g_acc / n_acc) << 8) | (b_acc / n_acc)) : ((0x4DU << 16) | (0xA3U << 8) | 0xFFU);
    out->valid = true;
    return true;
}
#endif

/** @brief Decode a downloaded still image while the caller holds s_decode_lock. */
static bool cover_decode_still_jpeg(cover_http_sink_t *sink, int target_w, int target_h, ha_cover_result_t *out)
{
#if SOC_JPEG_DECODE_SUPPORTED
    if (cover_jpeg_software_only(sink->buf, sink->len))
    {
        /* Stripping metadata cannot turn an extended or progressive frame into a baseline frame. */
        return cover_decode_stb_jpeg(sink->buf, sink->len, target_w, target_h, out);
    }
#endif
    if (cover_decode_native_jpeg(sink->buf, sink->len, target_w, target_h, out))
    {
        return true;
    }

    size_t original_len = sink->len;
    sink->len = cover_jpeg_sanitize(sink->buf, original_len);
    if (sink->len != original_len)
    {
        ESP_LOGI(TAG, "retrying sanitized jpeg: len=%u -> %u", (unsigned) original_len, (unsigned) sink->len);
        if (cover_decode_native_jpeg(sink->buf, sink->len, target_w, target_h, out))
        {
            return true;
        }
    }
#if SOC_JPEG_DECODE_SUPPORTED
    ESP_LOGI(TAG, "retrying jpeg with software decoder");
    return cover_decode_stb_jpeg(sink->buf, sink->len, target_w, target_h, out);
#else
    return false;
#endif
}

/* ---- Worker task ---- */

static void cover_task(void *arg)
{
    (void) arg;
    for (;;)
    {
        cover_req_t req;
        if (xQueueReceive(s_queue, &req, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }

        if (cover_request_cancelled(req.lifetime))
        {
            cover_request_finish(req.lifetime);
            continue;
        }

        /* 1) Wait for WS liveness, the heavy WS gate and a small internal
         *    heap/socket reserve. Cover fetches are nice-to-have UI work. */
        if (strncmp(req.url, "betta-camera:", 13) && !cover_wait_until_http_ready(req.lifetime))
        {
            cover_request_finish(req.lifetime);
            continue;
        }

        /* 2) Download with a few delayed retries for transient socket/TLS
         *    pressure. This avoids permanently losing the cover on one low
         *    internal-heap moment. */
        cover_http_sink_t sink = {0};
        esp_err_t download_err = ESP_FAIL;
        bool ok = false;
        bool cancelled_download = false;
        for (uint8_t attempt = 0; attempt < COVER_HTTP_MAX_ATTEMPTS; attempt++)
        {
            if (strncmp(req.url, "betta-camera:", 13) && !cover_wait_until_http_ready(req.lifetime))
            {
                cancelled_download = true;
                break;
            }

            download_err = cover_download(req.url, &sink, req.lifetime->ha_epoch);
            ha_client_set_aux_http_pressure(false, 0);
            if (download_err == ESP_OK)
            {
                ok = true;
                break;
            }

            if (sink.buf != NULL)
            {
                heap_caps_free(sink.buf);
                sink = (cover_http_sink_t) {0};
            }
            if (!cover_download_error_is_retryable(download_err) || attempt + 1 >= COVER_HTTP_MAX_ATTEMPTS)
            {
                break;
            }

            uint32_t retry_ms = COVER_HTTP_RETRY_DELAY_MS * (uint32_t) (attempt + 1U);
            ESP_LOGI(TAG,
                     "Cover HTTP retry %u/%u in %u ms after %s",
                     (unsigned) (attempt + 2U),
                     (unsigned) COVER_HTTP_MAX_ATTEMPTS,
                     (unsigned) retry_ms,
                     esp_err_to_name(download_err));
            if (!cover_delay_or_cancel(req.lifetime, retry_ms))
            {
                cancelled_download = true;
                break;
            }
        }
        ha_client_set_aux_http_pressure(false, 0);
        if (cancelled_download)
        {
            if (sink.buf != NULL)
            {
                heap_caps_free(sink.buf);
            }
            cover_request_finish(req.lifetime);
            continue;
        }

        /* 3) Decode + color */
        ha_cover_result_t result = {0};
        if (ok)
        {
            const char *format = cover_guess_format(sink.buf, sink.len);
            ESP_LOGD(TAG, "cover decode start: format=%s len=%u magic=%02x %02x %02x %02x", format, (unsigned) sink.len,
                     sink.len > 0 ? sink.buf[0] : 0, sink.len > 1 ? sink.buf[1] : 0, sink.len > 2 ? sink.buf[2] : 0,
                     sink.len > 3 ? sink.buf[3] : 0);
            if (cover_is_png(sink.buf, sink.len))
            {
                ok = cover_decode_png(sink.buf, sink.len, req.target_w, req.target_h, &result);
            }
            else if (sink.len >= 2 && sink.buf[0] == 0xFF && sink.buf[1] == 0xD8)
            {
                xSemaphoreTake(s_decode_lock, portMAX_DELAY); /* worker only; shared with MJPEG */
                ok = cover_decode_still_jpeg(&sink, req.target_w, req.target_h, &result);
                xSemaphoreGive(s_decode_lock);
            }
            else
            {
                ESP_LOGW(TAG, "unsupported cover image format: %s len=%u", format, (unsigned) sink.len);
                ok = false;
            }
            if (ok && result.valid && strstr(req.url, "camera_proxy") != NULL)
            {
                cover_downscale_rgb565(&result, req.target_w, req.target_h);
            }
            if (ok && result.valid && result.image.data != NULL)
            {
                ESP_LOGD(TAG, "cover decode ok: cf=%u out=%ux%u stride=%u size=%u src=%ux%u dominant=%06x",
                         (unsigned) result.image.header.cf, (unsigned) result.image.header.w, (unsigned) result.image.header.h,
                         (unsigned) result.image.header.stride, (unsigned) result.image.data_size, (unsigned) result.source_w,
                         (unsigned) result.source_h, (unsigned) (result.dominant_rgb & 0xFFFFFFU));
            }
            else
            {
                ESP_LOGW(TAG, "cover decode failed: format=%s len=%u", format, (unsigned) sink.len);
            }
        }
        if (sink.buf)
        {
            heap_caps_free(sink.buf);
        }

        /* Keep the cancellation ticket alive through LVGL dispatch. */
        bool cancelled_final = cover_request_cancelled(req.lifetime);

        if (cancelled_final)
        {
            ha_cover_result_release(&result);
            cover_request_finish(req.lifetime);
            continue;
        }

        if (req.cb != NULL)
        {
            cover_dispatch_t *disp = (cover_dispatch_t *) cover_heap_calloc(1, sizeof(cover_dispatch_t));
            if (disp == NULL)
            {
                ha_cover_result_release(&result);
                cover_request_finish(req.lifetime);
                continue;
            }
            disp->result = result;
            disp->cb = req.cb;
            disp->user = req.user;
            disp->lifetime = req.lifetime;
            /* lv_async_call() changes LVGL's timer list: only under the display lock (see ha_history.c). */
            bool queued = false;
            if (display_lock(COVER_DISPATCH_LOCK_MS))
            {
                queued = lv_async_call(cover_dispatch_on_lvgl, disp) == LV_RESULT_OK;
                display_unlock();
            }
            if (!queued)
            {
                ha_cover_result_release(&result);
                heap_caps_free(disp);
                cover_request_finish(req.lifetime);
            }
        }
        else
        {
            ha_cover_result_release(&result);
            cover_request_finish(req.lifetime);
        }
    }
}

static void cover_dispatch_on_lvgl(void *data)
{
    cover_dispatch_t *disp = (cover_dispatch_t *) data;
    if (disp == NULL)
    {
        return;
    }
    /* Final cancel check on the LVGL side – the consumer may have been
     * destroyed between enqueue and dispatch. */
    bool cancelled = cover_request_cancelled(disp->lifetime);

    if (!cancelled)
    {
        disp->cb(disp->user, &disp->result);
    }
    else
    {
        ha_cover_result_release(&disp->result);
    }
    /* If the callback did not keep the buffer, it must have called
     * ha_cover_result_release() which frees it. We cannot free here without
     * double-free risk; the contract is: callback owns the buffer. */
    cover_request_finish(disp->lifetime);
    heap_caps_free(disp);
}

/* ---- Public API ---- */

esp_err_t ha_cover_fetcher_init(void)
{
    if (s_task != NULL)
    {
        return ESP_OK;
    }
    s_lock = xSemaphoreCreateMutex();
    s_decode_lock = xSemaphoreCreateMutex();
    s_queue = xQueueCreate(COVER_Q_DEPTH, sizeof(cover_req_t));
    if (s_lock == NULL || s_decode_lock == NULL || s_queue == NULL)
    {
        return ESP_ERR_NO_MEM;
    }

#if SOC_JPEG_DECODE_SUPPORTED
    if (cover_jpeg_engine_init() != ESP_OK)
    {
        return ESP_FAIL;
    }
#endif

    /* Low priority (below HA WS RX task). Run on core 1 to keep core 0
     * for the HA WS / LVGL path. */
    BaseType_t ok;
/* the stack lives in PSRAM: the task used under 2.2 KB of 8 KB, and it never touches flash */
#if CONFIG_SPIRAM && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM
    ok = xTaskCreatePinnedToCoreWithCaps(cover_task, "ha_cover", APP_HA_COVER_TASK_STACK, NULL, APP_HA_COVER_TASK_PRIO, &s_task, 1,
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    ok = xTaskCreatePinnedToCore(cover_task, "ha_cover", APP_HA_COVER_TASK_STACK, NULL, APP_HA_COVER_TASK_PRIO, &s_task, 1);
#endif
    if (ok != pdPASS)
    {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t ha_cover_fetcher_request(const char *entity_picture, int target_w, int target_h, ha_cover_cb_t cb, void *user)
{
    if (s_queue == NULL)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (entity_picture == NULL || entity_picture[0] == '\0' || cb == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    bool ha = strncmp(entity_picture, "betta-camera:", 13) || camera_store_uses_ha(entity_picture + 13);
    uint32_t epoch = ha ? ha_client_epoch() : 0;
    if (ha &&
        (!ha_request_current(epoch) || ha_auth_state_blocked() || (cover_url_is_camera_proxy(entity_picture) && !ha_client_is_connected())))
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (target_w < COVER_MIN_W)
    {
        target_w = COVER_MIN_W;
    }
    if (target_h < COVER_MIN_H)
    {
        target_h = COVER_MIN_H;
    }

    cover_req_t req = {0};
    snprintf(req.url, sizeof(req.url), "%s", entity_picture);
    req.target_w = target_w;
    req.target_h = target_h;
    req.cb = cb;
    req.user = user;

    req.lifetime = cover_heap_calloc(1, sizeof(*req.lifetime));
    if (!req.lifetime)
    {
        return ESP_ERR_NO_MEM;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cover_request_lifetime_cancel(s_requests, user); /* only the newest request may answer this consumer */
    cover_request_lifetime_add(&s_requests, req.lifetime, user);
    req.lifetime->camera = cover_url_is_camera_proxy(entity_picture);
    req.lifetime->ha_epoch = epoch;
    xSemaphoreGive(s_lock);

    if (xQueueSend(s_queue, &req, 0) != pdTRUE)
    {
        /* Drop-oldest policy: the newest entity_picture supersedes any stale
         * queued request for the same consumer anyway. */
        cover_req_t drop;
        if (xQueueReceive(s_queue, &drop, 0) == pdTRUE)
        {
            /* The dropped request is never answered: its consumer has to cope (the camera tile times out). */
            ESP_LOGW(TAG, "cover queue full: dropped the oldest %s request", cover_url_kind(drop.url));
            cover_request_finish(drop.lifetime);
        }
        if (xQueueSend(s_queue, &req, 0) != pdTRUE)
        {
            cover_request_finish(req.lifetime);
            return ESP_ERR_NO_MEM;
        }
    }
    return ESP_OK;
}

void ha_cover_fetcher_cancel(void *user)
{
    if (s_lock == NULL)
    {
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cover_request_lifetime_cancel(s_requests, user);
    xSemaphoreGive(s_lock);
}

void ha_cover_fetcher_cancel_cameras(void)
{
    if (s_lock == NULL)
    {
        return;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cover_request_lifetime_cancel_cameras(s_requests);
    xSemaphoreGive(s_lock);
}

void ha_cover_result_release(ha_cover_result_t *result)
{
    if (result == NULL || !result->valid)
    {
        return;
    }
    if (result->image.data)
    {
        heap_caps_free((void *) result->image.data);
        result->image.data = NULL;
    }
    result->valid = false;
}

bool ha_cover_fetcher_decode_jpeg(const uint8_t *jpeg, size_t length, int width, int height, ha_cover_result_t *out)
{
    if (!out || !jpeg || !length || !s_decode_lock || xSemaphoreTake(s_decode_lock, pdMS_TO_TICKS(2500)) != pdTRUE)
    {
        return false;
    }
    memset(out, 0, sizeof(*out));
    bool ok = cover_decode_native_jpeg(jpeg, length, width, height, out);
    xSemaphoreGive(s_decode_lock);
    if (ok)
    {
        cover_downscale_rgb565(out, width, height);
    }
    return ok;
}
