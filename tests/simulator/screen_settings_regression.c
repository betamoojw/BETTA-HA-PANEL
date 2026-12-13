/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 * Real LVGL events, persistence round trips and narrow/wide view lifetimes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "settings/screen_settings_service.h"
#include "util/panel_date.h"
#include "ui/ui_screen_settings.h"
#include "ui/ui_display_protection.h"
#include "ui/ui_pages.h"
#include "host_adapters.h"
#include "ui/ui_transition.h"
#include "ui/fonts/app_symbols.h"
#include "ui/fonts/mdi_font_registry.h"
#include "ui/ui_i18n.h"
#include "ui/theme/theme_palette.h"
#include "ui/theme/theme_default.h"
#include "ui/theme/ui_style.h"
#include "ui/ui_popup.h"

static runtime_settings_t settings;
static screen_settings_t pending;
static int status;
static bool fail_save;
static int preview_percent, preview_kind;
static int saved_emoji;
static char saved_theme[32] = "dark_v2";
static unsigned checks;
#define CHECK(c) do { checks++; if (!(c)) { fprintf(stderr, "Screen settings line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

esp_err_t screen_settings_load(screen_settings_t *out)
{
    if (!settings.hardware_active_brightness_percent) {
        settings.hardware_active_brightness_percent = 60;
        settings.hardware_dim_brightness_percent = 30;
        settings.hardware_dim_timeout_seconds = 300;
        settings.hardware_saver_timeout_minutes = 10;
        strcpy(settings.hardware_saver_mode, "disabled");
        display_clock_defaults(&settings.display_clock);
        snprintf(settings.ui_language, sizeof(settings.ui_language), "%s", ui_i18n_get_language());
        snprintf(settings.ui_style, sizeof(settings.ui_style), "%s", ui_style_name(ui_style_get()));
        snprintf(saved_theme, sizeof(saved_theme), "%s", theme_palette_active_id());
        strcpy(settings.time_tz, "Asia/Shanghai");
    }
    screen_settings_read(out, &settings);
    out->xiaozhi_supported = true; out->value[SCREEN_XIAOZHI_EMOJI] = saved_emoji;
    snprintf(out->theme, sizeof(out->theme), "%s", saved_theme);
    out->custom_theme_count = 1;
    strcpy(out->custom_theme_ids[0], "imported_test");
    strcpy(out->custom_theme_names[0], "Imported\npalette");
    return ESP_OK;
}
bool screen_settings_submit(const screen_settings_t *patch) { pending = *patch; status = 1; return true; }
int screen_settings_status(bool ack) { int out = status; if (ack && status != 1) status = 0; return out; }
void screen_settings_process(void)
{
    if (status != 1) return;
    if (fail_save) { status = -1; return; }
    screen_settings_merge(&settings, &pending);
    if (pending.dirty & (1U << SCREEN_XIAOZHI_EMOJI)) saved_emoji = pending.value[SCREEN_XIAOZHI_EMOJI];
    if (pending.dirty & SYSTEM_DIRTY(SYSTEM_THEME)) snprintf(saved_theme, sizeof(saved_theme), "%s", pending.theme);
    cJSON *json = cJSON_CreateObject();
    CHECK(display_clock_write(json, &settings.display_clock));
    char *wire = cJSON_PrintUnformatted(json);
    cJSON *reloaded = cJSON_Parse(wire);
    display_clock_t clock;
    display_clock_defaults(&clock);
    CHECK(display_clock_parse(cJSON_GetObjectItemCaseSensitive(reloaded, "clock"), &clock));
    CHECK(display_clock_equal(&clock, &settings.display_clock));
    settings.display_clock = clock;
    cJSON_Delete(json); cJSON_Delete(reloaded); free(wire);
    status = 2;
}
bool ui_display_brightness_test_start(int percent, int kind)
{
    CHECK(percent >= 1 && percent <= 100);
    preview_percent = percent; preview_kind = kind;
    return true;
}
void ui_display_brightness_test_stop(void) { preview_percent = 0; }

static lv_obj_t *find_text(lv_obj_t *root, const char *text)
{
    if (lv_obj_check_type(root, &lv_label_class) && strcmp(lv_label_get_text(root), text) == 0) return root;
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); i++) {
        lv_obj_t *found = find_text(lv_obj_get_child(root, i), text);
        if (found != NULL) return found;
    }
    return NULL;
}

static lv_obj_t *settings_card(void)
{
    lv_obj_t *card = lv_obj_get_child(ui_screen_settings_root(), 0);
    CHECK(card && lv_obj_get_user_flag(card, UI_POPUP_CARD_FLAG_INDEX));
    return card;
}

static lv_obj_t *system_control(int field)
{
    lv_obj_t *row = lv_obj_get_child(lv_obj_get_child(settings_card(), 1), field);
    lv_obj_t *field_control = lv_obj_get_child_by_type(row, 0, &lv_dropdown_class);
    CHECK(field_control);
    return field_control;
}

static lv_obj_t *control(int field)
{
    lv_obj_t *body = lv_obj_get_child(settings_card(), 1);
    lv_obj_t *row = lv_obj_get_child(body, field + SYSTEM_FIELD_COUNT);
    for (uint32_t i = 0; i < lv_obj_get_child_count(row); i++) {
        lv_obj_t *child = lv_obj_get_child(row, i);
        if (lv_obj_check_type(child, &lv_slider_class) || lv_obj_check_type(child, &lv_dropdown_class) ||
            lv_obj_check_type(child, &lv_switch_class)) return child;
    }
    CHECK(false); return NULL;
}

static void set_mode(int mode)
{
    lv_obj_t *object = control(SCREEN_MODE);
    lv_dropdown_set_selected(object, mode);
    lv_obj_send_event(object, LV_EVENT_VALUE_CHANGED, NULL);
}

static void click_save(void)
{
    lv_obj_t *caption = find_text(ui_screen_settings_root(), ui_i18n_get("screen.save", "Save"));
    CHECK(caption != NULL);
    lv_obj_send_event(lv_obj_get_parent(caption), LV_EVENT_CLICKED, NULL);
    if (status == 1) {
        lv_obj_t *preview = lv_obj_get_child_by_type(lv_obj_get_parent(control(SCREEN_ACTIVE)), 0, &lv_button_class);
        CHECK(preview && lv_obj_has_state(preview, LV_STATE_DISABLED));
        CHECK(lv_obj_has_state(lv_obj_get_parent(caption), LV_STATE_DISABLED));
        CHECK(lv_obj_get_style_opa(lv_obj_get_parent(caption), 0) == LV_OPA_40);
    }
    screen_settings_process();
    /* Follow LVGL's selected real or virtual clock before polling the save result. */
    lv_delay_ms(110); lv_timer_handler();
    if (fail_save && ui_screen_settings_root()) {
        lv_obj_t *message = find_text(settings_card(), ui_i18n_get("screen.failed", "Could not save. Try again."));
        CHECK(message && lv_color_eq(lv_obj_get_style_text_color(message, 0), lv_color_hex(APP_UI_COLOR_ERROR)));
        lv_obj_t *preview = lv_obj_get_child_by_type(lv_obj_get_parent(control(SCREEN_ACTIVE)), 0, &lv_button_class);
        CHECK(!lv_obj_has_state(preview, LV_STATE_DISABLED) && !lv_obj_has_state(lv_obj_get_parent(caption), LV_STATE_DISABLED));
    }
}

static void select_system(int field, unsigned index)
{
    lv_obj_t *object = system_control(field);
    lv_dropdown_set_selected(object, index);
    lv_obj_send_event(object, LV_EVENT_VALUE_CHANGED, NULL);
}

static void check_system_settings(void)
{
    ui_screen_settings_open();
    lv_obj_t *cancel_emoji = control(SCREEN_XIAOZHI_EMOJI);
    lv_dropdown_set_selected(cancel_emoji, 1);
    lv_obj_send_event(cancel_emoji, LV_EVENT_VALUE_CHANGED, NULL);
    const int saved_dim = settings.hardware_dim_brightness_percent;
    lv_obj_t *dim = control(SCREEN_DIM);
    lv_slider_set_value(dim, 17, LV_ANIM_OFF); lv_obj_send_event(dim, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *preview = lv_obj_get_child_by_type(lv_obj_get_parent(dim), 0, &lv_button_class);
    CHECK(preview != NULL);
    lv_obj_send_event(preview, LV_EVENT_CLICKED, NULL);
    CHECK(preview_percent == 17 && preview_kind == 1 && settings.hardware_dim_brightness_percent == saved_dim);
    lv_obj_t *cancel = find_text(ui_screen_settings_root(), ui_i18n_get("screen.cancel", "Cancel"));
    lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
    CHECK(saved_emoji == 0 && ui_screen_settings_root() == NULL);
    CHECK(preview_percent == 0 && settings.hardware_dim_brightness_percent == saved_dim);
    for (int style = 1; style >= 0; style--) {
        ui_screen_settings_open();
        lv_obj_t *emoji = control(SCREEN_XIAOZHI_EMOJI);
        CHECK(lv_obj_check_type(emoji, &lv_dropdown_class));
        lv_dropdown_set_selected(emoji, style); lv_obj_send_event(emoji, LV_EVENT_VALUE_CHANGED, NULL);
        fail_save = true; click_save(); CHECK(ui_screen_settings_root() != NULL && saved_emoji != style);
        fail_save = false; click_save(); CHECK(saved_emoji == style);
        ui_screen_settings_open(); CHECK(lv_dropdown_get_selected(control(SCREEN_XIAOZHI_EMOJI)) == (unsigned)style);
        click_save();
    }
    ui_screen_settings_open();
    for (int field = 0; field < SYSTEM_FIELD_COUNT; field++) {
        lv_obj_t *object = system_control(field);
        lv_obj_scroll_to_view(lv_obj_get_parent(object), LV_ANIM_OFF);
        lv_dropdown_open(object); lv_obj_update_layout(ui_screen_settings_root());
        lv_area_t bounds; lv_obj_get_coords(lv_dropdown_get_list(object), &bounds);
        CHECK(bounds.x1 >= 0 && bounds.y1 >= 0);
        CHECK(bounds.x2 < lv_display_get_horizontal_resolution(lv_display_get_default()));
        CHECK(bounds.y2 < lv_display_get_vertical_resolution(lv_display_get_default()));
        lv_dropdown_close(object);
    }
    select_system(SYSTEM_ANIMATIONS, 1); /* enabled */
    select_system(SYSTEM_LANGUAGE, 6); /* Simplified Chinese */
    select_system(SYSTEM_TIMEZONE, 1); /* First shared catalog entry */
    select_system(SYSTEM_STYLE, 4); /* Matte */
    select_system(SYSTEM_THEME, 3); /* Light */
    strcpy(settings.ha_ws_url, "ws://example.invalid/concurrent");
    fail_save = true; click_save();
    CHECK(ui_screen_settings_root() != NULL && !strcmp(settings.ui_language, "en"));
    fail_save = false; click_save();
    CHECK(ui_screen_settings_root() == NULL);
    CHECK(settings.ui_page_animations);
    CHECK(!strcmp(settings.ui_language, "zh-cn") && !strcmp(settings.ui_style, "matte"));
    CHECK(strcmp(settings.time_tz, "Asia/Shanghai") != 0);
    CHECK(!strcmp(settings.ha_ws_url, "ws://example.invalid/concurrent"));
    CHECK(strcmp(saved_theme, "dark_v2") != 0);
    ui_screen_settings_open();
    select_system(SYSTEM_ANIMATIONS, 2); /* disabled */
    select_system(SYSTEM_THEME, 7); /* Imported palette after six built-ins */
    select_system(SYSTEM_LANGUAGE, 1);
    select_system(SYSTEM_LANGUAGE, 0); /* Return to preserved saved value */
    click_save(); CHECK(!strcmp(settings.ui_language, "zh-cn"));
    CHECK(!strcmp(saved_theme, "imported_test") && !settings.ui_page_animations);
    ui_screen_settings_open(); select_system(SYSTEM_LANGUAGE, 1);
    lv_obj_t *caption = find_text(ui_screen_settings_root(), ui_i18n_get("screen.cancel", "Cancel"));
    lv_obj_send_event(lv_obj_get_parent(caption), LV_EVENT_CLICKED, NULL);
    CHECK(!strcmp(settings.ui_language, "zh-cn"));
    strcpy(settings.ui_language, "en");
}

static void check_bounds(lv_obj_t *object, lv_obj_t *viewport)
{
    if (lv_obj_is_hidden(object)) return;
    lv_area_t a, b; lv_obj_get_coords(object, &a); lv_obj_get_coords(viewport, &b);
    CHECK(a.x1 >= b.x1 && a.x2 <= b.x2);
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); i++) check_bounds(lv_obj_get_child(object, i), viewport);
}

static void check_appearance(void)
{
    const ui_style_kind_t original_style = ui_style_get();
    const theme_entry_t *themes[16];
    size_t count = theme_palette_builtin_list(themes);
    theme_entry_t custom = *themes[0];
    strcpy(custom.id, "imported_test");
    custom.palette.content_bg = 0x293A42;
    custom.palette.nav_btn_bg_idle = 0x556574;
    custom.palette.state_on = 0xFFB960;
    char original_theme[32];
    snprintf(original_theme, sizeof(original_theme), "%s", theme_palette_active_id());
    for (size_t t = 0; t <= count; t++) {
        const theme_entry_t *theme = t < count ? themes[t] : &custom;
        theme_palette_set_active(&theme->palette, theme->id, theme->name);
        ui_style_kind_t style;
        for (size_t s = 0; ui_style_at(s, &style); s++) {
            ui_style_set(style);
            ui_screen_settings_open();
            lv_obj_t *card = settings_card();
            lv_obj_update_layout(card);
            lv_area_t outer, inner;
            lv_obj_get_coords(ui_screen_settings_root(), &outer); lv_obj_get_coords(card, &inner);
            CHECK(inner.x1 > outer.x1 && inner.y1 > outer.y1);
            CHECK(abs((inner.x1 - outer.x1) - (outer.x2 - inner.x2)) <= 1);
            CHECK(abs((inner.y1 - outer.y1) - (outer.y2 - inner.y2)) <= 1);
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(card, 0), lv_color_hex(theme->palette.content_bg)));
            CHECK(lv_obj_get_style_bg_opa(card, 0) == LV_OPA_COVER);
            CHECK(lv_obj_get_style_bg_opa(ui_screen_settings_root(), 0) == LV_OPA_60);
            lv_obj_t *cancel = lv_obj_get_parent(find_text(card, ui_i18n_get("screen.cancel", "Cancel")));
            lv_obj_t *save = lv_obj_get_parent(find_text(card, ui_i18n_get("screen.save", "Save")));
            lv_obj_t *zone = system_control(SYSTEM_TIMEZONE);
            const lv_color_t idle = ui_style_control_color(UI_CONTROL_ACTION, true);
            const lv_color_t selected = ui_style_control_color(UI_CONTROL_SELECTED, true);
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(zone, 0), lv_obj_get_style_bg_color(cancel, 0)));
            CHECK(lv_obj_get_style_bg_grad_dir(zone, 0) == lv_obj_get_style_bg_grad_dir(cancel, 0));
            lv_color_t ink = lv_obj_get_style_text_color(lv_obj_get_child(cancel, 0), 0);
            CHECK(lv_color_eq(lv_obj_get_style_text_color(zone, 0), ink));
            CHECK(lv_color_eq(lv_obj_get_style_text_color(zone, LV_PART_INDICATOR), ink));
            CHECK(!lv_color_eq(lv_obj_get_style_bg_color(save, 0), lv_obj_get_style_bg_color(cancel, 0)));
            if (style == UI_STYLE_GLASS && !strcmp(theme->id, "light"))
                CHECK(lv_color_brightness(lv_obj_get_style_text_color(lv_obj_get_child(save, 0), 0)) < 80);
            lv_dropdown_open(zone);
            lv_obj_t *list = lv_dropdown_get_list(zone);
            lv_obj_update_layout(list);
            CHECK(lv_dropdown_is_open(zone) && lv_obj_get_parent(list) == lv_screen_active());
            CHECK(lv_obj_get_width(list) == lv_obj_get_width(zone));
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(list, 0), lv_color_hex(theme->palette.content_bg)));
            CHECK(lv_color_eq(lv_obj_get_style_text_color(lv_obj_get_child(list, 0), 0), theme_default_color_text_primary()));
            lv_obj_add_state(list, LV_STATE_CHECKED);
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(list, LV_PART_SELECTED), selected));
            CHECK(lv_color_eq(lv_obj_get_style_text_color(list, LV_PART_SELECTED), ui_style_button_icon_color(selected)));
            lv_obj_remove_state(list, LV_STATE_CHECKED);
            lv_obj_add_state(list, LV_STATE_PRESSED);
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(list, LV_PART_SELECTED), idle));
            CHECK(lv_color_eq(lv_obj_get_style_text_color(list, LV_PART_SELECTED), ui_style_button_icon_color(idle)));
            lv_obj_remove_state(list, LV_STATE_PRESSED);
            lv_dropdown_close(zone);
            lv_obj_t *slider = control(SCREEN_ACTIVE), *toggle = control(SCREEN_CLOCK_24H);
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(slider, LV_PART_INDICATOR), ui_style_slider_fill(true, selected, idle)));
            CHECK(lv_obj_get_style_radius(slider, LV_PART_MAIN) == ui_style_track_radius());
            lv_obj_remove_state(toggle, LV_STATE_CHECKED);
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(toggle, 0), idle));
            lv_obj_add_state(toggle, LV_STATE_CHECKED);
            CHECK(lv_color_eq(lv_obj_get_style_bg_color(toggle, LV_PART_INDICATOR), selected));
            lv_area_t before, after;
            lv_obj_get_coords(save, &before);
            lv_obj_scroll_to_view(toggle, LV_ANIM_OFF);
            lv_obj_update_layout(card);
            lv_obj_get_coords(save, &after);
            CHECK(before.y1 == after.y1 && after.y2 < lv_display_get_vertical_resolution(lv_display_get_default()));
            select_system(SYSTEM_THEME, 1);
            CHECK(!strcmp(theme_palette_active_id(), theme->id));
            lv_obj_send_event(cancel, LV_EVENT_CLICKED, NULL);
            CHECK(ui_screen_settings_root() == NULL && !strcmp(theme_palette_active_id(), theme->id));
        }
    }
    CHECK(theme_palette_activate_by_id(original_theme) == ESP_OK);
    ui_style_set(original_style);
}

/* The bus symbol is drawn by the chip itself, without a glyph child. */
static lv_obj_t *knx_indicator(lv_obj_t *bar)
{
    lv_obj_t *found = NULL;
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); ++i) {
        lv_obj_t *chip = lv_obj_get_child(bar, i);
        if (lv_obj_check_type(chip, &lv_obj_class) && !lv_obj_get_child_count(chip) && lv_obj_is_clickable(chip) &&
            lv_obj_get_event_count(chip)) {
            CHECK(found == NULL);
            found = chip;
        }
    }
    CHECK(found != NULL);
    return found;
}

static void check_knx_ink(lv_obj_t *chip, lv_color_t expected)
{
    lv_draw_buf_t *image = lv_snapshot_take(chip, LV_COLOR_FORMAT_RGB888);
    CHECK(image && image->header.w >= 40 && image->header.h >= 40);
    /* Sample solid interiors, clear of antialiased edges. LVGL RGB888 stores B, G, R. */
    const int offsets[][2] = {{-8, -5}, {6, -8}, {6, 8}};
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        const int x = (image->header.w - 1) / 2 + offsets[i][0];
        const int y = (image->header.h - 1) / 2 + offsets[i][1];
        const uint8_t *p = image->data + y * image->header.stride + 3 * x;
        if (p[2] != expected.red || p[1] != expected.green || p[0] != expected.blue) {
            fprintf(stderr, "KNX ink at (%d,%d): #%02x%02x%02x, expected #%02x%02x%02x\n",
                    offsets[i][0], offsets[i][1], p[2], p[1], p[0], expected.red, expected.green, expected.blue);
            CHECK(false);
        }
    }
    lv_draw_buf_destroy(image);
}

static void integration_tick(lv_obj_t *bar)
{
    if (sim_clock_fixed()) {
        sim_virtual_delay(2001);
    } else {
        for (lv_timer_t *t = lv_timer_get_next(NULL); t; t = lv_timer_get_next(t)) lv_timer_ready(t);
    }
    lv_timer_handler();
    lv_obj_update_layout(bar);
}

static void check_ha_toggle(void)
{
    char original_theme[32];
    snprintf(original_theme, sizeof(original_theme), "%s", theme_palette_active_id());
    sim_knx_set_enabled(true);
    for (unsigned mode = 0; mode < 4; ++mode) {
        CHECK(theme_palette_activate_by_id((mode & 1) ? "light" : "dark_v2") == ESP_OK);
        sim_ha_set(false, true);
        ui_pages_init();
        if (mode & 2) {
            CHECK(ui_pages_add("p", "Test") && ui_pages_show("p"));
        } else {
            CHECK(ui_pages_show_default());
        }
        lv_obj_t *ha = lv_obj_get_parent(find_text(lv_screen_active(), MDI_GLYPH_HOME_ASSISTANT));
        lv_obj_t *bar = lv_obj_get_parent(ha);
        ui_pages_set_alert_warning(true);
        lv_obj_t *left = lv_obj_get_parent(find_text(bar, APP_SYMBOL_ALERT));
        lv_obj_update_layout(bar);
        int x = lv_obj_get_x(left);
        CHECK(lv_obj_is_hidden(ha) && !lv_obj_is_hidden(knx_indicator(bar)));
        for (int configured = 0; configured <= 1; ++configured) {
            sim_ha_set(true, configured);
            integration_tick(bar); /* Status remains disconnected throughout. */
            CHECK(!lv_obj_is_hidden(ha) && lv_obj_is_clickable(ha));
            CHECK(x - lv_obj_get_x(left) > lv_obj_get_width(ha));
            lv_obj_send_event(ha, LV_EVENT_CLICKED, NULL);
            char row[200];
            snprintf(row, sizeof(row), "%s: %s", ui_i18n_get("conn.status", "Status"),
                     configured ? ui_i18n_get("conn.disconnected", "Not connected")
                                : ui_i18n_get("boot.set_ha_url_token", "Enter Home Assistant URL and token"));
            CHECK(find_text(lv_layer_top(), row));
            /* An off/on pair can finish between two display updates. The
             * previous session's status and Reconnect control must disappear. */
            sim_ha_set(false, configured);
            sim_ha_set(true, configured);
            integration_tick(bar);
            CHECK(!lv_obj_is_hidden(ha) && !find_text(lv_layer_top(), row));
            lv_obj_send_event(ha, LV_EVENT_CLICKED, NULL);
            CHECK(find_text(lv_layer_top(), row));
            sim_ha_set(false, configured);
            integration_tick(bar);
            CHECK(lv_obj_is_hidden(ha) && lv_obj_get_x(left) == x);
            CHECK(!find_text(lv_layer_top(), row));
            lv_obj_send_event(ha, LV_EVENT_CLICKED, NULL); /* Even an already queued click is harmless. */
            CHECK(!find_text(lv_layer_top(), row));
        }
    }
    sim_ha_set(true, true);
    CHECK(theme_palette_activate_by_id(original_theme) == ESP_OK);
}

static void check_knx_toggle(void)
{
    sim_knx_set_enabled(false);
    ui_pages_init();
    ui_pages_set_topbar_status(NETWORK_ETH_READY, true, true);
    lv_obj_update_layout(lv_screen_active());
    lv_obj_t *ha = lv_obj_get_parent(find_text(lv_screen_active(), MDI_GLYPH_HOME_ASSISTANT));
    lv_obj_t *bar = lv_obj_get_parent(ha);
    lv_obj_t *knx = knx_indicator(bar);
    const int32_t original = lv_obj_get_x(ha);
    CHECK(lv_obj_is_hidden(knx));
    /* Toggle just KNX. No reload, HA change or explicit top-bar update. */
    for (int enable = 1; enable >= 0; --enable) {
        sim_knx_set_enabled(enable);
        integration_tick(bar);
        CHECK(lv_obj_is_hidden(knx) == !enable);
        if (enable) {
            CHECK(lv_obj_get_x(ha) < original);
            ui_pages_set_topbar_status(NETWORK_ETH_DOWN, false, false);
            CHECK(!lv_obj_is_hidden(knx));
            ui_pages_set_topbar_status(NETWORK_WIFI_STA, true, true);
            CHECK(!lv_obj_is_hidden(knx));
        } else {
            CHECK(lv_obj_get_x(ha) == original);
        }
    }
}

static void check_knx_routing_colors(void)
{
    char original_theme[32];
    snprintf(original_theme, sizeof(original_theme), "%s", theme_palette_active_id());
    const char *themes[] = {"dark_v2", "light"};
    sim_knx_set_enabled(true);
    knx_service_info_t initial;
    CHECK(knx_service_try_info(&initial));
    for (size_t i = 0; i < sizeof(themes) / sizeof(themes[0]); ++i) {
        CHECK(theme_palette_activate_by_id(themes[i]) == ESP_OK);
        ui_pages_init();
        lv_obj_t *ha_glyph = find_text(lv_screen_active(), MDI_GLYPH_HOME_ASSISTANT);
        CHECK(ha_glyph);
        lv_obj_t *bar = lv_obj_get_parent(lv_obj_get_parent(ha_glyph));
        lv_obj_t *chip = knx_indicator(bar);
        ui_pages_set_topbar_status(NETWORK_ETH_READY, false, false);
        const lv_color_t off = lv_obj_get_style_text_color(ha_glyph, LV_PART_MAIN);
        ui_pages_set_topbar_status(NETWORK_ETH_READY, true, true);
        const lv_color_t on = lv_obj_get_style_text_color(ha_glyph, LV_PART_MAIN);
        CHECK(!lv_color_eq(on, off));
        knx_service_info_t info = initial;
        const struct { const char *state; bool valid, active; } steps[] = {
            {"starting", true, false}, {"waiting_for_network", true, false}, {"error", true, false},
            {"running", false, false}, {"unknown", true, false}, {"running", true, true},
            {"waiting_for_network", true, false}, {"running", true, true},
        };
        for (size_t n = 0; n < sizeof(steps) / sizeof(steps[0]); ++n) {
            snprintf(info.state, sizeof(info.state), "%s", steps[n].state);
            info.configuration_valid = steps[n].valid;
            sim_knx_set_info(&info);
            integration_tick(bar);
            CHECK(!lv_obj_is_hidden(chip) && lv_obj_is_clickable(chip));
            check_knx_ink(chip, steps[n].active ? on : off);
        }
        sim_knx_set_info(NULL);
        integration_tick(bar);
        check_knx_ink(chip, on);
        /* An off/on pair between ticks must discard the previous session's status, even on contention. */
        sim_knx_set_enabled(false);
        sim_knx_set_enabled(true);
        integration_tick(bar);
        check_knx_ink(chip, off);
        sim_knx_set_info(&initial);
        integration_tick(bar);
        check_knx_ink(chip, on);
    }
    sim_knx_set_enabled(false);
    CHECK(theme_palette_activate_by_id(original_theme) == ESP_OK);
}

static lv_obj_t *knx_row(const char *key, const char *value)
{
    const char *name = ui_i18n_get(key, NULL);
    CHECK(name && name[0] && value && value[0]);
    char text[240];
    snprintf(text, sizeof(text), "%s: %s", name, value);
    lv_obj_t *label = find_text(lv_layer_top(), text);
    CHECK(label);
    return label;
}

static void check_knx_card(void)
{
    sim_knx_set_enabled(true);
    ui_pages_init();
    lv_obj_t *bar = lv_obj_get_parent(lv_obj_get_parent(find_text(lv_screen_active(), APP_SYMBOL_SETTINGS)));
    lv_obj_t *chip = knx_indicator(bar);
    knx_service_info_t initial;
    CHECK(knx_service_try_info(&initial));
    unsigned writes = sim_knx_writes();
    knx_service_info_t info = initial;
    lv_obj_send_event(chip, LV_EVENT_PRESSED, NULL);
    lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
    lv_obj_t *title = find_text(lv_layer_top(), "KNXnet/IP");
    CHECK(title);
    knx_row("conn.status", ui_i18n_get("knx.running", NULL));
    knx_row("knx.media", "knx_ip");
    knx_row("knx.multicast", "239.1.2.3:48001");
    knx_row("knx.transport", "routing");
    knx_row("knx.address", "1.2.31");
    char nat[40];
    snprintf(nat, sizeof(nat), "NAT: %s", ui_i18n_get("common.off", "Off"));
    CHECK(find_text(lv_layer_top(), nat));
    /* The open card follows network loss, then a committed replacement with a long interface label. */
    strcpy(info.state, "waiting_for_network");
    memset(info.interface_identifier, 'M', sizeof(info.interface_identifier) - 1);
    info.interface_identifier[sizeof(info.interface_identifier) - 1] = 0;
    strcpy(info.physical_address, "15.15.241");
    strcpy(info.multicast_address, "239.255.255.255");
    info.udp_port = 65535;
    sim_knx_set_info(&info); integration_tick(bar);
    CHECK(!lv_obj_is_hidden(chip));
    knx_row("conn.status", ui_i18n_get("knx.wait_network", NULL));
    lv_obj_t *name = knx_row("knx.interface", info.interface_identifier);
    knx_row("knx.address", info.physical_address);
    knx_row("knx.multicast", "239.255.255.255:65535");
    lv_obj_t *card = lv_obj_get_parent(title), *body = lv_obj_get_parent(name);
    lv_area_t area, clipped;
    lv_obj_get_coords(card, &area); lv_obj_get_coords(body, &clipped);
    CHECK(area.x1 >= 0 && area.y1 >= 0 && area.x2 < lv_obj_get_width(lv_screen_active()) && area.y2 < lv_obj_get_height(lv_screen_active()));
    CHECK(clipped.x1 >= area.x1 && clipped.y1 >= area.y1 && clipped.x2 <= area.x2 && clipped.y2 <= area.y2);
    CHECK(lv_obj_get_x(name) + lv_obj_get_width(name) <= lv_obj_get_content_width(body) && lv_label_get_long_mode(name) == LV_LABEL_LONG_WRAP);
    strcpy(info.state, "starting");
    sim_knx_set_info(&info); integration_tick(bar);
    knx_row("conn.status", ui_i18n_get("knx.starting", NULL));
    info.configuration_valid = false; strcpy(info.state, "error"); strcpy(info.last_error, "Invalid registry");
    sim_knx_set_info(&info); integration_tick(bar);
    knx_row("knx.last_error", info.last_error);
    knx_row("conn.status", ui_i18n_get("knx.error", NULL));
    knx_row("knx.config", ui_i18n_get("common.unavailable", NULL));
    CHECK(!find_text(lv_layer_top(), nat));
    sim_knx_set_info(NULL); integration_tick(bar);
    knx_row("conn.status", ui_i18n_get("common.unavailable", NULL));
    sim_knx_set_info(&initial); integration_tick(bar);
    knx_row("conn.status", ui_i18n_get("knx.running", NULL));
    lv_obj_t *close = find_text(card, APP_SYMBOL_CLOSE);
    CHECK(close);
    lv_obj_send_event(lv_obj_get_parent(close), LV_EVENT_CLICKED, NULL);
    ui_transition_finish();
    CHECK(!find_text(lv_layer_top(), "KNXnet/IP"));
    lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
    CHECK(find_text(lv_layer_top(), "KNXnet/IP"));
    /* A press on the old session must not reopen it after a rapid off/on. */
    lv_obj_send_event(chip, LV_EVENT_PRESSED, NULL);
    sim_knx_set_enabled(false); sim_knx_set_enabled(true); integration_tick(bar);
    CHECK(!find_text(lv_layer_top(), "KNXnet/IP") && !lv_obj_is_hidden(chip));
    lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
    CHECK(!find_text(lv_layer_top(), "KNXnet/IP"));
    lv_obj_send_event(chip, LV_EVENT_PRESSED, NULL); lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
    CHECK(find_text(lv_layer_top(), "KNXnet/IP"));
    sim_knx_set_enabled(false); integration_tick(bar);
    lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
    CHECK(lv_obj_is_hidden(chip) && !find_text(lv_layer_top(), "KNXnet/IP"));
    CHECK(sim_knx_writes() == writes);
}

int sim_screen_settings_regression(void)
{
    extern bool g_sim_mqtt;
    extern void sim_chart_graph_cases(void);
    if (sim_clock_fixed()) sim_chart_graph_cases();
    check_ha_toggle();
    check_knx_toggle();
    check_knx_routing_colors();
    for (int state = 0; state < 64; state++) {
        g_sim_mqtt = (state & 1) != 0;
        sim_knx_set_enabled((state & 16) != 0);
        sim_ha_set(!(state & 32), true);
        ui_pages_init();
        ui_pages_set_topbar_status((state & 8) ? NETWORK_ETH_READY : (state & 2) ? NETWORK_WIFI_AP : NETWORK_WIFI_STA, true, true);
        ui_pages_set_alert_warning((state & 4) != 0);
        lv_obj_update_layout(lv_screen_active());
        lv_obj_t *gear = find_text(lv_screen_active(), APP_SYMBOL_SETTINGS);
        lv_obj_t *bar = lv_obj_get_parent(lv_obj_get_parent(gear));
        CHECK(lv_obj_is_hidden(knx_indicator(bar)) == !(state & 16));
        CHECK(lv_obj_is_hidden(lv_obj_get_parent(find_text(bar, MDI_GLYPH_HOME_ASSISTANT))) == !!(state & 32));
        if (lv_display_get_horizontal_resolution(lv_display_get_default()) >= 720) {
            lv_obj_t *assistant = ui_pages_create_topbar_action(bar, APP_SYMBOL_AI_AGENT, NULL, NULL);
            ui_pages_set_topbar_auxiliary(assistant);
            lv_obj_update_layout(assistant);
            CHECK(lv_obj_get_width(assistant) == lv_obj_get_width(lv_obj_get_parent(gear)));
            CHECK(lv_obj_get_height(assistant) == lv_obj_get_height(lv_obj_get_parent(gear)));
            if (state & 4) {
                lv_obj_t *warning = find_text(bar, APP_SYMBOL_ALERT);
                CHECK(lv_obj_get_x(lv_obj_get_parent(warning)) < lv_obj_get_x(assistant));
            }
            lv_obj_update_layout(lv_screen_active());
        }
        for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
            lv_obj_t *a = lv_obj_get_child(bar, i);
            if (lv_obj_is_hidden(a)) continue;
            lv_area_t r; lv_obj_get_coords(a, &r);
            CHECK(r.x1 >= 0 && r.x2 < lv_display_get_horizontal_resolution(lv_display_get_default()));
            for (uint32_t j = i + 1; j < lv_obj_get_child_count(bar); j++) {
                lv_obj_t *b = lv_obj_get_child(bar, j);
                if (lv_obj_is_hidden(b)) continue;
                lv_area_t q; lv_obj_get_coords(b, &q);
                if (!(r.x2 < q.x1 || q.x2 < r.x1 || r.y2 < q.y1 || q.y2 < r.y1))
                    fprintf(stderr, "header state=%d objects=%u,%u x=%d..%d,%d..%d\n", state, i, j, r.x1, r.x2, q.x1, q.x2);
                CHECK(r.x2 < q.x1 || q.x2 < r.x1 || r.y2 < q.y1 || q.y2 < r.y1);
            }
        }
    }
    g_sim_mqtt = false;
    sim_ha_set(true, true);
    sim_knx_set_enabled(false);
    check_system_settings();
    check_appearance();
    sim_network_set_link(NETWORK_WIFI_DOWN);
    const char *languages[] = {"en", "de", "es", "fr", "pl", "zh-cn", "zh-tw"};
    for (unsigned lang = 0; lang < sizeof(languages) / sizeof(languages[0]); lang++) {
        CHECK(ui_i18n_init(languages[lang]) == ESP_OK);
        char original_theme[32];
        snprintf(original_theme, sizeof(original_theme), "%s", theme_palette_active_id());
        CHECK(theme_palette_activate_by_id(lang % 2 ? "light" : "dark_v2") == ESP_OK);
        check_knx_card();
        CHECK(theme_palette_activate_by_id(original_theme) == ESP_OK);
        ui_pages_init(); lv_obj_update_layout(lv_screen_active());
        lv_obj_t *gear = find_text(lv_screen_active(), APP_SYMBOL_SETTINGS);
        lv_obj_t *wifi = find_text(lv_screen_active(), APP_SYMBOL_WIFI_OFF);
        CHECK(gear && wifi);
        lv_obj_t *gear_chip = lv_obj_get_parent(gear), *wifi_chip = lv_obj_get_parent(wifi);
        CHECK(lv_obj_get_height(gear_chip) == 40 && lv_obj_get_height(wifi_chip) == 40);
        CHECK(lv_obj_get_width(gear_chip) == lv_obj_get_width(wifi_chip));
        lv_obj_send_event(gear_chip, LV_EVENT_CLICKED, NULL);
        CHECK(ui_screen_settings_root() != NULL);
        set_mode(1);
        lv_obj_update_layout(ui_screen_settings_root());
        check_bounds(ui_screen_settings_root(), ui_screen_settings_root());
        lv_dropdown_set_selected(control(SCREEN_CLOCK_STYLE), DISPLAY_CLOCK_FLIP);
        lv_obj_send_event(control(SCREEN_CLOCK_STYLE), LV_EVENT_VALUE_CHANGED, NULL);
        CHECK(lv_obj_is_hidden(lv_obj_get_parent(control(SCREEN_CLOCK_DATE))));
        CHECK(lv_obj_is_hidden(lv_obj_get_parent(control(SCREEN_CLOCK_SECONDS))));
        lv_obj_t *clock_off = control(SCREEN_CLOCK_OFF);
        lv_obj_remove_state(clock_off, LV_STATE_CHECKED);
        lv_obj_send_event(clock_off, LV_EVENT_VALUE_CHANGED, NULL);
        CHECK(lv_obj_is_hidden(lv_obj_get_parent(control(SCREEN_CLOCK_OFF_SECONDS))));
        lv_obj_t *slider = control(SCREEN_CLOCK_BRIGHTNESS);
        lv_slider_set_value(slider, 17, LV_ANIM_OFF);
        lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, NULL);
        /* A concurrent editor change to unrelated fields must survive the local patch. */
        strcpy(settings.ui_language, "en"); strcpy(settings.ha_ws_url, "ws://example.invalid/api/websocket");
        settings.hardware_active_brightness_percent = 76;
        click_save(); CHECK(ui_screen_settings_root() == NULL);
        CHECK(settings.display_clock.brightness == 17 && !settings.display_clock.off_enabled && settings.display_clock.style == DISPLAY_CLOCK_FLIP);
        CHECK(settings.hardware_active_brightness_percent == 76 && strcmp(settings.ui_language, "en") == 0);
        CHECK(strcmp(settings.ha_ws_url, "ws://example.invalid/api/websocket") == 0);
        ui_screen_settings_open(); CHECK(lv_slider_get_value(control(SCREEN_CLOCK_BRIGHTNESS)) == 17);
        set_mode(0); click_save(); CHECK(strcmp(settings.hardware_saver_mode, "disabled") == 0);
        ui_screen_settings_open(); set_mode(1); click_save();
        CHECK(settings.display_clock.brightness == 17 && !settings.display_clock.off_enabled && settings.display_clock.style == DISPLAY_CLOCK_FLIP);
        settings.display_clock.show_date = false; settings.display_clock.show_seconds = false;
        settings.display_clock.format_24h = false;
        for (int style = DISPLAY_CLOCK_DIGITAL; style <= DISPLAY_CLOCK_FLIP; style++) {
            ui_screen_settings_open();
            lv_dropdown_set_selected(control(SCREEN_CLOCK_STYLE), style);
            lv_obj_send_event(control(SCREEN_CLOCK_STYLE), LV_EVENT_VALUE_CHANGED, NULL);
            lv_obj_update_layout(ui_screen_settings_root());
            check_bounds(ui_screen_settings_root(), ui_screen_settings_root());
            CHECK(lv_obj_is_hidden(lv_obj_get_parent(control(SCREEN_CLOCK_DATE))) == (style == DISPLAY_CLOCK_FLIP));
            CHECK(lv_obj_is_hidden(lv_obj_get_parent(control(SCREEN_CLOCK_SECONDS))) == (style == DISPLAY_CLOCK_FLIP));
            click_save();
            CHECK(settings.display_clock.style == (display_clock_style_t)style);
            CHECK(!settings.display_clock.show_date && !settings.display_clock.show_seconds && !settings.display_clock.format_24h);
            ui_screen_settings_open();
            CHECK(lv_dropdown_get_selected(control(SCREEN_CLOCK_STYLE)) == (unsigned)style);
            click_save();
        }
        ui_screen_settings_open(); set_mode(2); fail_save = true; click_save();
        CHECK(ui_screen_settings_root() != NULL && strcmp(settings.hardware_saver_mode, "clock") == 0);
        fail_save = false; click_save(); CHECK(ui_screen_settings_root() == NULL);
    }
    printf("KNX top-bar toggle and status popup passed in %zu languages\n", sizeof(languages) / sizeof(languages[0]));
    for (int angle = 0; angle < 4; angle++) {
        ui_screen_settings_open();
        lv_obj_t *rotation = control(SCREEN_ROTATION);
        CHECK(lv_obj_check_type(rotation, &lv_dropdown_class));
        lv_dropdown_set_selected(rotation, angle);
        lv_obj_send_event(rotation, LV_EVENT_VALUE_CHANGED, NULL);
        click_save();
        CHECK(settings.hardware_rotation == angle * 90);
        ui_screen_settings_open();
        CHECK(lv_dropdown_get_selected(control(SCREEN_ROTATION)) == (unsigned)angle);
        click_save();
    }
    for (int i = 0; i < 100; i++) {
        ui_screen_settings_open(); CHECK(ui_screen_settings_root() != NULL);
        if (i == 0) {
            lv_obj_t *field = system_control(SYSTEM_LANGUAGE);
            lv_obj_update_layout(field);
            lv_dropdown_open(field);
            CHECK(lv_dropdown_is_open(field));
        }
        ui_pages_init(); CHECK(ui_screen_settings_root() == NULL);
        if (i == 0) CHECK(!lv_obj_get_child_by_type(lv_screen_active(), 0, &lv_dropdownlist_class));
        lv_delay_ms(110); lv_timer_handler();
    }
    display_clock_t clock; display_clock_defaults(&clock);
    CHECK(!display_clock_is_off(&clock, 359999) && display_clock_is_off(&clock, 360000));
    clock.off_enabled = false; CHECK(!display_clock_is_off(&clock, 4000000));
    const char *bad[] = {"[]", "{\"brightness\":0}", "{\"show_date\":1}", "{\"start_seconds\":15.5}",
        "{\"brightness\":17,\"style\":\"unknown\"}", "{\"style\":1}", "{\"style\":null}", "{\"analog\":1}"};
    for (unsigned i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        cJSON *json = cJSON_Parse(bad[i]); display_clock_t before = clock;
        CHECK(!display_clock_parse(json, &clock) && display_clock_equal(&clock, &before)); cJSON_Delete(json);
    }
    CHECK(clock.style == DISPLAY_CLOCK_DIGITAL);
    cJSON *patch = cJSON_Parse("{\"analog\":true}");
    CHECK(display_clock_parse(patch, &clock) && clock.style == DISPLAY_CLOCK_ANALOG); cJSON_Delete(patch);
    patch = cJSON_Parse("{\"analog\":false}");
    CHECK(display_clock_parse(patch, &clock) && clock.style == DISPLAY_CLOCK_DIGITAL); cJSON_Delete(patch);
    patch = cJSON_Parse("{\"style\":\"flip\",\"analog\":true}");
    CHECK(display_clock_parse(patch, &clock) && clock.style == DISPLAY_CLOCK_FLIP); cJSON_Delete(patch);
    patch = cJSON_CreateObject(); CHECK(display_clock_write(patch, &clock));
    CHECK(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(patch, "clock"), "analog")));
    display_clock_t roundtrip; display_clock_defaults(&roundtrip);
    CHECK(display_clock_parse(cJSON_GetObjectItemCaseSensitive(patch, "clock"), &roundtrip));
    CHECK(display_clock_equal(&clock, &roundtrip)); cJSON_Delete(patch);
    patch = cJSON_Parse("{}"); CHECK(display_clock_parse(patch, &clock) && clock.style == DISPLAY_CLOCK_FLIP); cJSON_Delete(patch);
    struct tm time = {.tm_year=126, .tm_mon=9, .tm_mday=24, .tm_hour=0, .tm_min=5, .tm_sec=7};
    panel_date_set_pattern("Y/M/D");
    char text[32], date[32]; display_clock_format(&clock, &time, text, sizeof(text), date, sizeof(date));
    CHECK(strcmp(text, "00:05:07") == 0 && strcmp(date, "2026/10/24") == 0);
    clock.format_24h = false; clock.show_date = false;
    display_clock_format(&clock, &time, text, sizeof(text), date, sizeof(date));
    CHECK(strcmp(text, "12:05:07 AM") == 0 && date[0] == '\0');
    ui_transition_configure(true);
    ui_screen_settings_open();
    lv_obj_t *animated = ui_screen_settings_root();
    CHECK(lv_obj_get_style_opa(animated, 0) == 0);
    lv_delay_ms(900); lv_timer_handler();
    CHECK(lv_obj_get_style_opa(animated, 0) == 255);
    lv_obj_t *cancel = lv_obj_get_parent(find_text(animated, ui_i18n_get("screen.cancel", "Cancel")));
    lv_obj_send_event(cancel, LV_EVENT_CLICKED, NULL);
    CHECK(ui_screen_settings_root() == animated && lv_obj_has_state(cancel, LV_STATE_DISABLED));
    lv_obj_send_event(cancel, LV_EVENT_CLICKED, NULL); /* duplicate close is harmless */
    lv_delay_ms(900); lv_timer_handler();
    CHECK(ui_screen_settings_root() == NULL);
    ui_screen_settings_open();
    ui_pages_init(); /* rebuild while settings fade in */
    lv_delay_ms(900); lv_timer_handler();
    CHECK(ui_screen_settings_root() == NULL);
    ui_transition_configure(false);
    printf("Screen settings: %u checks passed\n", checks); return 0;
}
