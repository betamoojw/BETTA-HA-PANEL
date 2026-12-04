/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file Bounded, volatile event queue for the Panel10 optical test. */
#include "drivers/panel10_camera_diag.h"
#include "drivers/display_init.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <inttypes.h>
#include <stdatomic.h>

typedef struct
{
    int64_t time_us;
    const char *event;
    int32_t a, b;
} sample_t;

static QueueHandle_t queue;
static DRAM_ATTR atomic_uint active;
static atomic_uint dropped;

static void write_trace(void *arg)
{
    (void) arg;
    sample_t s;
    for (;;)
    {
        if (xQueueReceive(queue, &s, pdMS_TO_TICKS(500)) == pdTRUE)
        {
            ESP_LOGI("cam_diag", "%" PRId64 " %s %" PRId32 " %" PRId32, s.time_us, s.event, s.a, s.b);
        }
        unsigned lost = atomic_exchange(&dropped, 0);
        if (lost)
        {
            ESP_LOGW("cam_diag", "incomplete trace, dropped %u", lost);
        }
    }
}

void panel10_diag_init(void)
{
    if (queue)
    {
        return;
    }
    queue = xQueueCreate(32, sizeof(sample_t));
    if (queue && xTaskCreate(write_trace, "cam_diag", 3584, NULL, 2, NULL) == pdPASS)
    {
        ESP_LOGW("cam_diag", "Panel10 camera diagnostic image");
        return;
    }
    if (queue)
    {
        vQueueDelete(queue);
    }
    queue = NULL;
    ESP_LOGE("cam_diag", "trace unavailable, trials disabled");
}

bool IRAM_ATTR panel10_diag_active(void)
{
    return atomic_load_explicit(&active, memory_order_relaxed) != 0;
}

void panel10_diag_mark(const char *event, int32_t a, int32_t b)
{
    if (!panel10_diag_active())
    {
        return;
    }
    sample_t s = {esp_timer_get_time(), event, a, b};
    if (xQueueSend(queue, &s, 0) != pdTRUE)
    {
        atomic_fetch_add(&dropped, 1);
    }
}

bool panel10_diag_hold(bool start)
{
    if (start)
    {
        if (!queue || display_get_brightness_percent() <= 0 || atomic_exchange(&active, true))
        {
            return false;
        }
        panel10_diag_mark("begin", display_get_brightness_percent(), 0);
    }
    else if (atomic_exchange(&active, false))
    {
        display_set_ambient_limit_percent(display_get_ambient_limit_percent());
    }
    return true;
}
