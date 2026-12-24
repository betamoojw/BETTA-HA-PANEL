/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "esp_app_desc.h"
#include "drivers/display_init.h"
#include "sim_clock.h"
#include "ui/periodic_refresh.h"
#include "ui/text_font.h"
#include "ui/ui_boot_splash.h"
#include "ui/ui_license_warning.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static bool fail_lock;
static bool contend_after_unlock;
static unsigned lock_attempts;
static unsigned activity_events;
static unsigned completed_frames;
static uint16_t scanout[480][480];
static void (*before_display_lock)(void);
static ui_license_warning_status_t license_status(void)
{ return (ui_license_warning_status_t){.state = LICENSE_MISSING, .uptime_us = LICENSE_LCD_DELAY_US}; }
bool display_is_ready(void) { return true; }
bool display_lock(uint32_t ms)
{
    (void)ms;
    ++lock_attempts;
    if (before_display_lock != NULL) {
        void (*interleave)(void) = before_display_lock;
        before_display_lock = NULL;
        interleave();
    }
    return !fail_lock;
}
void display_unlock(void)
{
    if (contend_after_unlock) {
        contend_after_unlock = false;
        fail_lock = true;
    }
}
void display_note_activity(void) { ++activity_events; }
int display_geometry_width(void) { return 480; }
int display_geometry_height(void) { return 480; }
const lv_font_t *ui_font_role(ui_text_role_t role) { (void)role; return LV_FONT_DEFAULT; }
const char *ui_i18n_get(const char *key, const char *fallback) { (void)key; return fallback; }
const char *ui_i18n_get_language(void) { return "en"; }
const esp_app_desc_t *esp_app_get_description(void)
{ static const esp_app_desc_t desc = {.version = "test"}; return &desc; }
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p)
{
    const size_t stride = lv_draw_buf_width_to_stride(lv_area_get_width(a), LV_COLOR_FORMAT_RGB565);
    for (int y = a->y1; y <= a->y2; ++y) {
        memcpy(&scanout[y][a->x1], p, lv_area_get_width(a) * sizeof(uint16_t));
        p += stride;
    }
    if (lv_display_flush_is_last(d)) ++completed_frames;
    lv_display_flush_ready(d);
}

/* Use a white prefill so a missing strip cannot masquerade as black. */
static void check_splash_frame(bool provisioning)
{
    /* The setup timer draws the license warning across the top 60 rows. */
    for (int y = provisioning ? 60 : 0; y < 480; ++y) {
        CHECK(scanout[y][0] == 0 && scanout[y][479] == 0);
    }
    lv_obj_t *root = lv_obj_get_child(lv_layer_top(), -1);
    lv_obj_t *bar = lv_obj_get_child_by_type(root, 0, &lv_bar_class);
    CHECK(bar != NULL);
    lv_area_t rect;
    lv_obj_get_coords(bar, &rect);
    CHECK(rect.x1 == 70 && rect.x2 == 409 && rect.y1 >= 0 && rect.y2 < 480);
    CHECK(scanout[(rect.y1 + rect.y2) / 2][240] != 0);
}

static void advance_time(uint32_t ms)
{
    sim_virtual_delay(ms);
    lv_tick_inc(ms);
}

static void reshow_splash(void) { CHECK(ui_boot_splash_show(NULL) == ESP_OK); }
static void run_due_timers(void) { (void)lv_timer_handler(); }

static void check_dismissal_interleavings(uint32_t children)
{
    CHECK(ui_boot_splash_show(NULL) == ESP_OK);
    advance_time(1500);
    const unsigned activity_before_hide = activity_events;
    before_display_lock = reshow_splash;
    ui_boot_splash_hide();
    lv_timer_handler();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
    CHECK(activity_events == activity_before_hide);

    /* LVGL may delete the labels while a caller is waiting for the display lock. */
    ui_boot_splash_request_hide();
    advance_time(280);
    before_display_lock = run_due_timers;
    ui_boot_splash_set_title("Late title update");
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children);
    CHECK(activity_events == activity_before_hide + 1);

    CHECK(ui_boot_splash_show(NULL) == ESP_OK);
    advance_time(1500);
    fail_lock = true;
    ui_boot_splash_hide();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
    fail_lock = false;
    lv_timer_handler();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children);
    CHECK(activity_events == activity_before_hide + 3);

    CHECK(ui_boot_splash_show(NULL) == ESP_OK);
    advance_time(1199);
    /* The scheduler delay stub leaves the virtual clock just before the deadline. */
    ui_boot_splash_hide();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
    advance_time(280);
    lv_timer_handler();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children);
}

static unsigned periodic_refreshes;

static void record_periodic_refresh(void) { ++periodic_refreshes; }

static void check_periodic_refresh(void)
{
    ui_periodic_refresh_t refresh = {.run = record_periodic_refresh};
    lv_timer_t *timer = ui_periodic_refresh_create(&refresh);
    CHECK(timer != NULL);
    advance_time(UI_PERIODIC_REFRESH_MS);
    lv_timer_handler();
    CHECK(periodic_refreshes == 0);

    const unsigned locks_before = lock_attempts;
    atomic_store(&refresh.enabled, true);
    /* While LVGL owns the display, another task cannot take the lock. */
    fail_lock = true;
    advance_time(UI_PERIODIC_REFRESH_MS - 1);
    lv_timer_handler();
    CHECK(periodic_refreshes == 0);
    advance_time(1);
    lv_timer_handler();
    CHECK(periodic_refreshes == 1);
    advance_time(3 * UI_PERIODIC_REFRESH_MS);
    lv_timer_handler();
    lv_timer_handler();
    CHECK(periodic_refreshes == 2);
    CHECK(lock_attempts == locks_before);
    fail_lock = false;
    lv_timer_delete(timer);
}

static void check_initial_network_status(uint32_t children, bool ethernet, const char *expected)
{
    const unsigned locks_before = lock_attempts;
    const unsigned frames_before = completed_frames;
    /* The adapter may take the display lock as soon as the first refresh releases it. */
    contend_after_unlock = true;
    CHECK(ui_boot_splash_show(ui_boot_splash_network_init_text(ethernet)) == ESP_OK);
    CHECK(fail_lock);
    CHECK(completed_frames > frames_before);
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
    lv_obj_t *splash = lv_obj_get_child(lv_layer_top(), -1);
    lv_obj_t *status = lv_obj_get_child_by_type(splash, -1, &lv_label_class);
    CHECK(status != NULL);
    CHECK(strcmp(lv_label_get_text(status), expected) == 0);
    CHECK(lock_attempts == locks_before + 1);

    fail_lock = false;
    ui_boot_splash_request_hide();
    advance_time(1500);
    lv_timer_handler();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children);
}

int main(void)
{
    sim_clock_set(1);
    lv_init();
    lv_display_t *d = lv_display_create(480, 480);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    memset(scanout, 0xff, sizeof(scanout));
    static uint16_t buffer[480 * 10];
    lv_display_set_buffers(d, buffer, NULL, sizeof(buffer), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    lv_obj_t *dashboard = lv_label_create(lv_screen_active());
    lv_label_set_text(dashboard, "Dashboard");
    const uint32_t children = lv_obj_get_child_count(lv_layer_top());
    ui_license_warning_set_source(license_status);
    for (int manual = 0; manual < 2; ++manual) {
        CHECK(ui_boot_splash_show(NULL) == ESP_OK);
        check_splash_frame(false);
        if (manual) {
            ui_boot_splash_set_progress(100);
            ui_boot_splash_set_setup();
            advance_time(1500);
            lv_timer_handler();
            /* Provisioning remains visible past the minimum without a hide request. */
            check_splash_frame(true);
            lv_obj_t *root = lv_obj_get_child(lv_layer_top(), -1);
            lv_obj_t *bar = lv_obj_get_child_by_type(root, 0, &lv_bar_class);
            uint32_t before_qr = lv_obj_get_child_count(root);
            ui_boot_splash_set_wifi_qr("WIFI:T:WPA;S:Panel;P:example1;;", "Join the setup AP");
            ui_boot_splash_set_status("Wi-Fi credentials missing");
            ui_boot_splash_set_status("AP: Panel");
            ui_boot_splash_set_status("Password: example1");
            ui_boot_splash_set_status("Open BETTA Editor:");
            ui_boot_splash_set_status("http://192.168.4.1");
            lv_obj_update_layout(root);
            CHECK(lv_obj_is_hidden(bar));
            CHECK(lv_obj_get_child_count(root) == before_qr + 2);
            for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i) {
                lv_obj_t *child = lv_obj_get_child(root, i);
                if (lv_obj_is_hidden(child)) continue;
                lv_area_t area;
                lv_obj_get_coords(child, &area);
                CHECK(area.y1 >= 0 && area.y2 < 480);
            }
            ui_boot_splash_clear_status();
            CHECK(lv_obj_get_child_count(root) == before_qr);
            CHECK(!lv_obj_is_hidden(bar));
            CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
            lv_draw_buf_t *image = lv_snapshot_take(lv_layer_top(), LV_COLOR_FORMAT_RGB888);
            CHECK(image != NULL); lv_draw_buf_destroy(image);
        }
        CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
        const unsigned locks_before_hide = lock_attempts;
        const unsigned activity_before_hide = activity_events;
        fail_lock = true;
        ui_boot_splash_request_hide();
        ui_boot_splash_request_hide();
        CHECK(lock_attempts == locks_before_hide);
        /* A busy render keeps the LVGL timer from running until it finishes. */
        advance_time(manual ? 2040 : 1199);
        CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
        CHECK(activity_events == activity_before_hide);
        lv_timer_handler();
        if (!manual) {
            CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
            CHECK(activity_events == activity_before_hide);
            advance_time(280);
            lv_timer_handler();
        }
        CHECK(lv_obj_get_child_count(lv_layer_top()) == children);
        CHECK(lv_obj_is_valid(dashboard));
        CHECK(lock_attempts == locks_before_hide);
        CHECK(activity_events == activity_before_hide + 1);
        ui_boot_splash_request_hide(); /* A stale request must not dismiss the next splash. */
        fail_lock = false;
    }

    CHECK(ui_boot_splash_show(NULL) == ESP_OK);
    advance_time(1500);
    ui_boot_splash_request_hide();
    CHECK(ui_boot_splash_show(NULL) == ESP_OK);
    lv_timer_handler();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children + 1);
    ui_boot_splash_hide(); /* Coprocessor update error paths retain synchronous dismissal. */
    CHECK(lv_obj_get_child_count(lv_layer_top()) == children);

    check_dismissal_interleavings(children);
    check_periodic_refresh();
    check_initial_network_status(children, true, "Initializing system\nInitializing Ethernet");
    check_initial_network_status(children, false, "Initializing system\nInitializing Wi-Fi");
    puts("boot splash: minimum time, provisioning, and lock-free dismiss passed");
    puts("boot splash: first refresh includes Ethernet or Wi-Fi status with one lock attempt");
    puts("periodic refresh: runtime start, LVGL dispatch, and no catch-up passed");
    return 0;
}
