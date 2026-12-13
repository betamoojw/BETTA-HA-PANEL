/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include "popup_contract_regression.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lvgl.h"
#include "ui/ui_popup.h"
#include "ui/ui_conn_popup.h"
#include "ui/ui_pages.h"
#include "ui/ui_energy_timeline_popup.h"
#include "ui/ui_widget_factory.h"
#include "ui/widgets/weather_tile_internal.h"
#include "host_adapters.h"
#include "ha/ha_auth_state.h"
#include "ui/ui_i18n.h"
#include "ui/theme/theme_default.h"
#include "ui/theme/ui_style.h"
#include "ui/fonts/app_symbols.h"

static unsigned checks, cards;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr, "popup contract line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static double linear(double x) { x /= 255.0; return x <= .04045 ? x / 12.92 : pow((x + .055) / 1.055, 2.4); }
static double luminance(lv_color_t c) { return .2126 * linear(c.red) + .7152 * linear(c.green) + .0722 * linear(c.blue); }
static double contrast(lv_color_t a, lv_color_t b)
{
    const double x = luminance(a), y = luminance(b);
    return (fmax(x, y) + .05) / (fmin(x, y) + .05);
}
static bool inside(lv_obj_t *object, lv_obj_t *parent)
{
    lv_area_t a, b; lv_obj_get_coords(object, &a); lv_obj_get_coords(parent, &b);
    return a.x1 >= b.x1 - 1 && a.y1 >= b.y1 - 1 && a.x2 <= b.x2 + 1 && a.y2 <= b.y2 + 1;
}
static void labels(lv_obj_t *object, lv_obj_t *card, bool scrolling, lv_color_t background)
{
    if (lv_obj_is_hidden(object)) return;
    const lv_opa_t opacity = lv_obj_get_style_bg_opa(object, LV_PART_MAIN);
    if (opacity > LV_OPA_TRANSP)
        background = lv_color_mix(lv_obj_get_style_bg_color(object, LV_PART_MAIN), background, opacity);
    scrolling |= lv_obj_is_scrollable(object);
    if (lv_obj_check_type(object, &lv_label_class) && lv_label_get_text(object)[0]) {
        const double ratio = contrast(lv_obj_get_style_text_color(object, LV_PART_MAIN), background);
        /* Near-invisible-text guard, not a complete accessibility assessment. */
        if (ratio < 1.5) fprintf(stderr, "popup unreadable label [%s], contrast %.2f\n", lv_label_get_text(object), ratio);
        CHECK(ratio >= 1.5);
        CHECK(lv_obj_get_width(object) > 0 && lv_obj_get_height(object) > 0);
        if (ui_text_role(object) == UI_TEXT_VALUE && ui_text_is_essential(object) &&
            lv_label_get_long_mode(object) == LV_LABEL_LONG_CLIP) {
            lv_point_t extent;
            lv_text_get_size(&extent, lv_label_get_text(object), lv_obj_get_style_text_font(object, LV_PART_MAIN),
                             lv_obj_get_style_text_letter_space(object, LV_PART_MAIN), 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            CHECK(extent.x <= lv_obj_get_content_width(object));
        }
        if (!scrolling) {
            if (!inside(object, card)) fprintf(stderr, "popup outside card: [%s]\n", lv_label_get_text(object));
            CHECK(inside(object, card));
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); i++) labels(lv_obj_get_child(object, i), card, scrolling, background);
}
static void visit(lv_obj_t *object)
{
    if (lv_obj_is_hidden(object)) return;
    if (lv_obj_get_user_flag(object, UI_POPUP_CARD_FLAG_INDEX)) {
        cards++;
        CHECK(inside(object, lv_layer_top()));
        CHECK(lv_obj_get_style_bg_opa(object, LV_PART_MAIN) == LV_OPA_COVER);
        CHECK(lv_color_eq(lv_obj_get_style_text_color(object, LV_PART_MAIN), theme_default_color_text_primary()));
        labels(object, object, false, lv_obj_get_style_bg_color(object, LV_PART_MAIN));
    } else {
        for (uint32_t i = 0; i < lv_obj_get_child_count(object); i++) visit(lv_obj_get_child(object, i));
    }
}
void sim_popup_contract_check(void)
{
    if (lv_obj_get_child_count(lv_layer_top()) == 0) return;
    lv_obj_update_layout(lv_layer_top());
    visit(lv_layer_top());
}
static void close_card(lv_event_t *event) { lv_obj_delete(lv_event_get_user_data(event)); }
static lv_obj_t *find_close(lv_obj_t *object)
{
    if (lv_obj_check_type(object, &lv_label_class) && !strcmp(lv_label_get_text(object), APP_SYMBOL_CLOSE))
        return lv_obj_get_parent(object);
    for (uint32_t i = 0; i < lv_obj_get_child_count(object); i++) {
        lv_obj_t *found = find_close(lv_obj_get_child(object, i)); if (found != NULL) return found;
    }
    return NULL;
}
static void close_current(void)
{
    lv_obj_t *close = find_close(lv_layer_top()); CHECK(close != NULL);
    lv_obj_send_event(close, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();
    if (lv_obj_get_child_count(lv_layer_top()) != 0) fprintf(stderr, "popup close left %u top-layer objects\n", lv_obj_get_child_count(lv_layer_top()));
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
}
static void additional_dialogs(void)
{
    const int original_step = ui_fonts_user_step();
    ui_fonts_set_user_step(2);
    ui_widget_def_t def = {.w = 600, .h = 400};
    strcpy(def.type, "room_tile"); strcpy(def.entity_id, "sensor.popup_temperature");
    strcpy(def.title, "Room details");
    ui_widget_instance_t widget = {0};
    CHECK(ui_widget_factory_create(&def, lv_screen_active(), &widget) == ESP_OK);
    lv_obj_send_event(widget.obj, LV_EVENT_CLICKED, NULL);
    sim_popup_contract_check();
    lv_obj_t *card = lv_obj_get_child(lv_obj_get_child(lv_layer_top(), 0), 0);
    lv_obj_t *list = lv_obj_get_child(card, 2);
    lv_obj_t *row_name = lv_obj_get_child(lv_obj_get_child(list, 0), 0);
    CHECK(lv_obj_check_type(row_name, &lv_label_class));
    CHECK(lv_obj_get_height(row_name) == lv_font_get_line_height(ui_font_role(UI_TEXT_META)));
    close_current(); lv_obj_delete(widget.obj);
    ui_fonts_set_user_step(original_step);

    memset(&def, 0, sizeof(def)); def.w = 600; def.h = 400;
    strcpy(def.type, "weather_tile"); def.weather_days = true; strcpy(def.entity_id, "weather.popup_test");
    strcpy(def.secondary_entity_id, "sensor.popup_report");
    CHECK(ui_widget_factory_create(&def, lv_screen_active(), &widget) == ESP_OK);
    ha_state_t state = {0}; strcpy(state.entity_id, def.entity_id); strcpy(state.state, "sunny");
    strcpy(state.attributes_json, "{\"temperature\":21,\"temperature_unit\":\"°C\",\"humidity\":50}");
    ui_widget_factory_apply_state(&widget, &state);
    strcpy(state.entity_id, def.secondary_entity_id); strcpy(state.state, "Synthetic weather report");
    strcpy(state.attributes_json, "{\"s\":\"Synthetic weather report\",\"d\":{\"0\":\"Cloudy\",\"1\":\"Cloudy\",\"2\":\"Cloudy\",\"3\":\"Cloudy\",\"4\":\"Cloudy\",\"5\":\"Cloudy\",\"6\":\"Cloudy\"}}");
    ui_widget_factory_apply_state(&widget, &state);
    w_weather_tile_ctx_t *ctx = widget.ctx;
    CHECK(ctx->report_label != NULL);
    lv_obj_send_event(ctx->report_label, LV_EVENT_CLICKED, NULL);
    CHECK(ctx->popup != NULL); sim_popup_contract_check(); close_current();
    CHECK(ctx->cols[0].box != NULL);
    lv_obj_send_event(ctx->cols[0].box, LV_EVENT_CLICKED, NULL);
    CHECK(ctx->popup != NULL); sim_popup_contract_check(); close_current();
    lv_obj_delete(widget.obj);

    ui_energy_timeline_popup_info_t info = {0}; strcpy(info.title, "Energy details");
    ha_energy_timeline_snapshot_t *snapshot = calloc(1, sizeof(*snapshot)); CHECK(snapshot != NULL);
    ui_energy_timeline_popup_open(&info, snapshot);
    sim_popup_contract_check(); close_current(); free(snapshot);
}

static lv_obj_t *find_text(lv_obj_t *root, const char *text)
{
    if (lv_obj_check_type(root, &lv_label_class) && strcmp(lv_label_get_text(root), text) == 0) return root;
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); i++) {
        lv_obj_t *found = find_text(lv_obj_get_child(root, i), text);
        if (found) return found;
    }
    return NULL;
}

static void network_dialog(void (*advance)(uint32_t))
{
    char saved_language[APP_UI_LANGUAGE_MAX_LEN];
    snprintf(saved_language, sizeof(saved_language), "%s", ui_i18n_get_language());
    CHECK(ui_i18n_init("en") == ESP_OK);
    sim_network_set_link(NETWORK_ETH_READY);
    ui_pages_init();
    ui_pages_set_topbar_status(NETWORK_ETH_READY, true, true);
    lv_obj_t *icon = find_text(lv_screen_active(), APP_SYMBOL_ETHERNET);
    CHECK(icon && !find_text(lv_screen_active(), "ETH"));
    lv_font_glyph_dsc_t glyph = {0};
    CHECK(lv_font_get_glyph_dsc(lv_obj_get_style_text_font(icon, 0), &glyph, 0xF0318, 0) && !glyph.is_placeholder);
    lv_obj_send_event(lv_obj_get_parent(icon), LV_EVENT_CLICKED, NULL);
    ui_conn_popup_process_network();
    lv_obj_t *overlay = lv_obj_get_child(lv_layer_top(), -1);
    CHECK(overlay && find_text(overlay, "Ethernet") && !find_text(overlay, "Wi-Fi"));
    CHECK(find_text(overlay, "PHY: IP101 (RMII)") && find_text(overlay, "Link: 100 Mbit/s (Full duplex)"));
    CHECK(find_text(overlay, "Gateway: 198.51.100.1") && find_text(overlay, "MAC: 02:00:00:00:00:02"));
    CHECK(find_text(overlay, "Netmask: 255.255.255.0"));
    const network_link_t transitions[] = {NETWORK_ETH_DOWN, NETWORK_ETH_WAIT_IP, NETWORK_WIFI_STA, NETWORK_WIFI_AP,
                                          NETWORK_WIFI_DOWN, NETWORK_ETH_READY};
    for (size_t i = 0; i < sizeof(transitions) / sizeof(transitions[0]); i++)
    {
        sim_network_set_link(transitions[i]);
        ui_pages_set_topbar_status(transitions[i], true, true);
        advance(2100);
        ui_conn_popup_process_network();
        CHECK(overlay == lv_obj_get_child(lv_layer_top(), -1));
        CHECK(find_text(overlay, network_link_is_ethernet(transitions[i]) ? "Ethernet" : "Wi-Fi"));
        if (transitions[i] == NETWORK_ETH_DOWN || transitions[i] == NETWORK_ETH_WAIT_IP || transitions[i] == NETWORK_WIFI_DOWN)
        {
            CHECK(!find_text(overlay, "IP address: -") && !find_text(overlay, "Netmask: -") && !find_text(overlay, "Gateway: -"));
            CHECK(!find_text(overlay, "IP address: 198.51.100.20") && !find_text(overlay, "IP address: 192.168.4.1"));
            CHECK(!find_text(overlay, "Link: Not connected"));
        }
        if (transitions[i] == NETWORK_WIFI_STA)
        {
            CHECK(find_text(overlay, "BSSID: 02:00:00:00:00:09") && find_text(overlay, "Channel: 6"));
            CHECK(find_text(overlay, "PHY: 802.11n (HT20)") && find_text(overlay, "Gateway: 192.0.2.1"));
            CHECK(!find_text(overlay, "PHY: IP101 (RMII)"));
        }
        else if (transitions[i] == NETWORK_WIFI_AP)
        {
            CHECK(find_text(overlay, "Password: demo-only") && !find_text(overlay, "BSSID: 02:00:00:00:00:09"));
        }
        else if (transitions[i] == NETWORK_WIFI_DOWN)
        {
            CHECK(find_text(overlay, "Status: Not connected") && !find_text(overlay, "Password: demo-only"));
            CHECK(!find_text(overlay, "PHY: -") && !find_text(overlay, "MAC: -"));
        }
        else
        {
            CHECK(find_text(overlay, "PHY: IP101 (RMII)") && find_text(overlay, "MAC: 02:00:00:00:00:02"));
            CHECK((find_text(overlay, "Link: 100 Mbit/s (Full duplex)") != NULL) == (transitions[i] != NETWORK_ETH_DOWN));
            CHECK(!find_text(overlay, "Password: demo-only") && !find_text(overlay, "Gateway: 192.0.2.1"));
            CHECK(find_text(overlay, transitions[i] == NETWORK_ETH_DOWN      ? "Status: Not connected"
                                     : transitions[i] == NETWORK_ETH_WAIT_IP ? "Status: Link up, waiting for IP"
                                                                             : "Status: Connected"));
        }
        sim_popup_contract_check();
    }
    close_current();
    sim_network_set_link(NETWORK_WIFI_STA);
    ui_pages_set_topbar_status(NETWORK_WIFI_STA, true, true);
    lv_obj_send_event(lv_obj_get_parent(icon), LV_EVENT_CLICKED, NULL);
    ui_conn_popup_process_network();
    CHECK(find_text(lv_layer_top(), "Wi-Fi"));
    close_current();
    ui_conn_popup_show_network();
    close_current();
    ui_conn_popup_process_network();
    CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
    ui_conn_popup_show_network();
    ui_conn_popup_show_ha();
    ui_conn_popup_process_network();
    CHECK(find_text(lv_layer_top(), "Home Assistant") && !find_text(lv_layer_top(), "Wi-Fi"));
    close_current();
    CHECK(ui_i18n_init(saved_language) == ESP_OK);
}

static void settings_timeout_dialogs(void (*advance)(uint32_t))
{
    extern bool g_sim_mqtt;
    const bool mqtt = g_sim_mqtt, online = ha_client_is_connected();
    char language[APP_UI_LANGUAGE_MAX_LEN];
    snprintf(language, sizeof(language), "%s", ui_i18n_get_language());
    CHECK(ui_i18n_init("en") == ESP_OK);
    const char *broker = "building-one-floor-two-long-broker-name-for-testing."
                         "building-two-floor-one-long-broker-name-for-testing.invalid";
    char broker_row[160];
    snprintf(broker_row, sizeof(broker_row), "Broker: %s:1883", broker);
    const char *themes[] = {"dark_v2", "light"};
    for (int i = 0; i < 2; ++i) {
        CHECK(theme_palette_activate_by_id(themes[i]) == ESP_OK);
        ui_fonts_set_user_step(i * 2);
        for (int ha = 0; ha <= 1; ++ha) {
            const char *before = ha ? "Host: homeassistant.local:8123" : broker_row;
            const char *after = ha ? "Host: [::1]:8443" : "Broker: new.invalid:1883";
            sim_host_set_online(true);
            ui_conn_popup_set_api_status(true, true);
            g_sim_mqtt = true;
            sim_popup_settings(NULL, broker, false);
            if (ha) ui_conn_popup_show_ha();
            else ui_conn_popup_show_mqtt();
            CHECK(find_text(lv_layer_top(), before));
            sim_popup_contract_check();

            sim_popup_settings(NULL, NULL, true);
            sim_host_set_online(false);
            g_sim_mqtt = false;
            for (int tick = 0; tick < 2; ++tick) {
                advance(2100);
                CHECK(find_text(lv_layer_top(), before));
                CHECK(find_text(lv_layer_top(), "Status: Not connected"));
                sim_popup_contract_check();
            }
            sim_host_set_online(true);
            g_sim_mqtt = true;
            sim_popup_settings("wss://[::1]:8443/api/websocket", "new.invalid", false);
            advance(2100);
            CHECK(!find_text(lv_layer_top(), before) && find_text(lv_layer_top(), after));
            CHECK(find_text(lv_layer_top(), "Status: Connected"));
            sim_popup_contract_check();
            close_current();

            sim_popup_settings(NULL, NULL, true);
            if (ha) ui_conn_popup_show_ha();
            else ui_conn_popup_show_mqtt();
            CHECK(!find_text(lv_layer_top(), after));
            sim_popup_settings("wss://[::1]:8443/api/websocket", "new.invalid", false);
            advance(2100);
            CHECK(find_text(lv_layer_top(), after));
            sim_popup_settings("", "", false);
            advance(2100);
            CHECK(!find_text(lv_layer_top(), after));
            sim_popup_contract_check();
            close_current();
        }
    }
    sim_popup_settings(NULL, NULL, false);
    g_sim_mqtt = mqtt;
    sim_host_set_online(online);
    ui_conn_popup_set_api_status(online, online);
    CHECK(ui_i18n_init(language) == ESP_OK);
    puts("popup settings: MQTT and HA timeout, recovery and clearing passed");
}

static void reconnect_dialogs(void (*advance)(uint32_t))
{
    const bool online = ha_client_is_connected();
    char original_language[APP_UI_LANGUAGE_MAX_LEN];
    snprintf(original_language, sizeof(original_language), "%s", ui_i18n_get_language());
    const char *languages[] = {"en", "de"};
    const char *themes[] = {"dark_v2", "light"};
    for (size_t language = 0; language < 2; language++) {
        CHECK(ui_i18n_init(languages[language]) == ESP_OK);
        for (int step = 0; step <= 2; step += 2) {
            ui_fonts_set_user_step(step);
            for (size_t i = 0; i < 2; i++) {
                sim_host_set_online(false);
                ui_conn_popup_set_api_status(false, false);
                CHECK(theme_palette_activate_by_id(themes[i]) == ESP_OK);
                ha_auth_state_reset();
                const int denial = i == 0 ? 403 : 401;
                CHECK(ha_auth_state_report_http(denial, false, false));
                ui_conn_popup_show_ha();
                sim_popup_contract_check();
                char access[200];
                snprintf(access, sizeof(access), "%s: %s", ui_i18n_get("conn.access", "Access"),
                         ui_i18n_get(denial == 403 ? "conn.forbidden" : "conn.token_rejected", ""));
                CHECK(find_text(lv_layer_top(), access));
                lv_obj_t *label = find_text(lv_layer_top(), ui_i18n_get("conn.reconnect", "Reconnect"));
                CHECK(label != NULL);
                lv_obj_t *button = lv_obj_get_parent(label);
                lv_obj_t *body = lv_obj_get_parent(button);
                uint32_t children = lv_obj_get_child_count(body);
                if (step == 0 && lv_obj_get_height(lv_screen_active()) >= 720) CHECK(inside(button, body));
                CHECK(!lv_obj_has_state(button, LV_STATE_DISABLED));
                lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
                CHECK(lv_obj_has_state(button, LV_STATE_DISABLED));
                CHECK(ha_auth_state_blocked()); /* the UI never clears the guard itself */
                CHECK(ha_auth_state_take_retry());
                lv_obj_send_event(button, LV_EVENT_CLICKED, NULL);
                CHECK(!ha_auth_state_take_retry());
                ha_auth_state_begin_retry(); /* the HA task has stopped the old transport */
                CHECK(!ha_auth_state_blocked());
                sim_popup_contract_check();
                sim_host_set_online(true);
                ui_conn_popup_set_api_status(true, true);
                advance(2100);
                CHECK(!find_text(body, access) && lv_obj_get_child_count(body) + 1 == children);
                CHECK(lv_obj_has_state(button, LV_STATE_DISABLED));
                CHECK(strcmp(lv_label_get_text(label), ui_i18n_get("conn.reconnect", "Reconnect")) == 0);
                sim_popup_contract_check();
                close_current();
            }
        }
    }
    ha_auth_state_reset();
    sim_host_set_online(online);
    ui_conn_popup_set_api_status(online, online);
    CHECK(ui_i18n_init(original_language) == ESP_OK);
}

void sim_popup_contract_regression(void (*advance)(uint32_t))
{
    const ui_style_kind_t original = ui_style_get();
    const int original_step = ui_fonts_user_step();
    char original_theme[32]; snprintf(original_theme, sizeof(original_theme), "%s", theme_palette_active_id());
    const char *themes[] = {"classic_v1", "dark_v2", "light", "ocean", "contrast", "black"};
    const ui_style_kind_t styles[] = {UI_STYLE_FLAT, UI_STYLE_GLOW, UI_STYLE_GLASS, UI_STYLE_MATTE};
    const ui_popup_label_role_t roles[] = {UI_POPUP_LABEL_TITLE, UI_POPUP_LABEL_BODY, UI_POPUP_LABEL_CAPTION,
                                         UI_POPUP_LABEL_HINT, UI_POPUP_LABEL_VALUE};
    for (int step = 0; step <= 2; step += 2) {
        ui_fonts_set_user_step(step);
        for (size_t t = 0; t < 6; t++) {
            CHECK(theme_palette_activate_by_id(themes[t]) == ESP_OK);
            for (size_t s = 0; s < 4; s++) {
                ui_style_set(styles[s]);
                const uint32_t before = lv_obj_get_child_count(lv_layer_top());
                lv_obj_t *card = ui_popup_card_create(lv_layer_top());
                lv_obj_set_size(card, lv_obj_get_width(lv_layer_top()) - 32, lv_obj_get_height(lv_layer_top()) - 48);
                lv_obj_center(card); lv_obj_set_style_pad_all(card, 14, LV_PART_MAIN);
                int y = 0;
                for (size_t i = 0; i < 5; i++) {
                    lv_obj_t *text = ui_popup_label_create(card, "Forecast 24.5 kWh", roles[i]);
                    lv_obj_set_pos(text, 0, y);
                    y += lv_obj_get_style_text_font(text, LV_PART_MAIN)->line_height + 8;
                }
                lv_obj_t *fallback = lv_label_create(card); lv_label_set_text(fallback, "Unstyled legacy label");
                lv_obj_set_pos(fallback, 0, y);
                CHECK(lv_color_eq(lv_obj_get_style_text_color(fallback, LV_PART_MAIN), theme_default_color_text_primary()));
                CHECK(lv_obj_get_style_text_font(fallback, LV_PART_MAIN) == ui_font_role(UI_TEXT_LABEL));
                lv_obj_t *choice = lv_button_create(card);
                lv_obj_set_size(choice, 240, UI_POPUP_CLOSE_SIZE);
                lv_obj_set_pos(choice, 0, y + ui_font_role(UI_TEXT_LABEL)->line_height + 8);
                lv_obj_t *choice_text = ui_popup_label_create(choice, "Selected", UI_POPUP_LABEL_BODY);
                ui_style_action_button(choice, choice_text, UI_CONTROL_SELECTED, true);
                lv_obj_center(choice_text);
                lv_obj_t *close = ui_popup_close_button(card, lv_color_hex(APP_UI_COLOR_NAV_BTN_BG_IDLE), close_card, card);
                lv_obj_align(close, LV_ALIGN_TOP_RIGHT, 0, 0);
                sim_popup_contract_check();
                lv_obj_send_event(close, LV_EVENT_CLICKED, NULL);
                CHECK(lv_obj_get_child_count(lv_layer_top()) == before);
            }
        }
    }
    ui_fonts_set_user_step(original_step);
    CHECK(theme_palette_activate_by_id(original_theme) == ESP_OK); ui_style_set(original);
    void (*connections[])(void) = {ui_conn_popup_show_network, ui_conn_popup_show_ha, ui_conn_popup_show_mqtt};
    for (size_t i = 0; i < 3; i++) {
        connections[i](); sim_popup_contract_check();
        close_current();
    }
    additional_dialogs();
    network_dialog(advance);
    settings_timeout_dialogs(advance);
    reconnect_dialogs(advance);
    ui_fonts_set_user_step(original_step);
    CHECK(theme_palette_activate_by_id(original_theme) == ESP_OK); ui_style_set(original);
    CHECK(cards >= 55);
    printf("popup contract: %u checks, %u card inspections\n", checks, cards);
}
