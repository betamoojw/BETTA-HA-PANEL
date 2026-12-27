/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Compare the emitted trace with the host allocator's independent ledger. */
#pragma once
#include <stdarg.h>

static struct {
    struct { void *ptr; size_t bytes; } blocks[4];
    size_t live, peak;
    unsigned attempts, releases, inflates, raw_errors, zlib_errors, transfers, write_errors, allocations;
} trace;

static void record_allocation(void *ptr, size_t bytes)
{
    unsigned i = 0;
    while (i < 4 && trace.blocks[i].ptr) i++;
    CHECK(i < 4);
    trace.blocks[i].ptr = ptr;
    trace.blocks[i].bytes = bytes + 8; /* Model allocator padding, not an ESP-IDF measurement. */
    trace.allocations++;
    trace.live += trace.blocks[i].bytes;
    if (trace.live > trace.peak) trace.peak = trace.live;
}

static unsigned find_block(void *ptr)
{
    for (unsigned i = 0; i < 4; i++) {
        if (ptr && ptr == trace.blocks[i].ptr) return i;
    }
    CHECK(false);
    return 0;
}

size_t heap_caps_get_allocated_size(void *ptr)
{
    return trace.blocks[find_block(ptr)].bytes;
}

static void record_free(void *ptr)
{
    unsigned i = find_block(ptr);
    trace.live -= trace.blocks[i].bytes;
    trace.blocks[i].ptr = NULL;
}

void heap_caps_get_info(multi_heap_info_t *info, uint32_t caps)
{
    switch (caps) {
        case MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT: *info = (multi_heap_info_t){9000000, 7000000, 6000000}; break;
        case MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT: *info = (multi_heap_info_t){100000, 60000, 50000}; break;
        case MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT: *info = (multi_heap_info_t){30000, 16000, 8000}; break;
        default: CHECK(false);
    }
}

void c6_test_log(const char *tag, const char *format, ...)
{
    CHECK(!strcmp(tag, "c6_diag"));
    char line[384], stage[32];
    va_list args;
    va_start(args, format);
    int len = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    CHECK(len > 0 && (size_t)len < sizeof(line));
    unsigned attempt, allocs;
    size_t offset, raw, zlib, peak;
    CHECK(sscanf(line, "attempt=%u task=c6_test stage=%31s offset=%zu raw=%zu zlib=%zu peak=%zu allocs=%u",
                 &attempt, stage, &offset, &raw, &zlib, &peak, &allocs) == 7);
    CHECK(strstr(line, "psram=9000000/7000000 int=100000/60000 min_int=50000 dma=30000/16000 stack_min=1234"));
    if (!strcmp(stage, "start")) {
        CHECK(!trace.live && !sim.raw);
        trace.attempts++;
        trace.peak = trace.allocations = 0;
    } else if (!strcmp(stage, "inflate")) {
        CHECK(raw && zlib);
        trace.inflates++;
    } else if (!strcmp(stage, "raw_oom")) {
        CHECK(sim.fault == RAW_OOM);
        trace.raw_errors++;
    } else if (!strcmp(stage, "zlib_oom")) {
        CHECK(sim.fault == ZLIB_OOM);
        trace.zlib_errors++;
    } else if (!strcmp(stage, "write_failed")) {
        CHECK(sim.fault == WRITE && offset == sim.fail_offset && offset == sim.accepted);
        trace.write_errors++;
    } else if (!strcmp(stage, "transfer")) {
        CHECK(offset == sim.accepted && offset >= original_size / 2 && offset < original_size / 2 + EH_HOST_CP_OTA_CHUNK_MAX);
        trace.transfers++;
    } else if (!strcmp(stage, "release")) {
        CHECK(!sim.raw && !trace.live && !sim.restarts);
        trace.releases++;
    }
    CHECK(attempt == trace.attempts && allocs == trace.allocations && peak == trace.peak);
    CHECK(raw == (sim.raw ? heap_caps_get_allocated_size(sim.raw) : 0));
    CHECK(raw + zlib == trace.live);
}

static void check_trace(void)
{
    CHECK(!trace.live && trace.attempts == trace.releases + trace.raw_errors);
    CHECK(trace.releases == trace.inflates + trace.zlib_errors);
}
