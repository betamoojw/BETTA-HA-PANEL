/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Vacuum map image ownership, calibration and trail rendering.
 */
#include "vacuum_internal.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "ha/ha_cover_fetcher.h"
#include "ui/theme/theme_default.h"
#include "ui/theme/ui_style.h"
#include "ui/ui_i18n.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define W_RR_MAP_REFRESH_ACTIVE_MS 5000
#define W_RR_MAP_REFRESH_IDLE_MS   30000
#define W_RR_MAP_RETRY_MS          12000

static bool w_rr_compute_affine_from_calibration(const w_rr_cal_point_t *pts, size_t count, double *a, double *b, double *c, double *d,
                                                 double *e, double *f)
{
    if (pts == NULL || count < 3 || a == NULL || b == NULL || c == NULL || d == NULL || e == NULL || f == NULL)
    {
        return false;
    }

    double x1 = pts[0].vacuum_x, y1 = pts[0].vacuum_y;
    double x2 = pts[1].vacuum_x, y2 = pts[1].vacuum_y;
    double x3 = pts[2].vacuum_x, y3 = pts[2].vacuum_y;
    double u1 = pts[0].map_x, v1 = pts[0].map_y;
    double u2 = pts[1].map_x, v2 = pts[1].map_y;
    double u3 = pts[2].map_x, v3 = pts[2].map_y;

    double den = x1 * (y2 - y3) + x2 * (y3 - y1) + x3 * (y1 - y2);
    if (fabs(den) < 0.000001)
    {
        return false;
    }

    *a = (u1 * (y2 - y3) + u2 * (y3 - y1) + u3 * (y1 - y2)) / den;
    *b = (u1 * (x3 - x2) + u2 * (x1 - x3) + u3 * (x2 - x1)) / den;
    *c = (u1 * (x2 * y3 - x3 * y2) + u2 * (x3 * y1 - x1 * y3) + u3 * (x1 * y2 - x2 * y1)) / den;
    *d = (v1 * (y2 - y3) + v2 * (y3 - y1) + v3 * (y1 - y2)) / den;
    *e = (v1 * (x3 - x2) + v2 * (x1 - x3) + v3 * (x2 - x1)) / den;
    *f = (v1 * (x2 * y3 - x3 * y2) + v2 * (x3 * y1 - x1 * y3) + v3 * (x1 * y2 - x2 * y1)) / den;
    return true;
}

static void w_rr_apply_affine(double a, double b, double c, double d, double e, double f, double x, double y, double *out_x, double *out_y)
{
    if (out_x == NULL || out_y == NULL)
    {
        return;
    }
    *out_x = a * x + b * y + c;
    *out_y = d * x + e * y + f;
}

void w_rr_release_popup_map(w_rr_ctx_t *ctx)
{
    if (ctx == NULL)
    {
        return;
    }
    if (ctx->popup_map_img != NULL)
    {
        lv_image_set_src(ctx->popup_map_img, NULL);
    }
    if (ctx->popup_map_dsc.data != NULL)
    {
        heap_caps_free((void *) ctx->popup_map_dsc.data);
        ctx->popup_map_dsc.data = NULL;
        ctx->popup_map_dsc.data_size = 0;
    }
    if (ctx->popup_map_overlay != NULL)
    {
        lv_obj_clean(ctx->popup_map_overlay);
        lv_obj_set_hidden(ctx->popup_map_overlay, true);
    }
    ctx->map_source_w = 0;
    ctx->map_source_h = 0;
    ctx->map_content_bounds_valid = false;
    ctx->map_content_x0 = 0;
    ctx->map_content_y0 = 0;
    ctx->map_content_x1 = 0;
    ctx->map_content_y1 = 0;
    ctx->map_loaded_url[0] = '\0';
}

/* Only a pending map request needs a spinner above the placeholder. */
static void w_rr_popup_show_map_placeholder(w_rr_ctx_t *ctx, const char *text, bool busy)
{
    if (ctx == NULL || ctx->popup_map_panel == NULL || ctx->popup_map_placeholder == NULL)
    {
        return;
    }
    if (ctx->popup_map_img != NULL)
    {
        lv_image_set_src(ctx->popup_map_img, NULL);
    }
    if (ctx->popup_map_overlay != NULL)
    {
        lv_obj_set_hidden(ctx->popup_map_overlay, true);
        lv_obj_clean(ctx->popup_map_overlay);
    }
    lv_obj_set_hidden(ctx->popup_map_placeholder, false);
    lv_label_set_text(ctx->popup_map_placeholder, text != NULL ? text : "");
    if (ctx->popup_map_spinner != NULL)
    {
        lv_obj_set_hidden(ctx->popup_map_spinner, !busy);
    }
    lv_obj_align(ctx->popup_map_placeholder, LV_ALIGN_CENTER, 0, busy ? 14 : 0);
    lv_obj_set_style_bg_color(ctx->popup_map_panel, w_rr_surface_fill(190), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ctx->popup_map_panel, LV_OPA_COVER, LV_PART_MAIN);
}

static void w_rr_update_map_content_bounds(w_rr_ctx_t *ctx)
{
    if (ctx == NULL)
    {
        return;
    }

    ctx->map_content_bounds_valid = false;
    ctx->map_content_x0 = 0;
    ctx->map_content_y0 = 0;
    ctx->map_content_x1 = 0;
    ctx->map_content_y1 = 0;

    const lv_image_dsc_t *dsc = &ctx->popup_map_dsc;
    if (dsc->data == NULL || dsc->header.cf != LV_COLOR_FORMAT_RGB565A8 || dsc->header.w == 0 || dsc->header.h == 0 ||
        dsc->header.stride == 0)
    {
        return;
    }

    uint32_t w = dsc->header.w;
    uint32_t h = dsc->header.h;
    uint32_t color_stride = dsc->header.stride;
    uint32_t alpha_stride = color_stride / 2U;
    size_t alpha_offset = (size_t) color_stride * h;
    size_t min_size = alpha_offset + ((size_t) alpha_stride * h);
    if (alpha_stride < w || dsc->data_size < min_size)
    {
        return;
    }

    const uint8_t *alpha = ((const uint8_t *) dsc->data) + alpha_offset;
    uint32_t x0 = w;
    uint32_t y0 = h;
    uint32_t x1 = 0;
    uint32_t y1 = 0;
    uint32_t samples = 0;

    for (uint32_t y = 0; y < h; y++)
    {
        const uint8_t *row = alpha + ((size_t) y * alpha_stride);
        for (uint32_t x = 0; x < w; x++)
        {
            if (row[x] < 24U)
            {
                continue;
            }
            if (x < x0)
            {
                x0 = x;
            }
            if (y < y0)
            {
                y0 = y;
            }
            if (x > x1)
            {
                x1 = x;
            }
            if (y > y1)
            {
                y1 = y;
            }
            samples++;
        }
    }

    if (samples == 0 || x0 > x1 || y0 > y1)
    {
        return;
    }

    ctx->map_content_bounds_valid = true;
    ctx->map_content_x0 = x0;
    ctx->map_content_y0 = y0;
    ctx->map_content_x1 = x1;
    ctx->map_content_y1 = y1;
}

static bool w_rr_project_vacuum_to_overlay(const w_rr_ctx_t *ctx, double vacuum_x, double vacuum_y, lv_coord_t map_w, lv_coord_t map_h,
                                           uint32_t source_w, uint32_t source_h, lv_coord_t *out_x, lv_coord_t *out_y)
{
    if (ctx == NULL || ctx->calibration_count < 3 || out_x == NULL || out_y == NULL || map_w <= 0 || map_h <= 0 || source_w == 0 ||
        source_h == 0)
    {
        return false;
    }

    double a = 0.0, b = 0.0, c = 0.0, d = 0.0, e = 0.0, f = 0.0;
    if (!w_rr_compute_affine_from_calibration(ctx->calibration, ctx->calibration_count, &a, &b, &c, &d, &e, &f))
    {
        return false;
    }

    double map_px = 0.0;
    double map_py = 0.0;
    w_rr_apply_affine(a, b, c, d, e, f, vacuum_x, vacuum_y, &map_px, &map_py);

    lv_coord_t x = (lv_coord_t) ((map_px / (double) source_w) * map_w);
    lv_coord_t y = (lv_coord_t) ((map_py / (double) source_h) * map_h);
    if (x < -24 || y < -24 || x > map_w + 24 || y > map_h + 24)
    {
        return false;
    }

    if (x < 0)
    {
        x = 0;
    }
    if (y < 0)
    {
        y = 0;
    }
    if (x > map_w)
    {
        x = map_w;
    }
    if (y > map_h)
    {
        y = map_h;
    }
    *out_x = x;
    *out_y = y;
    return true;
}

static bool w_rr_render_robot_overlay(w_rr_ctx_t *ctx, lv_coord_t map_w, lv_coord_t map_h, uint32_t source_w, uint32_t source_h)
{
    if (ctx == NULL || ctx->popup_map_overlay == NULL || !ctx->robot_position.valid)
    {
        return false;
    }

    bool rendered = false;
    lv_color_t accent = lv_color_mix(lv_color_hex(APP_UI_COLOR_STATE_ON), lv_color_hex(APP_UI_COLOR_NAV_BTN_BG_ACTIVE), 172);
    lv_color_t halo = lv_color_mix(accent, lv_color_white(), 72);
    lv_color_t core = lv_color_hex(APP_UI_COLOR_TEXT_PRIMARY);
    lv_color_t ring = lv_color_white();

    for (size_t i = 0; i < ctx->robot_trail_count && i < W_RR_POSITION_TRAIL_POINTS; i++)
    {
        const w_rr_position_t *pos = &ctx->robot_trail[i];
        if (!pos->valid)
        {
            continue;
        }

        lv_coord_t x = 0;
        lv_coord_t y = 0;
        if (!w_rr_project_vacuum_to_overlay(ctx, pos->x, pos->y, map_w, map_h, source_w, source_h, &x, &y))
        {
            continue;
        }

        uint8_t age = (uint8_t) (ctx->robot_trail_count - i);
        lv_coord_t size = 7 + (lv_coord_t) (age / 2U);
        lv_obj_t *dot = lv_obj_create(ctx->popup_map_overlay);
        lv_obj_remove_style_all(dot);
        lv_obj_set_clickable(dot, false);
        lv_obj_set_scrollable(dot, false);
        lv_obj_set_size(dot, size, size);
        lv_obj_set_pos(dot, x - size / 2, y - size / 2);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(dot, accent, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(dot, age > 5 ? LV_OPA_50 : LV_OPA_30, LV_PART_MAIN);
        rendered = true;
    }

    lv_coord_t x = 0;
    lv_coord_t y = 0;
    if (!w_rr_project_vacuum_to_overlay(ctx, ctx->robot_position.x, ctx->robot_position.y, map_w, map_h, source_w, source_h, &x, &y))
    {
        return rendered;
    }

    lv_obj_t *marker = lv_obj_create(ctx->popup_map_overlay);
    lv_obj_remove_style_all(marker);
    lv_obj_set_clickable(marker, false);
    lv_obj_set_scrollable(marker, false);
    lv_obj_set_size(marker, 30, 30);
    lv_obj_set_pos(marker, x - 15, y - 15);
    lv_obj_set_style_radius(marker, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(marker, halo, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(marker, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_border_width(marker, 3, LV_PART_MAIN);
    lv_obj_set_style_border_color(marker, ring, LV_PART_MAIN);
    lv_obj_set_style_border_opa(marker, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t *inner = lv_obj_create(marker);
    lv_obj_remove_style_all(inner);
    lv_obj_set_clickable(inner, false);
    lv_obj_set_scrollable(inner, false);
    lv_obj_set_size(inner, 18, 18);
    lv_obj_set_style_radius(inner, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(inner, accent, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(inner, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_center(inner);

    lv_obj_t *core_dot = lv_obj_create(marker);
    lv_obj_remove_style_all(core_dot);
    lv_obj_set_clickable(core_dot, false);
    lv_obj_set_scrollable(core_dot, false);
    lv_obj_set_size(core_dot, 7, 7);
    lv_obj_set_style_radius(core_dot, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(core_dot, core, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(core_dot, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_center(core_dot);
    return true;
}

static bool w_rr_map_can_refresh_now(w_rr_ctx_t *ctx, int64_t now_ms)
{
    if (ctx == NULL || ctx->card == NULL || ctx->popup_map_panel == NULL || !w_rr_has_map_entity(ctx))
    {
        return false;
    }
    if (!w_rr_is_visible(ctx) || !lv_obj_is_visible(ctx->popup_map_panel))
    {
        return false;
    }

    int64_t min_interval = ctx->active_clean ? W_RR_MAP_REFRESH_ACTIVE_MS : W_RR_MAP_REFRESH_IDLE_MS;
    if (ctx->popup_map_failed)
    {
        min_interval = W_RR_MAP_RETRY_MS;
    }
    if (ctx->last_map_request_ms > 0 && (now_ms - ctx->last_map_request_ms) < min_interval)
    {
        return false;
    }
    return true;
}

static bool w_rr_get_displayed_map_rect(const w_rr_ctx_t *ctx, lv_coord_t *out_x, lv_coord_t *out_y, lv_coord_t *out_w, lv_coord_t *out_h,
                                        uint16_t *out_zoom)
{
    if (ctx == NULL || ctx->popup_map_panel == NULL || ctx->popup_map_dsc.data == NULL || ctx->popup_map_dsc.header.w == 0 ||
        ctx->popup_map_dsc.header.h == 0)
    {
        return false;
    }

    lv_coord_t tgt_w = lv_obj_get_width(ctx->popup_map_panel);
    lv_coord_t tgt_h = lv_obj_get_height(ctx->popup_map_panel);
    if (tgt_w <= 0 || tgt_h <= 0)
    {
        return false;
    }

    int32_t zoom_w = (int32_t) ((int64_t) tgt_w * 256 / ctx->popup_map_dsc.header.w);
    int32_t zoom_h = (int32_t) ((int64_t) tgt_h * 256 / ctx->popup_map_dsc.header.h);
    int32_t zoom = zoom_w < zoom_h ? zoom_w : zoom_h;
    if (zoom < 16)
    {
        zoom = 16;
    }

    int32_t disp_w = (int32_t) (((int64_t) ctx->popup_map_dsc.header.w * zoom) / 256);
    int32_t disp_h = (int32_t) (((int64_t) ctx->popup_map_dsc.header.h * zoom) / 256);
    if (disp_w < 1 || disp_h < 1)
    {
        return false;
    }

    int32_t rect_x = (tgt_w - disp_w) / 2;
    int32_t rect_y = (tgt_h - disp_h) / 2;

    if (ctx->map_content_bounds_valid)
    {
        int32_t content_cx = (int32_t) (((int64_t) (ctx->map_content_x0 + ctx->map_content_x1 + 1U) * zoom) / 512);
        int32_t content_cy = (int32_t) (((int64_t) (ctx->map_content_y0 + ctx->map_content_y1 + 1U) * zoom) / 512);
        rect_x += (tgt_w / 2) - (rect_x + content_cx);
        rect_y += (tgt_h / 2) - (rect_y + content_cy);
    }

    if (out_x != NULL)
    {
        *out_x = (lv_coord_t) rect_x;
    }
    if (out_y != NULL)
    {
        *out_y = (lv_coord_t) rect_y;
    }
    if (out_w != NULL)
    {
        *out_w = (lv_coord_t) disp_w;
    }
    if (out_h != NULL)
    {
        *out_h = (lv_coord_t) disp_h;
    }
    if (out_zoom != NULL)
    {
        *out_zoom = (uint16_t) zoom;
    }
    return true;
}

static bool w_rr_has_no_map_view(const w_rr_ctx_t *ctx)
{
    return ctx != NULL && !w_rr_has_map_entity(ctx);
}

static void w_rr_clear_map_view(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->popup_map_panel == NULL || ctx->popup_map_overlay == NULL)
    {
        return;
    }
    lv_obj_clean(ctx->popup_map_overlay);
    lv_obj_set_hidden(ctx->popup_map_overlay, true);
    if (ctx->popup_map_img != NULL)
    {
        lv_image_set_src(ctx->popup_map_img, NULL);
    }
    if (ctx->popup_map_placeholder != NULL)
    {
        lv_obj_set_hidden(ctx->popup_map_placeholder, true);
    }
    if (ctx->popup_map_spinner != NULL)
    {
        lv_obj_set_hidden(ctx->popup_map_spinner, true);
    }
    if (ctx->popup_map_name_label != NULL)
    {
        lv_obj_set_hidden(ctx->popup_map_name_label, true);
    }
}

void w_rr_render_map_overlay(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->popup_map_overlay == NULL)
    {
        return;
    }

    lv_obj_clean(ctx->popup_map_overlay);
    if (w_rr_has_no_map_view(ctx))
    {
        w_rr_clear_map_view(ctx);
        return;
    }
    lv_obj_set_scrollable(ctx->popup_map_overlay, false);
    lv_obj_set_scroll_dir(ctx->popup_map_overlay, LV_DIR_NONE);
    lv_obj_set_scrollbar_mode(ctx->popup_map_overlay, LV_SCROLLBAR_MODE_OFF);
    if (ctx->popup_map_dsc.data == NULL || ctx->calibration_count < 3)
    {
        lv_obj_set_hidden(ctx->popup_map_overlay, true);
        return;
    }

    uint32_t source_w = ctx->map_source_w > 0 ? ctx->map_source_w : ctx->popup_map_dsc.header.w;
    uint32_t source_h = ctx->map_source_h > 0 ? ctx->map_source_h : ctx->popup_map_dsc.header.h;
    if (source_w == 0 || source_h == 0)
    {
        lv_obj_set_hidden(ctx->popup_map_overlay, true);
        return;
    }

    lv_coord_t map_x = 0;
    lv_coord_t map_y = 0;
    lv_coord_t map_w = 0;
    lv_coord_t map_h = 0;
    if (!w_rr_get_displayed_map_rect(ctx, &map_x, &map_y, &map_w, &map_h, NULL) || map_w <= 0 || map_h <= 0)
    {
        lv_obj_set_hidden(ctx->popup_map_overlay, true);
        return;
    }

    lv_obj_set_pos(ctx->popup_map_overlay, map_x, map_y);
    lv_obj_set_size(ctx->popup_map_overlay, map_w, map_h);
    lv_obj_set_hidden(ctx->popup_map_overlay, false);
    lv_obj_move_foreground(ctx->popup_map_overlay);
    if (ctx->popup_map_name_label != NULL)
    {
        lv_obj_move_foreground(ctx->popup_map_name_label);
    }

    if (!w_rr_render_robot_overlay(ctx, map_w, map_h, source_w, source_h))
    {
        lv_obj_set_hidden(ctx->popup_map_overlay, true);
    }
}

void w_rr_layout_map_visual(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->popup_map_panel == NULL)
    {
        return;
    }

    if (!w_rr_has_map_entity(ctx))
    {
        w_rr_release_popup_map(ctx);
        lv_obj_set_hidden(ctx->popup_map_panel, true);
        ctx->popup_map_request_pending = false;
        ctx->popup_map_failed = false;
        return;
    }
    lv_obj_set_hidden(ctx->popup_map_panel, false);

    if (ctx->popup_map_placeholder != NULL)
    {
        lv_obj_center(ctx->popup_map_placeholder);
    }

    if (w_rr_has_no_map_view(ctx))
    {
        w_rr_clear_map_view(ctx);
        return;
    }

    if (ctx->popup_map_img == NULL || ctx->popup_map_dsc.data == NULL || ctx->popup_map_dsc.header.w == 0 ||
        ctx->popup_map_dsc.header.h == 0)
    {
        if (ctx->popup_map_img != NULL)
        {
            lv_obj_set_pos(ctx->popup_map_img, 0, 0);
            lv_obj_set_size(ctx->popup_map_img, 1, 1);
        }
        if (ctx->popup_map_overlay != NULL)
        {
            lv_obj_set_hidden(ctx->popup_map_overlay, true);
        }
        return;
    }

    lv_coord_t map_x = 0;
    lv_coord_t map_y = 0;
    uint16_t zoom = 0;
    if (!w_rr_get_displayed_map_rect(ctx, &map_x, &map_y, NULL, NULL, &zoom))
    {
        return;
    }
    lv_image_set_inner_align(ctx->popup_map_img, LV_IMAGE_ALIGN_TOP_LEFT);
    lv_image_set_pivot(ctx->popup_map_img, 0, 0);
    lv_obj_set_size(ctx->popup_map_img, ctx->popup_map_dsc.header.w, ctx->popup_map_dsc.header.h);
    lv_image_set_scale(ctx->popup_map_img, zoom);
    lv_obj_set_pos(ctx->popup_map_img, map_x, map_y);
    w_rr_render_map_overlay(ctx);
}

static void w_rr_popup_map_cb(void *user, const ha_cover_result_t *result)
{
    w_rr_ctx_t *ctx = (w_rr_ctx_t *) user;
    if (ctx == NULL)
    {
        return;
    }
    int64_t now_ms = w_rr_now_ms();
    ctx->popup_map_request_inflight = false;
    bool had_visible_map = (ctx->popup_map_dsc.data != NULL);
    if (ctx->popup_map_panel == NULL)
    {
        if (result != NULL && result->valid && result->image.data != NULL)
        {
            heap_caps_free((void *) result->image.data);
        }
        return;
    }
    if (result == NULL || !result->valid)
    {
        ctx->popup_map_failed = true;
        ctx->last_map_failure_ms = now_ms;
        ctx->popup_map_request_pending = true;
        ESP_LOGW(W_RR_TAG, "Map fetch failed for %s", ctx->map_url);
        if (!had_visible_map)
        {
            w_rr_popup_show_map_placeholder(ctx, ui_i18n_get("roborock.map_failed", "Map preview unavailable"), false);
        }
        return;
    }

    w_rr_release_popup_map(ctx);
    ctx->popup_map_dsc = result->image;
    ctx->map_source_w = result->source_w;
    ctx->map_source_h = result->source_h;
    w_rr_update_map_content_bounds(ctx);
    ctx->popup_map_failed = false;
    ctx->last_map_success_ms = now_ms;
    snprintf(ctx->map_loaded_url, sizeof(ctx->map_loaded_url), "%s", ctx->map_url);

    if (ctx->popup_map_img != NULL)
    {
        lv_image_set_src(ctx->popup_map_img, &ctx->popup_map_dsc);
        lv_obj_set_hidden(ctx->popup_map_placeholder, true);
        if (ctx->popup_map_spinner != NULL)
        {
            lv_obj_set_hidden(ctx->popup_map_spinner, true);
        }
        w_rr_layout_map_visual(ctx);
        lv_obj_set_style_bg_opa(ctx->popup_map_panel, LV_OPA_TRANSP, LV_PART_MAIN);
        ESP_LOGI(W_RR_TAG, "Map fetched: %ux%u for %s", (unsigned) ctx->popup_map_dsc.header.w, (unsigned) ctx->popup_map_dsc.header.h,
                 ctx->map_entity_id);
    }
}

void w_rr_request_popup_map(w_rr_ctx_t *ctx)
{
    if (ctx == NULL || ctx->popup_map_panel == NULL)
    {
        return;
    }
    if (!w_rr_has_map_entity(ctx))
    {
        ctx->popup_map_request_pending = false;
        ctx->popup_map_failed = false;
        w_rr_layout_map_visual(ctx);
        return;
    }
    if (ctx->popup_map_request_inflight)
    {
        return;
    }
    if (ctx->map_url[0] == '\0')
    {
        ctx->popup_map_request_pending = false;
        ctx->popup_map_failed = false;
        if (ctx->map_entity_id[0] != '\0')
        {
            w_rr_popup_show_map_placeholder(ctx, ui_i18n_get("roborock.map_waiting", "Waiting for map"), true);
        }
        else
        {
            w_rr_clear_map_view(ctx);
        }
        return;
    }
    if (strncmp(ctx->map_loaded_url, ctx->map_url, sizeof(ctx->map_loaded_url)) == 0 && ctx->popup_map_dsc.data != NULL)
    {
        ctx->popup_map_request_pending = false;
        return;
    }

    int64_t now_ms = w_rr_now_ms();
    if (!w_rr_map_can_refresh_now(ctx, now_ms))
    {
        ctx->popup_map_request_pending = true;
        return;
    }

    lv_coord_t tgt_w = lv_obj_get_width(ctx->popup_map_panel);
    lv_coord_t tgt_h = lv_obj_get_height(ctx->popup_map_panel);
    if (tgt_w <= 0)
    {
        tgt_w = 320;
    }
    if (tgt_h <= 0)
    {
        tgt_h = 160;
    }

    ctx->popup_map_request_inflight = true;
    ctx->popup_map_request_pending = false;
    ctx->last_map_request_ms = now_ms;
    if (ctx->popup_map_dsc.data == NULL)
    {
        w_rr_popup_show_map_placeholder(ctx, ui_i18n_get("roborock.map_loading", "Loading map"), true);
    }
    if (ha_cover_fetcher_request(ctx->map_url, tgt_w, tgt_h, w_rr_popup_map_cb, ctx) != ESP_OK)
    {
        ctx->popup_map_request_inflight = false;
        ctx->popup_map_request_pending = true;
        ctx->popup_map_failed = false;
        if (ctx->popup_map_dsc.data == NULL)
        {
            w_rr_popup_show_map_placeholder(ctx, ui_i18n_get("roborock.map_waiting", "Waiting for map"), true);
        }
    }
}
