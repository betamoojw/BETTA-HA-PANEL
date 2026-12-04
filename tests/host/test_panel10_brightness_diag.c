/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include "freertos/queue.h"
#include "freertos/task.h"

/* Exercise the real hold/release and dim callback with a manual timer.
 * The fake queue checks that producers never wait. No serial writer runs. */
typedef void *esp_timer_handle_t;
typedef struct {
    void (*callback)(void *);
    void *arg;
    int dispatch_method;
    const char *name;
    bool skip_unhandled_events;
} esp_timer_create_args_t;
static esp_timer_create_args_t dim;
static bool protected;
static int level, writes, restarts;
#define ESP_TIMER_TASK 0
static int esp_timer_create(const esp_timer_create_args_t *args, esp_timer_handle_t *t)
{ dim = *args; *t = &dim; return 0; }
static bool esp_timer_is_active(esp_timer_handle_t t) { return t == &dim; }
static int esp_timer_stop(esp_timer_handle_t t) { assert(t == &dim); return 0; }
static int esp_timer_start_once(esp_timer_handle_t t, uint64_t us)
{ assert(t == &dim && us); ++restarts; return 0; }
int64_t esp_timer_get_time(void) { return 1000; }
QueueHandle_t xQueueCreate(unsigned n, unsigned size) { assert(n && size); return &writes; }
BaseType_t xQueueSend(QueueHandle_t q, const void *data, TickType_t wait)
{ assert(q && data && !wait); return pdTRUE; }
BaseType_t xQueueReceive(QueueHandle_t q, void *data, TickType_t wait)
{ (void)q; (void)data; (void)wait; return pdFALSE; }
static void vQueueDelete(QueueHandle_t q) { (void)q; }
BaseType_t xTaskCreate(void (*fn)(void *), const char *name, unsigned stack, void *arg, unsigned priority, TaskHandle_t *task)
{ (void)fn; (void)name; (void)stack; (void)arg; (void)priority; (void)task; return pdPASS; }

#include "drivers/display_brightness.c"
#include "drivers/panel10_camera_diag.c"

bool display_is_ready(void) { return true; }
esp_err_t display_backlight_write(int percent) { level = percent; ++writes; return ESP_OK; }
static bool night;
bool night_mode_active(void) { return night; }
int night_mode_brightness_percent(void) { return 15; }
bool ui_display_protection_is_active(void) { return protected; }
bool ui_display_protection_note_activity(void) { return protected; }
int ui_display_brightness_test_percent(void) { return -1; }

int main(void)
{
    assert(display_brightness_start() == ESP_OK);
    display_configure_brightness(80, 40, 30);
    assert(level == 80 && panel10_diag_hold(true));
    assert(!panel10_diag_hold(true));
    const int initial = writes, timers = restarts;
    display_set_ambient_limit_percent(75);
    display_set_ambient_limit_percent(50);
    display_note_activity();
    assert(display_get_ambient_limit_percent() == 50 && writes == initial && restarts == timers + 1);
    assert(panel10_diag_hold(false) && !panel10_diag_active());
    assert(level == 40 && writes == initial + 1);

    assert(panel10_diag_hold(true));
    dim.callback(dim.arg);
    assert(level == 20 && display_is_dimmed());
    display_set_ambient_limit_percent(75);
    display_note_activity();
    assert(level == 60 && !display_is_dimmed());
    protected = true;
    assert(display_set_brightness_percent(0) == ESP_OK && !level);
    display_set_ambient_limit_percent(100);
    assert(panel10_diag_hold(false) && !level && !panel10_diag_hold(true));
    protected = false;
    display_note_activity();
    assert(level == 80);
    assert(panel10_diag_hold(true));
    night = true;
    assert(display_set_brightness_percent(15) == ESP_OK && display_is_dimmed());
    display_note_activity();
    if (level != 80 || display_is_dimmed()) {
        fputs("Diagnostic hold blocked wake from nonzero night brightness\n", stderr);
        return 1;
    }
    assert(panel10_diag_hold(false));
    puts("Panel10 backlight hold: PASS (ambient, activity, release, dim, night wake, explicit off)");
}
