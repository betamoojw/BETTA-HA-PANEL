/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Vacuum commands, suction levels and cleaning mode pickers.
 */
#include "vacuum_internal.h"

#include "cJSON.h"
#include "esp_log.h"
#include "ha/ha_client.h"
#include "ui/fonts/app_symbols.h"
#include "ui/theme/ui_typography.h"
#include "ui/ui_i18n.h"
#include "ui/ui_option_picker.h"
#include <stdio.h>
#include <string.h>

/* Home Assistant VacuumEntityFeature bits the tile cares about. */
#define W_RR_FEAT_FAN_SPEED 32U

static esp_err_t w_rr_call_vacuum_simple(const char *service, const char *entity_id)
{
    if (service == NULL || entity_id == NULL || entity_id[0] == '\0')
    {
        return ESP_ERR_INVALID_ARG;
    }
    char payload[160];
    snprintf(payload, sizeof(payload), "{\"entity_id\":\"%s\"}", entity_id);
    return ha_client_call_service("vacuum", service, payload);
}

#define W_RR_NOTICE_MS 3000

/* A command that could not be sent says so in the state line for a few seconds, then the real state returns. */
static void w_rr_command_failed(w_rr_ctx_t *ctx, const char *what, esp_err_t err)
{
    ESP_LOGW(W_RR_TAG, "%s failed (%s): %s", what, ctx->entity_id, esp_err_to_name(err));
    if (ctx->notice_until_ms == 0)
    {
        strlcpy(ctx->restore_text, ctx->state_text, sizeof(ctx->restore_text));
    }
    const char *text = err == ESP_ERR_INVALID_STATE ? ui_i18n_get("roborock.not_connected", "Home Assistant not connected")
                                                    : ui_i18n_get("roborock.send_failed", "Command not sent");
    snprintf(ctx->state_text, sizeof(ctx->state_text), "%s", text);
    ctx->notice_until_ms = w_rr_now_ms() + W_RR_NOTICE_MS;
    w_rr_apply_visual(ctx);
}

bool w_rr_can_set_fan(const w_rr_ctx_t *ctx)
{
    return ctx->fan_options.count > 0 && (!ctx->features_known || (ctx->features & W_RR_FEAT_FAN_SPEED) != 0);
}

static void w_rr_fan_picker_closed(void *user)
{
    ((w_rr_ctx_t *) user)->fan_popup = NULL;
}

static void w_rr_fan_picker_label(void *user, size_t index, char *out, size_t out_len)
{
    snprintf(out, out_len, "%s", ((w_rr_ctx_t *) user)->fan_options.values[index]);
}

static void w_rr_fan_picker_chosen(void *user, size_t index)
{
    w_rr_ctx_t *ctx = user;
    if (ctx->unavailable || !ha_client_is_connected() || !w_rr_can_set_fan(ctx) || index >= ctx->fan_options.count)
    {
        return;
    }
    char payload[768];
    if (!ha_control_option_payload(ctx->entity_id, "fan_speed", ctx->fan_options.values[index], payload, sizeof(payload)))
    {
        return;
    }
    if (ha_client_call_service("vacuum", "set_fan_speed", payload) == ESP_OK)
    {
        snprintf(ctx->fan_speed, sizeof(ctx->fan_speed), "%s", ctx->fan_options.values[index]);
        w_rr_layout_card(ctx);
    }
}

static void w_rr_fan_event_cb(lv_event_t *event)
{
    w_rr_ctx_t *ctx = lv_event_get_user_data(event);
    if (ctx->unavailable || !w_rr_can_set_fan(ctx) || ctx->fan_popup != NULL)
    {
        return;
    }
    int current = ha_control_options_find(&ctx->fan_options, ctx->fan_speed);
    ui_option_picker_cfg_t cfg = {
        .title = ui_i18n_get("roborock.fan_title", "Suction level"),
        .count = ctx->fan_options.count,
        .current = current >= 0 ? (size_t) current : UI_OPTION_PICKER_NONE,
        .label = w_rr_fan_picker_label,
        .chosen = w_rr_fan_picker_chosen,
        .closed = w_rr_fan_picker_closed,
        .user = ctx,
    };
    ctx->fan_popup = ui_option_picker_open(&cfg);
}

static void w_rr_stop_event_cb(lv_event_t *event)
{
    if (event == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) lv_event_get_user_data(event);
    if (ctx == NULL || ctx->unavailable)
    {
        return;
    }
    esp_err_t err = w_rr_call_vacuum_simple("stop", ctx->entity_id);
    if (err != ESP_OK)
    {
        w_rr_command_failed(ctx, "stop", err);
    }
}

/* The cleaning-mode popup is the shared option picker (ui_option_picker.c). */
void w_rr_mode_popup_close(w_rr_ctx_t *ctx)
{
    if (ctx != NULL && ctx->mode_popup != NULL)
    {
        ui_option_picker_close(ctx->mode_popup); /* its closed callback clears mode_popup */
    }
}

static void w_rr_mode_picker_closed(void *user)
{
    ((w_rr_ctx_t *) user)->mode_popup = NULL;
}

static void w_rr_mode_picker_label(void *user, size_t index, char *out, size_t out_len)
{
    w_rr_mode_label(((w_rr_ctx_t *) user)->mode_options[index], out, out_len);
}

/* Ask Home Assistant to switch the mode select to option (built with cJSON so option names with
 * quotes or backslashes stay valid). */
static esp_err_t w_rr_select_mode(const w_rr_ctx_t *ctx, const char *option)
{
    cJSON *payload = cJSON_CreateObject();
    char *text = NULL;
    if (payload != NULL)
    {
        cJSON_AddStringToObject(payload, "entity_id", ctx->mode_entity_id);
        cJSON_AddStringToObject(payload, "option", option);
        text = cJSON_PrintUnformatted(payload);
    }
    esp_err_t err = (text != NULL) ? ha_client_call_service("select", "select_option", text) : ESP_ERR_NO_MEM;
    cJSON_free(text);
    cJSON_Delete(payload);
    return err;
}

static void w_rr_mode_picker_chosen(void *user, size_t idx)
{
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) user;
    if (ctx == NULL || ctx->unavailable || !ha_client_is_connected() || ctx->mode_entity_id[0] == '\0' || idx >= ctx->mode_count)
    {
        return;
    }

    esp_err_t err = w_rr_select_mode(ctx, ctx->mode_options[idx]);
    if (err != ESP_OK)
    {
        ESP_LOGW(W_RR_TAG, "select_option failed (%s): %s", ctx->mode_entity_id, esp_err_to_name(err));
        return;
    }

    strlcpy(ctx->mode_current, ctx->mode_options[idx], sizeof(ctx->mode_current));
    if (!ctx->unavailable)
    {
        char mode_text[W_RR_MODE_LEN];
        w_rr_mode_label(ctx->mode_current, mode_text, sizeof(mode_text));
        snprintf(ctx->detail_text, sizeof(ctx->detail_text), "%s: %s", ui_i18n_get("roborock.mode", "Mode"), mode_text);
    }
    w_rr_apply_visual(ctx);
}

/* The cleaning modes of the configured select entity; a tap on one calls select.select_option. */
static void w_rr_show_mode_popup(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->mode_popup != NULL || ctx->mode_count == 0)
    {
        return;
    }
    size_t current = UI_OPTION_PICKER_NONE;
    for (size_t i = 0; i < ctx->mode_count; i++)
    {
        if (strcmp(ctx->mode_options[i], ctx->mode_current) == 0)
        {
            current = i;
        }
    }
    const ui_option_picker_cfg_t cfg = {
        .title = ui_i18n_get("roborock.mode_title", "Cleaning mode"),
        .count = ctx->mode_count,
        .current = current,
        .label = w_rr_mode_picker_label,
        .chosen = w_rr_mode_picker_chosen,
        .closed = w_rr_mode_picker_closed,
        .user = ctx,
    };
    ctx->mode_popup = ui_option_picker_open(&cfg);
}

static void w_rr_popup_clean_event_cb(lv_event_t *event)
{
    if (event == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) lv_event_get_user_data(event);
    if (ctx == NULL || ctx->unavailable)
    {
        return;
    }
    w_rr_show_mode_popup(ctx);
}

static void w_rr_start_event_cb(lv_event_t *event)
{
    if (event == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) lv_event_get_user_data(event);
    if (ctx == NULL || ctx->unavailable)
    {
        return;
    }

    bool should_pause = ctx->active_clean || ctx->returning;
    if (!should_pause && !ctx->paused && ctx->default_mode[0] != '\0' && ctx->mode_entity_id[0] != '\0' &&
        strcmp(ctx->mode_current, ctx->default_mode) != 0)
    {
        /* The configured default cleaning program applies to a fresh start, not to resuming a pause. */
        if (w_rr_select_mode(ctx, ctx->default_mode) == ESP_OK)
        {
            strlcpy(ctx->mode_current, ctx->default_mode, sizeof(ctx->mode_current));
        }
    }
    esp_err_t err = w_rr_call_vacuum_simple(should_pause ? "pause" : "start", ctx->entity_id);
    if (err != ESP_OK)
    {
        w_rr_command_failed(ctx, should_pause ? "pause" : "start", err);
        return;
    }
    ctx->notice_until_ms = 0;

    if (should_pause)
    {
        ctx->active_clean = false;
        ctx->paused = true;
        ctx->returning = false;
        snprintf(ctx->state_text, sizeof(ctx->state_text), "%s", ui_i18n_get("common.paused", "Paused"));
    }
    else
    {
        ctx->active_clean = true;
        ctx->paused = false;
        ctx->returning = false;
        ctx->charging = false;
        snprintf(ctx->state_text, sizeof(ctx->state_text), "%s", ui_i18n_get("roborock.cleaning", "Cleaning"));
    }
    w_rr_apply_visual(ctx);
}

static void w_rr_dock_event_cb(lv_event_t *event)
{
    if (event == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) lv_event_get_user_data(event);
    if (ctx == NULL || ctx->unavailable)
    {
        return;
    }
    const esp_err_t err = w_rr_call_vacuum_simple("return_to_base", ctx->entity_id);
    if (err != ESP_OK)
    {
        w_rr_command_failed(ctx, "return_to_base", err);
        return;
    }
    ctx->notice_until_ms = 0;
    ctx->active_clean = false;
    ctx->paused = false;
    ctx->returning = true;
    ctx->charging = false;
    snprintf(ctx->state_text, sizeof(ctx->state_text), "%s", ui_i18n_get("roborock.returning", "Returning"));
    w_rr_apply_visual(ctx);
}

static lv_obj_t *w_rr_make_small_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, w_rr_ctx_t *ctx, lv_obj_t **out_label)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_scrollable(btn, false);
    lv_obj_set_event_bubble(btn, false);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, ctx);
    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, ui_font_role(UI_TEXT_META), LV_PART_MAIN);
    lv_obj_center(label);
    if (out_label != NULL)
    {
        *out_label = label;
    }
    return btn;
}

void w_rr_create_controls(w_rr_ctx_t *ctx)
{
    ctx->controls_panel = lv_obj_create(ctx->card);
    lv_obj_set_scrollable(ctx->controls_panel, false);
    lv_obj_set_style_bg_opa(ctx->controls_panel, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(ctx->controls_panel, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(ctx->controls_panel, 0, LV_PART_MAIN);

    ctx->stop_btn = w_rr_make_small_button(ctx->controls_panel, APP_SYMBOL_STOP, w_rr_stop_event_cb, ctx, &ctx->stop_label);

    ctx->start_btn =
        w_rr_make_small_button(ctx->controls_panel, ui_i18n_get("common.start", "Start"), w_rr_start_event_cb, ctx, &ctx->start_label);
    ctx->dock_btn =
        w_rr_make_small_button(ctx->controls_panel, ui_i18n_get("roborock.dock", "Dock"), w_rr_dock_event_cb, ctx, &ctx->dock_label);
    ctx->fan_btn = w_rr_make_small_button(ctx->controls_panel, ui_i18n_get("roborock.fan_title", "Suction level"), w_rr_fan_event_cb, ctx,
                                          &ctx->fan_label);
    lv_obj_set_hidden(ctx->fan_btn, true);
    ctx->rooms_btn = w_rr_make_small_button(ctx->controls_panel, ui_i18n_get("roborock.clean_selected_short", "Clean"),
                                            w_rr_popup_clean_event_cb, ctx, &ctx->rooms_label);

    /* Dropdown arrow of the mode chip (generic vacuum card only). */
    ctx->mode_arrow = lv_label_create(ctx->rooms_btn);
    lv_label_set_text(ctx->mode_arrow, APP_SYMBOL_CHEVRON_DOWN);
    lv_obj_set_style_text_font(ctx->mode_arrow, APP_FONT_SYMBOL_SMALL, LV_PART_MAIN);
    lv_obj_align(ctx->mode_arrow, LV_ALIGN_RIGHT_MID, -16, 0);
    lv_obj_set_hidden(ctx->mode_arrow, true);
}

void w_rr_close_pickers(w_rr_ctx_t *ctx)
{
    w_rr_mode_popup_close(ctx);
    if (ctx->fan_popup != NULL)
    {
        ui_option_picker_close(ctx->fan_popup);
    }
}
