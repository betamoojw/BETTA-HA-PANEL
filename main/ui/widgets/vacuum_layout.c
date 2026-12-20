/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Vacuum card geometry, labels and visual state.
 */
#include "vacuum_internal.h"

#include "ui/fonts/app_symbols.h"
#include "ui/theme/theme_default.h"
#include "ui/theme/ui_style.h"
#include "ui/theme/ui_typography.h"
#include "ui/ui_i18n.h"
#include <stdio.h>
#include <string.h>

/* Home Assistant VacuumEntityFeature bits the tile cares about. */
#define W_RR_FEAT_STOP 8U
#define W_RR_ICON_FONT APP_FONT_SYMBOL_MEDIUM

lv_color_t w_rr_surface_fill(uint8_t mix)
{
    return lv_color_mix(lv_color_hex(APP_UI_COLOR_TOPBAR_CHIP_BG), lv_color_hex(APP_UI_COLOR_CARD_BG_OFF), mix);
}

static lv_color_t w_rr_contrast_text(lv_color_t bg)
{
    return lv_color_brightness(bg) > 150 ? lv_color_hex(0x101418) : lv_color_hex(0xFFFFFF);
}

/* Readable text for a cleaning mode value such as "vac_and_mop": a translation from the
 * "vacmode" table when there is one, else the value with underscores as spaces. */
void w_rr_mode_label(const char *raw, char *out, size_t out_len)
{
    char key[48];
    char pretty[W_RR_MODE_LEN];
    size_t n = 0;
    for (const char *p = raw; *p != '\0' && n + 1 < sizeof(pretty); p++)
    {
        pretty[n++] = *p == '_' ? ' ' : *p;
    }
    pretty[n] = '\0';
    if (n > 0 && pretty[0] >= 'a' && pretty[0] <= 'z')
    {
        pretty[0] = (char) (pretty[0] - 'a' + 'A');
    }
    snprintf(key, sizeof(key), "vacmode.%s", raw);
    for (char *p = key + 8; *p != '\0'; p++)
    {
        if (*p >= 'A' && *p <= 'Z')
        {
            *p = (char) (*p - 'A' + 'a');
        }
        else if (*p == ' ' || *p == '-')
        {
            *p = '_';
        }
    }
    snprintf(out, out_len, "%s", ui_i18n_get(key, pretty));
}

/* The state ("In der Station") shrinks to the board's smallest text before it ends in dots beside the charge chip. */
static void w_rr_fit_state(w_rr_ctx_t *ctx)
{
    const lv_coord_t width = lv_obj_get_width(ctx->state_label);
    if (width <= 0)
    {
        return;
    }
    ui_text_record(ctx->state_label, UI_TEXT_META, true);
    lv_obj_set_style_text_font(
        ctx->state_label,
        ui_text_fit(ctx->state_text, ui_font_role(UI_TEXT_META), width, lv_font_get_line_height(ui_font_role(UI_TEXT_META))), LV_PART_MAIN);
}

static void w_rr_style_control(lv_obj_t *btn, lv_obj_t *label, ui_control_role_t role, bool enabled)
{
    if (btn == NULL)
    {
        return;
    }
    lv_obj_set_style_radius(btn, ui_style_radius(18), LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    ui_style_action_button(btn, label, role, enabled);
}

void w_rr_style_stop_button(w_rr_ctx_t *ctx)
{
    if (ctx != NULL)
    {
        w_rr_style_control(ctx->stop_btn, ctx->stop_label, UI_CONTROL_ACTION, !ctx->unavailable);
    }
}

/* Colors of the line-art robot: gray while idle, accent while working, red on
 * an error. */
static void w_rr_update_art_colors(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->art == NULL)
    {
        return;
    }
    lv_color_t line = lv_color_hex(APP_UI_COLOR_TEXT_MUTED);
    if (ctx->unavailable)
    {
        line = lv_color_mix(lv_color_hex(APP_UI_COLOR_TEXT_MUTED), lv_color_hex(APP_UI_COLOR_CARD_BG_OFF), 120);
    }
    else if (ctx->error)
    {
        line = lv_color_hex(APP_UI_COLOR_ERROR);
    }
    else if (ctx->active_clean || ctx->returning)
    {
        line = lv_color_hex(APP_UI_COLOR_STATE_ON);
    }
    else if (ctx->paused)
    {
        line = lv_color_hex(APP_UI_COLOR_NAV_BTN_BG_ACTIVE);
    }
    lv_color_t fill = w_rr_surface_fill(206);
    lv_obj_set_style_border_color(ctx->art_disc, line, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ctx->art_disc, fill, LV_PART_MAIN);
    lv_obj_set_style_border_color(ctx->art_inner, lv_color_mix(line, fill, 150), LV_PART_MAIN);
    lv_obj_set_style_border_color(ctx->art_lidar, line, LV_PART_MAIN);
    lv_obj_set_style_border_color(ctx->art_slot, lv_color_mix(line, fill, 190), LV_PART_MAIN);
}

/* Sizes and places the four circles of the robot inside a square of `side`. */
static void w_rr_layout_art(w_rr_ctx_t *ctx, lv_coord_t x, lv_coord_t y, lv_coord_t side)
{
    if (ctx == NULL || ctx->art == NULL || side < 40)
    {
        return;
    }
    lv_obj_set_pos(ctx->art, x, y);
    lv_obj_set_size(ctx->art, side, side);
    const lv_coord_t stroke = LV_MAX(2, side / 48);
    lv_obj_set_size(ctx->art_disc, side, side);
    lv_obj_set_pos(ctx->art_disc, 0, 0);
    lv_obj_set_style_border_width(ctx->art_disc, stroke + 1, LV_PART_MAIN);
    const lv_coord_t inner = (side * 80) / 100;
    lv_obj_set_size(ctx->art_inner, inner, inner);
    lv_obj_set_pos(ctx->art_inner, (side - inner) / 2, (side - inner) / 2);
    lv_obj_set_style_border_width(ctx->art_inner, stroke, LV_PART_MAIN);
    const lv_coord_t lidar = (side * 27) / 100;
    lv_obj_set_size(ctx->art_lidar, lidar, lidar);
    lv_obj_set_pos(ctx->art_lidar, (side - lidar) / 2, (side * 20) / 100);
    lv_obj_set_style_border_width(ctx->art_lidar, stroke + 1, LV_PART_MAIN);
    const lv_coord_t slot_w = LV_MAX(6, (side * 8) / 100);
    const lv_coord_t slot_h = LV_MAX(10, (side * 17) / 100);
    lv_obj_set_size(ctx->art_slot, slot_w, slot_h);
    lv_obj_set_pos(ctx->art_slot, (side - slot_w) / 2, (side * 68) / 100);
    lv_obj_set_style_border_width(ctx->art_slot, stroke, LV_PART_MAIN);
    w_rr_update_art_colors(ctx);
}

static void w_rr_set_hidden(lv_obj_t *obj, bool hidden)
{
    if (obj == NULL)
    {
        return;
    }
    if (hidden)
    {
        lv_obj_set_hidden(obj, true);
    }
    else
    {
        lv_obj_set_hidden(obj, false);
    }
}

static void w_rr_set_label_if_changed(lv_obj_t *label, const lv_font_t *font, const char *text)
{
    if (label == NULL)
    {
        return;
    }
    if (font != NULL)
    {
        lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    }
    if (text != NULL && strcmp(lv_label_get_text(label), text) != 0)
    {
        lv_label_set_text(label, text);
    }
}

/* Wide cards place the robot beside the controls, tall cards above them. */
static void w_rr_layout_generic(w_rr_ctx_t *ctx, lv_coord_t inner_w, lv_coord_t inner_h)
{
    w_rr_set_hidden(ctx->popup_map_name_label, true);
    w_rr_set_hidden(ctx->detail_label, true);
    w_rr_set_hidden(ctx->art, false);

    const bool wide = inner_w * 10 >= inner_h * 12;
    /* Height the name, the state, the chip and the button row need under the picture or the map: it grows with
     * the text size (a larger step has taller lines), so the picture gets only what is left. */
    const lv_coord_t meta_line = lv_font_get_line_height(ui_font_role(UI_TEXT_META));
    const lv_coord_t below_art = meta_line + 11 + ui_widget_name_gap(ctx->title_label, meta_line + 7) + 40 + 12 + 46;
    /* An image entity replaces the picture with the live map: left of the controls on a wide tile, above the
     * name on a tall one, as long as the tile leaves the controls their ~200 px (a smaller tile keeps the picture). */
    const bool map_entity = w_rr_has_map_entity(ctx) && ctx->popup_map_panel != NULL;
    lv_coord_t map_w = 0;
    lv_coord_t map_h = 0;
    if (map_entity)
    {
        if (wide)
        {
            map_w = (inner_w * 56) / 100;
            map_h = inner_h;
        }
        else
        {
            map_w = inner_w;
            map_h = inner_h - 10 - below_art;
        }
        if (map_w < 96 || map_h < 96)
        {
            map_w = 0;
            map_h = 0;
        }
    }
    const bool show_map = map_w > 0 && map_h > 0;
    w_rr_set_hidden(ctx->popup_map_panel, !show_map);
    const bool show_battery = ctx->battery_pct >= 0;
    lv_coord_t battery_w = 0;
    if (ctx->battery_chip != NULL)
    {
        w_rr_set_hidden(ctx->battery_chip, !show_battery);
        if (show_battery)
        {
            lv_obj_update_layout(ctx->battery_chip);
            battery_w = lv_obj_get_width(ctx->battery_chip);
            lv_obj_align(ctx->battery_chip, LV_ALIGN_TOP_RIGHT, 0, 0); /* created TOP_RIGHT: set_pos would offset from that */
        }
    }

    lv_coord_t art_side;
    lv_coord_t col_x;
    lv_coord_t col_w;
    lv_coord_t name_y;
    if (show_map)
    {
        w_rr_set_hidden(ctx->art, true);
        lv_obj_set_pos(ctx->popup_map_panel, 0, 0);
        lv_obj_set_size(ctx->popup_map_panel, map_w, map_h);
        if (wide)
        {
            col_x = map_w + 16;
            col_w = inner_w - col_x;
            name_y = 0;
        }
        else
        {
            col_x = 0;
            col_w = inner_w;
            name_y = map_h + 10;
        }
        w_rr_layout_map_visual(ctx);
        if (ctx->battery_chip != NULL)
        {
            lv_obj_move_foreground(ctx->battery_chip); /* the charge chip stays readable on top of the map */
        }
    }
    else if (wide)
    {
        art_side = LV_MIN(inner_h - 4, (inner_w * 42) / 100);
        w_rr_layout_art(ctx, 0, (inner_h - art_side) / 2, art_side);
        col_x = art_side + 16;
        col_w = inner_w - col_x;
        name_y = 0;
    }
    else
    {
        /* The picture gets what is left after name, state, chip and buttons
         * (about 170 px); on short tiles it is dropped so the buttons stay. */
        art_side = LV_MIN((inner_w * 70) / 100, LV_MIN((inner_h * 45) / 100, inner_h - 12 - below_art));
        col_x = 0;
        col_w = inner_w;
        if (art_side >= 56)
        {
            w_rr_set_hidden(ctx->art, false);
            w_rr_layout_art(ctx, (inner_w - art_side) / 2, 4, art_side);
            name_y = art_side + 12;
        }
        else
        {
            w_rr_set_hidden(ctx->art, true);
            name_y = 0;
        }
    }

    /* Name and state. */
    const bool beside_chip = wide || name_y == 0; /* no picture: left-aligned beside the chip, not centred under it */
    lv_coord_t text_w = col_w - (beside_chip ? battery_w + 8 : 0);
    if (text_w < 60)
    {
        text_w = 60;
    }
    /* the name-to-state gap and the state row follow the line height of the text (25 px at the reference size: the former 32 and 36) */
    const lv_coord_t name_line = lv_font_get_line_height(ui_font_role(UI_TEXT_META));
    const lv_coord_t name_gap = name_line + 7;
    if (ctx->title_label != NULL)
    {
        lv_obj_set_style_text_font(ctx->title_label, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
        lv_obj_set_style_text_color(ctx->title_label, lv_color_hex(APP_UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
        lv_obj_set_style_text_align(ctx->title_label, beside_chip ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_size(
            ctx->title_label, text_w,
            lv_font_get_line_height(ui_font_role(UI_TEXT_META))); /* one line in dot mode: a wrapped name would run into the state line */
        lv_obj_set_pos(ctx->title_label, col_x, name_y + 2);
    }
    if (ctx->state_label != NULL)
    {
        lv_obj_set_style_text_align(ctx->state_label, beside_chip ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_size(ctx->state_label, text_w, name_line);
        lv_obj_set_pos(ctx->state_label, col_x, name_y + ui_widget_name_gap(ctx->title_label, name_gap));
        w_rr_fit_state(ctx);
    }

    /* Controls: chip on top, icon buttons at the bottom. */
    const lv_coord_t controls_y = name_y + name_line + 11 + ui_widget_name_gap(ctx->title_label, name_gap);
    lv_coord_t controls_h = inner_h - controls_y;
    if (controls_h < 96)
    {
        controls_h = 96;
    }
    if (ctx->controls_panel != NULL)
    {
        lv_obj_set_pos(ctx->controls_panel, col_x, controls_y);
        lv_obj_set_size(ctx->controls_panel, col_w, controls_h);
    }
    const lv_coord_t chip_h = 40;
    const lv_coord_t btn_h = 46;
    if (ctx->rooms_btn != NULL)
    {
        lv_obj_set_pos(ctx->rooms_btn, 0, 0);
        lv_obj_set_size(ctx->rooms_btn, col_w, chip_h);
    }

    const bool fan = w_rr_can_set_fan(ctx);
    const bool mode = ctx->mode_count > 0;
    /* Two chips share the row by text length: halves unless one text is short and the other would be cut. */
    lv_coord_t mode_w = fan && mode ? (col_w - 8) / 2 : col_w;
    if (fan && mode && ctx->rooms_label != NULL && ctx->fan_label != NULL)
    {
        const lv_font_t *font = ui_font_role(UI_TEXT_META);
        lv_point_t a, b;
        char mode_label[W_RR_MODE_LEN];
        w_rr_mode_label(ctx->mode_current, mode_label, sizeof(mode_label));
        lv_text_get_size(&a, ctx->mode_current[0] != '\0' ? mode_label : ui_i18n_get("roborock.mode", "Mode"), font, 0, 0, LV_COORD_MAX,
                         LV_TEXT_FLAG_NONE);
        const char *fan_text = ctx->fan_speed[0] != '\0' ? ctx->fan_speed : ui_i18n_get("roborock.fan_title", "Suction level");
        lv_text_get_size(&b, fan_text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        const lv_coord_t room = col_w - 8, want_a = a.x + 16, want_b = b.x + 16, half = room / 2;
        if (want_a < half && want_b > half)
        {
            mode_w = LV_MAX(want_a, room - want_b);
        }
        else if (want_b < half && want_a > half)
        {
            mode_w = LV_MIN(room - LV_MAX(want_b, 48), want_a);
        }
        mode_w = LV_CLAMP(48, mode_w, room - 48);
    }
    if (ctx->rooms_btn != NULL)
    {
        w_rr_set_hidden(ctx->rooms_btn, fan && !mode);
        lv_obj_set_size(ctx->rooms_btn, mode_w, chip_h);
    }
    if (ctx->fan_btn != NULL)
    {
        w_rr_set_hidden(ctx->fan_btn, !fan);
        lv_coord_t fan_x = mode ? (fan ? mode_w + 8 : (col_w + 8) / 2) : 0;
        lv_coord_t fan_w = col_w - fan_x;
        lv_obj_set_pos(ctx->fan_btn, fan_x, 0);
        lv_obj_set_size(ctx->fan_btn, fan_w, chip_h);
        lv_obj_set_state(ctx->fan_btn, LV_STATE_DISABLED, ctx->unavailable);
        w_rr_style_control(ctx->fan_btn, ctx->fan_label, UI_CONTROL_ACTION, !ctx->unavailable);
        lv_label_set_text(ctx->fan_label, ctx->fan_speed[0] != '\0' ? ctx->fan_speed : ui_i18n_get("roborock.fan_title", "Suction level"));
        lv_label_set_long_mode(ctx->fan_label, LV_LABEL_LONG_DOT);
        lv_obj_set_size(ctx->fan_label, fan_w - 16, lv_font_get_line_height(ui_font_role(UI_TEXT_META)));
        lv_obj_center(ctx->fan_label);
    }

    /* Icon buttons: start/pause, stop (only if supported) and dock. */
    lv_obj_t *icon_btns[3] = {ctx->start_btn, ctx->stop_btn, ctx->dock_btn};
    bool show_icon[3] = {true, (ctx->features & W_RR_FEAT_STOP) != 0U, true};
    int shown = 0;
    for (int i = 0; i < 3; i++)
    {
        if (show_icon[i])
        {
            shown++;
        }
    }
    const lv_coord_t gap = 8;
    lv_coord_t btn_w = shown > 0 ? (col_w - gap * (shown - 1)) / shown : 0;
    if (btn_w > 72)
    {
        btn_w = 72;
    }
    if (btn_w < 40)
    {
        btn_w = 40;
    }
    lv_coord_t row_w = btn_w * shown + gap * (shown > 0 ? shown - 1 : 0);
    lv_coord_t row_x = wide ? 0 : LV_MAX(0, (col_w - row_w) / 2);
    /* Wide: buttons at the bottom of the column. Tall: right under the chip,
     * so free space collects at the bottom like on Home Assistant's card. */
    lv_coord_t row_y = wide ? controls_h - btn_h : chip_h + 12;
    if (row_y < chip_h + 8)
    {
        row_y = chip_h + 8;
    }
    int slot = 0;
    for (int i = 0; i < 3; i++)
    {
        lv_obj_t *btn = icon_btns[i];
        if (btn == NULL)
        {
            continue;
        }
        if (!show_icon[i])
        {
            w_rr_set_hidden(btn, true);
            continue;
        }
        w_rr_set_hidden(btn, false);
        lv_obj_set_pos(btn, row_x + slot * (btn_w + gap), row_y);
        lv_obj_set_size(btn, btn_w, btn_h);
        slot++;
    }
    const char *start_symbol = (ctx->active_clean || ctx->returning) ? APP_SYMBOL_PAUSE : APP_SYMBOL_PLAY;
    w_rr_set_label_if_changed(ctx->start_label, W_RR_ICON_FONT, start_symbol);
    w_rr_set_label_if_changed(ctx->stop_label, W_RR_ICON_FONT, APP_SYMBOL_STOP);
    w_rr_set_label_if_changed(ctx->dock_label, W_RR_ICON_FONT, APP_SYMBOL_HOME);
    w_rr_set_label_if_changed(ctx->rooms_label, ui_font_role(UI_TEXT_META), NULL);

    w_rr_update_popup_clean_button(ctx);
}

void w_rr_layout_card(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->card == NULL)
    {
        return;
    }

    lv_obj_update_layout(ctx->card);
    lv_coord_t inner_w = lv_obj_get_content_width(ctx->card);
    lv_coord_t inner_h = lv_obj_get_content_height(ctx->card);
    if (inner_w <= 0 || inner_h <= 0)
    {
        return;
    }
    w_rr_layout_generic(ctx, inner_w, inner_h);
}

void w_rr_update_popup_clean_button(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->rooms_btn == NULL || ctx->rooms_label == NULL)
    {
        return;
    }

    const bool enabled = !ctx->unavailable && ctx->mode_count > 0;
    w_rr_style_control(ctx->rooms_btn, ctx->rooms_label, UI_CONTROL_ACTION, enabled);

    char text[64] = {0};
    char mode_text[W_RR_MODE_LEN];
    w_rr_mode_label(ctx->mode_current, mode_text, sizeof(mode_text));
    snprintf(text, sizeof(text), "%s", ctx->mode_current[0] != '\0' ? mode_text : ui_i18n_get("roborock.mode", "Mode"));
    lv_label_set_text(ctx->rooms_label, text);
    lv_label_set_long_mode(ctx->rooms_label, LV_LABEL_LONG_DOT);
    /* Dropdown look: left-aligned text and an arrow on the right. */
    const bool compact_pair = w_rr_can_set_fan(ctx) && ctx->mode_count > 0;
    lv_obj_set_width(ctx->rooms_label, lv_obj_get_width(ctx->rooms_btn) - (compact_pair ? 16 : 40));
    lv_obj_set_height(ctx->rooms_label, lv_font_get_line_height(ui_font_role(UI_TEXT_META)));
    lv_obj_set_style_text_align(ctx->rooms_label, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);
    lv_obj_align(ctx->rooms_label, LV_ALIGN_LEFT_MID, 8, 0);
    if (ctx->mode_arrow != NULL)
    {
        lv_obj_align(ctx->mode_arrow, LV_ALIGN_RIGHT_MID, -8, 0);
        lv_obj_set_hidden(ctx->mode_arrow, compact_pair);
        lv_obj_set_style_text_color(ctx->mode_arrow, lv_color_hex(APP_UI_COLOR_TEXT_MUTED), LV_PART_MAIN);
    }
    lv_obj_set_style_opa(ctx->rooms_btn, enabled ? LV_OPA_COVER : LV_OPA_60, LV_PART_MAIN);
}

void w_rr_apply_visual(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->card == NULL)
    {
        return;
    }

    lv_color_t active_bg = lv_color_mix(lv_color_hex(APP_UI_COLOR_STATE_ON), lv_color_hex(APP_UI_COLOR_CARD_BG_ON), 100);
    lv_color_t paused_bg = lv_color_mix(lv_color_hex(APP_UI_COLOR_NAV_BTN_BG_ACTIVE), lv_color_hex(APP_UI_COLOR_CARD_BG_ON), 90);
    lv_color_t returning_bg = lv_color_mix(lv_color_hex(APP_UI_COLOR_NAV_BTN_BG_ACTIVE), lv_color_hex(APP_UI_COLOR_CARD_BG_OFF), 118);
    lv_color_t card_bg = lv_color_hex(APP_UI_COLOR_CARD_BG_OFF);
    lv_color_t border = lv_color_hex(APP_UI_COLOR_CARD_BORDER);

    if (ctx->unavailable)
    {
        card_bg = lv_color_hex(APP_UI_COLOR_CARD_BG_OFF);
    }
    else if (ctx->returning)
    {
        card_bg = returning_bg;
        border = lv_color_mix(returning_bg, border, 156);
    }
    else if (ctx->active_clean)
    {
        card_bg = active_bg;
        border = lv_color_mix(active_bg, border, 150);
    }
    else if (ctx->paused)
    {
        card_bg = paused_bg;
        border = lv_color_mix(paused_bg, border, 130);
    }

    lv_obj_set_style_bg_color(ctx->card, card_bg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ctx->card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(ctx->card, border, LV_PART_MAIN);
    ui_style_card_set_active(ctx->card, !ctx->unavailable && (ctx->returning || ctx->active_clean || ctx->paused));

    lv_color_t text_primary = lv_color_hex(ctx->unavailable ? APP_UI_COLOR_TEXT_MUTED : APP_UI_COLOR_TEXT_PRIMARY);
    lv_color_t text_muted = lv_color_hex(APP_UI_COLOR_TEXT_MUTED);
    if (ctx->title_label != NULL)
    {
        lv_obj_set_style_text_color(ctx->title_label, text_muted, LV_PART_MAIN);
    }
    if (ctx->state_label != NULL)
    {
        lv_obj_set_style_text_color(ctx->state_label, text_primary, LV_PART_MAIN);
    }
    if (ctx->detail_label != NULL)
    {
        lv_obj_set_style_text_color(ctx->detail_label, text_muted, LV_PART_MAIN);
    }

    if (ctx->state_label != NULL)
    {
        lv_label_set_text(ctx->state_label, ctx->state_text);
        w_rr_fit_state(ctx);
    }
    if (ctx->detail_label != NULL)
    {
        lv_label_set_text(ctx->detail_label, ctx->detail_text);
    }

    if (ctx->battery_chip != NULL && ctx->battery_label != NULL)
    {
        lv_color_t chip_bg = w_rr_surface_fill(216);
        if (!ctx->unavailable && ctx->battery_pct >= 0 && ctx->battery_pct < 20)
        {
            chip_bg = lv_color_mix(lv_color_hex(APP_UI_COLOR_ERROR), lv_color_hex(APP_UI_COLOR_CARD_BG_OFF), 84);
        }
        else if (!ctx->unavailable && (ctx->active_clean || ctx->charging))
        {
            chip_bg = lv_color_mix(lv_color_hex(APP_UI_COLOR_OK), lv_color_hex(APP_UI_COLOR_CARD_BG_OFF), 84);
        }
        lv_color_t chip_text = w_rr_contrast_text(chip_bg);
        lv_obj_set_style_bg_color(ctx->battery_chip, chip_bg, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(ctx->battery_chip, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(ctx->battery_chip, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(ctx->battery_chip, lv_color_hex(APP_UI_COLOR_TOPBAR_CHIP_BORDER), LV_PART_MAIN);
        lv_obj_set_style_radius(ctx->battery_chip, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_left(ctx->battery_chip, 12, LV_PART_MAIN);
        lv_obj_set_style_pad_right(ctx->battery_chip, 12, LV_PART_MAIN);
        lv_obj_set_style_pad_top(ctx->battery_chip, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_bottom(ctx->battery_chip, 6, LV_PART_MAIN);
        lv_obj_set_style_text_color(ctx->battery_label, chip_text, LV_PART_MAIN);

        char battery_text[16];
        if (ctx->battery_pct >= 0)
        {
            snprintf(battery_text, sizeof(battery_text), "%d%%", ctx->battery_pct);
        }
        else
        {
            snprintf(battery_text, sizeof(battery_text), "--");
        }
        lv_label_set_text(ctx->battery_label, battery_text);
    }

    /* The primary control pauses both cleaning and return movement. */
    const bool running = ctx->active_clean || ctx->returning;
    w_rr_style_control(ctx->start_btn, ctx->start_label, running ? UI_CONTROL_ACTIVE : UI_CONTROL_ACTION, !ctx->unavailable);
    w_rr_style_control(ctx->dock_btn, ctx->dock_label, UI_CONTROL_ACTION, !ctx->unavailable);
    w_rr_layout_card(ctx);

    if (ctx->popup_map_panel != NULL)
    {
        w_rr_style_stop_button(ctx);
        if (w_rr_has_map_entity(ctx) && ctx->popup_map_request_pending && w_rr_is_visible(ctx))
        {
            w_rr_request_popup_map(ctx);
        }
    }
}
