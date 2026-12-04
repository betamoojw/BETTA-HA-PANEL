/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
#include "ui/ui_widget_factory.h"
#include "ui/ui_camera_view.h"
#include "ui/ui_conn_popup.h"
#include "ui/ui_i18n.h"
#ifdef BETTA_PANEL10_CAMERA_DIAG
#include "drivers/panel10_camera_diag.h"
#endif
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

static void dismiss_popup(void)
{
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 1);
    lv_obj_send_event(lv_obj_get_child(lv_layer_top(), 0), LV_EVENT_CLICKED, NULL);
    advance();
    advance();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
}

#ifdef BETTA_PANEL10_CAMERA_DIAG
/* Only the device's brightness/trace service is substituted. Popup ownership,
 * feed polling and the frame displayed by LVGL use the firmware paths. */
static bool holding;
static unsigned previews, opened, closed;
bool panel10_diag_active(void) { return holding; }
bool panel10_diag_hold(bool active)
{
    if (active && holding) return false;
    holding = active;
    return true;
}
void panel10_diag_mark(const char *event, int32_t a, int32_t b)
{
    if (!holding) return;
    if (!strcmp(event, "preview")) {
        CHECK(a == 64 && b == 36);
        previews++;
    } else if (!strcmp(event, "network")) {
        if (a) opened++;
        else closed++;
    }
}

static void poll_after(uint32_t ms)
{
    now += ms;
    lv_timer_handler();
}

static lv_obj_t *local_feed(void)
{
    lv_obj_t *feed = ui_camera_feed_create(lv_screen_active(), "betta-camera:local", 320, 180);
    CHECK(feed);
    lv_obj_update_layout(feed);
    advance();
    return feed;
}

static uint16_t frame_pixel(lv_obj_t *feed)
{
    lv_obj_t *image = lv_obj_get_child(feed, 0);
    const lv_image_dsc_t *src = lv_image_get_src(image);
    CHECK(!lv_obj_is_hidden(image) && src && src->data);
    CHECK(lv_obj_is_hidden(lv_obj_get_child(feed, 1)));
    return ((const uint16_t *)src->data)[0];
}

/* Check both sides of each ten-second HA snapshot deadline. */
static void snapshot_due(ui_widget_instance_t *widget, uint32_t deadline, unsigned expected)
{
    poll_after(deadline - now - 250);
    CHECK(sim_host_picture_requests() == expected - 1);
    advance();
    CHECK(sim_host_picture_requests() == expected && visible_images(widget->obj) == 1);
}

static void diagnostic_phases(void)
{
    previews = opened = closed = 0;
    sim_camera_status(HA_CAMERA_WAITING);
    lv_obj_t *feed = local_feed();
    poll_after(20000);
    CHECK(!holding);
    sim_camera_status(HA_CAMERA_LIVE);
    advance();
    uint32_t start = now;
    uint16_t first = frame_pixel(feed);
    CHECK(holding && sim_camera_active() == 1);
    poll_after(19750);
    uint16_t last = frame_pixel(feed);
    CHECK(last != first);
    advance(); /* 20 s after the first good frame */
    CHECK(holding && !sim_camera_active() && frame_pixel(feed) == last);
    ui_widget_def_t def = {.x = 340, .w = 160, .h = 120, .entity_id = "camera.synthetic"};
    ui_widget_instance_t snapshot = {0};
    const unsigned requests = sim_host_picture_requests();
    CHECK(w_camera_create(&def, lv_screen_active(), &snapshot) == ESP_OK);
    lv_obj_update_layout(snapshot.obj);
    apply(&snapshot, "idle", "file:tests/simulator/camera_preview.png");
    CHECK(sim_host_picture_requests() == requests + 1 && visible_images(snapshot.obj) == 1);
    snapshot_due(&snapshot, start + 30000, requests + 2);
    poll_after(9750);
    CHECK(holding && !sim_camera_active() && frame_pixel(feed) == last);
    CHECK(previews == 2 && sim_host_picture_requests() == requests + 2);
    advance(); /* 40 s */
    CHECK(sim_host_picture_requests() == requests + 3 && visible_images(snapshot.obj) == 1);
    CHECK(holding && sim_camera_active() == 1 && frame_pixel(feed) != last);

    /* Only the trial owner may keep streaming behind Network. */
    lv_obj_t *other = local_feed();
    CHECK(sim_camera_active() == 2);
    unsigned starts = sim_camera_starts();
    last = frame_pixel(feed);
    ui_conn_popup_show_network();
    advance();
    CHECK(holding && sim_camera_active() == 1 && frame_pixel(feed) != last);
    CHECK(sim_camera_starts() == starts);
    lv_obj_delete(other);
    snapshot_due(&snapshot, start + 50000, requests + 4);
    last = frame_pixel(feed);
    dismiss_popup();
    CHECK(sim_camera_active() == 1 && frame_pixel(feed) != last && sim_camera_starts() == starts);
    CHECK(opened == 1 && closed == 1);
    snapshot_due(&snapshot, start + 60000, requests + 5);
    lv_obj_delete(snapshot.obj);

    ui_conn_popup_show_network();
    poll_after(119750 - (now - start));
    CHECK(holding && sim_camera_active() == 1);
    advance(); /* 120 s, even if Network remains open */
    CHECK(!holding && !sim_camera_active());
    dismiss_popup();
    CHECK(!holding && sim_camera_active() == 1);
    lv_obj_delete(feed);
    CHECK(!sim_camera_active());
}

static void diagnostic_abort(void)
{
    lv_obj_t *feed = local_feed();
    poll_after(20000);
    sim_camera_output_enabled(false);
    advance();
    lv_obj_t *image = lv_obj_get_child(feed, 0);
    CHECK(!holding && !sim_camera_active() && lv_obj_is_hidden(image) && !lv_image_get_src(image));
    sim_camera_output_enabled(true);
    advance();
    CHECK(!holding && sim_camera_active() == 1);
    lv_obj_delete(feed);

    feed = local_feed();
    poll_after(20000);
    sim_camera_output_enabled(true); /* new generation, permission unchanged */
    advance();
    CHECK(!holding && sim_camera_active() == 1);
    lv_obj_delete(feed);

    feed = local_feed();
    poll_after(20000);
    lv_obj_set_hidden(feed, true);
    advance();
    CHECK(!holding && !sim_camera_active());
    lv_obj_set_hidden(feed, false);
    advance();
    CHECK(!holding && sim_camera_active() == 1);
    lv_obj_delete(feed);

    feed = local_feed();
    poll_after(20000);
    lv_obj_delete(feed);
    advance();
    CHECK(!holding && !sim_camera_active());

    feed = local_feed();
    poll_after(20000);
    sim_camera_sleep(true);
    advance();
    CHECK(!holding && !sim_camera_active());
    sim_camera_sleep(false);
    advance();
    CHECK(!holding && sim_camera_active() == 1);
    lv_obj_delete(feed);

    lv_obj_t *view = ui_camera_view_open("betta-camera:local", NULL, NULL, NULL);
    CHECK(view);
    advance();
    advance();
    CHECK(!holding && sim_camera_active() == 1);
    lv_obj_delete(view);
    CHECK(!sim_camera_active());

    feed = local_feed();
    poll_after(20000);
    poll_after(20000);
    ui_conn_popup_show_network();
    advance();
    CHECK(holding && sim_camera_active() == 1);
    ui_conn_popup_show_ha();
    advance();
    CHECK(!holding && !sim_camera_active());
    dismiss_popup();
    CHECK(!holding && sim_camera_active() == 1);
    lv_obj_delete(feed);
    CHECK(!sim_camera_active());
}
#endif

int sim_camera_regression(void)
{
    now = lv_tick_get(); lv_tick_set_cb(tick);
    sim_host_set_online(true);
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
    CHECK(visible_images(widget.obj) == 0 &&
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
#ifdef BETTA_PANEL10_CAMERA_DIAG
        CHECK(holding == (i == 0));
#endif
        ui_conn_popup_show_network(); advance();
        CHECK(sim_camera_active() == 0);
#ifdef BETTA_PANEL10_CAMERA_DIAG
        CHECK(!holding);
#endif
        dismiss_popup();
        CHECK(sim_camera_active() == 1);
        sim_camera_output_enabled(false);advance();CHECK(sim_camera_active()==0);
        CHECK(lv_obj_is_hidden(image)&&lv_image_get_src(image)==NULL);
        lv_obj_delete(widget.obj);advance();
    }
    sim_camera_output_enabled(true);
#ifdef BETTA_PANEL10_CAMERA_DIAG
    diagnostic_phases();
    diagnostic_abort();
#endif
    printf("camera lifecycle: %u checks passed\n", checks);
    return 0;
}
