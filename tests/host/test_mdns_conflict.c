/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void increment(char *ret, int baseLen, int suffix)
{
#include "increment.inc"
}

int main(void)
{
    char in[64], ret[66];
    for (int n = 1; n <= 63; ++n) {
        memset(in, 'x', n);
        in[n] = 0;
#include "first.inc"
        size_t kept = n > 61 ? 61 : n;
        assert(!strncmp(ret, in, kept) && !strcmp(ret + kept, "-2"));
    }
    increment(ret, 61, 9);
    assert(strlen(ret) == 63 && !strcmp(ret + 60, "-10"));
    increment(ret, 60, 99);
    assert(strlen(ret) == 63 && !strcmp(ret + 59, "-100"));
    increment(ret, 5, INT_MAX);
    assert(!strcmp(ret, "xxxxx-2"));
    return 0;
}
