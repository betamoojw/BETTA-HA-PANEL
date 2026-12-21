/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Private state and interfaces shared by the vacuum widget modules.
 */
#pragma once

#include "ha/ha_control_options.h"
#include "ha_widget_request.h"
#include "ui/ui_widget_factory.h"
#include <stdbool.h>
#include <stdint.h>

#define W_RR_TAG                   "w_roborock"
#define W_RR_MAP_URL_LEN           512
#define W_RR_MAX_CAL_POINTS        4
#define W_RR_POSITION_TRAIL_POINTS 8
#define W_RR_MAX_MODES             16
#define W_RR_MODE_LEN              48

/** A point expressed both in robot coordinates and in source image pixels. */
typedef struct
{
    double vacuum_x;
    double vacuum_y;
    double map_x;
    double map_y;
} w_rr_cal_point_t;

/** Robot position and the monotonic time of the sample. */
typedef struct
{
    double x;
    double y;
    int64_t updated_ms;
    bool valid;
} w_rr_position_t;

/** Per-card state. The UI task drains staged HA positions. */
typedef struct w_rr_ctx
{
    char entity_id[APP_MAX_ENTITY_ID_LEN];
    char map_entity_id[APP_MAX_ENTITY_ID_LEN];
    /* Optional select.* entity holding the cleaning mode (tertiary_entity_id). */
    char mode_entity_id[APP_MAX_ENTITY_ID_LEN];
    char title[APP_MAX_NAME_LEN];
    char battery_entity_id[APP_MAX_ENTITY_ID_LEN]; /* optional sensor with the charge in %: the entity has no battery attribute since HA
                                                      2026.9 */
    int battery_sensor_pct;                        /* -1 until that sensor reports a number */
    bool history_popup;                            /* long press opens the recent-activity popup */

    lv_obj_t *card;
    lv_obj_t *controls_panel;
    lv_obj_t *title_label;
    lv_obj_t *state_label;
    lv_obj_t *detail_label;
    lv_obj_t *battery_chip;
    lv_obj_t *battery_label;
    lv_obj_t *start_btn;
    lv_obj_t *start_label;
    lv_obj_t *dock_btn;
    lv_obj_t *dock_label;
    lv_obj_t *rooms_btn;
    lv_obj_t *rooms_label;

    /* Generic vacuum card: line-art robot and the arrow of the mode chip. */
    lv_obj_t *art;
    lv_obj_t *art_disc;
    lv_obj_t *art_inner;
    lv_obj_t *art_lidar;
    lv_obj_t *art_slot;
    lv_obj_t *mode_arrow;

    lv_obj_t *popup_map_panel;
    lv_obj_t *popup_map_img;
    lv_obj_t *popup_map_overlay;
    lv_obj_t *popup_map_name_label;
    lv_obj_t *popup_map_placeholder;
    lv_obj_t *popup_map_spinner; /* shown above the placeholder text while a map/room list fetch is in flight */
    lv_obj_t *stop_btn;
    lv_obj_t *stop_label;

    lv_timer_t *tick_timer;
    ha_widget_request_t position_request;

    bool unavailable;
    bool error;
    bool active_clean;
    bool paused;
    bool returning;
    bool charging;
    int battery_pct;
    bool position_fetching;
    bool position_failed;
    uint32_t position_request_seq;
    int64_t last_position_request_ms;
    int64_t last_position_success_ms;
    w_rr_position_t robot_position;
    w_rr_position_t pending_robot_position;
    bool pending_position_ready;
    bool pending_position_failure;
    w_rr_position_t robot_trail[W_RR_POSITION_TRAIL_POINTS];
    size_t robot_trail_count;

    char state_text[48];
    char restore_text[48];   /* state_text while a failed command's notice replaces it */
    int64_t notice_until_ms; /* 0: no notice shown */
    char detail_text[160];
    char fan_speed[HA_CONTROL_OPTION_LEN];
    ha_control_options_t fan_options;
    lv_obj_t *fan_btn;
    lv_obj_t *fan_label;
    lv_obj_t *fan_popup;
    char map_state_value[APP_MAX_STATE_LEN];

    char map_url[W_RR_MAP_URL_LEN];
    char map_loaded_url[W_RR_MAP_URL_LEN];
    bool popup_map_request_pending;
    bool popup_map_request_inflight;
    bool popup_map_failed;
    int64_t last_map_request_ms;
    int64_t last_map_success_ms;
    int64_t last_map_failure_ms;
    uint32_t map_source_w;
    uint32_t map_source_h;
    bool map_content_bounds_valid;
    uint32_t map_content_x0;
    uint32_t map_content_y0;
    uint32_t map_content_x1;
    uint32_t map_content_y1;
    lv_image_dsc_t popup_map_dsc;
    w_rr_cal_point_t calibration[W_RR_MAX_CAL_POINTS];
    size_t calibration_count;

    /* supported_features of the vacuum; 0 until the first state arrived. */
    uint32_t features;
    bool features_known;
    char mode_current[W_RR_MODE_LEN];
    char mode_options[W_RR_MAX_MODES][W_RR_MODE_LEN];
    char default_mode[W_RR_MODE_LEN]; /* selected before Start when it differs from the current mode */
    size_t mode_count;
    lv_obj_t *mode_popup;

    bool visible;
} w_rr_ctx_t;

/** Monotonic clock shared by refresh, retry and command notice deadlines. */
int64_t w_rr_now_ms(void);
/** Require both an active page and a visible LVGL card. */
bool w_rr_is_visible(const w_rr_ctx_t *ctx);
/** The map binding can exist before its first successful fetch. */
bool w_rr_has_map_entity(const w_rr_ctx_t *ctx);

/** Mix the chip and inactive card colors for controls and map overlays. */
lv_color_t w_rr_surface_fill(uint8_t mix);
/** Translate a cleaning mode or format its raw value for display. */
void w_rr_mode_label(const char *raw, char *out, size_t out_len);
/** Style the stop action using the current availability. */
void w_rr_style_stop_button(w_rr_ctx_t *ctx);
/** Lay out the card using the current inner dimensions. */
void w_rr_layout_card(w_rr_ctx_t *ctx);
/** Refresh the selected mode, picker availability and arrow. */
void w_rr_update_popup_clean_button(w_rr_ctx_t *ctx);
/** Apply state, relayout and request a pending map when visible. */
void w_rr_apply_visual(w_rr_ctx_t *ctx);

/** Check the reported suction options and feature mask. */
bool w_rr_can_set_fan(const w_rr_ctx_t *ctx);
/** Close the mode picker before replacing its options. */
void w_rr_mode_popup_close(w_rr_ctx_t *ctx);
/** Create action buttons and bind their command handlers. */
void w_rr_create_controls(w_rr_ctx_t *ctx);
/** Dismiss both pickers when a card is hidden, unavailable or deleted. */
void w_rr_close_pickers(w_rr_ctx_t *ctx);

/** Detach the LVGL image before releasing its pixels and clearing the overlay. */
void w_rr_release_popup_map(w_rr_ctx_t *ctx);
/** Project the robot and its trail onto the displayed map. */
void w_rr_render_map_overlay(w_rr_ctx_t *ctx);
/** Fit the map and align its overlay to the image bounds. */
void w_rr_layout_map_visual(w_rr_ctx_t *ctx);
/** Fetch a map subject to visibility, in-flight and retry limits. */
void w_rr_request_popup_map(w_rr_ctx_t *ctx);

/** Consume the staged position or failure on the UI task. */
void w_rr_drain_pending_position(w_rr_ctx_t *ctx);
/** Discard any position request before the widget is destroyed or goes offline. */
void w_rr_cancel_position(w_rr_ctx_t *ctx);
/** Poll for position only when an active vacuum has a calibrated map. */
void w_rr_refresh_position(w_rr_ctx_t *ctx, int64_t now);
