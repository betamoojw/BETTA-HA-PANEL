/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Runtime settings snapshots, updates and backup sanitization.
 */
#include "api/api_routes.h"
#include "api/api_time_status.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_system.h"
#include "esp_timer.h"

#include "api/http_user_auth.h"
#include "app_config.h"
#include "app_events.h"
#include "bsp/display.h"
#include "device_capabilities.h"
#include "drivers/ambient_camera.h"
#include "drivers/audio_out.h"
#include "drivers/chime.h"
#include "drivers/display_init.h"
#include "drivers/display_orientation.h"
#include "ha/ha_auth_state.h"
#include "ha/ha_client.h"
#include "lwip/sockets.h"
#include "net/auto_update_task.h"
#include "net/mqtt_mgr.h"
#include "net/net_mgr.h"
#include "net/network_service.h"
#include "net/time_sync.h"
#include "net/update_check.h"
#include "net/wifi_csi.h"
#include "net/wifi_mgr.h"
#include "settings/admin_auth.h"
#include "settings/brightness_model.h"
#include "settings/device_identity.h"
#include "settings/i18n_store.h"
#include "settings/night_mode.h"
#include "settings/runtime_settings.h"
#include "settings/settings_restart.h"
#include "settings/settings_validate.h"
#include "ui/text_scale.h"
#include "ui/theme/ui_style_registry.h"
#include "ui/ui_memory.h"
#include "util/entity_id.h"
#include "util/reboot_log_esp.h"

static esp_timer_handle_t s_restart_timer = NULL;

static void set_json_headers(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

static esp_err_t send_json(httpd_req_t *req, cJSON *root)
{
    char *payload = root ? cJSON_PrintUnformatted(root) : NULL;
    cJSON_Delete(root);
    if (!payload)
    {
        /* Delivering an HTTP 500 does not mean the requested JSON was sent. */
        (void) httpd_resp_send_500(req);
        return ESP_ERR_NO_MEM;
    }
    set_json_headers(req);
    esp_err_t err = httpd_resp_sendstr(req, payload);
    cJSON_free(payload);
    return err;
}

static uint32_t management_destination(httpd_req_t *req)
{
    struct sockaddr_storage addr = {0};
    socklen_t size = sizeof(addr);
    if (getsockname(httpd_req_to_sockfd(req), (struct sockaddr *) &addr, &size) == 0)
    {
        if (addr.ss_family == AF_INET)
        {
            return ((struct sockaddr_in *) &addr)->sin_addr.s_addr;
        }
#if LWIP_IPV6
        if (addr.ss_family == AF_INET6)
        {
            const struct in6_addr *ip = &((struct sockaddr_in6 *) &addr)->sin6_addr;
            if (IN6_IS_ADDR_V4MAPPED(ip))
            {
                uint32_t v4;
                memcpy(&v4, ip->s6_addr + 12, sizeof(v4));
                return v4;
            }
        }
#endif
    }
    return 0;
}

static esp_err_t send_field_error(httpd_req_t *req, network_field_error_t error)
{
    cJSON *root = cJSON_CreateObject();
    if (!root || !cJSON_AddBoolToObject(root, "ok", false) || !cJSON_AddStringToObject(root, "error", error.code) ||
        !cJSON_AddStringToObject(root, "field", error.field) || !cJSON_AddStringToObject(root, "message", "Invalid network settings"))
    {
        cJSON_Delete(root);
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_status(req, "400 Bad Request");
    return send_json(req, root);
}

static esp_err_t send_json_error(httpd_req_t *req, const char *status, const char *message)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL)
    {
        return httpd_resp_send_500(req);
    }
    cJSON_AddBoolToObject(root, "ok", false);
    cJSON_AddStringToObject(root, "error", (message != NULL) ? message : "Invalid request");
    char *payload = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (payload == NULL)
    {
        return httpd_resp_send_500(req);
    }

    set_json_headers(req);
    if (status != NULL)
    {
        httpd_resp_set_status(req, status);
    }
    esp_err_t err = httpd_resp_sendstr(req, payload);
    cJSON_free(payload);
    return err;
}

static bool has_ws_scheme(const char *url)
{
    if (url == NULL || url[0] == '\0')
    {
        return true;
    }
    return strncmp(url, "ws://", 5) == 0 || strncmp(url, "wss://", 6) == 0;
}

static bool normalize_country_code(char *country_code, size_t country_code_len)
{
    if (country_code == NULL || country_code_len < APP_WIFI_COUNTRY_CODE_MAX_LEN)
    {
        return false;
    }
    if (country_code[0] == '\0')
    {
        strlcpy(country_code, APP_WIFI_COUNTRY_CODE, country_code_len);
        return true;
    }
    if (strlen(country_code) != 2)
    {
        return false;
    }
    if (!isalpha((unsigned char) country_code[0]) || !isalpha((unsigned char) country_code[1]))
    {
        return false;
    }

    country_code[0] = (char) toupper((unsigned char) country_code[0]);
    country_code[1] = (char) toupper((unsigned char) country_code[1]);
    country_code[2] = '\0';
    return true;
}

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9')
    {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f')
    {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F')
    {
        return 10 + (c - 'A');
    }
    return -1;
}

static bool normalize_bssid(char *bssid, size_t bssid_len)
{
    if (bssid == NULL || bssid_len < APP_WIFI_BSSID_MAX_LEN)
    {
        return false;
    }
    if (bssid[0] == '\0')
    {
        return true;
    }
    if (strlen(bssid) != 17U)
    {
        return false;
    }

    char sep = bssid[2];
    if (sep != ':' && sep != '-')
    {
        return false;
    }

    for (size_t i = 0; i < 6; i++)
    {
        size_t idx = i * 3;
        int hi = hex_nibble(bssid[idx]);
        int lo = hex_nibble(bssid[idx + 1]);
        if (hi < 0 || lo < 0)
        {
            return false;
        }
        bssid[idx] = (char) toupper((unsigned char) bssid[idx]);
        bssid[idx + 1] = (char) toupper((unsigned char) bssid[idx + 1]);
        if (i < 5)
        {
            if (bssid[idx + 2] != sep)
            {
                return false;
            }
            bssid[idx + 2] = ':';
        }
    }
    bssid[17] = '\0';
    return true;
}

static bool normalize_ui_language(char *language, size_t language_len)
{
    if (language == NULL || language_len == 0)
    {
        return false;
    }
    if (language[0] == '\0')
    {
        strlcpy(language, APP_UI_DEFAULT_LANGUAGE, language_len);
        return true;
    }

    char normalized[APP_UI_LANGUAGE_MAX_LEN] = {0};
    if (!i18n_store_normalize_language_code(language, normalized, sizeof(normalized)))
    {
        return false;
    }
    strlcpy(language, normalized, language_len);
    return true;
}

/* Brightness, night mode and the presence sensors take effect without a reboot
 * (PUT with "reboot": false, used by the editor's live sliders). */
/* Keep the existing bounded UI signature. Compare alarm subscriptions and the time zone separately. */
static void ui_settings_signature(const runtime_settings_t *s, char *out, size_t out_len)
{
    snprintf(out, out_len, "%s|%s|%s|%s|%s|%d|%s|%s|%d|%d", s->ui_language, s->ui_style, s->topbar_left_slots[0], s->topbar_left_slots[1],
             s->topbar_left_slots[2], s->topbar_weather_enabled ? 1 : 0, s->topbar_weather_entity_id, s->topbar_stock_entity_id,
             s->ui_text_step, s->ui_page_animations);
}

static void apply_hardware_settings_live(const runtime_settings_t *settings)
{
    display_orientation_configure(settings->hardware_auto_rotation, settings->hardware_rotation);
    chime_configure(settings->sound_enabled, settings->sound_volume, settings->sound_night_mute);
    /* The time zone is a single call. */
    (void) time_sync_set_timezone(settings->time_tz);
    display_configure_brightness(settings->hardware_active_brightness_percent, settings->hardware_dim_brightness_percent,
                                 settings->hardware_dim_timeout_seconds);
    night_mode_configure(settings->hardware_night_enabled, settings->hardware_night_start_min, settings->hardware_night_end_min,
                         settings->hardware_night_brightness_percent);
    ambient_camera_configure(settings->hardware_auto_brightness, settings->hardware_presence_wake, settings->hardware_presence_sensitivity,
                             settings->hardware_night_presence_wake);
    wifi_csi_configure(settings);
}

static void restart_timer_cb(void *arg)
{
    (void) arg;
    /* Avoid random panel colors during software reset. */
    (void) bsp_display_backlight_off();
    esp_restart();
}

static void schedule_restart(void)
{
    reboot_log_mark(REBOOT_CAUSE_SETTINGS);
    if (s_restart_timer == NULL)
    {
        const esp_timer_create_args_t timer_args = {
            .callback = &restart_timer_cb,
            .arg = NULL,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "settings_restart",
            .skip_unhandled_events = true,
        };
        if (esp_timer_create(&timer_args, &s_restart_timer) != ESP_OK)
        {
            esp_restart();
            return;
        }
    }

    if (esp_timer_is_active(s_restart_timer))
    {
        (void) esp_timer_stop(s_restart_timer);
    }
    if (esp_timer_start_once(s_restart_timer, 1500ULL * 1000ULL) != ESP_OK)
    {
        esp_restart();
    }
}

/** @brief Return stored settings rather than editable defaults; never return stored passwords or tokens.
 *
 * A clock-only request skips the settings load. Account policy filters the
 * full response before serialization.
 */
esp_err_t api_settings_get_handler(httpd_req_t *req)
{
    char query[48], flag[4];
    const bool admin = http_user_auth_current()->role == USER_ROLE_ADMIN;
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK)
    {
        if (httpd_query_key_value(query, "network_only", flag, sizeof(flag)) == ESP_OK && !strcmp(flag, "1"))
        {
            if (!admin)
            {
                return send_json_error(req, "403 Forbidden", "Administrator required");
            }
            cJSON *status = cJSON_CreateObject();
            if (!status || !network_service_add_status(status, management_destination(req)) ||
                !cJSON_AddBoolToObject(status, "wifi_csi_available", wifi_csi_available()) || !cJSON_AddBoolToObject(status, "ok", true))
            {
                cJSON_Delete(status);
                return httpd_resp_send_500(req);
            }
            return send_json(req, status);
        }
        if (httpd_query_key_value(query, "time_only", flag, sizeof(flag)) == ESP_OK && !strcmp(flag, "1"))
        {
            return api_time_status_get(req);
        }
    }
    runtime_settings_t *settings = ui_calloc_prefer_psram(1, sizeof(runtime_settings_t));
    if (settings == NULL)
    {
        return httpd_resp_send_500(req);
    }

    /* Not the defaults: an editor that saves what it was shown would overwrite the real settings. The editor
     * retries a failed read (settings.js, loadSettingsForBootstrap). */
    esp_err_t settings_err = runtime_settings_load(settings);
    if (settings_err != ESP_OK)
    {
        free(settings);
        return send_json_error(req, "500 Internal Server Error", "Stored settings could not be read");
    }

    cJSON *root = cJSON_CreateObject();
    cJSON *wifi = cJSON_CreateObject();
    cJSON *ha = cJSON_CreateObject();
    cJSON *mqtt = cJSON_CreateObject();
    cJSON *time_cfg = cJSON_CreateObject();
    cJSON *ui = cJSON_CreateObject();
    cJSON *topbar = cJSON_CreateObject();
    cJSON *topbar_left_slots = cJSON_CreateArray();
    cJSON *hardware = cJSON_CreateObject();
    if (root == NULL || wifi == NULL || ha == NULL || mqtt == NULL || time_cfg == NULL || ui == NULL || topbar == NULL ||
        topbar_left_slots == NULL || hardware == NULL)
    {
        cJSON_Delete(root);
        cJSON_Delete(wifi);
        cJSON_Delete(ha);
        cJSON_Delete(mqtt);
        cJSON_Delete(time_cfg);
        cJSON_Delete(ui);
        cJSON_Delete(topbar);
        cJSON_Delete(topbar_left_slots);
        cJSON_Delete(hardware);
        free(settings);
        return httpd_resp_send_500(req);
    }

    cJSON_AddStringToObject(wifi, "ssid", settings->wifi_ssid);
    cJSON_AddStringToObject(wifi, "country_code", settings->wifi_country_code);
    cJSON_AddStringToObject(wifi, "bssid", settings->wifi_bssid);
    cJSON_AddBoolToObject(wifi, "password_set", settings->wifi_password[0] != '\0');
    cJSON_AddBoolToObject(wifi, "configured", runtime_settings_has_wifi(settings));
    cJSON_AddBoolToObject(wifi, "connected", wifi_mgr_is_connected());
    cJSON_AddBoolToObject(wifi, "setup_ap_active", wifi_mgr_is_setup_ap_active());
    cJSON_AddBoolToObject(wifi, "provisioning_required", network_service_provisioning_required());
    cJSON_AddStringToObject(wifi, "setup_ap_ssid", wifi_mgr_get_setup_ap_ssid());
    wifi_mgr_sta_ap_info_t sta_ap = {0};
    if (wifi_mgr_get_sta_ap_info(&sta_ap) == ESP_OK)
    {
        char connected_bssid[APP_WIFI_BSSID_MAX_LEN] = {0};
        snprintf(connected_bssid,
                 sizeof(connected_bssid),
                 "%02X:%02X:%02X:%02X:%02X:%02X",
                 sta_ap.bssid[0],
                 sta_ap.bssid[1],
                 sta_ap.bssid[2],
                 sta_ap.bssid[3],
                 sta_ap.bssid[4],
                 sta_ap.bssid[5]);
        cJSON_AddNumberToObject(wifi, "rssi_dbm", (double) sta_ap.rssi);
        cJSON_AddStringToObject(wifi, "connected_bssid", connected_bssid);
        cJSON_AddNumberToObject(wifi, "connected_channel", (double) sta_ap.channel);
    }
    else
    {
        cJSON_AddNullToObject(wifi, "rssi_dbm");
        cJSON_AddNullToObject(wifi, "connected_bssid");
        cJSON_AddNullToObject(wifi, "connected_channel");
    }
    const device_capabilities_t caps = device_capabilities_get();
    /* Keep saved preferences available to backups even when the C6 lease expires. */
    const bool csi_available = admin && caps.wifi_csi && wifi_csi_available();
    cJSON_AddBoolToObject(wifi, "scan_supported", caps.wifi);
    cJSON_AddBoolToObject(wifi, "scan_available", wifi_mgr_scan_available());
    cJSON_AddItemToObject(root, "wifi", wifi);
    if (admin && (!network_settings_write(root, wifi, settings, caps.wifi, caps.ethernet, caps.wifi_ap) ||
                  (caps.wifi_csi && (!wifi_csi_settings_write(root, &settings->wifi_csi) ||
                                     !cJSON_AddBoolToObject(root, "wifi_csi_available", csi_available) ||
                                     (csi_available && !wifi_csi_add_status_json(root)))) ||
                  !network_service_add_status(root, management_destination(req))))
    {
        cJSON_Delete(root);
        cJSON_Delete(ha);
        cJSON_Delete(mqtt);
        cJSON_Delete(time_cfg);
        cJSON_Delete(ui);
        cJSON_Delete(topbar);
        cJSON_Delete(topbar_left_slots);
        cJSON_Delete(hardware);
        free(settings);
        return httpd_resp_send_500(req);
    }

    cJSON_AddStringToObject(ha, "ws_url", settings->ha_ws_url);
    cJSON_AddBoolToObject(ha, "access_token_set", settings->ha_access_token[0] != '\0');
    cJSON_AddBoolToObject(ha, "rest_enabled", settings->ha_rest_enabled);
    cJSON_AddBoolToObject(ha, "configured", runtime_settings_has_ha(settings));
    cJSON_AddBoolToObject(ha, "enabled", settings->ha_enabled);
    cJSON_AddNumberToObject(ha, "epoch", ha_client_epoch());
    cJSON_AddBoolToObject(ha, "setup_complete", settings->ha_setup_complete);
    cJSON_AddBoolToObject(ha, "connected", ha_client_is_connected());
    /* "ok", or why the panel stopped talking to Home Assistant (ha_auth_state.h). */
    cJSON_AddStringToObject(ha, "auth", ha_auth_state_name());
    cJSON_AddItemToObject(root, "ha", ha);

    cJSON_AddBoolToObject(mqtt, "enabled", settings->mqtt_enabled);
    cJSON_AddStringToObject(mqtt, "broker_host", settings->mqtt_broker_host);
    cJSON_AddNumberToObject(mqtt, "broker_port", settings->mqtt_broker_port);
    cJSON_AddBoolToObject(mqtt, "tls_enabled", settings->mqtt_tls_enabled);
    cJSON_AddStringToObject(mqtt, "username", settings->mqtt_username);
    cJSON_AddStringToObject(mqtt, "topic_prefix", settings->mqtt_topic_prefix);
    cJSON_AddStringToObject(mqtt, "device_name", settings->mqtt_device_name);
    cJSON_AddBoolToObject(mqtt, "password_set", settings->mqtt_password[0] != '\0');
    cJSON_AddBoolToObject(mqtt, "configured", runtime_settings_has_mqtt(settings));
    cJSON_AddBoolToObject(mqtt, "connected", mqtt_mgr_is_connected());
    const char *command_topic = mqtt_mgr_get_command_topic();
    if (command_topic != NULL && command_topic[0] != '\0')
    {
        cJSON_AddStringToObject(mqtt, "command_topic", command_topic);
    }
    cJSON_AddItemToObject(root, "mqtt", mqtt);
    {
        /* Device identity: the room the panel stands in and the id derived from it. */
        cJSON *device = cJSON_CreateObject();
        char id[40] = {0};
        char name[64] = {0};
        device_identity_set_room(settings->device_room);
        device_identity_effective_id(id, sizeof(id));
        device_identity_display_name(name, sizeof(name));
        cJSON_AddStringToObject(device, "room", settings->device_room);
        cJSON_AddStringToObject(device, "id", id);
        cJSON_AddStringToObject(device, "name", name);
        cJSON_AddItemToObject(root, "device", device);
    }
    {
        cJSON *security = cJSON_CreateObject();
        cJSON_AddBoolToObject(security, "password_set", user_auth_state() != USER_AUTH_OPEN);
        cJSON_AddStringToObject(security, "user", ADMIN_AUTH_USER);
        cJSON_AddItemToObject(root, "security", security);
    }

    cJSON_AddStringToObject(time_cfg, "ntp_server", settings->ntp_server);
    cJSON_AddStringToObject(time_cfg, "timezone", settings->time_tz);
    api_time_status_add(time_cfg);
    cJSON *zones = cJSON_AddArrayToObject(time_cfg, "timezones");
    for (size_t i = 0; zones && time_sync_tz_name(i); ++i)
    {
        cJSON_AddItemToArray(zones, cJSON_CreateString(time_sync_tz_name(i)));
    }
    cJSON_AddItemToObject(root, "time", time_cfg);

    cJSON_AddStringToObject(ui, "language", settings->ui_language);
    cJSON_AddStringToObject(ui, "style", settings->ui_style);
    cJSON_AddBoolToObject(ui, "page_animations", settings->ui_page_animations);
    cJSON_AddNumberToObject(ui, "text_step", settings->ui_text_step);
    cJSON_AddItemToObject(root, "ui", ui);

    for (size_t i = 0; i < APP_TOPBAR_LEFT_SLOTS; i++)
    {
        cJSON *item = cJSON_CreateString(settings->topbar_left_slots[i]);
        if (item == NULL)
        {
            cJSON_Delete(root);
            cJSON_Delete(topbar);
            cJSON_Delete(topbar_left_slots);
            cJSON_Delete(hardware);
            free(settings);
            return httpd_resp_send_500(req);
        }
        cJSON_AddItemToArray(topbar_left_slots, item);
    }
    cJSON_AddItemToObject(topbar, "left_slots", topbar_left_slots);
    cJSON_AddStringToObject(topbar, "weather_entity_id", settings->topbar_weather_entity_id);
    cJSON_AddStringToObject(topbar, "stock_entity_id", settings->topbar_stock_entity_id);
    cJSON_AddBoolToObject(topbar, "sonos_alarm_visible", settings->topbar_sonos_alarm_visible);
    cJSON_AddBoolToObject(topbar, "sonos_alarm_wake", settings->topbar_sonos_alarm_wake);
    cJSON_AddStringToObject(topbar, "sonos_alarm_entity", settings->topbar_sonos_alarm_entity);
    cJSON_AddStringToObject(topbar, "sonos_alarm_player", settings->topbar_sonos_alarm_player);
    cJSON_AddItemToObject(root, "topbar", topbar);

    cJSON_AddNumberToObject(hardware, "active_brightness", settings->hardware_active_brightness_percent);
    cJSON_AddNumberToObject(hardware, "dim_brightness", settings->hardware_dim_brightness_percent);
    cJSON_AddNumberToObject(hardware, "dim_timeout_seconds", settings->hardware_dim_timeout_seconds);
    cJSON_AddStringToObject(hardware, "saver_mode", settings->hardware_saver_mode);
    display_clock_write(hardware, &settings->display_clock);
    cJSON_AddNumberToObject(hardware, "saver_timeout_minutes", settings->hardware_saver_timeout_minutes);
    cJSON_AddNumberToObject(hardware, "saver_weather_minutes", settings->hardware_saver_weather_minutes);
    cJSON_AddNumberToObject(hardware, "saver_pages_minutes", settings->hardware_saver_pages_minutes);
    cJSON_AddNumberToObject(hardware, "saver_page_interval_minutes", settings->hardware_saver_page_interval_minutes);
    cJSON_AddBoolToObject(hardware, "saver_page_wake_home", settings->hardware_saver_page_wake_home);
    cJSON_AddNumberToObject(hardware, "saver_weather_brightness_percent", settings->hardware_saver_weather_brightness_percent);
    cJSON_AddBoolToObject(hardware, "saver_pixel_refresh", settings->hardware_saver_pixel_refresh);
    cJSON_AddStringToObject(hardware, "saver_weather_entity_id", settings->hardware_saver_weather_entity_id);
    cJSON_AddBoolToObject(hardware, "sound_supported", audio_out_available());
    cJSON_AddBoolToObject(hardware, "sound_enabled", settings->sound_enabled);
    cJSON_AddNumberToObject(hardware, "sound_volume", settings->sound_volume);
    cJSON_AddBoolToObject(hardware, "sound_night_mute", settings->sound_night_mute);
    cJSON_AddBoolToObject(hardware, "night_enabled", settings->hardware_night_enabled);
    cJSON_AddNumberToObject(hardware, "night_brightness_percent", settings->hardware_night_brightness_percent);
    cJSON_AddBoolToObject(hardware, "auto_brightness", settings->hardware_auto_brightness);
    cJSON_AddBoolToObject(hardware, "rotation_supported", display_orientation_supported());
    cJSON_AddBoolToObject(hardware, "auto_rotation_supported", display_orientation_auto_supported());
    cJSON_AddNumberToObject(hardware, "rotation", settings->hardware_rotation);
    cJSON_AddBoolToObject(hardware, "auto_rotation", settings->hardware_auto_rotation);
    cJSON_AddBoolToObject(hardware, "presence_wake", settings->hardware_presence_wake);
    cJSON_AddNumberToObject(hardware, "presence_sensitivity", settings->hardware_presence_sensitivity);
    cJSON_AddBoolToObject(hardware, "night_presence_wake", settings->hardware_night_presence_wake);
    {
        char hhmm[8];
        runtime_settings_format_hhmm(settings->hardware_night_start_min, hhmm, sizeof(hhmm));
        cJSON_AddStringToObject(hardware, "night_start", hhmm);
        runtime_settings_format_hhmm(settings->hardware_night_end_min, hhmm, sizeof(hhmm));
        cJSON_AddStringToObject(hardware, "night_end", hhmm);
    }
    cJSON_AddItemToObject(root, "hardware", hardware);
    {
        cJSON *ota = cJSON_AddObjectToObject(root, "ota");
        cJSON_AddBoolToObject(ota, "update_check", settings->ota_update_check);
        cJSON_AddBoolToObject(ota, "include_prereleases", settings->ota_include_prereleases);
        cJSON_AddBoolToObject(ota, "auto_install", settings->ota_auto_install);
    }

    cJSON_AddBoolToObject(root, "ok", true);

    http_user_auth_filter_settings(root);
    char *payload = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    free(settings);
    if (payload == NULL)
    {
        return httpd_resp_send_500(req);
    }

    set_json_headers(req);
    esp_err_t err = httpd_resp_sendstr(req, payload);
    cJSON_free(payload);
    return err;
}

static bool update_string_setting(cJSON *obj, const char *key, char *dst, size_t dst_len, bool *out_invalid_type, bool *out_too_long)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (item == NULL)
    {
        return false;
    }

    if (cJSON_IsString(item) && item->valuestring != NULL)
    {
        if (strlen(item->valuestring) >= dst_len)
        {
            if (out_too_long != NULL)
            {
                *out_too_long = true;
            }
            return false;
        }
        strlcpy(dst, item->valuestring, dst_len);
        return true;
    }
    if (cJSON_IsNull(item))
    {
        dst[0] = '\0';
        return true;
    }

    if (out_invalid_type != NULL)
    {
        *out_invalid_type = true;
    }
    return false;
}

static bool update_bool_setting(cJSON *obj, const char *key, bool *dst, bool *out_invalid_type)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (item == NULL)
    {
        return false;
    }

    if (cJSON_IsBool(item))
    {
        *dst = cJSON_IsTrue(item);
        return true;
    }

    if (out_invalid_type != NULL)
    {
        *out_invalid_type = true;
    }
    return false;
}

static bool update_int_setting(cJSON *obj,
                               const char *key,
                               int *dst,
                               int min_value,
                               int max_value,
                               bool *out_invalid_type,
                               bool *out_out_of_range)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (item == NULL)
    {
        return false;
    }

    if (cJSON_IsNumber(item))
    {
        if (item->valuedouble != floor(item->valuedouble))
        {
            if (out_invalid_type != NULL)
            {
                *out_invalid_type = true; /* 50.7 is not a whole number: reject instead of truncating */
            }
            return false;
        }
        int value = item->valueint;
        if (value < min_value || value > max_value)
        {
            if (out_out_of_range != NULL)
            {
                *out_out_of_range = true;
            }
            return false;
        }
        *dst = value;
        return true;
    }

    if (out_invalid_type != NULL)
    {
        *out_invalid_type = true;
    }
    return false;
}

static bool topbar_slot_is_valid(const char *slot)
{
    return slot != NULL && (strcmp(slot, "") == 0 || strcmp(slot, "none") == 0 || strcmp(slot, "date") == 0 ||
                            strcmp(slot, "weather") == 0 || strcmp(slot, "stock") == 0);
}

static bool topbar_has_slot(const runtime_settings_t *settings, const char *slot)
{
    if (settings == NULL || slot == NULL)
    {
        return false;
    }
    for (size_t i = 0; i < APP_TOPBAR_LEFT_SLOTS; i++)
    {
        if (strcmp(settings->topbar_left_slots[i], slot) == 0)
        {
            return true;
        }
    }
    return false;
}

/** @brief Validate a partial update against the stored settings before saving.
 *
 * Keep omitted credentials attached to their configured destinations. Apply
 * eligible changes live after saving, or schedule a restart when required.
 */
static esp_err_t commit_settings(const runtime_settings_t *settings, uint32_t revision, bool reboot, bool toggle_only,
                                 const char *admin_password)
{
    const runtime_settings_t *before = &settings[1];
    /* Prepare the worker while still disabled; storage failure must not change HA intent. */
    if (!reboot && settings->ha_enabled && !ha_client_enabled() && runtime_settings_has_ha(settings))
    {
        const ha_client_config_t cfg = {.ws_url = settings->ha_ws_url,
                                        .access_token = settings->ha_access_token,
                                        .rest_enabled = settings->ha_rest_enabled};
        if (ha_client_start(&cfg) != ESP_OK)
        {
            return ESP_ERR_NOT_FINISHED;
        }
    }
    esp_err_t err = runtime_settings_save_revision(settings, revision);
    if (err != ESP_OK)
    {
        return err;
    }
    if (strcmp(before->mdns_hostname, settings->mdns_hostname))
    {
        network_service_set_mdns(settings->mdns_hostname);
    }
    if (!reboot || !settings->ha_enabled)
    {
        ha_client_set_enabled(settings->ha_enabled);
    }
    if (admin_password)
    {
        err = admin_auth_set_password(admin_password);
        user_auth_revoke_all();
        if (err != ESP_OK)
        {
            return err;
        }
    }
    if (!reboot && !toggle_only)
    {
        apply_hardware_settings_live(settings);
        update_check_configure(settings->ota_update_check, settings->ota_include_prereleases);
        auto_update_task_configure(settings->ota_auto_install);
        bool saver_source_changed = strcmp(before->hardware_saver_mode, settings->hardware_saver_mode) != 0 ||
                                    strcmp(before->hardware_saver_weather_entity_id, settings->hardware_saver_weather_entity_id) != 0;
        bool saver_changed = saver_source_changed || !display_clock_equal(&before->display_clock, &settings->display_clock) ||
                             before->hardware_saver_timeout_minutes != settings->hardware_saver_timeout_minutes ||
                             before->hardware_saver_weather_minutes != settings->hardware_saver_weather_minutes ||
                             before->hardware_saver_pages_minutes != settings->hardware_saver_pages_minutes ||
                             before->hardware_saver_page_interval_minutes != settings->hardware_saver_page_interval_minutes ||
                             before->hardware_saver_weather_brightness_percent != settings->hardware_saver_weather_brightness_percent ||
                             (before->hardware_dim_brightness_percent != settings->hardware_dim_brightness_percent &&
                              (strcmp(before->hardware_saver_mode, "pages") == 0 || strcmp(settings->hardware_saver_mode, "pages") == 0)) ||
                             before->hardware_saver_page_wake_home != settings->hardware_saver_page_wake_home ||
                             before->hardware_saver_pixel_refresh != settings->hardware_saver_pixel_refresh;
        if (saver_changed)
        {
            app_event_t protection_event = {.type = EV_DISPLAY_PROTECTION_UPDATED};
            (void) app_events_publish(&protection_event, pdMS_TO_TICKS(20));
        }
        const bool alarm_subscription_changed = settings->topbar_sonos_alarm_visible != before->topbar_sonos_alarm_visible ||
                                                strcmp(settings->topbar_sonos_alarm_entity, before->topbar_sonos_alarm_entity) != 0 ||
                                                strcmp(settings->topbar_sonos_alarm_player, before->topbar_sonos_alarm_player) != 0;
        if (saver_source_changed || alarm_subscription_changed)
        {
            (void) ha_client_notify_layout_updated();
        }
        char before_signature[512], after_signature[512];
        ui_settings_signature(before, before_signature, sizeof(before_signature));
        ui_settings_signature(settings, after_signature, sizeof(after_signature));
        if (alarm_subscription_changed || settings->topbar_sonos_alarm_wake != before->topbar_sonos_alarm_wake ||
            strcmp(before_signature, after_signature) != 0 || strcmp(settings->time_tz, before->time_tz) != 0)
        {
            app_event_t event = {.type = EV_LAYOUT_UPDATED};
            (void) app_events_publish(&event, pdMS_TO_TICKS(20));
        }
    }
    return ESP_OK;
}

static esp_err_t send_commit_result(httpd_req_t *req, esp_err_t err, bool reboot, bool timezone_requested, bool network_confirmed)
{
    if (err == ESP_ERR_NOT_FINISHED)
    {
        return send_json_error(req, "503 Service Unavailable", "Could not start Home Assistant");
    }
    if (err == ESP_ERR_INVALID_STATE)
    {
        return send_json_error(req, "409 Conflict", "Saved settings changed; reload and try again");
    }
    if (err != ESP_OK)
    {
        return send_json_error(req, "500 Internal Server Error", "Could not save settings");
    }
    cJSON *resp = cJSON_CreateObject();
    if (!resp || !cJSON_AddBoolToObject(resp, "ok", true) || !cJSON_AddBoolToObject(resp, "rebooting", reboot) ||
        (network_confirmed && !network_service_add_trial(resp, "network_apply", 0)))
    {
        cJSON_Delete(resp);
        return httpd_resp_send_500(req);
    }
    if (!reboot)
    {
        api_ha_status_add(resp);
        if (timezone_requested)
        {
            api_time_status_add(resp);
        }
    }
    esp_err_t sent = send_json(req, resp);
    if (sent == ESP_OK && reboot)
    {
        schedule_restart();
    }
    return sent;
}

/** Require an uplink on the destination board. Neither AP policy is an uplink. */
static network_field_error_t network_management_error(const runtime_settings_t *settings, const device_capabilities_t *caps)
{
    const bool station = caps->wifi && settings->wifi_ipv4.enabled;
    if ((caps->ethernet && settings->ethernet_ipv4.enabled) ||
        (station && runtime_settings_has_wifi(settings) && settings->wifi_ssid[strspn(settings->wifi_ssid, " \t\r\n\v\f")]))
    {
        return (network_field_error_t) {0};
    }
    const char *field = station ? "wifi.ssid" : caps->ethernet ? "ethernet.ipv4.enabled" : "wifi.ipv4.enabled";
    return (network_field_error_t) {field, "no_management_path"};
}

static esp_err_t send_network_trial_reply(httpd_req_t *req, uint32_t response_id)
{
    cJSON *resp = cJSON_CreateObject();
    if (!resp || !cJSON_AddBoolToObject(resp, "ok", true) || !cJSON_AddBoolToObject(resp, "rebooting", false) ||
        !network_service_add_trial(resp, "network_apply", 0))
    {
        cJSON_Delete(resp);
        resp = NULL;
    }
    esp_err_t sent = send_json(req, resp);
    network_service_release(response_id, sent == ESP_OK);
    return sent;
}

static esp_err_t handle_network_control(httpd_req_t *req, cJSON *root, const cJSON *confirm, const cJSON *cancel)
{
    const bool valid = cJSON_GetArraySize(root) == 1 && cJSON_IsTrue(confirm ? confirm : cancel);
    const bool commit = confirm != NULL;
    cJSON_Delete(root);
    if (!valid)
    {
        return send_json_error(req, "400 Bad Request", "Send network_confirm or network_cancel as true by itself");
    }
    if (!commit)
    {
        uint32_t response_id;
        if (!network_service_cancel(&response_id))
        {
            return send_json_error(req, "409 Conflict", "No network settings trial is active");
        }
        return send_network_trial_reply(req, response_id);
    }
    network_trial_t trial;
    if (!network_service_confirm(management_destination(req), &trial))
    {
        return send_json_error(req, "409 Conflict", "Connect to a ready management address before confirming");
    }
    esp_err_t err = commit_settings(trial.settings, trial.revision, trial.reboot, false, NULL);
    network_service_finish(err);
    return send_commit_result(req, err, trial.reboot, trial.timezone_requested, true);
}

esp_err_t api_settings_put_handler(httpd_req_t *req)
{
    if (req->content_len <= 0 || req->content_len > APP_SETTINGS_MAX_REQUEST_LEN)
    {
        return send_json_error(req, "400 Bad Request", "Invalid payload size");
    }

    char *buf = ui_calloc_prefer_psram((size_t) req->content_len + 1U, sizeof(char));
    if (buf == NULL)
    {
        return httpd_resp_send_500(req);
    }

    int received = 0;
    while (received < req->content_len)
    {
        int r = httpd_req_recv(req, buf + received, req->content_len - received);
        if (r <= 0)
        {
            free(buf);
            return send_json_error(req, "400 Bad Request", "Failed to read request body");
        }
        received += r;
    }

    cJSON *root = network_settings_json_text(buf, (size_t) req->content_len)
                      ? cJSON_ParseWithLengthOpts(buf, (size_t) req->content_len + 1U, NULL, true)
                      : NULL;
    free(buf);
    if (!cJSON_IsObject(root))
    {
        cJSON_Delete(root);
        return send_json_error(req, "400 Bad Request", "Invalid JSON");
    }
    const cJSON *confirm = cJSON_GetObjectItemCaseSensitive(root, "network_confirm");
    const cJSON *cancel = cJSON_GetObjectItemCaseSensitive(root, "network_cancel");
    if (confirm || cancel)
    {
        return handle_network_control(req, root, confirm, cancel);
    }
    if (network_service_busy())
    {
        cJSON_Delete(root);
        return send_json_error(req, "409 Conflict", "A network settings trial is active");
    }
    const cJSON *skip = cJSON_GetObjectItemCaseSensitive(root, "skip_ha_setup");
    if (skip != NULL)
    {
        /* Skip is a standalone choice. Keep stored credentials and all unrelated settings. */
        bool valid = cJSON_IsTrue(skip) && cJSON_GetArraySize(root) == 1;
        cJSON_Delete(root);
        if (!valid)
            return send_json_error(req, "400 Bad Request", "Send skip_ha_setup: true by itself");
        if (runtime_settings_skip_ha_setup() != ESP_OK)
        {
            return send_json_error(req, "500 Internal Server Error", "Could not save the setup choice");
        }
        ha_client_set_enabled(false);
        set_json_headers(req);
        return httpd_resp_sendstr(req, "{\"ok\":true,\"rebooting\":false}");
    }

    if (cJSON_HasObjectItem(root, "security") && user_auth_migrated())
    {
        cJSON_Delete(root);
        return send_json_error(req, "409 Conflict", "Manage credentials through Users");
    }

    /* settings[1] keeps the stored values for "reboot": "auto"; one allocation, so every
     * free(settings) below releases both. */
    runtime_settings_t *settings = ui_calloc_prefer_psram(2, sizeof(runtime_settings_t));
    if (settings == NULL)
    {
        cJSON_Delete(root);
        return httpd_resp_send_500(req);
    }

    /* A failed read must not turn into a save of defaults plus this request: that would overwrite the stored
     * Wi-Fi, Home Assistant and MQTT settings and erase their secrets. Boot already rewrites a missing or
     * corrupt file (runtime_settings_init), so only a transient error (storage, memory) reaches this point. */
    uint32_t revision = 0;
    esp_err_t load_err = runtime_settings_load_revision(settings, &revision);
    if (load_err != ESP_OK)
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "500 Internal Server Error", "Stored settings could not be read; nothing was changed");
    }
    settings[1] = settings[0];
    /* What is stored now: a changed address must not receive the stored secret (see the check below). */
    char old_ws_url[sizeof(settings->ha_ws_url)];
    char old_mqtt_host[sizeof(settings->mqtt_broker_host)];
    strlcpy(old_ws_url, settings->ha_ws_url, sizeof(old_ws_url));
    strlcpy(old_mqtt_host, settings->mqtt_broker_host, sizeof(old_mqtt_host));
    const bool had_ha_token = settings->ha_access_token[0] != '\0';
    const bool had_mqtt_password = settings->mqtt_password[0] != '\0';

    cJSON *wifi = cJSON_GetObjectItemCaseSensitive(root, "wifi");
    cJSON *ha = cJSON_GetObjectItemCaseSensitive(root, "ha");
    cJSON *mqtt = cJSON_GetObjectItemCaseSensitive(root, "mqtt");
    cJSON *time_cfg = cJSON_GetObjectItemCaseSensitive(root, "time");
    bool timezone_requested = cJSON_IsString(cJSON_GetObjectItemCaseSensitive(time_cfg, "timezone"));
    cJSON *ui = cJSON_GetObjectItemCaseSensitive(root, "ui");
    cJSON *topbar = cJSON_GetObjectItemCaseSensitive(root, "topbar");
    cJSON *hardware = cJSON_GetObjectItemCaseSensitive(root, "hardware");
    cJSON *security_cfg = cJSON_GetObjectItemCaseSensitive(root, "security");
    cJSON *ota = cJSON_GetObjectItemCaseSensitive(root, "ota");
    if (!wifi_csi_settings_parse(cJSON_GetObjectItemCaseSensitive(root, "wifi_csi"), &settings->wifi_csi))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request",
                               "wifi_csi expects boolean enabled and night_wake, integer sensitivity 1-10 and hold_seconds 5-300");
    }
    if (ota != NULL && !cJSON_IsObject(ota))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "ota must be an object");
    }
    if (wifi != NULL && !cJSON_IsObject(wifi))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "wifi must be an object");
    }
    if (ha != NULL && !cJSON_IsObject(ha))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "ha must be an object");
    }
    if (mqtt != NULL && !cJSON_IsObject(mqtt))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "mqtt must be an object");
    }
    if (time_cfg != NULL && !cJSON_IsObject(time_cfg))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "time must be an object");
    }
    if (ui != NULL && !cJSON_IsObject(ui))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "ui must be an object");
    }
    if (topbar != NULL && !cJSON_IsObject(topbar))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "topbar must be an object");
    }
    if (hardware != NULL && !cJSON_IsObject(hardware))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "hardware must be an object");
    }
    if (security_cfg != NULL && !cJSON_IsObject(security_cfg))
    {
        cJSON_Delete(root);
        free(settings);
        return send_json_error(req, "400 Bad Request", "security must be an object");
    }

    const device_capabilities_t caps = device_capabilities_get();
    const cJSON *wired = cJSON_GetObjectItemCaseSensitive(root, "ethernet");
    network_field_error_t field_error = {0};
    if ((wifi && !caps.wifi) || (wired && !caps.ethernet) || (cJSON_HasObjectItem(wifi, "ap") && !caps.wifi_ap))
    {
        field_error = (network_field_error_t) {wifi && !caps.wifi        ? "wifi"
                                               : wired && !caps.ethernet ? "ethernet.ipv4"
                                                                         : "wifi.ap",
                                               "unsupported"};
    }
    else
    {
        field_error = network_settings_read(root, settings, false, NULL);
    }
    if (field_error.code)
    {
        cJSON_Delete(root);
        free(settings);
        return send_field_error(req, field_error);
    }

    bool invalid_type = false;
    bool too_long = false;
    bool out_of_range = false;
    bool change_admin_password = false;
    char admin_password[ADMIN_AUTH_MAX_LEN + 1] = {0};
    if (cJSON_IsObject(wifi))
    {
        const struct
        {
            const char *key, *path;
            char *value;
            size_t capacity;
        } fields[] = {
            {"ssid", "wifi.ssid", settings->wifi_ssid, sizeof(settings->wifi_ssid)},
            {"password", "wifi.password", settings->wifi_password, sizeof(settings->wifi_password)},
            {"country_code", "wifi.country_code", settings->wifi_country_code, sizeof(settings->wifi_country_code)},
            {"bssid", "wifi.bssid", settings->wifi_bssid, sizeof(settings->wifi_bssid)},
        };

        for (size_t i = 0; i < sizeof(fields) / sizeof(*fields); ++i)
        {
            (void) update_string_setting(wifi, fields[i].key, fields[i].value, fields[i].capacity, &invalid_type, &too_long);
            if (invalid_type || too_long)
            {
                const network_field_error_t err = {fields[i].path, invalid_type ? "invalid_type" : "too_long"};
                cJSON_Delete(root);
                free(settings);
                return send_field_error(req, err);
            }
        }
    }
    if (cJSON_IsObject(ha))
    {
        if (update_bool_setting(ha, "enabled", &settings->ha_enabled, &invalid_type))
        {
            settings->ha_setup_complete = true;
        }
        (void) update_string_setting(ha, "ws_url", settings->ha_ws_url, sizeof(settings->ha_ws_url), &invalid_type, &too_long);
        (void) update_string_setting(ha, "access_token", settings->ha_access_token, sizeof(settings->ha_access_token), &invalid_type,
                                     &too_long);
        (void) update_bool_setting(ha, "rest_enabled", &settings->ha_rest_enabled, &invalid_type);
    }
    if (cJSON_IsObject(mqtt))
    {
        (void) update_bool_setting(mqtt, "enabled", &settings->mqtt_enabled, &invalid_type);
        (void) update_string_setting(mqtt, "broker_host", settings->mqtt_broker_host, sizeof(settings->mqtt_broker_host), &invalid_type,
                                     &too_long);
        (void) update_int_setting(mqtt, "broker_port", &settings->mqtt_broker_port, 1, 65535, &invalid_type, &out_of_range);
        (void) update_bool_setting(mqtt, "tls_enabled", &settings->mqtt_tls_enabled, &invalid_type);
        (void) update_string_setting(mqtt, "username", settings->mqtt_username, sizeof(settings->mqtt_username), &invalid_type, &too_long);
        (void) update_string_setting(mqtt, "password", settings->mqtt_password, sizeof(settings->mqtt_password), &invalid_type, &too_long);
        (void) update_string_setting(mqtt, "topic_prefix", settings->mqtt_topic_prefix, sizeof(settings->mqtt_topic_prefix), &invalid_type,
                                     &too_long);
        (void) update_string_setting(mqtt, "device_name", settings->mqtt_device_name, sizeof(settings->mqtt_device_name), &invalid_type,
                                     &too_long);
    }
    cJSON *device_cfg = cJSON_GetObjectItemCaseSensitive(root, "device");
    if (cJSON_IsObject(device_cfg))
    {
        (void) update_string_setting(device_cfg, "room", settings->device_room, sizeof(settings->device_room), &invalid_type, &too_long);
    }
    if (cJSON_IsObject(security_cfg))
    {
        cJSON *pw = cJSON_GetObjectItemCaseSensitive(security_cfg, "admin_password");
        if (cJSON_IsString(pw) && pw->valuestring != NULL)
        {
            const size_t n = strlen(pw->valuestring);
            if (n != 0 && (n < ADMIN_AUTH_MIN_LEN || n > ADMIN_AUTH_MAX_LEN))
            {
                too_long = true;
            }
            else
            {
                strlcpy(admin_password, pw->valuestring, sizeof(admin_password));
                change_admin_password = true;
            }
        }
        else if (pw != NULL)
        {
            invalid_type = true;
        }
    }
    if (cJSON_IsObject(time_cfg))
    {
        (void) update_string_setting(time_cfg, "ntp_server", settings->ntp_server, sizeof(settings->ntp_server), &invalid_type, &too_long);
        (void) update_string_setting(time_cfg, "timezone", settings->time_tz, sizeof(settings->time_tz), &invalid_type, &too_long);
    }
    if (cJSON_IsObject(ui))
    {
        (void) update_string_setting(ui, "language", settings->ui_language, sizeof(settings->ui_language), &invalid_type, &too_long);
        (void) update_int_setting(ui, "text_step", &settings->ui_text_step, 0, TEXT_USER_STEP_MAX, &invalid_type, &out_of_range);
        (void) update_bool_setting(ui, "page_animations", &settings->ui_page_animations, &invalid_type);
        cJSON *style_item = cJSON_GetObjectItemCaseSensitive(ui, "style");
        if (style_item != NULL)
        {
            ui_style_kind_t style_kind;
            if (cJSON_IsString(style_item) && ui_style_lookup(style_item->valuestring, &style_kind))
            {
                strlcpy(settings->ui_style, ui_style_name(style_kind), sizeof(settings->ui_style));
            }
            else
            {
                invalid_type = true;
            }
        }
    }
    if (cJSON_IsObject(topbar))
    {
        cJSON *left_slots = cJSON_GetObjectItemCaseSensitive(topbar, "left_slots");
        if (left_slots != NULL && !cJSON_IsArray(left_slots))
        {
            invalid_type = true;
        }
        else if (cJSON_IsArray(left_slots))
        {
            for (size_t i = 0; i < APP_TOPBAR_LEFT_SLOTS; i++)
            {
                cJSON *item = cJSON_GetArrayItem(left_slots, (int) i);
                if (item == NULL || cJSON_IsNull(item))
                {
                    settings->topbar_left_slots[i][0] = '\0';
                    continue;
                }
                if (!cJSON_IsString(item) || item->valuestring == NULL)
                {
                    invalid_type = true;
                    continue;
                }
                if (strlen(item->valuestring) >= sizeof(settings->topbar_left_slots[i]))
                {
                    too_long = true;
                    continue;
                }
                if (!topbar_slot_is_valid(item->valuestring))
                {
                    invalid_type = true;
                    continue;
                }
                strlcpy(settings->topbar_left_slots[i], item->valuestring, sizeof(settings->topbar_left_slots[i]));
            }
        }
        (void) update_string_setting(topbar, "weather_entity_id", settings->topbar_weather_entity_id,
                                     sizeof(settings->topbar_weather_entity_id), &invalid_type, &too_long);
        (void) update_string_setting(topbar, "stock_entity_id", settings->topbar_stock_entity_id, sizeof(settings->topbar_stock_entity_id),
                                     &invalid_type, &too_long);
        (void) update_bool_setting(topbar, "sonos_alarm_visible", &settings->topbar_sonos_alarm_visible, &invalid_type);
        (void) update_bool_setting(topbar, "sonos_alarm_wake", &settings->topbar_sonos_alarm_wake, &invalid_type);
        (void) update_string_setting(topbar, "sonos_alarm_entity", settings->topbar_sonos_alarm_entity,
                                     sizeof(settings->topbar_sonos_alarm_entity), &invalid_type, &too_long);
        (void) update_string_setting(topbar, "sonos_alarm_player", settings->topbar_sonos_alarm_player,
                                     sizeof(settings->topbar_sonos_alarm_player), &invalid_type, &too_long);
    }
    if (cJSON_IsObject(topbar))
    {
        settings->topbar_weather_enabled = topbar_has_slot(settings, "weather");
    }
    if (cJSON_IsObject(hardware))
    {
        (void) update_int_setting(hardware, "active_brightness", &settings->hardware_active_brightness_percent, 1, 100, &invalid_type,
                                  &out_of_range);
        (void) update_int_setting(hardware, "dim_brightness", &settings->hardware_dim_brightness_percent, 1, 100, &invalid_type,
                                  &out_of_range);
        (void) update_int_setting(hardware, "dim_timeout_seconds", &settings->hardware_dim_timeout_seconds, 5, 3600, &invalid_type,
                                  &out_of_range);
        (void) update_string_setting(hardware, "saver_mode", settings->hardware_saver_mode, sizeof(settings->hardware_saver_mode),
                                     &invalid_type, &too_long);
        if (!display_clock_parse(cJSON_GetObjectItemCaseSensitive(hardware, "clock"), &settings->display_clock))
            invalid_type = true;
        (void) update_int_setting(hardware, "saver_timeout_minutes", &settings->hardware_saver_timeout_minutes, 1, 120, &invalid_type,
                                  &out_of_range);
        (void) update_int_setting(hardware, "saver_weather_minutes", &settings->hardware_saver_weather_minutes, 1, 120, &invalid_type,
                                  &out_of_range);
        (void) update_int_setting(hardware, "saver_pages_minutes", &settings->hardware_saver_pages_minutes, 1, 120, &invalid_type,
                                  &out_of_range);
        (void) update_int_setting(hardware, "saver_page_interval_minutes", &settings->hardware_saver_page_interval_minutes, 1, 30,
                                  &invalid_type, &out_of_range);
        (void) update_bool_setting(hardware, "saver_page_wake_home", &settings->hardware_saver_page_wake_home, &invalid_type);
        (void) update_int_setting(hardware, "saver_weather_brightness_percent", &settings->hardware_saver_weather_brightness_percent, 1, 30,
                                  &invalid_type, &out_of_range);
        (void) update_bool_setting(hardware, "saver_pixel_refresh", &settings->hardware_saver_pixel_refresh, &invalid_type);
        (void) update_string_setting(hardware, "saver_weather_entity_id", settings->hardware_saver_weather_entity_id,
                                     sizeof(settings->hardware_saver_weather_entity_id), &invalid_type, &too_long);
        (void) update_int_setting(hardware, "night_brightness_percent", &settings->hardware_night_brightness_percent, 0, 100, &invalid_type,
                                  &out_of_range);
        (void) update_bool_setting(hardware, "sound_enabled", &settings->sound_enabled, &invalid_type);
        (void) update_bool_setting(hardware, "sound_night_mute", &settings->sound_night_mute, &invalid_type);
        (void) update_int_setting(hardware, "sound_volume", &settings->sound_volume, 0, 100, &invalid_type, &out_of_range);
        (void) update_bool_setting(hardware, "night_enabled", &settings->hardware_night_enabled, &invalid_type);
        (void) update_bool_setting(hardware, "auto_brightness", &settings->hardware_auto_brightness, &invalid_type);
        cJSON *rotation = cJSON_GetObjectItemCaseSensitive(hardware, "rotation");
        if (rotation)
        {
            if (!cJSON_IsNumber(rotation))
                invalid_type = true;
            else if (rotation->valuedouble != 0 && rotation->valuedouble != 90 && rotation->valuedouble != 180 &&
                     rotation->valuedouble != 270)
                out_of_range = true;
            else
                settings->hardware_rotation = rotation->valueint;
        }
        (void) update_bool_setting(hardware, "auto_rotation", &settings->hardware_auto_rotation, &invalid_type);
        (void) update_bool_setting(hardware, "presence_wake", &settings->hardware_presence_wake, &invalid_type);
        (void) update_bool_setting(hardware, "night_presence_wake", &settings->hardware_night_presence_wake, &invalid_type);
        (void) update_int_setting(hardware, "presence_sensitivity", &settings->hardware_presence_sensitivity, 1, 10, &invalid_type,
                                  &out_of_range);
        static const char *const night_keys[2] = {"night_start", "night_end"};
        int *const night_dst[2] = {&settings->hardware_night_start_min, &settings->hardware_night_end_min};
        for (int i = 0; i < 2; i++)
        {
            cJSON *item = cJSON_GetObjectItemCaseSensitive(hardware, night_keys[i]);
            if (item == NULL)
            {
                continue;
            }
            int minutes = 0;
            if (cJSON_IsString(item) && runtime_settings_parse_hhmm(item->valuestring, &minutes))
            {
                *night_dst[i] = minutes;
            }
            else
            {
                invalid_type = true;
            }
        }
    }

    if (ota != NULL)
    {
        (void) update_bool_setting(ota, "update_check", &settings->ota_update_check, &invalid_type);
        (void) update_bool_setting(ota, "include_prereleases", &settings->ota_include_prereleases, &invalid_type);
        (void) update_bool_setting(ota, "auto_install", &settings->ota_auto_install, &invalid_type);
    }

    /* true, false, or "auto": restart only when a setting changed that takes effect at boot. */
    const bool toggle_only = ((ha && cJSON_HasObjectItem(ha, "enabled") && cJSON_GetArraySize(ha) == 1) ||
                              cJSON_GetObjectItemCaseSensitive(root, "mdns_hostname")) &&
                             cJSON_GetArraySize(root) == (cJSON_HasObjectItem(root, "reboot") ? 2 : 1);
    bool reboot = !toggle_only;
    bool reboot_auto = false;
    cJSON *reboot_item = cJSON_GetObjectItemCaseSensitive(root, "reboot");
    if (reboot_item != NULL)
    {
        if (cJSON_IsBool(reboot_item))
        {
            reboot = cJSON_IsTrue(reboot_item);
        }
        else if (cJSON_IsString(reboot_item) && strcmp(reboot_item->valuestring, "auto") == 0)
        {
            reboot_auto = true;
        }
        else
        {
            cJSON_Delete(root);
            free(settings);
            return send_json_error(req, "400 Bad Request", "reboot must be true, false or \"auto\"");
        }
    }

    /* Did this request carry a new secret? (read before the JSON tree is freed) */
    bool token_supplied = false;
    bool password_supplied = false;
    {
        const cJSON *tok = cJSON_IsObject(ha) ? cJSON_GetObjectItemCaseSensitive(ha, "access_token") : NULL;
        token_supplied = cJSON_IsString(tok) && tok->valuestring != NULL && tok->valuestring[0] != '\0';
        const cJSON *pw = cJSON_IsObject(mqtt) ? cJSON_GetObjectItemCaseSensitive(mqtt, "password") : NULL;
        password_supplied = cJSON_IsString(pw) && pw->valuestring != NULL && pw->valuestring[0] != '\0';
    }

    cJSON_Delete(root);

    if (invalid_type)
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", "One or more settings fields have invalid type");
    }
    if (too_long)
    {
        free(settings);
        return send_json_error(
            req,
            "400 Bad Request",
            "One or more settings values are too long (ssid<=32, wifi_password<=64, country_code<=2, bssid<=17, ws_url<=255, token<=511, ntp<=127, timezone<=127, language<=15, entity_id<=95, mqtt_broker_host<=127, mqtt_username<=63, mqtt_password<=127, mqtt_topic_prefix<=31, mqtt_device_name<=47)");
    }
    if (out_of_range)
    {
        free(settings);
        return send_json_error(
            req, "400 Bad Request",
            "numbers out of range: brightness 1-100 (night 0-100), dim timeout 5-3600 s, saver minutes 1-120, page interval 1-30, saver brightness 1-30, sensitivity 1-10, volume 0-100, mqtt broker_port 1-65535");
    }
    const char *unsupported = device_capabilities_settings_error(&settings[1], settings);
    if (unsupported != NULL)
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", unsupported);
    }
    if (strcmp(settings->hardware_saver_mode, "disabled") != 0 && strcmp(settings->hardware_saver_mode, "off") != 0 &&
        strcmp(settings->hardware_saver_mode, "weather") != 0 && strcmp(settings->hardware_saver_mode, "pages") != 0 &&
        strcmp(settings->hardware_saver_mode, "clock") != 0)
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", "hardware.saver_mode must be disabled, clock, off, weather or pages");
    }
    if (settings->hardware_saver_weather_entity_id[0] != '\0' && strncmp(settings->hardware_saver_weather_entity_id, "weather.", 8) != 0)
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", "hardware.saver_weather_entity_id must be a weather entity");
    }
    if (!settings_host_valid(settings->ntp_server) || !settings_host_valid(settings->mqtt_broker_host))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request",
                               "time.ntp_server and mqtt.broker_host may only contain letters, digits, '.', '-', '_' and ':'");
    }
    if (!settings_timezone_valid(settings->time_tz) ||
        (strcmp(settings->time_tz, settings[1].time_tz) != 0 && strchr(settings->time_tz, '/') && !strchr(settings->time_tz, ',') &&
         !time_sync_tz_rules(settings->time_tz)))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", "time.timezone must be a supported Region/City name or printable POSIX TZ rules");
    }
    if (!settings_topic_prefix_valid(settings->mqtt_topic_prefix))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request",
                               "mqtt.topic_prefix must not contain spaces, '+', '#', or a leading, trailing or doubled '/'");
    }
    if (!settings_text_valid(settings->device_room) || !settings_text_valid(settings->mqtt_device_name) ||
        !settings_text_valid(settings->mqtt_username))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request",
                               "device.room, mqtt.device_name and mqtt.username must not contain control characters");
    }
    if ((settings->topbar_weather_entity_id[0] != '\0' && !entity_id_valid(settings->topbar_weather_entity_id)) ||
        (settings->topbar_stock_entity_id[0] != '\0' && !entity_id_valid(settings->topbar_stock_entity_id)) ||
        (settings->hardware_saver_weather_entity_id[0] != '\0' && !entity_id_valid(settings->hardware_saver_weather_entity_id)))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request",
                               "entity ids must look like domain.object_id (lowercase letters, digits, underscore)");
    }
    const char *alarm_entity = settings->topbar_sonos_alarm_entity;
    const char *alarm_player = settings->topbar_sonos_alarm_player;
    if (((alarm_entity[0] || settings->topbar_sonos_alarm_visible) &&
         (!entity_id_valid(alarm_entity) || strncmp(alarm_entity, "switch.", 7) != 0)) ||
        ((alarm_player[0] || settings->topbar_sonos_alarm_visible) &&
         (!entity_id_valid(alarm_player) || strncmp(alarm_player, "media_player.", 13) != 0)))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", "Choose a Sonos alarm switch and a media player");
    }
    if (!has_ws_scheme(settings->ha_ws_url))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", "ha.ws_url must start with ws:// or wss://");
    }
    /* Anyone who can change the address could point the panel at a host of their own and receive the stored
     * token (or MQTT password) on the next connect. A changed address therefore needs the secret in the same
     * request, which only someone who knows it can send. */
    if (had_ha_token && !token_supplied && strcmp(old_ws_url, settings->ha_ws_url) != 0)
    {
        free(settings);
        return send_json_error(
            req, "400 Bad Request",
            "ha.access_token is required in the same request when ha.ws_url changes (the stored token is not sent to a new address)");
    }
    if (had_mqtt_password && !password_supplied && strcmp(old_mqtt_host, settings->mqtt_broker_host) != 0)
    {
        free(settings);
        return send_json_error(
            req, "400 Bad Request",
            "mqtt.password is required in the same request when mqtt.broker_host changes (the stored password is not sent to a new broker)");
    }
    if (!normalize_country_code(settings->wifi_country_code, sizeof(settings->wifi_country_code)))
    {
        free(settings);
        return send_field_error(req, (network_field_error_t) {"wifi.country_code", "invalid_country"});
    }
    if (!normalize_bssid(settings->wifi_bssid, sizeof(settings->wifi_bssid)))
    {
        free(settings);
        return send_field_error(req, (network_field_error_t) {"wifi.bssid", "invalid_bssid"});
    }
    if (strcmp(settings->wifi_password, settings[1].wifi_password) && !network_password_valid(settings->wifi_password, true))
    {
        free(settings);
        return send_field_error(req, (network_field_error_t) {"wifi.password", "invalid_password"});
    }
    field_error = network_settings_validate(settings, caps.wifi, caps.ethernet, caps.wifi_ap);
    if (field_error.code)
    {
        free(settings);
        return send_field_error(req, field_error);
    }
    if (settings->wifi_ssid[0] == '\0')
    {
        settings->wifi_password[0] = '\0';
        settings->wifi_bssid[0] = '\0';
    }
    if (settings->ntp_server[0] == '\0')
    {
        strlcpy(settings->ntp_server, APP_NTP_SERVER, sizeof(settings->ntp_server));
    }
    if (settings->time_tz[0] == '\0')
    {
        strlcpy(settings->time_tz, APP_TIME_TZ, sizeof(settings->time_tz));
    }
    if (settings->mqtt_topic_prefix[0] == '\0')
    {
        strlcpy(settings->mqtt_topic_prefix, "betta_ha_panel", sizeof(settings->mqtt_topic_prefix));
    }
    if (settings->mqtt_broker_port <= 0)
    {
        settings->mqtt_broker_port = 1883;
    }
    if (!normalize_ui_language(settings->ui_language, sizeof(settings->ui_language)))
    {
        free(settings);
        return send_json_error(req, "400 Bad Request", "ui.language must use [a-z0-9_-] and be 2-15 chars");
    }

    brightness_levels_t levels = {settings->hardware_active_brightness_percent, settings->hardware_dim_brightness_percent,
                                  settings->hardware_night_brightness_percent};
    brightness_levels_normalize(&levels); /* one scale: night <= dimmed <= active */
    settings->hardware_active_brightness_percent = levels.active;
    settings->hardware_dim_brightness_percent = levels.dimmed;
    settings->hardware_night_brightness_percent = levels.night;

    unsigned network_changes = network_settings_changes(&settings[1], settings);
    if (reboot_auto)
    {
        reboot = settings_non_network_need_restart(&settings[1], settings);
        /* After Home Assistant rejected the panel (ha_auth_state.h) it makes no further request until a restart; a token typed in
         * again, even an identical one, is the signal to try once more. */
        if (!reboot && token_supplied && ha_auth_state_blocked())
        {
            reboot = true;
        }
    }
    if (network_changes)
    {
        if (change_admin_password)
        {
            free(settings);
            return send_json_error(req, "409 Conflict", "Save the administrator password separately from network changes");
        }
        esp_err_t size_error = runtime_settings_check_size(settings);
        if (size_error != ESP_OK)
        {
            free(settings);
            return size_error == ESP_ERR_INVALID_SIZE
                       ? send_json_error(req, "400 Bad Request", "Settings exceed the device's storage limit")
                       : send_json_error(req, "503 Service Unavailable", "Could not validate settings storage size");
        }
        field_error = network_management_error(settings, &caps);
        if (field_error.code)
        {
            free(settings);
            return send_field_error(req, field_error);
        }
        const network_trial_t trial = {.settings = settings,
                                       .revision = revision,
                                       .changes = network_changes,
                                       .reboot = reboot,
                                       .timezone_requested = timezone_requested};
        uint32_t response_id;
        if (network_service_prepare(trial, &response_id) != ESP_OK)
        {
            free(settings);
            return send_json_error(req, "503 Service Unavailable", "Network configuration service is not available");
        }
        return send_network_trial_reply(req, response_id);
    }
    esp_err_t err = commit_settings(settings, revision, reboot, toggle_only, change_admin_password ? admin_password : NULL);
    free(settings);
    return send_commit_result(req, err, reboot, timezone_requested, false);
}
