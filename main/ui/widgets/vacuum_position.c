/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Robot position requests and handoff from the HA callback to the UI task.
 */
#include "vacuum_internal.h"

#include "cJSON.h"
#include "esp_log.h"
#include "ha/ha_client.h"
#include <stdio.h>
#include <string.h>

#define W_RR_POSITION_REFRESH_ACTIVE_MS 4000
#define W_RR_POSITION_RETRY_MS          12000

static ha_widget_requests_t s_positions = HA_WIDGET_REQUESTS_INIT;

static void w_rr_format_coord(double value, char *buf, size_t buf_len)
{
    if (buf == NULL || buf_len == 0)
    {
        return;
    }

    double scaled_value = value * 10.0;
    int64_t scaled = (int64_t) (scaled_value >= 0.0 ? scaled_value + 0.5 : scaled_value - 0.5);
    const bool negative = scaled < 0;
    if (negative)
    {
        scaled = -scaled;
    }

    (void) snprintf(buf, buf_len, "%s%lld.%01lld", negative ? "-" : "", (long long) (scaled / 10), (long long) (scaled % 10));
}

static bool w_rr_parse_position_object(cJSON *obj, w_rr_position_t *out)
{
    if (!cJSON_IsObject(obj) || out == NULL)
    {
        return false;
    }

    cJSON *x = cJSON_GetObjectItemCaseSensitive(obj, "x");
    cJSON *y = cJSON_GetObjectItemCaseSensitive(obj, "y");
    if (!cJSON_IsNumber(x) || !cJSON_IsNumber(y))
    {
        return false;
    }

    out->x = x->valuedouble;
    out->y = y->valuedouble;
    out->updated_ms = w_rr_now_ms();
    out->valid = true;
    return true;
}

static bool w_rr_parse_position_any(cJSON *node, w_rr_position_t *out, uint8_t depth)
{
    if (node == NULL || out == NULL || depth > 4)
    {
        return false;
    }
    if (w_rr_parse_position_object(node, out))
    {
        return true;
    }

    if (cJSON_IsArray(node) && cJSON_GetArraySize(node) >= 2)
    {
        cJSON *x = cJSON_GetArrayItem(node, 0);
        cJSON *y = cJSON_GetArrayItem(node, 1);
        if (cJSON_IsNumber(x) && cJSON_IsNumber(y))
        {
            out->x = x->valuedouble;
            out->y = y->valuedouble;
            out->updated_ms = w_rr_now_ms();
            out->valid = true;
            return true;
        }
    }

    if (cJSON_IsObject(node) || cJSON_IsArray(node))
    {
        cJSON *child = NULL;
        cJSON_ArrayForEach(child, node)
        {
            if (w_rr_parse_position_any(child, out, depth + 1U))
            {
                return true;
            }
        }
    }
    return false;
}

static bool w_rr_parse_position_result(cJSON *result, w_rr_position_t *out)
{
    if (result == NULL || out == NULL)
    {
        return false;
    }
    return w_rr_parse_position_any(result, out, 0);
}

static void w_rr_position_response_cb(bool success, cJSON *result, void *user)
{
    w_rr_position_t parsed = {0};
    bool parse_ok = success && w_rr_parse_position_result(result, &parsed);
    const int64_t now = w_rr_now_ms();
    HA_WIDGET_LOCK(s_positions);
    w_rr_ctx_t *ctx = ha_widget_request_owner_locked(&s_positions, user, true);
    if (!ctx)
    {
        HA_WIDGET_UNLOCK(s_positions);
        return;
    }
    const uint32_t request_seq = ctx->position_request_seq;
    const int64_t request_ms = ctx->last_position_request_ms;
    ctx->pending_robot_position = parsed;
    ctx->pending_position_failure = !parse_ok;
    ctx->pending_position_ready = true;
    HA_WIDGET_UNLOCK(s_positions);

    const long long latency_ms = request_ms > 0 ? (long long) (now - request_ms) : -1LL;
    if (parse_ok)
    {
        char x_text[24];
        char y_text[24];
        w_rr_format_coord(parsed.x, x_text, sizeof(x_text));
        w_rr_format_coord(parsed.y, y_text, sizeof(y_text));
        ESP_LOGD(W_RR_TAG, "get_vacuum_current_position[%u] ok: x=%s y=%s latency=%lld ms", (unsigned) request_seq, x_text, y_text,
                 latency_ms);
    }
    else
    {
        ESP_LOGW(W_RR_TAG, "get_vacuum_current_position[%u] failed: success=%d has_result=%d latency=%lld ms", (unsigned) request_seq,
                 success ? 1 : 0, result != NULL ? 1 : 0, latency_ms);
    }
}

void w_rr_cancel_position(w_rr_ctx_t *ctx)
{
    ha_widget_request_cancel(&s_positions, &ctx->position_request, w_rr_position_response_cb);
    ctx->position_fetching = false;
    ctx->pending_position_ready = false;
}

static void w_rr_push_robot_position(w_rr_ctx_t *ctx, const w_rr_position_t *pos)
{
    if (ctx == NULL || pos == NULL || !pos->valid)
    {
        return;
    }

    if (ctx->robot_position.valid)
    {
        double dx = ctx->robot_position.x - pos->x;
        double dy = ctx->robot_position.y - pos->y;
        double dist2 = dx * dx + dy * dy;
        if (dist2 > 6400.0)
        {
            if (ctx->robot_trail_count >= W_RR_POSITION_TRAIL_POINTS)
            {
                memmove(&ctx->robot_trail[0], &ctx->robot_trail[1], sizeof(ctx->robot_trail[0]) * (W_RR_POSITION_TRAIL_POINTS - 1U));
                ctx->robot_trail_count = W_RR_POSITION_TRAIL_POINTS - 1U;
            }
            ctx->robot_trail[ctx->robot_trail_count++] = ctx->robot_position;
        }
    }

    ctx->robot_position = *pos;
}

void w_rr_drain_pending_position(w_rr_ctx_t *ctx)
{
    bool connected, synced;
    if (ctx == NULL || !ctx->position_fetching || !ha_client_try_ui_status(&connected, &synced))
    {
        return;
    }

    bool ready = false;
    bool failed = false;
    w_rr_position_t staged = {0};

    HA_WIDGET_LOCK(s_positions);
    ready = ctx->pending_position_ready;
    if (ready)
    {
        failed = ctx->pending_position_failure;
        staged = ctx->pending_robot_position;
        ctx->pending_robot_position = (w_rr_position_t) {0};
        ctx->pending_position_ready = false;
        ctx->pending_position_failure = false;
    }
    HA_WIDGET_UNLOCK(s_positions);

    if (!ready)
    {
        return;
    }

    ctx->position_fetching = false;
    failed = failed || ctx->position_request.epoch != ha_client_epoch() || !connected;
    ctx->position_failed = failed;
    if (!failed && staged.valid)
    {
        ctx->last_position_success_ms = staged.updated_ms;
        w_rr_push_robot_position(ctx, &staged);
        w_rr_render_map_overlay(ctx);
    }
}

static void w_rr_request_position(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->entity_id[0] == '\0' || ctx->position_fetching)
    {
        return;
    }
    bool connected, synced;
    if (!ha_client_try_ui_status(&connected, &synced) || !connected || !synced)
    {
        return;
    }

    ctx->position_fetching = true;
    int64_t previous_request_ms = ctx->last_position_request_ms;
    int64_t now = w_rr_now_ms();
    uint32_t request_seq = ++ctx->position_request_seq;
    ctx->last_position_request_ms = now;
    ESP_LOGD(W_RR_TAG,
             "Requesting roborock.get_vacuum_current_position[%u] for %s interval=%lld ms",
             (unsigned) request_seq,
             ctx->entity_id,
             previous_request_ms > 0 ? (long long) (now - previous_request_ms) : -1LL);
    void *user = ha_widget_request_begin(&s_positions, &ctx->position_request, ctx);
    esp_err_t err = ha_client_call_service_with_response("roborock", "get_vacuum_current_position", ctx->entity_id, NULL,
                                                         w_rr_position_response_cb, user);
    if (err != ESP_OK)
    {
        w_rr_cancel_position(ctx);
        if (err != ESP_ERR_INVALID_STATE)
        {
            ctx->position_failed = true;
            ESP_LOGW(W_RR_TAG,
                     "get_vacuum_current_position[%u] request failed (%s): %s",
                     (unsigned) request_seq,
                     ctx->entity_id,
                     esp_err_to_name(err));
        }
    }
}

void w_rr_refresh_position(w_rr_ctx_t *ctx, int64_t now)
{
    if (!(ctx->active_clean || ctx->returning || ctx->paused) || ctx->popup_map_dsc.data == NULL || ctx->calibration_count < 3 ||
        ctx->position_fetching)
    {
        return;
    }
    const int64_t interval = ctx->position_failed ? W_RR_POSITION_RETRY_MS : W_RR_POSITION_REFRESH_ACTIVE_MS;
    if (ctx->last_position_request_ms == 0 || now - ctx->last_position_request_ms >= interval)
    {
        w_rr_request_position(ctx);
    }
}
