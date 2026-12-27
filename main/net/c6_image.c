/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Unpack and verify the embedded ESP-Hosted coprocessor image.
 *
 * The archive contains a magic value, little-endian decoded length and SHA-256
 * followed by zlib data. Accept only a complete stream with the expected digest.
 */
#include "net/c6_image.h"
#include <stdbool.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "util/sha256_soft.h"
#include "zlib.h"

#if CONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS
#  include "esp_log.h"
#  include "freertos/FreeRTOS.h"
#  include "freertos/task.h"

/* Boot and deferred updates are serialized. Each unpack owns a separate peak. */
static struct
{
    unsigned attempt;
    unsigned allocations;
    size_t raw;
    size_t zlib;
    size_t peak;
} s_trace;

void c6_image_trace(const char *stage, size_t offset)
{
    multi_heap_info_t psram, internal, dma;
    heap_caps_get_info(&psram, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    heap_caps_get_info(&internal, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    heap_caps_get_info(&dma, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    ESP_LOGI("c6_diag",
             "attempt=%u task=%s stage=%s offset=%zu raw=%zu zlib=%zu peak=%zu allocs=%u psram=%zu/%zu int=%zu/%zu min_int=%zu dma=%zu/%zu "
             "stack_min=%u",
             s_trace.attempt, pcTaskGetName(NULL), stage, offset, s_trace.raw, s_trace.zlib, s_trace.peak, s_trace.allocations,
             psram.total_free_bytes, psram.largest_free_block, internal.total_free_bytes, internal.largest_free_block,
             internal.minimum_free_bytes, dma.total_free_bytes, dma.largest_free_block, (unsigned) uxTaskGetStackHighWaterMark(NULL));
}

void c6_image_trace_released(void)
{
    s_trace.raw = 0;
    c6_image_trace("release", 0);
}
#endif

static voidpf image_alloc(voidpf opaque, uInt count, uInt size)
{
    (void) opaque;
    void *memory = heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#if CONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS
    if (memory != NULL)
    {
        s_trace.allocations++;
        s_trace.zlib += heap_caps_get_allocated_size(memory);
        if (s_trace.raw + s_trace.zlib > s_trace.peak)
        {
            s_trace.peak = s_trace.raw + s_trace.zlib;
        }
    }
#endif
    return memory;
}

static void image_free(voidpf opaque, voidpf memory)
{
    (void) opaque;
#if CONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS
    if (memory != NULL)
    {
        s_trace.zlib -= heap_caps_get_allocated_size(memory);
    }
#endif
    heap_caps_free(memory);
}

esp_err_t c6_image_unpack(const uint8_t *archive, size_t archive_size, uint8_t **data, size_t *size)
{
    if (data == NULL || size == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }
    *data = NULL;
    *size = 0;
    if (archive == NULL || archive_size <= 40 || archive_size > 4 * 1024 * 1024 || memcmp(archive, "BC6Z", 4) != 0)
    {
        return ESP_ERR_INVALID_SIZE;
    }
    const uint32_t raw_size =
        (uint32_t) archive[4] | ((uint32_t) archive[5] << 8) | ((uint32_t) archive[6] << 16) | ((uint32_t) archive[7] << 24);
    if (raw_size < 288 || raw_size > 4 * 1024 * 1024)
    {
        return ESP_ERR_INVALID_SIZE;
    }
#if CONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS
    s_trace.attempt++;
    s_trace.allocations = 0;
    s_trace.peak = 0;
    c6_image_trace("start", 0);
#endif
    uint8_t *raw = heap_caps_malloc(raw_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (raw == NULL)
    {
        c6_image_trace("raw_oom", 0);
        return ESP_ERR_NO_MEM;
    }
#if CONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS
    s_trace.allocations++;
    s_trace.raw = heap_caps_get_allocated_size(raw);
    s_trace.peak = s_trace.raw;
    c6_image_trace("raw", 0);
#endif
    z_stream stream = {.zalloc = image_alloc, .zfree = image_free};
    int status = inflateInit(&stream);
    if (status == Z_OK)
    {
        stream.next_in = (Bytef *) (archive + 40);
        stream.avail_in = (uInt) (archive_size - 40);
        stream.next_out = raw;
        stream.avail_out = raw_size;
        status = inflate(&stream, Z_FINISH);
        const bool complete = status == Z_STREAM_END && stream.total_out == raw_size && stream.avail_in == 0;
        c6_image_trace("inflate", 0);
        (void) inflateEnd(&stream);
        c6_image_trace("inflate_end", 0);
        if (complete)
        {
            sha256_soft_t hash;
            uint8_t digest[32];
            sha256_soft_init(&hash);
            sha256_soft_update(&hash, raw, raw_size);
            sha256_soft_final(&hash, digest);
            if (memcmp(digest, archive + 8, sizeof(digest)) == 0)
            {
                *data = raw;
                *size = raw_size;
                c6_image_trace("verified", 0);
                return ESP_OK;
            }
        }
    }
    c6_image_trace(status == Z_MEM_ERROR ? "zlib_oom" : "invalid", 0);
    heap_caps_free(raw);
    c6_image_trace_released();
    return status == Z_MEM_ERROR ? ESP_ERR_NO_MEM : ESP_ERR_INVALID_RESPONSE;
}
