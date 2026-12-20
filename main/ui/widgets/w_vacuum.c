/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Vacuum card creation, visibility, refresh and teardown.
 */
#include "vacuum_internal.h"

#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "ha/ha_client.h"
#include "ha/ha_cover_fetcher.h"
#include "ui/theme/theme_default.h"
#include "ui/theme/ui_style.h"
#include "ui/theme/ui_typography.h"
#include "ui/ui_history_popup.h"
#include "ui/ui_i18n.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W_RR_TICK_MS 1000

int64_t w_rr_now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

bool w_rr_is_visible(const w_rr_ctx_t *ctx)
{
    return ctx != NULL && ctx->visible && ctx->card != NULL && lv_obj_is_visible(ctx->card);
}

bool w_rr_has_map_entity(const w_rr_ctx_t *ctx)
{
    return ctx != NULL && ctx->map_entity_id[0] != '\0';
}

static void *w_rr_calloc(size_t count, size_t size)
{
    void *ptr = heap_caps_calloc(count, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr == NULL)
    {
        ptr = calloc(count, size);
    }
    return ptr;
}

/* Long press on the card (not on a button): the last 24 hours of the vacuum's state, as a timeline and a list of changes. */
static void w_rr_history_long_press_cb(lv_event_t *event)
{
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) lv_event_get_user_data(event);
    if (ctx == NULL || !ctx->history_popup || lv_event_get_target(event) != lv_event_get_current_target(event))
    {
        return;
    }
    ui_history_popup_open(ctx->entity_id, ctx->title, ctx->state_text, false, "vacuum");
}

static void w_rr_tick_cb(lv_timer_t *timer)
{
    if (timer == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) lv_timer_get_user_data(timer);
    if (ctx == NULL || ctx->destroyed)
    {
        return;
    }

    if (!w_rr_is_visible(ctx))
    {
        return;
    }

    w_rr_drain_pending_position(ctx);

    int64_t now = w_rr_now_ms();
    if (ctx->notice_until_ms != 0 && now >= ctx->notice_until_ms)
    {
        ctx->notice_until_ms = 0;
        strlcpy(ctx->state_text, ctx->restore_text, sizeof(ctx->state_text));
        w_rr_apply_visual(ctx);
    }
    if (w_rr_has_map_entity(ctx) && ctx->popup_map_panel != NULL && ctx->popup_map_request_pending && !ctx->popup_map_request_inflight)
    {
        w_rr_request_popup_map(ctx);
    }

    w_rr_refresh_position(ctx, now);
}

static void w_rr_card_event_cb(lv_event_t *event)
{
    if (event == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) lv_event_get_user_data(event);
    if (ctx == NULL)
    {
        return;
    }

    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_SIZE_CHANGED)
    {
        w_rr_layout_card(ctx);
        return;
    }

    if (code != LV_EVENT_DELETE)
    {
        return;
    }

    ha_client_cancel_pending_responses_for_user(ctx);
    ha_cover_fetcher_cancel(ctx);
    w_rr_close_pickers(ctx);
    if (ctx->tick_timer != NULL)
    {
        lv_timer_del(ctx->tick_timer);
        ctx->tick_timer = NULL;
    }
    if (ctx->staging_mutex != NULL)
    {
        xSemaphoreTake(ctx->staging_mutex, portMAX_DELAY);
        ctx->destroyed = true;
        xSemaphoreGive(ctx->staging_mutex);
        vSemaphoreDelete(ctx->staging_mutex);
        ctx->staging_mutex = NULL;
    }
    w_rr_release_popup_map(ctx);
    free(ctx);
}

esp_err_t w_vacuum_create(const ui_widget_def_t *def, lv_obj_t *parent, ui_widget_instance_t *out_instance)
{
    if (def == NULL || parent == NULL || out_instance == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_pos(card, def->x, def->y);
    lv_obj_set_size(card, def->w, def->h);
    lv_obj_set_scrollable(card, false);
    theme_default_style_card(card);
    lv_obj_set_style_pad_all(card, 14, LV_PART_MAIN);

    w_rr_ctx_t *ctx = w_rr_calloc(1, sizeof(*ctx));
    if (ctx == NULL)
    {
        lv_obj_del(card);
        return ESP_ERR_NO_MEM;
    }

    snprintf(ctx->entity_id, sizeof(ctx->entity_id), "%s", def->entity_id);
    snprintf(ctx->map_entity_id, sizeof(ctx->map_entity_id), "%s", def->secondary_entity_id);
    snprintf(ctx->mode_entity_id, sizeof(ctx->mode_entity_id), "%s", def->tertiary_entity_id);
    snprintf(ctx->default_mode, sizeof(ctx->default_mode), "%s", def->default_mode);
    snprintf(ctx->battery_entity_id, sizeof(ctx->battery_entity_id), "%s", def->extra_entity_id[UI_VACUUM_EXTRA_BATTERY]);
    ctx->battery_sensor_pct = -1;
    ctx->history_popup = def->history_popup;
    strlcpy(ctx->title, def->title[0] != '\0' ? def->title : def->entity_id, sizeof(ctx->title));
    ctx->battery_pct = -1;
    snprintf(ctx->state_text, sizeof(ctx->state_text), "%s", ui_i18n_get("roborock.ready", "Ready"));

    ctx->staging_mutex = xSemaphoreCreateMutex();
    if (ctx->staging_mutex == NULL)
    {
        free(ctx);
        lv_obj_del(card);
        return ESP_ERR_NO_MEM;
    }

    ctx->card = card;

    lv_obj_t *title = ui_widget_name_create(card, !def->hide_name);
    lv_label_set_text(title, def->title[0] != '\0' ? def->title : def->entity_id);
    lv_obj_set_style_text_font(title, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
    lv_obj_set_style_text_color(title, lv_color_hex(APP_UI_COLOR_TEXT_MUTED), LV_PART_MAIN);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(title, def->w - 120);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);
    ctx->title_label = title;

    lv_obj_t *battery_chip = lv_obj_create(card);
    lv_obj_set_size(battery_chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(battery_chip, false);
    lv_obj_align(battery_chip, LV_ALIGN_TOP_RIGHT, 0, 0);
    ctx->battery_chip = battery_chip;

    lv_obj_t *battery_label = lv_label_create(battery_chip);
    lv_label_set_text(battery_label, "--");
    lv_obj_set_style_text_font(battery_label, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
    lv_obj_center(battery_label);
    ctx->battery_label = battery_label;

    lv_obj_t *state_label = lv_label_create(card);
    lv_label_set_text(state_label, "");
    lv_obj_set_style_text_font(state_label, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
    lv_label_set_long_mode(state_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(state_label, def->w - 28);
    lv_obj_align(state_label, LV_ALIGN_TOP_LEFT, 0, 40);
    ctx->state_label = state_label;

    lv_obj_t *detail_label = lv_label_create(card);
    lv_label_set_text(detail_label, "");
    lv_obj_set_style_text_font(detail_label, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
    lv_label_set_long_mode(detail_label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(detail_label, def->w - 28);
    lv_obj_align(detail_label, LV_ALIGN_TOP_LEFT, 0, 82);
    ctx->detail_label = detail_label;

    ctx->popup_map_panel = lv_obj_create(card);
    lv_obj_set_scrollable(ctx->popup_map_panel, false);
    lv_obj_set_style_radius(ctx->popup_map_panel, 16, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(ctx->popup_map_panel, true, LV_PART_MAIN);
    lv_obj_set_style_border_width(ctx->popup_map_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(ctx->popup_map_panel, lv_color_hex(APP_UI_COLOR_TOPBAR_CHIP_BORDER), LV_PART_MAIN);
    lv_obj_set_style_pad_all(ctx->popup_map_panel, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ctx->popup_map_panel, w_rr_surface_fill(190), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ctx->popup_map_panel, LV_OPA_COVER, LV_PART_MAIN);

    ctx->popup_map_img = lv_image_create(ctx->popup_map_panel);
    lv_image_set_inner_align(ctx->popup_map_img, LV_IMAGE_ALIGN_TOP_LEFT);
    lv_image_set_pivot(ctx->popup_map_img, 0, 0);
    lv_obj_set_pos(ctx->popup_map_img, 0, 0);

    ctx->popup_map_overlay = lv_obj_create(ctx->popup_map_panel);
    lv_obj_set_scrollable(ctx->popup_map_overlay, false);
    lv_obj_set_style_bg_opa(ctx->popup_map_overlay, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(ctx->popup_map_overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(ctx->popup_map_overlay, 0, LV_PART_MAIN);
    lv_obj_set_hidden(ctx->popup_map_overlay, true);

    ctx->popup_map_placeholder = lv_label_create(ctx->popup_map_panel);
    lv_obj_set_width(ctx->popup_map_placeholder, LV_PCT(100));
    lv_obj_set_style_text_font(ctx->popup_map_placeholder, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
    lv_obj_set_style_text_align(ctx->popup_map_placeholder, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(ctx->popup_map_placeholder, lv_color_hex(APP_UI_COLOR_TEXT_MUTED), LV_PART_MAIN);
    lv_obj_center(ctx->popup_map_placeholder);

    /* Above the text while a fetch is in flight (w_rr_popup_show_map_placeholder); hidden the rest of the time. */
    ctx->popup_map_spinner = lv_spinner_create(ctx->popup_map_panel);
    lv_obj_set_size(ctx->popup_map_spinner, 28, 28);
    lv_obj_set_style_arc_width(ctx->popup_map_spinner, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(ctx->popup_map_spinner, lv_color_hex(APP_UI_COLOR_CARD_BORDER), LV_PART_MAIN);
    lv_obj_set_style_arc_width(ctx->popup_map_spinner, 3, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(ctx->popup_map_spinner, lv_color_hex(APP_UI_COLOR_STATE_ON), LV_PART_INDICATOR);
    lv_obj_align(ctx->popup_map_spinner, LV_ALIGN_CENTER, 0, -26);
    lv_obj_set_hidden(ctx->popup_map_spinner, true);

    ctx->popup_map_name_label = lv_label_create(ctx->popup_map_panel);
    lv_obj_set_style_text_font(ctx->popup_map_name_label, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
    lv_obj_set_style_text_color(ctx->popup_map_name_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_color(ctx->popup_map_name_label, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ctx->popup_map_name_label, LV_OPA_40, LV_PART_MAIN);
    lv_obj_set_style_radius(ctx->popup_map_name_label, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_left(ctx->popup_map_name_label, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_right(ctx->popup_map_name_label, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_top(ctx->popup_map_name_label, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(ctx->popup_map_name_label, 4, LV_PART_MAIN);
    lv_obj_align(ctx->popup_map_name_label, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lv_obj_set_hidden(ctx->popup_map_name_label, true);

    w_rr_create_controls(ctx);

    /* The layout chooses between the line-art robot and the map. */
    ctx->art = lv_obj_create(card);
    lv_obj_remove_style_all(ctx->art);
    lv_obj_set_clickable(ctx->art, false);
    lv_obj_set_scrollable(ctx->art, false);
    lv_obj_t **art_parts[4] = {&ctx->art_disc, &ctx->art_inner, &ctx->art_lidar, &ctx->art_slot};
    for (int i = 0; i < 4; i++)
    {
        lv_obj_t *part = lv_obj_create(ctx->art);
        lv_obj_remove_style_all(part);
        lv_obj_set_clickable(part, false);
        lv_obj_set_scrollable(part, false);
        lv_obj_set_style_radius(part, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_border_opa(part, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(part, i == 0 ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(part, 2, LV_PART_MAIN);
        *art_parts[i] = part;
    }
    lv_obj_set_hidden(ctx->art, true);

    lv_obj_add_event_cb(card, w_rr_card_event_cb, LV_EVENT_DELETE, ctx);
    if (def->history_popup)
    {
        lv_obj_add_event_cb(card, w_rr_history_long_press_cb, LV_EVENT_LONG_PRESSED, ctx);
    }
    lv_obj_add_event_cb(card, w_rr_card_event_cb, LV_EVENT_SIZE_CHANGED, ctx);

    ctx->tick_timer = lv_timer_create(w_rr_tick_cb, W_RR_TICK_MS, ctx);
    if (ctx->tick_timer == NULL)
    {
        /* LV_EVENT_DELETE owns the mutex and context once the callback is registered. */
        lv_obj_del(card);
        return ESP_ERR_NO_MEM;
    }
    lv_timer_pause(ctx->tick_timer);

    if (!w_rr_has_map_entity(ctx) && ctx->popup_map_panel != NULL)
    {
        lv_obj_set_hidden(ctx->popup_map_panel, true);
    }
    ctx->popup_map_request_pending = w_rr_has_map_entity(ctx);
    w_rr_style_stop_button(ctx);
    w_rr_layout_card(ctx);
    w_rr_apply_visual(ctx);

    out_instance->obj = card;
    out_instance->ctx = ctx;
    return ESP_OK;
}

void w_vacuum_mark_unavailable(ui_widget_instance_t *instance)
{
    if (instance == NULL || instance->ctx == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) instance->ctx;
    ctx->unavailable = true;
    w_rr_close_pickers(ctx);
    ctx->active_clean = false;
    ctx->paused = false;
    ctx->returning = false;
    ctx->charging = false;
    ctx->battery_pct = -1;
    ctx->detail_text[0] = '\0';
    snprintf(ctx->state_text, sizeof(ctx->state_text), "%s", ui_i18n_get("common.unavailable", "Unavailable"));
    w_rr_apply_visual(ctx);
}

void w_vacuum_set_visible(ui_widget_instance_t *instance, bool visible)
{
    if (instance == NULL || instance->ctx == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) instance->ctx;
    if (ctx->destroyed)
    {
        return;
    }

    ctx->visible = visible;
    if (!visible)
    {
        w_rr_close_pickers(ctx);
        if (ctx->popup_map_request_inflight)
        {
            ha_cover_fetcher_cancel(ctx);
            ctx->popup_map_request_inflight = false;
            ctx->popup_map_request_pending = w_rr_has_map_entity(ctx);
        }
        if (ctx->tick_timer != NULL)
        {
            lv_timer_pause(ctx->tick_timer);
        }
        return;
    }

    if (ctx->tick_timer != NULL)
    {
        lv_timer_resume(ctx->tick_timer);
    }

    w_rr_drain_pending_position(ctx);
    if (w_rr_has_map_entity(ctx) && ctx->popup_map_panel != NULL && ctx->popup_map_request_pending && !ctx->popup_map_request_inflight)
    {
        w_rr_request_popup_map(ctx);
    }
    w_rr_apply_visual(ctx);
}
