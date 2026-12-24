/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Track discovery generations, deadlines, and heap thresholds without performing I/O.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define HA_DISCOVERY_PRIORITY_MS 8000
#define HA_DISCOVERY_STALL_MS    45000
#define HA_DISCOVERY_TOTAL_MS    180000
#define HA_DISCOVERY_VACUUM_MS   30000

typedef enum
{
    HA_DISCOVERY_WAIT_NONE,
    HA_DISCOVERY_WAIT_INTERNAL,
    HA_DISCOVERY_WAIT_PSRAM,
    HA_DISCOVERY_WAIT_ALLOCATION,
    HA_DISCOVERY_WAIT_CONNECTION,
    HA_DISCOVERY_WAIT_BUSY,
    HA_DISCOVERY_WAIT_HTTP,
    HA_DISCOVERY_WAIT_PERMISSION,
    HA_DISCOVERY_WAIT_RESPONSE,
} ha_discovery_wait_t;

/** @brief HA client mutex-protected discovery state with monotonic deadlines. */
typedef struct
{
    uint32_t generation;
    uint32_t total_ms;
    int64_t started_ms;
    int64_t progress_ms;
    ha_discovery_wait_t reason;
    bool active;
    bool failed;
    bool timed_out;
} ha_discovery_guard_t;

/** @brief Begin a new generation and initialize both deadlines at monotonic now_ms. */
void ha_discovery_begin(ha_discovery_guard_t *guard, int64_t now_ms, const char *domain);
/** @brief Invalidate outstanding work and advance the generation, skipping zero at wrap. */
void ha_discovery_cancel(ha_discovery_guard_t *guard);
void ha_discovery_finish(ha_discovery_guard_t *guard);
void ha_discovery_fail(ha_discovery_guard_t *guard, ha_discovery_wait_t reason);
/** @return True when the active request reached its idle or total timeout and was failed. */
bool ha_discovery_expire(ha_discovery_guard_t *guard, int64_t now_ms);
bool ha_discovery_matches(const ha_discovery_guard_t *guard, uint32_t generation);
/** @return True for the current generation or zero, the legacy unconditional poll. */
bool ha_discovery_accept_poll(const ha_discovery_guard_t *guard, uint32_t generation);
/** @brief Parse a nonzero unsigned decimal generation; absent input selects legacy generation zero. */
bool ha_discovery_parse_generation(const char *value, uint32_t *generation);
/** @brief Check total free heap and largest allocatable blocks, all measured in bytes.
 * @return Memory wait reason, or HA_DISCOVERY_WAIT_NONE when the board's reserves permit a request.
 */
ha_discovery_wait_t ha_discovery_memory_wait(int64_t waited_ms, size_t free_internal, size_t largest_internal, size_t free_psram,
                                             size_t largest_psram, const char *ws_url);
const char *ha_discovery_wait_name(ha_discovery_wait_t reason);
uint16_t ha_discovery_smaller_page(uint16_t page_size);
