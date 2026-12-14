/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 * S3-only link wrappers: configure the RGB driver's otherwise private DMA
 * allocation without modifying the installed IDF or unrelated peripherals.
 */
#include "drivers/display_panels3_dma.h"
#include "esp_attr.h"
#include "esp_intr_alloc.h"
#include "esp_log.h"
#include "esp_private/gdma.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/interrupts.h"

#if CONFIG_APP_WS4_RGB_DIAGNOSTICS
#  include "esp_heap_caps.h"
static intr_handler_t s_vsync_handler;
static uint32_t s_last_us, s_intervals, s_min_us, s_max_us;
#endif

#define TRACK_ISR_RESETS (!CONFIG_LCD_RGB_RESTART_IN_VSYNC && (!CONFIG_APP_PANEL_S3_WS4 || CONFIG_APP_WS4_RGB_DIAGNOSTICS))

static TaskHandle_t s_constructor_task;
#if TRACK_ISR_RESETS
static gdma_channel_handle_t s_rgb_dma;
static portMUX_TYPE s_counter_lock = portMUX_INITIALIZER_UNLOCKED;
static uint32_t s_isr_resets;
esp_err_t __real_gdma_reset(gdma_channel_handle_t);
#endif

esp_err_t __real_gdma_new_ahb_channel(const gdma_channel_alloc_config_t *, gdma_channel_handle_t *, gdma_channel_handle_t *);
esp_err_t __real_esp_intr_alloc_intrstatus(int, int, uint32_t, uint32_t, intr_handler_t, void *, intr_handle_t *);

esp_err_t __wrap_gdma_new_ahb_channel(const gdma_channel_alloc_config_t *config,
                                    gdma_channel_handle_t *tx, gdma_channel_handle_t *rx)
{
    if (xTaskGetCurrentTaskHandle() != s_constructor_task || !config || !tx || rx)
        return __real_gdma_new_ahb_channel(config, tx, rx);
    gdma_channel_alloc_config_t adjusted = *config;
    /* Refill must preempt ordinary peripheral interrupts, not only LVGL tasks.
     * Level 3 remains compatible with the driver's FreeRTOS ISR callbacks. */
    adjusted.intr_priority = 3;
    esp_err_t err = __real_gdma_new_ahb_channel(&adjusted, tx, rx);
#if TRACK_ISR_RESETS
    if (err == ESP_OK)
    {
        s_rgb_dma = *tx;
    }
#endif
    return err;
}

#if CONFIG_APP_WS4_RGB_DIAGNOSTICS
/* The S3 RGB interrupt mask contains only VSYNC_END. Run the driver's
 * handler before updating the counters so recovery keeps its deadline. */
static void IRAM_ATTR trace_vsync(void *arg)
{
    const uint32_t now = (uint32_t) esp_timer_get_time();
    s_vsync_handler(arg);
    const uint32_t elapsed = now - s_last_us;
    if (s_last_us)
    {
        portENTER_CRITICAL_ISR(&s_counter_lock);
        if (!s_intervals || elapsed < s_min_us)
        {
            s_min_us = elapsed;
        }
        if (!s_intervals || elapsed > s_max_us)
        {
            s_max_us = elapsed;
        }
        s_intervals++;
        portEXIT_CRITICAL_ISR(&s_counter_lock);
    }
    s_last_us = now;
}
#endif

esp_err_t __wrap_esp_intr_alloc_intrstatus(int source, int flags, uint32_t reg,
                                         uint32_t mask, intr_handler_t handler,
                                         void *arg, intr_handle_t *handle)
{
    if (source == ETS_LCD_CAM_INTR_SOURCE && xTaskGetCurrentTaskHandle() == s_constructor_task)
    {
        /* DMA EOF must preempt VSYNC: the RGB VSYNC handler checks the EOF
         * count before deciding to restart. Equal priorities can let VSYNC
         * inspect a stale count while the final DMA EOF is still pending. */
        flags = (flags & ~ESP_INTR_FLAG_LOWMED) | ESP_INTR_FLAG_LEVEL2;
#if CONFIG_APP_WS4_RGB_DIAGNOSTICS
        s_vsync_handler = handler;
        handler = trace_vsync;
#endif
    }
    return __real_esp_intr_alloc_intrstatus(source, flags, reg, mask, handler, arg, handle);
}

#if TRACK_ISR_RESETS
esp_err_t IRAM_ATTR __wrap_gdma_reset(gdma_channel_handle_t channel)
{
    /* Count VSYNC resets, including explicit post-write recovery requests.
     * Initialization/task resets and other peripherals are excluded. */
    if (channel == s_rgb_dma && xPortInIsrContext()) {
        portENTER_CRITICAL_ISR(&s_counter_lock);
        s_isr_resets++;
        portEXIT_CRITICAL_ISR(&s_counter_lock);
    }
    return __real_gdma_reset(channel);
}

static void report_dma(void *arg)
{
    (void) arg;
    portENTER_CRITICAL(&s_counter_lock);
    uint32_t count = s_isr_resets;
#  if CONFIG_APP_WS4_RGB_DIAGNOSTICS
    const uint32_t n = s_intervals, shortest = s_min_us, longest = s_max_us;
    s_intervals = s_min_us = s_max_us = 0;
    portEXIT_CRITICAL(&s_counter_lock);
    multi_heap_info_t ram, dma;
    heap_caps_get_info(&ram, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    heap_caps_get_info(&dma, MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    ESP_LOGI("display",
             "WS4 VSYNC intervals=%lu min/max=%lu/%lu us resets(total)=%lu "
             "internal free/largest/min=%u/%u/%u DMA free/largest=%u/%u",
             (unsigned long) n, (unsigned long) shortest, (unsigned long) longest, (unsigned long) count, (unsigned) ram.total_free_bytes,
             (unsigned) ram.largest_free_block, (unsigned) ram.minimum_free_bytes, (unsigned) dma.total_free_bytes,
             (unsigned) dma.largest_free_block);
#  else
    portEXIT_CRITICAL(&s_counter_lock);
    static uint32_t last = UINT32_MAX;
    if (count != last) {
        ESP_LOGI("display", "RGB DMA ISR recoveries: %lu (LCD priority 2, GDMA priority 3)", (unsigned long)count);
        last = count;
    }
#  endif
}
#endif

void display_panels3_dma_begin(void) { s_constructor_task = xTaskGetCurrentTaskHandle(); }
void display_panels3_dma_end(void)
{
    s_constructor_task = NULL;
#if CONFIG_LCD_RGB_RESTART_IN_VSYNC
    /* The driver resets DMA every frame. Counting those as faults is misleading. */
    ESP_LOGI("display", "RGB scanout resync at every VSYNC");
#elif TRACK_ISR_RESETS
#  if CONFIG_APP_WS4_RGB_DIAGNOSTICS
    report_dma(NULL);
#  endif
    const esp_timer_create_args_t args = {.callback = report_dma, .name = "rgb_dma_stats"};
    esp_timer_handle_t timer;
    if (esp_timer_create(&args, &timer) == ESP_OK) {
        if (esp_timer_start_periodic(timer, 10000000) != ESP_OK) esp_timer_delete(timer);
    }
#endif
}
