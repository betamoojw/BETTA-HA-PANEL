/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork.
 */
/** @file
 * @brief Manage the startup and provisioning overlay, including progress, status lines, and deferred dismissal.
 */
#include "ui/display_geometry.h"
#include "ui/ui_boot_splash.h"
#include "ui/ui_license_warning.h"

#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "app_config.h"
#include "drivers/display_init.h"
#include "ui/theme/ui_typography.h"
#include "ui/ui_i18n.h"
#include "util/log_tags.h"

#if defined(__has_include)
#  if __has_include("ui/assets/splash_house_image.h")
#    include "ui/assets/splash_house_image.h"
#    define APP_HAVE_SPLASH_HOUSE_IMAGE 1
#  endif
#endif

#ifndef APP_HAVE_SPLASH_HOUSE_IMAGE
#  define APP_HAVE_SPLASH_HOUSE_IMAGE 0
#endif

#ifndef APP_HAVE_SMART86OS_BETTA_IMAGE
#  define APP_HAVE_SMART86OS_BETTA_IMAGE 0
#endif

#if APP_HAVE_SMART86OS_BETTA_IMAGE
extern const lv_image_dsc_t SMART86OS_Betta;
#endif

#define SPLASH_ACCENT_HEX      0x38F2FF
#define SPLASH_BG_SOLID_HEX    0x000000
#define SPLASH_PROGRESS_BG_HEX 0x2A2F34
#define SPLASH_TITLE_HEX       0xF4F7FA
#define SPLASH_STATUS_HEX      0x8D98A5
#define SPLASH_PROGRESS_STEP   5
#define SPLASH_STATUS_LINE_LEN 64

#define SPLASH_STATUS_MAX_LINES          5
#define SPLASH_STATUS_X_OFFSET_DEFAULT   24
#define SPLASH_STATUS_WIDTH_DEFAULT      400
#define SPLASH_STATUS_TEXT_ALIGN_DEFAULT LV_TEXT_ALIGN_LEFT
#if defined(CONFIG_APP_PANEL_VARIANT_S3_480)
/* Keep the setup SSID/passphrase and all five status lines on the 480px screen. */
#  define SPLASH_BETTA_EMBLEM_W   160
#  define SPLASH_BETTA_EMBLEM_H   148
#  define SPLASH_BETTA_EMBLEM_TOP 30
#  if defined(APP_GUITION_NATIVE_LOGO)
#    define SPLASH_BETTA_IMAGE_SCALE LV_SCALE_NONE
#  else
#    define SPLASH_BETTA_IMAGE_SCALE (160 * LV_SCALE_NONE / 370)
#  endif
#  define SPLASH_HOUSE_EMBLEM_W      160
#  define SPLASH_HOUSE_EMBLEM_H      160
#  define SPLASH_HOUSE_EMBLEM_TOP    30
#  define SPLASH_HOUSE_IMAGE_SCALE   (160 * LV_SCALE_NONE / 220)
#  define SPLASH_FALLBACK_EMBLEM_W   320
#  define SPLASH_FALLBACK_EMBLEM_H   160
#  define SPLASH_FALLBACK_EMBLEM_TOP 30
#else
#  define SPLASH_BETTA_EMBLEM_W      370
#  define SPLASH_BETTA_EMBLEM_H      340
#  define SPLASH_BETTA_EMBLEM_TOP    66
#  define SPLASH_BETTA_IMAGE_SCALE   LV_SCALE_NONE
#  define SPLASH_HOUSE_EMBLEM_W      220
#  define SPLASH_HOUSE_EMBLEM_H      220
#  define SPLASH_HOUSE_EMBLEM_TOP    110
#  define SPLASH_HOUSE_IMAGE_SCALE   LV_SCALE_NONE
#  define SPLASH_FALLBACK_EMBLEM_W   360
#  define SPLASH_FALLBACK_EMBLEM_H   220
#  define SPLASH_FALLBACK_EMBLEM_TOP 100
#endif
#define SPLASH_PROGRESS_W   340
#define SPLASH_PROGRESS_H   10
#define SPLASH_PROGRESS_GAP 24
#define SPLASH_TITLE_GAP    18
#define SPLASH_STATUS_GAP   14
#define SPLASH_TITLE_W      (APP_SCREEN_WIDTH < 672 ? APP_SCREEN_WIDTH - 32 : 640)
/* Reserve a four-module quiet zone and leave room for the setup text on 480px panels. */
#define SPLASH_QR_SCALE (APP_VIEW_HEIGHT <= 480 ? 4 : 8)
#define SPLASH_QR_SIZE  (33 * SPLASH_QR_SCALE)
#define SPLASH_QR_QUIET (4 * SPLASH_QR_SCALE)
#define SPLASH_QR_GAP   (APP_VIEW_HEIGHT <= 480 ? 6 : 12)

#if !LV_USE_QRCODE
#  error "CONFIG_LV_USE_QRCODE is off: delete build/<variant>/sdkconfig so config/sdkconfig.defaults applies again"
#endif

typedef struct
{
    lv_obj_t *root;
    lv_obj_t *emblem;
    lv_obj_t *progress;
    lv_obj_t *title;
    lv_obj_t *status;
    lv_obj_t *qr_card;
    lv_obj_t *qr_hint;
    lv_timer_t *timer;
    uint8_t progress_value;
    uint8_t status_line_count;
    int64_t shown_at_ms;
    char status_lines[SPLASH_STATUS_MAX_LINES][SPLASH_STATUS_LINE_LEN];
} boot_splash_state_t;

static boot_splash_state_t s_splash = {0};
static atomic_bool s_hide_requested;
static atomic_bool s_setup_mode;

void ui_boot_splash_set_setup(void)
{
    atomic_store(&s_setup_mode, true);
}

static bool s_manual_progress;

/** @brief Delete the overlay and timer together, and clear the pending dismissal.
 * @pre The caller owns the display, including when invoked from an LVGL timer.
 */
static void splash_hide_locked(void)
{
    if (s_splash.timer != NULL)
    {
        lv_timer_del(s_splash.timer);
    }
    if (s_splash.root != NULL)
    {
        lv_obj_del(s_splash.root);
    }
    memset(&s_splash, 0, sizeof(s_splash));
    atomic_store(&s_hide_requested, false);
    lv_obj_invalidate(lv_scr_act());
    ESP_LOGI(TAG_UI, "Boot splash hidden");
}

static const int64_t BOOT_SPLASH_MIN_SHOW_MS = 1200;
static int16_t s_status_x_offset = SPLASH_STATUS_X_OFFSET_DEFAULT;
static lv_coord_t s_status_width = SPLASH_STATUS_WIDTH_DEFAULT;
static lv_text_align_t s_status_text_align = SPLASH_STATUS_TEXT_ALIGN_DEFAULT;

/* Poppins, not LVGL's ASCII-only Montserrat: status lines are translated ("BETTA Editor öffnen:")
 * and can show an SSID. Poppins 38 is about as wide as the Montserrat 34 it replaces. */
static const lv_font_t *splash_title_font(void)
{
    return ui_font_role(UI_TEXT_KEY);
}

static const lv_font_t *splash_status_font(void)
{
    return ui_font_role(UI_TEXT_META);
}

/* Only called from splash_create_emblem()'s own #else fallback branch below, which itself only
 * compiles when neither splash image is available -- on a build where one is (every variant this
 * project currently ships, e.g. APP_HAVE_SPLASH_HOUSE_IMAGE on panel4), this function is defined
 * but never called, an unused-function warning found via a clean rebuild. Guarded by the same
 * condition as that call site instead of unconditionally, so it only exists where it is needed. */
#if !APP_HAVE_SMART86OS_BETTA_IMAGE && !APP_HAVE_SPLASH_HOUSE_IMAGE
static const lv_font_t *splash_fallback_font(void)
{
    return ui_font_role(UI_TEXT_KEY);
}
#endif

static const char *splash_app_version(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();
    if (desc == NULL || desc->version[0] == '\0')
    {
        return "unknown";
    }
    return desc->version;
}

static int64_t splash_now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static int64_t splash_remaining_ms_locked(void)
{
    return BOOT_SPLASH_MIN_SHOW_MS - (splash_now_ms() - s_splash.shown_at_ms);
}

static bool splash_hide_pending_locked(void)
{
    return s_splash.root != NULL && atomic_load(&s_hide_requested);
}

static bool splash_hide_if_due_locked(void)
{
    if (!splash_hide_pending_locked() || splash_remaining_ms_locked() > 0)
    {
        return false;
    }
    splash_hide_locked();
    return true;
}

/* Title above status lines; in the setup layout the whole column (title, code, hint, lines) is centred. */
static void splash_layout(void)
{
    if (s_splash.title == NULL || s_splash.status == NULL)
    {
        return;
    }
    if (s_splash.qr_card == NULL)
    {
        lv_obj_align_to(s_splash.status, s_splash.title, LV_ALIGN_OUT_BOTTOM_MID, s_status_x_offset, SPLASH_STATUS_GAP);
        return;
    }
    lv_obj_update_layout(s_splash.root);
    int32_t title_h = lv_obj_get_height(s_splash.title);
    int32_t card_h = lv_obj_get_height(s_splash.qr_card);
    int32_t hint_h = lv_obj_get_height(s_splash.qr_hint);
    int32_t total = title_h + card_h + hint_h + lv_obj_get_height(s_splash.status) + 3 * SPLASH_QR_GAP;
    int32_t y = LV_MAX((APP_VIEW_HEIGHT - total) / 2, 0);
    lv_obj_align(s_splash.title, LV_ALIGN_TOP_MID, 0, y);
    y += title_h + SPLASH_QR_GAP;
    lv_obj_align(s_splash.qr_card, LV_ALIGN_TOP_MID, 0, y);
    y += card_h + SPLASH_QR_GAP;
    lv_obj_align(s_splash.qr_hint, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_align(s_splash.status, LV_ALIGN_TOP_MID, 0, y + hint_h + SPLASH_QR_GAP);
}

static void splash_render_status_lines(void)
{
    if (s_splash.status == NULL)
    {
        return;
    }

    char text[(SPLASH_STATUS_MAX_LINES * SPLASH_STATUS_LINE_LEN) + SPLASH_STATUS_MAX_LINES] = {0};
    size_t offset = 0;
    for (uint8_t i = 0; i < s_splash.status_line_count; ++i)
    {
        int written = snprintf(text + offset,
                               sizeof(text) - offset,
                               "%s%s",
                               s_splash.status_lines[i],
                               (i + 1U < s_splash.status_line_count) ? "\n" : "");
        if (written <= 0)
        {
            break;
        }
        size_t w = (size_t) written;
        if (w >= (sizeof(text) - offset))
        {
            offset = sizeof(text) - 1U;
            break;
        }
        offset += w;
    }

    lv_label_set_text(s_splash.status, text);
    lv_obj_set_width(s_splash.status, s_status_width);
    lv_obj_set_style_text_align(s_splash.status, s_status_text_align, LV_PART_MAIN);
    splash_layout();
}

static void splash_add_status_line(const char *status_text)
{
    if (status_text == NULL || status_text[0] == '\0')
    {
        return;
    }

    if (s_splash.status_line_count < SPLASH_STATUS_MAX_LINES)
    {
        snprintf(s_splash.status_lines[s_splash.status_line_count],
                 sizeof(s_splash.status_lines[s_splash.status_line_count]),
                 "%s",
                 status_text);
        s_splash.status_line_count++;
    }
    else
    {
        for (uint8_t i = 0; i + 1U < SPLASH_STATUS_MAX_LINES; ++i)
        {
            memmove(s_splash.status_lines[i], s_splash.status_lines[i + 1U], sizeof(s_splash.status_lines[i]));
        }
        snprintf(s_splash.status_lines[SPLASH_STATUS_MAX_LINES - 1U],
                 sizeof(s_splash.status_lines[SPLASH_STATUS_MAX_LINES - 1U]),
                 "%s",
                 status_text);
    }

    splash_render_status_lines();
}

static void splash_set_progress_value(uint8_t value)
{
    if (s_splash.progress == NULL)
    {
        return;
    }
    s_splash.progress_value = value;
    lv_bar_set_value(s_splash.progress, (int) value, LV_ANIM_OFF);
}

static void splash_step_progress(void)
{
    if (s_splash.progress == NULL)
    {
        return;
    }

    int value = (int) s_splash.progress_value + SPLASH_PROGRESS_STEP;
    if (value >= 100)
    {
        value = 0;
    }

    splash_set_progress_value((uint8_t) value);
}

static void splash_timer_cb(lv_timer_t *timer)
{
    (void) timer;
    if (splash_hide_if_due_locked())
    {
        display_note_activity();
        return;
    }
    if (!s_manual_progress)
    {
        splash_step_progress();
    }
    if (atomic_load(&s_setup_mode))
    {
        (void) ui_license_warning_attach(s_splash.root, NULL, APP_CONTENT_BOX_Y);
    }
}

static lv_obj_t *splash_create_emblem(lv_obj_t *parent)
{
    lv_obj_t *emblem = lv_obj_create(parent);
    lv_obj_set_style_bg_opa(emblem, LV_OPA_0, LV_PART_MAIN);
    lv_obj_set_style_border_width(emblem, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(emblem, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(emblem, false);

#if APP_HAVE_SMART86OS_BETTA_IMAGE
    lv_obj_set_size(emblem, SPLASH_BETTA_EMBLEM_W, SPLASH_BETTA_EMBLEM_H);
    lv_obj_align(emblem, LV_ALIGN_TOP_MID, 0, SPLASH_BETTA_EMBLEM_TOP);
    lv_obj_t *img = lv_image_create(emblem);
    lv_obj_set_size(img, SPLASH_BETTA_EMBLEM_W, SPLASH_BETTA_EMBLEM_H);
    lv_image_set_src(img, &SMART86OS_Betta);
    lv_image_set_scale(img, SPLASH_BETTA_IMAGE_SCALE);
    lv_obj_center(img);
#elif APP_HAVE_SPLASH_HOUSE_IMAGE
    lv_obj_set_size(emblem, SPLASH_HOUSE_EMBLEM_W, SPLASH_HOUSE_EMBLEM_H);
    lv_obj_align(emblem, LV_ALIGN_TOP_MID, 0, SPLASH_HOUSE_EMBLEM_TOP);
    lv_obj_t *img = lv_image_create(emblem);
    lv_obj_set_size(img, SPLASH_HOUSE_EMBLEM_W, SPLASH_HOUSE_EMBLEM_H);
    lv_image_set_src(img, &splash_house_image);
    lv_image_set_scale(img, SPLASH_HOUSE_IMAGE_SCALE);
    lv_obj_center(img);
#else
    lv_obj_set_size(emblem, SPLASH_FALLBACK_EMBLEM_W, SPLASH_FALLBACK_EMBLEM_H);
    lv_obj_align(emblem, LV_ALIGN_TOP_MID, 0, SPLASH_FALLBACK_EMBLEM_TOP);
    lv_obj_t *fallback = lv_label_create(emblem);
    lv_label_set_text(fallback, "BETTA86");
    lv_obj_set_style_text_color(fallback, lv_color_hex(SPLASH_ACCENT_HEX), LV_PART_MAIN);
    lv_obj_set_style_text_font(fallback, splash_fallback_font(), LV_PART_MAIN);
    lv_obj_center(fallback);
#endif

    return emblem;
}

const char *ui_boot_splash_network_init_text(bool ethernet)
{
    return ethernet ? ui_i18n_get("boot.initializing_ethernet", "Initializing Ethernet")
                    : ui_i18n_get("boot.initializing_wifi", "Initializing Wi-Fi");
}

esp_err_t ui_boot_splash_show(const char *initial_status)
{
    if (!display_is_ready())
    {
        return ESP_ERR_INVALID_STATE;
    }

    if (!display_lock(200))
    {
        return ESP_ERR_TIMEOUT;
    }

    /* An explicit show supersedes a pending dismissal, including when reusing the overlay. */
    atomic_store(&s_hide_requested, false);
    if (s_splash.root != NULL)
    {
        display_unlock();
        return ESP_OK;
    }

    /* Install the timer before showing an overlay that only this timer can dismiss. */
    s_splash.timer = lv_timer_create(splash_timer_cb, 280, NULL);
    if (s_splash.timer == NULL)
    {
        display_unlock();
        return ESP_ERR_NO_MEM;
    }

    lv_obj_t *top_layer = lv_layer_top();
    s_splash.root = lv_obj_create(top_layer);
    if (s_splash.root == NULL)
    {
        lv_timer_delete(s_splash.timer);
        s_splash.timer = NULL;
        display_unlock();
        return ESP_ERR_NO_MEM;
    }
    atomic_store(&s_setup_mode, false);
    lv_obj_set_size(s_splash.root, APP_VIEW_WIDTH, APP_VIEW_HEIGHT);
    lv_obj_set_pos(s_splash.root, 0, 0);
    lv_obj_set_scrollable(s_splash.root, false);
    lv_obj_set_style_radius(s_splash.root, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_splash.root, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_splash.root, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_splash.root, lv_color_hex(SPLASH_BG_SOLID_HEX), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(s_splash.root, lv_color_hex(SPLASH_BG_SOLID_HEX), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(s_splash.root, LV_GRAD_DIR_NONE, LV_PART_MAIN);
    lv_obj_move_foreground(s_splash.root);

    s_splash.emblem = splash_create_emblem(s_splash.root);

    s_splash.progress = lv_bar_create(s_splash.root);
    lv_obj_set_size(s_splash.progress, SPLASH_PROGRESS_W, SPLASH_PROGRESS_H);
    lv_obj_align_to(s_splash.progress, s_splash.emblem, LV_ALIGN_OUT_BOTTOM_MID, 0, SPLASH_PROGRESS_GAP);
    lv_bar_set_range(s_splash.progress, 0, 100);
    lv_bar_set_value(s_splash.progress, 20, LV_ANIM_OFF);
    lv_obj_set_style_radius(s_splash.progress, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(s_splash.progress, 0, LV_PART_INDICATOR);
    lv_obj_set_style_border_width(s_splash.progress, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_splash.progress, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_splash.progress, lv_color_hex(SPLASH_PROGRESS_BG_HEX), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_splash.progress, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_splash.progress, lv_color_hex(SPLASH_ACCENT_HEX), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s_splash.progress, LV_OPA_COVER, LV_PART_INDICATOR);

    s_splash.title = lv_label_create(s_splash.root);
    char title[64] = {0};
    snprintf(title, sizeof(title), "BETTA OS %s", splash_app_version());
    lv_label_set_text(s_splash.title, title);
    lv_label_set_long_mode(s_splash.title, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_splash.title, SPLASH_TITLE_W);
    lv_obj_set_style_text_color(s_splash.title, lv_color_hex(SPLASH_TITLE_HEX), LV_PART_MAIN);
    lv_obj_set_style_text_font(s_splash.title, splash_title_font(), LV_PART_MAIN);
    lv_obj_set_style_text_align(s_splash.title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align_to(s_splash.title, s_splash.progress, LV_ALIGN_OUT_BOTTOM_MID, 0, SPLASH_TITLE_GAP);

    s_splash.status = lv_label_create(s_splash.root);
    s_status_x_offset = SPLASH_STATUS_X_OFFSET_DEFAULT;
    s_status_width = SPLASH_STATUS_WIDTH_DEFAULT;
    s_status_text_align = SPLASH_STATUS_TEXT_ALIGN_DEFAULT;
    lv_obj_set_style_text_color(s_splash.status, lv_color_hex(SPLASH_STATUS_HEX), LV_PART_MAIN);
    lv_obj_set_style_text_font(s_splash.status, splash_status_font(), LV_PART_MAIN);
    lv_obj_set_width(s_splash.status, s_status_width);
    lv_obj_set_style_text_align(s_splash.status, s_status_text_align, LV_PART_MAIN);
    lv_obj_align_to(s_splash.status, s_splash.title, LV_ALIGN_OUT_BOTTOM_MID, s_status_x_offset, SPLASH_STATUS_GAP);

    s_splash.status_line_count = 0;
    splash_add_status_line(ui_i18n_get("boot.initializing_system", "Initializing system"));
    splash_add_status_line(initial_status);
    s_splash.progress_value = 0;
    s_manual_progress = false;
    s_splash.shown_at_ms = splash_now_ms();

    lv_refr_now(NULL);
    display_unlock();
    display_note_activity();
    ESP_LOGI(TAG_UI, "Boot splash shown");
    return ESP_OK;
}

static bool splash_lock_visible(void)
{
    if (!display_is_ready() || !display_lock(50))
    {
        return false;
    }
    if (s_splash.root != NULL)
    {
        return true;
    }
    display_unlock();
    return false;
}

void ui_boot_splash_set_status(const char *status_text)
{
    if (status_text == NULL || status_text[0] == '\0' || !splash_lock_visible())
    {
        return;
    }
    splash_add_status_line(status_text);
    display_unlock();
}

void ui_boot_splash_set_network_connected(bool ethernet)
{
    ui_boot_splash_set_status(ethernet ? ui_i18n_get("boot.ethernet_connected", "Ethernet connected")
                                       : ui_i18n_get("boot.wifi_connected", "Wi-Fi connected"));
}

void ui_boot_splash_set_title(const char *title_text)
{
    if (title_text == NULL || title_text[0] == '\0' || !splash_lock_visible())
    {
        return;
    }
    lv_label_set_text(s_splash.title, title_text);
    if (s_splash.progress != NULL)
    {
        lv_obj_align_to(s_splash.title, s_splash.progress, LV_ALIGN_OUT_BOTTOM_MID, 0, SPLASH_TITLE_GAP);
    }
    splash_layout();
    display_unlock();
}

void ui_boot_splash_clear_status(void)
{
    if (!splash_lock_visible())
    {
        return;
    }
    /* Leaving generated credentials for a private AP or offline mode must also remove the old code. */
    if (s_splash.qr_card != NULL)
    {
        lv_obj_delete(s_splash.qr_card);
        lv_obj_delete(s_splash.qr_hint);
        s_splash.qr_card = s_splash.qr_hint = NULL;
        lv_obj_set_hidden(s_splash.emblem, false);
        lv_obj_set_hidden(s_splash.progress, false);
        lv_obj_align_to(s_splash.title, s_splash.progress, LV_ALIGN_OUT_BOTTOM_MID, 0, SPLASH_TITLE_GAP);
    }
    s_splash.status_line_count = 0;
    memset(s_splash.status_lines, 0, sizeof(s_splash.status_lines));
    splash_render_status_lines();
    display_unlock();
}

void ui_boot_splash_set_progress(uint8_t progress_percent)
{
    if (!splash_lock_visible())
    {
        return;
    }

    /* Keep the timer alive to service a deferred hide even in manual mode. */
    s_manual_progress = true;
    if (progress_percent > 100U)
    {
        progress_percent = 100U;
    }
    splash_set_progress_value(progress_percent);
    display_unlock();
}

void ui_boot_splash_set_status_x_offset(int16_t x_offset)
{
    if (!splash_lock_visible())
    {
        return;
    }
    s_status_x_offset = x_offset;
    splash_render_status_lines();
    display_unlock();
}

void ui_boot_splash_set_status_layout(bool centered, uint16_t width, int16_t x_offset)
{
    if (!splash_lock_visible())
    {
        return;
    }

    if (width >= 120U && width <= (uint16_t) APP_VIEW_WIDTH)
    {
        s_status_width = (lv_coord_t) width;
    }
    s_status_text_align = centered ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT;
    s_status_x_offset = x_offset;
    splash_render_status_lines();
    display_unlock();
}

void ui_boot_splash_set_wifi_qr(const char *payload, const char *hint)
{
    if (payload == NULL || payload[0] == '\0' || !splash_lock_visible())
    {
        return;
    }
    if (s_splash.qr_card == NULL)
    {
        s_splash.qr_card = lv_obj_create(s_splash.root);
        lv_obj_remove_style_all(s_splash.qr_card);
        lv_obj_set_size(s_splash.qr_card, SPLASH_QR_SIZE + 2 * SPLASH_QR_QUIET, SPLASH_QR_SIZE + 2 * SPLASH_QR_QUIET);
        lv_obj_set_style_bg_color(s_splash.qr_card, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s_splash.qr_card, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(s_splash.qr_card, 8, LV_PART_MAIN);
        lv_obj_set_scrollable(s_splash.qr_card, false);
        lv_obj_t *qr = lv_qrcode_create(s_splash.qr_card);
        lv_qrcode_set_size(qr, SPLASH_QR_SIZE);
        lv_obj_center(qr);

        s_splash.qr_hint = lv_label_create(s_splash.root);
        lv_obj_set_style_text_color(s_splash.qr_hint, lv_color_hex(SPLASH_TITLE_HEX), LV_PART_MAIN);
        lv_obj_set_style_text_font(s_splash.qr_hint, splash_status_font(), LV_PART_MAIN);
        lv_obj_set_width(s_splash.qr_hint, SPLASH_TITLE_W);
        lv_obj_set_style_text_align(s_splash.qr_hint, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_hidden(s_splash.emblem, true);
        lv_obj_set_hidden(s_splash.progress, true);
    }
    lv_qrcode_set_data(lv_obj_get_child(s_splash.qr_card, 0), payload);
    lv_label_set_text(s_splash.qr_hint, hint != NULL ? hint : "");
    s_status_width = SPLASH_TITLE_W;
    splash_render_status_lines();
    display_unlock();
}

void ui_boot_splash_request_hide(void)
{
    atomic_store(&s_hide_requested, true);
}

static bool splash_lock_for_hide(void)
{
    if (display_lock(2000))
    {
        return true;
    }
    ESP_LOGW(TAG_UI, "Boot splash hide deferred until LVGL rendering completes");
    return false;
}

void ui_boot_splash_hide(void)
{
    if (!display_is_ready())
    {
        return;
    }

    ui_boot_splash_request_hide();
    if (!splash_lock_for_hide())
    {
        return;
    }

    const int64_t remaining = splash_hide_pending_locked() ? splash_remaining_ms_locked() : 0;
    if (remaining > 0)
    {
        /* LVGL owns the timer and must keep rendering during the minimum show time. */
        display_unlock();
        vTaskDelay(pdMS_TO_TICKS((uint32_t) remaining) + 1);
        if (!splash_lock_for_hide())
        {
            return;
        }
    }

    /* The timer may have closed it, or an explicit show may have cancelled the request. */
    const bool hidden = splash_hide_if_due_locked();
    display_unlock();
    if (hidden)
    {
        display_note_activity();
    }
}
