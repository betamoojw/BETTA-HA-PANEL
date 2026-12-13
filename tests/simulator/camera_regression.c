/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
#include "ui/ui_widget_factory.h"
#include "ui/ui_camera_view.h"
#include "ui/ui_i18n.h"
#include "host_adapters.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

esp_err_t w_camera_create(const ui_widget_def_t *, lv_obj_t *, ui_widget_instance_t *);
void w_camera_apply_state(ui_widget_instance_t *, const ha_state_t *);
void w_camera_mark_unavailable(ui_widget_instance_t *);
void w_camera_set_visible(ui_widget_instance_t *, bool);
static unsigned checks;
static uint32_t now;
#define CHECK(c) do { checks++; if (!(c)) { fprintf(stderr, "Camera regression %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static uint32_t tick(void) { return now; }
static void advance(void) { now += 250; lv_timer_handler(); }

static bool visible_text(lv_obj_t *root, const char *text)
{
    if (lv_obj_check_type(root, &lv_label_class) && lv_obj_is_visible(root) &&
        strcmp(lv_label_get_text(root), text) == 0) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
        if (visible_text(lv_obj_get_child(root, (int32_t)i), text)) return true;
    return false;
}

static unsigned visible_images(lv_obj_t *root)
{
    unsigned n = lv_obj_check_type(root, &lv_image_class) && lv_obj_is_visible(root);
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
        n += visible_images(lv_obj_get_child(root, (int32_t)i));
    return n;
}

static void apply(ui_widget_instance_t *widget, const char *status, const char *picture)
{
    ha_state_t state = {0};
    snprintf(state.entity_id, sizeof(state.entity_id), "camera.synthetic");
    snprintf(state.state, sizeof(state.state), "%s", status);
    if (picture) snprintf(state.attributes_json, sizeof(state.attributes_json),
                          "{\"entity_picture\":\"%s\"}", picture);
    w_camera_apply_state(widget, &state);
    advance();
}

/* Stay inside the image and above the two-line waiting label on compact tiles. */
static uint32_t stripe(lv_obj_t *tile)
{
    lv_draw_buf_t *shot = lv_snapshot_take(tile, LV_COLOR_FORMAT_RGB888);
    CHECK(shot && shot->header.w >= 100 && shot->header.h >= 80);
    const uint8_t *p = shot->data + (shot->header.h / 6) * shot->header.stride;
    uint32_t sum = 0;
    for (unsigned i = 24; i < (shot->header.w - 8U) * 3; ++i) sum = sum * 31 + p[i];
    lv_draw_buf_destroy(shot);
    return sum;
}

static void dual_camera(void)
{
    const char *first = "file:tests/simulator/camera_preview.png";
    const char *second = "file:tests/simulator/doorbell_camera.png";
    const char *failed = ui_i18n_get("camera.snapshot_failed", "Picture unavailable");
    const char *waiting = ui_i18n_get("camera.waiting", "Waiting for camera");
    ui_widget_def_t def = {.w = 200, .h = 120, .hide_name = true, .camera_live = true};
    ui_widget_instance_t local = {0}, ha = {0};
    const bool native = lv_display_get_horizontal_resolution(NULL) == 1280 &&
                        lv_display_get_vertical_resolution(NULL) == 800;
    if (native) {
        def.x = 20; def.y = 230; def.w = 630; def.h = 430;
        sim_camera_portrait(true);
    }
    advance();
    CHECK(sim_camera_active() == 0);
    strcpy(def.camera_source, "local");
    CHECK(w_camera_create(&def, lv_screen_active(), &local) == ESP_OK);
    advance(); advance();
    CHECK(visible_images(local.obj) == 1 && sim_camera_active() == 1);
    uint32_t live = stripe(local.obj);
    advance();
    CHECK(live != stripe(local.obj));
    live = stripe(local.obj);
    unsigned starts = sim_camera_starts();
    sim_camera_store_busy(true);
    advance(); advance();
    CHECK(sim_camera_active() == 1 && visible_images(local.obj) == 1 && stripe(local.obj) == live);
    sim_camera_store_busy(false);
    advance();
    CHECK(sim_camera_starts() == starts && stripe(local.obj) != live);

    def.camera_live = false;
    def.x = native ? 670 : 208;
    if (native) def.w = 600;
    def.camera_source[0] = 0;
    strcpy(def.entity_id, "camera.synthetic");
    CHECK(w_camera_create(&def, lv_screen_active(), &ha) == ESP_OK);
    apply(&ha, "idle", first);
    uint32_t still = stripe(ha.obj);
    live = stripe(local.obj);
    CHECK(visible_images(ha.obj) == 1);
    apply(&ha, "idle", second);
    lv_obj_send_event(ha.obj, LV_EVENT_CLICKED, NULL); advance();
    CHECK(stripe(ha.obj) != still && stripe(local.obj) != live);
    still = stripe(ha.obj);
    live = stripe(local.obj);
    lv_obj_t *overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(overlay, 160, 90);
    lv_obj_update_layout(overlay);
    advance(); advance();
    CHECK(!sim_camera_active());
    CHECK(stripe(local.obj) == live);
    apply(&ha, "idle", first);
    now += 10000; advance(); /* The independent snapshot timer still fires behind an overlay. */
    CHECK(stripe(ha.obj) != still && stripe(local.obj) == live);
    lv_obj_delete(overlay);
    advance(); advance();
    CHECK(sim_camera_active() == 1 && stripe(local.obj) != live);
    sim_camera_status(HA_CAMERA_WAITING);
    live = stripe(local.obj);
    still = stripe(ha.obj);
    const char *errors[] = {"synthetic:decode-error", "synthetic:no-memory"};
    for (unsigned i = 0; i < 2; ++i) {
        apply(&ha, "idle", errors[i]);
        lv_obj_send_event(ha.obj, LV_EVENT_CLICKED, NULL); advance();
        CHECK(visible_text(ha.obj, failed) && visible_images(ha.obj) == 1 && stripe(ha.obj) == still);
        CHECK(visible_text(local.obj, waiting) && visible_images(local.obj) == 1 && stripe(local.obj) == live);
    }
    sim_camera_status(HA_CAMERA_LIVE);
    apply(&ha, "idle", second);
    lv_obj_send_event(ha.obj, LV_EVENT_CLICKED, NULL); advance();
    CHECK(!visible_text(ha.obj, failed) && stripe(ha.obj) != still && stripe(local.obj) != live);
    for (int i = 0; i < 4; i++) {
        lv_obj_set_hidden(local.obj, true); lv_obj_set_hidden(ha.obj, true); advance();
        CHECK(!sim_camera_active());
        lv_obj_set_hidden(local.obj, false); lv_obj_set_hidden(ha.obj, false); advance();
        CHECK(sim_camera_active() == 1 && visible_images(local.obj) && visible_images(ha.obj));
    }
    sim_camera_output_enabled(false);
    sim_camera_store_busy(true);
    advance();
    CHECK(!sim_camera_active() && !visible_images(local.obj));
    sim_camera_store_busy(false);
    lv_obj_delete(local.obj);
    sim_camera_portrait(false);
    sim_camera_output_enabled(true);
    CHECK(visible_images(ha.obj) == 1);
    apply(&ha, "unavailable", NULL);
    CHECK(!visible_images(ha.obj));
    apply(&ha, "idle", "synthetic:decode-error");
    CHECK(visible_text(ha.obj, failed) && !visible_images(ha.obj));
    lv_obj_delete(ha.obj);
    CHECK(sim_camera_active() == 0);
    printf("dual camera: %s, overlay, busy store, decode/allocation failure, recovery and revocation passed\n",
           native ? "1280x800, 640x800 local + HA snapshot" : "compact local + HA snapshot");
}

int sim_camera_regression(void)
{
    now = lv_tick_get(); lv_tick_set_cb(tick);
    sim_host_set_online(true);
    dual_camera();
    unsigned start = sim_camera_starts();
    ui_widget_def_t def = {.w = 160, .h = 120, .hide_name = true};
    snprintf(def.entity_id, sizeof(def.entity_id), "camera.synthetic");
    ui_widget_instance_t widget = {0};
    CHECK(w_camera_create(&def, lv_screen_active(), &widget) == ESP_OK);
    advance();
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL);
    CHECK(sim_camera_starts() == start && lv_obj_get_child_count(lv_layer_top()) == 0);
    const char *unavailable = ui_i18n_get("common.unavailable", "unavailable");
    CHECK(visible_text(widget.obj, unavailable));
    const char *picture = "file:tests/simulator/camera_preview.png";
    apply(&widget, "idle", picture);
    CHECK(visible_images(widget.obj) == 1 && !visible_text(widget.obj, unavailable));
    apply(&widget, "unavailable", NULL);
    CHECK(visible_images(widget.obj) == 0 && visible_text(widget.obj, unavailable));
    apply(&widget, "unknown", NULL);
    CHECK(visible_text(widget.obj, unavailable));
    apply(&widget, "idle", picture);
    CHECK(visible_images(widget.obj) == 1 && !visible_text(widget.obj, unavailable));
    apply(&widget, "idle", "file:missing-camera-test-image.png");
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL); advance();
    CHECK(visible_images(widget.obj) == 1 &&
          visible_text(widget.obj, ui_i18n_get("camera.snapshot_failed", "Picture unavailable")));
    apply(&widget, "idle", picture);
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL); advance();
    CHECK(visible_images(widget.obj) == 1);
    w_camera_mark_unavailable(&widget); advance();
    CHECK(visible_images(widget.obj) == 0 && visible_text(widget.obj, unavailable));
    lv_obj_delete(widget.obj);
    def.w = 320; def.h = 180;
    def.camera_live = true;
    CHECK(w_camera_create(&def, lv_screen_active(), &widget) == ESP_OK);
    advance();
    CHECK(sim_camera_active() == 0 && visible_text(widget.obj, unavailable));
    apply(&widget, "idle", NULL);
    for (int i = 0; i < 10; i++) advance(); /* several buffer replacements */
    CHECK(sim_camera_active() == 1);
    sim_camera_status(HA_CAMERA_FAILED); advance();
    sim_camera_status(HA_CAMERA_UNSUPPORTED); advance();
    sim_camera_status(HA_CAMERA_LIVE); advance();
    lv_obj_set_hidden(widget.obj, true); advance();
    CHECK(sim_camera_active() == 0);
    lv_obj_set_hidden(widget.obj, false); advance();
    CHECK(sim_camera_active() == 1);
    sim_camera_sleep(true); advance();
    CHECK(sim_camera_active() == 0);
    sim_camera_sleep(false); advance();
    CHECK(sim_camera_active() == 1);
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL); advance(); advance();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 1 && sim_camera_active() == 1);
    apply(&widget, "unavailable", NULL);
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0 && sim_camera_active() == 0);
    CHECK(visible_text(widget.obj, unavailable) && visible_images(widget.obj) == 0);
    unsigned stopped = sim_camera_starts();
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL); advance();
    CHECK(sim_camera_starts() == stopped && lv_obj_get_child_count(lv_layer_top()) == 0);
    apply(&widget, "idle", NULL); advance();
    CHECK(sim_camera_active() == 1 && !visible_text(widget.obj, unavailable));
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL); advance(); advance();
    /* The fullscreen feed replaces the tile's stream; owner hide closes it. */
    w_camera_set_visible(&widget, false);
    lv_obj_set_hidden(widget.obj, true); advance();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0 && sim_camera_active() == 0);
    lv_obj_set_hidden(widget.obj, false); advance();
    for (int i = 0; i < 12; i++) {
        lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL); advance();
        CHECK(sim_camera_active() <= 1);
        w_camera_set_visible(&widget, false); advance();
        CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
    }
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL); advance();
    lv_obj_delete(widget.obj); advance();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0 && sim_camera_active() == 0);
    CHECK(sim_host_service_calls()->count == 0);
    for(int i=0;i<2;i++){
        snprintf(def.camera_source,sizeof(def.camera_source),"%s",i?"door":"local");
        sim_camera_output_enabled(false);
        CHECK(w_camera_create(&def,lv_screen_active(),&widget)==ESP_OK);advance();
        CHECK(sim_camera_active()==0);
        sim_camera_output_enabled(true);advance();advance();CHECK(sim_camera_active()==1);
        /* Missing HA state must not stop a saved local/IP source. */
        w_camera_mark_unavailable(&widget); advance();
        CHECK(sim_camera_active() == 1 && !visible_text(widget.obj, unavailable));
        lv_obj_t *feed=lv_obj_get_child(widget.obj,2),*image=lv_obj_get_child(feed,0);
        CHECK(!lv_obj_is_hidden(image));
        sim_camera_output_enabled(false);advance();CHECK(sim_camera_active()==0);
        CHECK(lv_obj_is_hidden(image)&&lv_image_get_src(image)==NULL);
        lv_obj_delete(widget.obj);advance();
    }
    sim_camera_output_enabled(true);
    /* An explicit local/IP source overrides even a stale camera.* binding. */
    sim_ha_set(false, true);
    CHECK(w_camera_create(&def, lv_screen_active(), &widget) == ESP_OK);
    advance(); advance();
    w_camera_mark_unavailable(&widget);
    CHECK(sim_camera_active() == 1 && visible_images(widget.obj));
    lv_obj_delete(widget.obj);
    strcpy(def.camera_source, "proxy");
    CHECK(w_camera_create(&def, lv_screen_active(), &widget) == ESP_OK); advance();
    CHECK(!sim_camera_active() && visible_text(widget.obj, unavailable));
    sim_ha_set(true, true); advance(); advance();
    CHECK(sim_camera_active() == 1 && visible_images(widget.obj));
    sim_ha_set(false, true); advance();
    CHECK(!sim_camera_active() && !visible_images(widget.obj) && visible_text(widget.obj, unavailable));
    sim_ha_set(true, true); advance(); advance();
    CHECK(sim_camera_active() == 1 && visible_images(widget.obj));
    lv_obj_delete(widget.obj);
    printf("camera lifecycle: %u checks passed\n", checks);
    return 0;
}
