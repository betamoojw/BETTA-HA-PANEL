/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Buffer event metadata for logging outside the ISR and LVGL callbacks.
 */
#include "drivers/panel10_camera_trace.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include <inttypes.h>

/** @brief Fixed-size entry shared by task and ISR producers. */
typedef struct
{
    const char *name; /**< Static label, or NULL for a DMA interval. */
    uint32_t us;      /**< Low 32 bits of the capture time in microseconds. */
    uint32_t a;       /**< First scalar value for this event. */
    uint32_t b;       /**< Second scalar value for this event. */
} trace_event_t;

/** @brief Bound the ISR queue even if the UI stalls. */
enum
{
    CAPACITY = 32 /**< Maximum undrained events. */
};

static trace_event_t events[CAPACITY];                   /**< FIFO in internal memory. */
static unsigned head;                                    /**< Oldest unread entry. */
static unsigned count;                                   /**< Entries awaiting output. */
static unsigned lost;                                    /**< Drops since the last drain. */
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED; /**< Serializes producers and the UI drain. */

/** @brief Append under the caller's critical section. */
static void IRAM_ATTR record(const char *name, uint32_t us, uint32_t a, uint32_t b)
{
    if (count == CAPACITY)
    {
        lost++;
        return;
    }
    trace_event_t *e = &events[(head + count++) % CAPACITY];
    e->name = name;
    e->us = us;
    e->a = a;
    e->b = b;
}

void panel10_trace(const char *name, uint32_t a, uint32_t b)
{
    uint32_t us = (uint32_t) esp_timer_get_time();
    portENTER_CRITICAL(&lock);
    record(name, us, a, b);
    portEXIT_CRITICAL(&lock);
}

void IRAM_ATTR panel10_trace_dma(void)
{
    /* One DPI channel. Compare callback spacing, not optical VSYNC. */
    static uint32_t previous, prior_gap;
    uint32_t us = (uint32_t) esp_timer_get_time();
    uint32_t gap = us - previous;
    if (previous && (gap < 7000 || gap > 25000))
    {
        portENTER_CRITICAL_ISR(&lock);
        record(NULL, us, gap, prior_gap);
        portEXIT_CRITICAL_ISR(&lock);
    }
    prior_gap = previous ? gap : 0;
    previous = us;
}

void panel10_trace_drain(void)
{
    for (int i = 0; i < 4; ++i)
    {
        portENTER_CRITICAL(&lock);
        if (!count)
        {
            portEXIT_CRITICAL(&lock);
            return;
        }
        trace_event_t e = events[head];
        head = (head + 1) % CAPACITY;
        count--;
        unsigned dropped = lost;
        lost = 0;
        portEXIT_CRITICAL(&lock);
        if (dropped)
        {
            ESP_LOGW("p10_trace", "incomplete trace: dropped %u events", dropped);
        }
        ESP_LOGI("p10_trace", "%" PRIu32 " %s %" PRIu32 " %" PRIu32, e.us, e.name ? e.name : "dma_gap", e.a, e.b);
    }
}
