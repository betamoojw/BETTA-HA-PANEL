/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Apply Home Assistant vacuum, map, cleaning mode and battery state.
 */
#include "vacuum_internal.h"

#include "cJSON.h"
#include "esp_log.h"
#include "ui/ui_i18n.h"
#include "ui/ui_option_picker.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool w_rr_state_is_unavailable(const char *state)
{
    if (state == NULL)
    {
        return false;
    }
    return strcmp(state, "unavailable") == 0 || strcmp(state, "unknown") == 0;
}

static bool w_rr_state_is_returning(const char *state)
{
    return state != NULL && strstr(state, "return") != NULL;
}

static bool w_rr_state_is_active_clean(const char *state)
{
    if (state == NULL)
    {
        return false;
    }
    return strcmp(state, "cleaning") == 0 || strcmp(state, "segment_cleaning") == 0 || strcmp(state, "zoned_cleaning") == 0 ||
           strcmp(state, "room_cleaning") == 0 || strcmp(state, "spot_cleaning") == 0 || strcmp(state, "target_found") == 0 ||
           strcmp(state, "going_to_target") == 0 || w_rr_state_is_returning(state);
}

static bool w_rr_state_has_value(const char *state)
{
    return state != NULL && state[0] != '\0' && strcmp(state, "unknown") != 0 && strcmp(state, "unavailable") != 0;
}

static bool w_rr_url_encode_component(const char *src, char *dst, size_t dst_sz)
{
    if (src == NULL || dst == NULL || dst_sz == 0)
    {
        return false;
    }

    static const char hex[] = "0123456789ABCDEF";
    size_t off = 0;
    for (const unsigned char *p = (const unsigned char *) src; *p != '\0'; p++)
    {
        unsigned char ch = *p;
        bool keep = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' ||
                    ch == '.' || ch == '~';
        if (keep)
        {
            if (off + 1 >= dst_sz)
            {
                dst[0] = '\0';
                return false;
            }
            dst[off++] = (char) ch;
            continue;
        }

        if (off + 3 >= dst_sz)
        {
            dst[0] = '\0';
            return false;
        }
        dst[off++] = '%';
        dst[off++] = hex[(ch >> 4) & 0x0F];
        dst[off++] = hex[ch & 0x0F];
    }

    dst[off] = '\0';
    return true;
}

static bool w_rr_build_image_proxy_url(const char *entity_id, const char *access_token, const char *state_value, char *out, size_t out_sz)
{
    if (entity_id == NULL || entity_id[0] == '\0' || out == NULL || out_sz == 0)
    {
        return false;
    }

    if (w_rr_state_has_value(state_value))
    {
        char encoded_state[128] = {0};
        if (!w_rr_url_encode_component(state_value, encoded_state, sizeof(encoded_state)))
        {
            return false;
        }

        int written = 0;
        if (access_token != NULL && access_token[0] != '\0')
        {
            written = snprintf(out, out_sz, "/api/image_proxy/%s?token=%s&state=%s", entity_id, access_token, encoded_state);
        }
        else
        {
            written = snprintf(out, out_sz, "/api/image_proxy/%s?state=%s", entity_id, encoded_state);
        }
        return written > 0 && (size_t) written < out_sz;
    }

    int written = 0;
    if (access_token != NULL && access_token[0] != '\0')
    {
        written = snprintf(out, out_sz, "/api/image_proxy/%s?token=%s", entity_id, access_token);
    }
    else
    {
        written = snprintf(out, out_sz, "/api/image_proxy/%s", entity_id);
    }
    return written > 0 && (size_t) written < out_sz;
}

static void w_rr_humanize_state(const char *state, char *out, size_t out_sz)
{
    if (out == NULL || out_sz == 0)
    {
        return;
    }
    out[0] = '\0';
    if (state == NULL || state[0] == '\0')
    {
        snprintf(out, out_sz, "%s", ui_i18n_get("common.unknown", "Unknown"));
        return;
    }

    /* Translated name for the common vacuum states ("roborock.state.<state>"). */
    char path[64] = "roborock.state.";
    size_t plen = strlen(path);
    for (size_t i = 0; state[i] != '\0' && plen + 1 < sizeof(path); i++)
    {
        path[plen++] = state[i];
    }
    path[plen] = '\0';
    const char *translated = ui_i18n_get(path, "");
    if (translated[0] != '\0')
    {
        snprintf(out, out_sz, "%s", translated);
        return;
    }

    size_t j = 0;
    bool upper = true;
    for (size_t i = 0; state[i] != '\0' && j + 1 < out_sz; i++)
    {
        char ch = state[i];
        if (ch == '_')
        {
            out[j++] = ' ';
            upper = true;
            continue;
        }
        if (upper && ch >= 'a' && ch <= 'z')
        {
            ch = (char) (ch - ('a' - 'A'));
        }
        out[j++] = ch;
        upper = (ch == ' ');
    }
    out[j] = '\0';
}

static bool w_rr_parse_calibration_point(cJSON *node, w_rr_cal_point_t *out)
{
    if (!cJSON_IsObject(node) || out == NULL)
    {
        return false;
    }

    cJSON *vacuum = cJSON_GetObjectItemCaseSensitive(node, "vacuum");
    cJSON *map = cJSON_GetObjectItemCaseSensitive(node, "map");
    if (!cJSON_IsObject(vacuum) || !cJSON_IsObject(map))
    {
        return false;
    }

    cJSON *vacuum_x = cJSON_GetObjectItemCaseSensitive(vacuum, "x");
    cJSON *vacuum_y = cJSON_GetObjectItemCaseSensitive(vacuum, "y");
    cJSON *map_x = cJSON_GetObjectItemCaseSensitive(map, "x");
    cJSON *map_y = cJSON_GetObjectItemCaseSensitive(map, "y");
    if (!cJSON_IsNumber(vacuum_x) || !cJSON_IsNumber(vacuum_y) || !cJSON_IsNumber(map_x) || !cJSON_IsNumber(map_y))
    {
        return false;
    }

    out->vacuum_x = vacuum_x->valuedouble;
    out->vacuum_y = vacuum_y->valuedouble;
    out->map_x = map_x->valuedouble;
    out->map_y = map_y->valuedouble;
    return true;
}

static void w_rr_merge_map_attr_metadata(w_rr_ctx_t *ctx, cJSON *attrs)
{
    if (ctx == NULL || !cJSON_IsObject(attrs))
    {
        return;
    }

    /* The map image's calibration points tie vacuum coordinates to map pixels (the robot marker and its trail). */
    cJSON *calibration_points = cJSON_GetObjectItemCaseSensitive(attrs, "calibration_points");
    size_t calibration_count = 0;
    w_rr_cal_point_t calibration[W_RR_MAX_CAL_POINTS] = {0};
    if (cJSON_IsArray(calibration_points))
    {
        cJSON *pt = NULL;
        cJSON_ArrayForEach(pt, calibration_points)
        {
            if (calibration_count >= W_RR_MAX_CAL_POINTS)
            {
                break;
            }
            if (w_rr_parse_calibration_point(pt, &calibration[calibration_count]))
            {
                calibration_count++;
            }
        }
    }

    if (calibration_count >= 3)
    {
        memcpy(ctx->calibration, calibration, calibration_count * sizeof(calibration[0]));
        ctx->calibration_count = calibration_count;
    }
    else
    {
        ctx->calibration_count = 0;
    }

    if (w_rr_is_visible(ctx))
    {
        w_rr_update_popup_clean_button(ctx);
    }
}

static void w_rr_apply_primary_state(w_rr_ctx_t *ctx, const ha_state_t *state)
{
    if (ctx == NULL || state == NULL)
    {
        return;
    }

    ctx->unavailable = w_rr_state_is_unavailable(state->state);
    ctx->active_clean = !ctx->unavailable && w_rr_state_is_active_clean(state->state) && strcmp(state->state, "paused") != 0;
    ctx->paused = !ctx->unavailable && strcmp(state->state, "paused") == 0;
    ctx->error = !ctx->unavailable && strcmp(state->state, "error") == 0;
    ctx->returning = !ctx->unavailable && w_rr_state_is_returning(state->state);
    ctx->charging = !ctx->unavailable && (strcmp(state->state, "charging") == 0 || strcmp(state->state, "docked") == 0);
    ctx->battery_pct = -1;
    ctx->fan_speed[0] = '\0';
    if (ctx->fan_popup != NULL)
    {
        ui_option_picker_close(ctx->fan_popup);
    }
    ha_control_options_parse(state->attributes_json, "fan_speed_list", "fan_speed", &ctx->fan_options);
    ctx->detail_text[0] = '\0';
    ctx->notice_until_ms = 0; /* a new state replaces a failed command's notice */

    if (ctx->charging && (ctx->robot_position.valid || ctx->robot_trail_count > 0 || ctx->position_failed))
    {
        ctx->robot_position = (w_rr_position_t) {0};
        ctx->robot_trail_count = 0;
        ctx->position_failed = false;
        w_rr_render_map_overlay(ctx);
    }

    if (ctx->unavailable)
    {
        w_rr_mode_popup_close(ctx);
        snprintf(ctx->state_text, sizeof(ctx->state_text), "%s", ui_i18n_get("common.unavailable", "Unavailable"));
        w_rr_apply_visual(ctx);
        return;
    }

    w_rr_humanize_state(state->state, ctx->state_text, sizeof(ctx->state_text));

    cJSON *attrs = cJSON_Parse(state->attributes_json);
    if (cJSON_IsObject(attrs))
    {
        cJSON *features = cJSON_GetObjectItemCaseSensitive(attrs, "supported_features");
        if (cJSON_IsNumber(features) && features->valuedouble >= 0)
        {
            ctx->features = (uint32_t) features->valuedouble;
            ctx->features_known = true;
        }

        /* Home Assistant 2026.9 dropped battery_level from the vacuum entity: only the sensor reports the charge. */
        ctx->battery_pct = ctx->battery_sensor_pct;

        cJSON *fan_speed = cJSON_GetObjectItemCaseSensitive(attrs, "fan_speed");
        if (cJSON_IsString(fan_speed) && fan_speed->valuestring != NULL && fan_speed->valuestring[0] != '\0')
        {
            snprintf(ctx->fan_speed, sizeof(ctx->fan_speed), "%s", fan_speed->valuestring);
        }
        else if (cJSON_IsNumber(fan_speed))
        {
            snprintf(ctx->fan_speed, sizeof(ctx->fan_speed), "%d", fan_speed->valueint);
        }
    }
    cJSON_Delete(attrs);

    if (ctx->fan_speed[0] != '\0')
    {
        snprintf(ctx->detail_text, sizeof(ctx->detail_text), "%s: %s", ui_i18n_get("roborock.fan", "Fan"), ctx->fan_speed);
    }
    else if (ctx->map_entity_id[0] != '\0' && ctx->map_url[0] != '\0')
    {
        snprintf(ctx->detail_text, sizeof(ctx->detail_text), "%s", ui_i18n_get("roborock.map_ready", "Map connected"));
    }
    else if (ctx->charging)
    {
        snprintf(ctx->detail_text, sizeof(ctx->detail_text), "%s", ui_i18n_get("roborock.ready_to_charge", "On dock"));
    }
    if (ctx->mode_current[0] != '\0')
    {
        {
            char mode_text[W_RR_MODE_LEN];
            w_rr_mode_label(ctx->mode_current, mode_text, sizeof(mode_text));
            snprintf(ctx->detail_text, sizeof(ctx->detail_text), "%s: %s", ui_i18n_get("roborock.mode", "Mode"), mode_text);
        }
    }

    w_rr_apply_visual(ctx);
}

/* State of the optional cleaning mode select: current option plus its list. */
static void w_rr_apply_mode_state(w_rr_ctx_t *ctx, const ha_state_t *state)
{
    if (ctx == NULL || state == NULL)
    {
        return;
    }
    /* strlcpy: the state can be longer than an option name we keep (truncated). */
    strlcpy(ctx->mode_current, w_rr_state_has_value(state->state) ? state->state : "", sizeof(ctx->mode_current));

    w_rr_mode_popup_close(ctx);
    ctx->mode_count = 0;
    cJSON *attrs = cJSON_Parse(state->attributes_json);
    if (cJSON_IsObject(attrs))
    {
        cJSON *options = cJSON_GetObjectItemCaseSensitive(attrs, "options");
        cJSON *option = NULL;
        if (cJSON_IsArray(options))
        {
            cJSON_ArrayForEach(option, options)
            {
                if (ctx->mode_count >= W_RR_MAX_MODES)
                {
                    break;
                }
                if (cJSON_IsString(option) && option->valuestring != NULL && option->valuestring[0] != '\0')
                {
                    snprintf(ctx->mode_options[ctx->mode_count], W_RR_MODE_LEN, "%s", option->valuestring);
                    ctx->mode_count++;
                }
            }
        }
    }
    cJSON_Delete(attrs);

    if (!ctx->unavailable && ctx->mode_current[0] != '\0')
    {
        {
            char mode_text[W_RR_MODE_LEN];
            w_rr_mode_label(ctx->mode_current, mode_text, sizeof(mode_text));
            snprintf(ctx->detail_text, sizeof(ctx->detail_text), "%s: %s", ui_i18n_get("roborock.mode", "Mode"), mode_text);
        }
    }
    w_rr_apply_visual(ctx);
}

static void w_rr_apply_battery_state(w_rr_ctx_t *ctx, const ha_state_t *state)
{
    char *end = NULL;
    const double value = strtod(state->state, &end);
    if (end == state->state || *end != '\0' || value < 0.0 || value > 100.0)
    {
        ctx->battery_sensor_pct = -1; /* unknown/unavailable: no charge chip */
    }
    else
    {
        ctx->battery_sensor_pct = (int) (value + 0.5);
        ctx->battery_pct = ctx->battery_sensor_pct;
    }
    w_rr_apply_visual(ctx);
}

static void w_rr_apply_secondary_state(w_rr_ctx_t *ctx, const ha_state_t *state)
{
    if (ctx == NULL || state == NULL)
    {
        return;
    }

    if (w_rr_state_has_value(state->state))
    {
        snprintf(ctx->map_state_value, sizeof(ctx->map_state_value), "%s", state->state);
    }

    char next_url[W_RR_MAP_URL_LEN] = {0};
    char access_token[APP_HA_ACCESS_TOKEN_MAX_LEN] = {0};
    cJSON *attrs = cJSON_Parse(state->attributes_json);
    if (cJSON_IsObject(attrs))
    {
        cJSON *entity_picture = cJSON_GetObjectItemCaseSensitive(attrs, "entity_picture");
        if (cJSON_IsString(entity_picture) && entity_picture->valuestring != NULL && entity_picture->valuestring[0] != '\0')
        {
            snprintf(next_url, sizeof(next_url), "%s", entity_picture->valuestring);
        }

        if (next_url[0] == '\0')
        {
            cJSON *entity_picture_local = cJSON_GetObjectItemCaseSensitive(attrs, "entity_picture_local");
            if (cJSON_IsString(entity_picture_local) && entity_picture_local->valuestring != NULL &&
                entity_picture_local->valuestring[0] != '\0')
            {
                snprintf(next_url, sizeof(next_url), "%s", entity_picture_local->valuestring);
            }
        }

        cJSON *token = cJSON_GetObjectItemCaseSensitive(attrs, "access_token");
        if (cJSON_IsString(token) && token->valuestring != NULL && token->valuestring[0] != '\0')
        {
            snprintf(access_token, sizeof(access_token), "%s", token->valuestring);
        }

        w_rr_merge_map_attr_metadata(ctx, attrs);
    }
    cJSON_Delete(attrs);

    if (next_url[0] == '\0')
    {
        const char *map_state_for_url = w_rr_state_has_value(ctx->map_state_value) ? ctx->map_state_value : state->state;
        if (w_rr_build_image_proxy_url(ctx->map_entity_id, access_token, map_state_for_url, next_url, sizeof(next_url)))
        {
            if (strncmp(ctx->map_url, next_url, sizeof(ctx->map_url)) != 0)
            {
                ESP_LOGI(W_RR_TAG, "Built fallback image_proxy URL for %s (token=%s, state=%s)", ctx->map_entity_id,
                         access_token[0] != '\0' ? "yes" : "no", w_rr_state_has_value(map_state_for_url) ? "yes" : "no");
            }
        }
        else if (ctx->map_entity_id[0] != '\0')
        {
            ESP_LOGW(W_RR_TAG, "No usable map URL yet for %s (state=%s, token=%s)", ctx->map_entity_id,
                     w_rr_state_has_value(map_state_for_url) ? map_state_for_url : state->state, access_token[0] != '\0' ? "yes" : "no");
        }
    }

    if (strncmp(ctx->map_url, next_url, sizeof(ctx->map_url)) != 0)
    {
        snprintf(ctx->map_url, sizeof(ctx->map_url), "%s", next_url);
        ctx->popup_map_request_pending = true;
        ctx->popup_map_failed = false;
        if (ctx->popup_map_panel != NULL && w_rr_is_visible(ctx))
        {
            w_rr_request_popup_map(ctx);
        }
    }

    if (ctx->detail_text[0] == '\0' && ctx->map_url[0] != '\0' && !ctx->unavailable)
    {
        snprintf(ctx->detail_text, sizeof(ctx->detail_text), "%s", ui_i18n_get("roborock.map_ready", "Map connected"));
        w_rr_apply_visual(ctx);
    }
}

void w_vacuum_apply_state(ui_widget_instance_t *instance, const ha_state_t *state)
{
    if (instance == NULL || state == NULL)
    {
        return;
    }
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) instance->ctx;
    if (ctx == NULL)
    {
        return;
    }
    if (strncmp(state->entity_id, ctx->entity_id, sizeof(ctx->entity_id)) == 0)
    {
        w_rr_apply_primary_state(ctx, state);
    }
    else if (ctx->map_entity_id[0] != '\0' && strncmp(state->entity_id, ctx->map_entity_id, sizeof(ctx->map_entity_id)) == 0)
    {
        w_rr_apply_secondary_state(ctx, state);
    }
    else if (ctx->mode_entity_id[0] != '\0' && strncmp(state->entity_id, ctx->mode_entity_id, sizeof(ctx->mode_entity_id)) == 0)
    {
        w_rr_apply_mode_state(ctx, state);
    }
    else if (ctx->battery_entity_id[0] != '\0' && strncmp(state->entity_id, ctx->battery_entity_id, sizeof(ctx->battery_entity_id)) == 0)
    {
        w_rr_apply_battery_state(ctx, state);
    }
}
