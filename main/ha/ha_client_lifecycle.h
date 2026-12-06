/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Fence HA transports across changes to persisted user intent.
 */
#pragma once

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    _Atomic uint32_t requested; /**< Odd epochs are enabled. Initially disabled. */
    _Atomic uint32_t active;    /**< Only the HA task publishes a ready epoch. */
} ha_lifecycle_t;

static inline void ha_lifecycle_set(ha_lifecycle_t *s, bool enabled)
{
    uint32_t expected = atomic_load(&s->requested);
    while ((expected & 1U) != enabled)
    {
        if (atomic_compare_exchange_weak(&s->requested, &expected, expected + 1U))
        {
            return;
        }
    }
}

static inline bool ha_lifecycle_current(const ha_lifecycle_t *s, uint32_t epoch)
{
    return (epoch & 1U) && atomic_load(&s->active) == epoch && atomic_load(&s->requested) == epoch;
}

/* Only the transport owner calls this, between synchronous operations. Publishing
 * the epoch last keeps all callers out while the previous session is drained. */
static inline bool ha_lifecycle_apply(ha_lifecycle_t *s, void (*suspend)(void), void (*prepare)(void))
{
    uint32_t old = atomic_load(&s->active);
    if (old == atomic_load(&s->requested))
    {
        return false;
    }
    if (old & 1U)
    {
        suspend();
    }
    uint32_t next = atomic_load(&s->requested);
    if (next & 1U)
    {
        prepare();
    }
    atomic_store(&s->active, next);
    return true;
}
