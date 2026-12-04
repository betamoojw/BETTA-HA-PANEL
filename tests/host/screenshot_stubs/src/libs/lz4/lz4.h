/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once
#ifdef SCREENSHOT_TEST_REAL_LZ4
/* Link the production LVGL codec without its unrelated UI headers. */
int LZ4_sizeofState(void);
int LZ4_compress_fast_extState(void *, const char *, char *, int, int, int);
int LZ4_decompress_safe(const char *, char *, int, int);
#else
/* Standard host checks have zlib but no LVGL. Exercise lossless storage,
 * capacity limits and ownership, not LZ4 itself or its compression ratio. */
#include <zlib.h>
static int LZ4_sizeofState(void) { return 16416; }
static int LZ4_compress_fast_extState(void *state, const char *src, char *dst, int size, int capacity, int acceleration)
{
    uLongf n = (uLongf)capacity;
    if (!state || acceleration != 1) return 0;
    return compress2((Bytef *)dst, &n, (const Bytef *)src, (uLong)size, 1) == Z_OK ? (int)n : 0;
}
static int LZ4_decompress_safe(const char *src, char *dst, int size, int capacity)
{
    uLongf n = (uLongf)capacity;
    return uncompress((Bytef *)dst, &n, (const Bytef *)src, (uLong)size) == Z_OK ? (int)n : -1;
}
#endif
