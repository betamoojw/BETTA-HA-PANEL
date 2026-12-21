/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include "cJSON.h"

/* A single synchronous send owns the cJSON hooks until the tree and payload are gone. */
static int ha_json_fail_index, ha_json_calls, ha_json_live;

static void *CJSON_CDECL ha_json_alloc(size_t bytes)
{
    if (++ha_json_calls == ha_json_fail_index)
        return NULL;
    void *ptr = malloc(bytes);
    assert(ptr);
    ha_json_live++;
    return ptr;
}

static void CJSON_CDECL ha_json_free(void *ptr)
{
    if (ptr)
    {
        assert(ha_json_live > 0);
        ha_json_live--;
        free(ptr);
    }
}

static void ha_json_fail_at(int index)
{
    cJSON_Hooks hooks = {.malloc_fn = ha_json_alloc, .free_fn = ha_json_free};
    ha_json_calls = 0;
    ha_json_fail_index = index;
    cJSON_InitHooks(&hooks);
}

static bool ha_json_faulted(void)
{
    cJSON_InitHooks(NULL);
    assert(ha_json_live == 0);
    return ha_json_calls >= ha_json_fail_index;
}
