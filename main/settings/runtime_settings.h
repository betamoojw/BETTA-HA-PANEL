/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Runtime settings snapshots and their storage/update contracts.
 */
#pragma once
#include "settings/display_clock.h"
#include "settings/network_settings.h"
#include "settings/wifi_csi_settings.h"

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

#include "app_config.h"

/** @brief Complete settings snapshot, including connection credentials.
 *
 * Do not export the raw snapshot. Persistence and editor responses handle
 * credentials separately from the public settings.
 */
typedef struct runtime_settings
{
    char wifi_ssid[APP_WIFI_SSID_MAX_LEN];
    char wifi_password[APP_WIFI_PASSWORD_MAX_LEN];
    char wifi_country_code[APP_WIFI_COUNTRY_CODE_MAX_LEN];
    char wifi_bssid[APP_WIFI_BSSID_MAX_LEN];
    ipv4_profile_t wifi_ipv4;
    ipv4_profile_t ethernet_ipv4;
    wifi_csi_settings_t wifi_csi; /**< Optional station-based movement wake preferences. */
    bool wifi_ap_always;
    char wifi_ap_password[NETWORK_AP_PASSWORD_CAPACITY];
    char mdns_hostname[NETWORK_MDNS_HOSTNAME_CAPACITY]; /**< Single DNS label, without .local. Empty disables mDNS. */
    char ha_ws_url[APP_HA_WS_URL_MAX_LEN];
    char ha_access_token[APP_HA_ACCESS_TOKEN_MAX_LEN];
    bool ha_rest_enabled;
    bool ha_enabled;        /**< Saved user choice, independent of credentials and connection. */
    bool ha_setup_complete; /**< The setup step was completed or skipped; not a connectivity flag. */
    bool mqtt_enabled;
    char mqtt_broker_host[APP_MQTT_BROKER_HOST_MAX_LEN];
    int mqtt_broker_port;
    bool mqtt_tls_enabled;
    char mqtt_username[APP_MQTT_USERNAME_MAX_LEN];
    char mqtt_password[APP_MQTT_PASSWORD_MAX_LEN];
    char mqtt_topic_prefix[APP_MQTT_TOPIC_PREFIX_MAX_LEN];
    /* Home Assistant-visible device name for MQTT discovery (e.g. "Kitchen
     * Panel"). Empty means "use the default" (see mqtt_mgr.c) -- lets
     * multiple panels on the same broker/topic_prefix show up as distinct
     * HA devices instead of all being named identically. */
    char mqtt_device_name[APP_MQTT_DEVICE_NAME_MAX_LEN];
    char device_room[32]; /**< Room name used to derive the panel's device ID. */
    char ntp_server[APP_NTP_SERVER_MAX_LEN];
    char time_tz[APP_TIME_TZ_MAX_LEN];
    char ui_language[APP_UI_LANGUAGE_MAX_LEN];
    char ui_style[12];       /**< Persisted appearance ID from the style registry. */
    bool ui_page_animations; /**< Enable page entrance and settings fade animations. */
    int ui_text_step;        /**< Text size setting: 0 standard, 1 larger, 2 largest. */
    char topbar_left_slots[APP_TOPBAR_LEFT_SLOTS][APP_MAX_UI_OPTION_LEN];
    bool topbar_weather_enabled;
    char topbar_weather_entity_id[APP_MAX_ENTITY_ID_LEN];
    char topbar_stock_entity_id[APP_MAX_ENTITY_ID_LEN];
    bool topbar_sonos_alarm_visible;
    bool topbar_sonos_alarm_wake;
    char topbar_sonos_alarm_entity[APP_MAX_ENTITY_ID_LEN];
    char topbar_sonos_alarm_player[APP_MAX_ENTITY_ID_LEN];
    int hardware_active_brightness_percent;
    int hardware_dim_brightness_percent;
    int hardware_dim_timeout_seconds;
    /* Inactivity protection: disabled, off, weather or page cycling followed by off. */
    char hardware_saver_mode[12];
    display_clock_t display_clock;
    int hardware_saver_timeout_minutes;
    int hardware_saver_weather_minutes;
    int hardware_saver_pages_minutes;
    int hardware_saver_page_interval_minutes;
    bool hardware_saver_page_wake_home;
    int hardware_saver_weather_brightness_percent;
    bool hardware_saver_pixel_refresh;
    char hardware_saver_weather_entity_id[APP_MAX_ENTITY_ID_LEN];
    bool sound_enabled;
    int sound_volume;
    bool sound_night_mute;
    bool hardware_night_enabled;           /**< Use the configured night level between the scheduled times. */
    bool hardware_auto_brightness;         /**< Allow ambient sensing to limit the backlight. */
    int hardware_rotation;                 /**< Manual rotation setting in quarter-turn degrees. */
    bool hardware_auto_rotation;           /**< Use orientation sensing on Tab5; other panels use the manual angle. */
    int hardware_presence_sensitivity;     /* 1 (low) .. 10 (high) */
    bool hardware_night_presence_wake;     /* movement may also wake the display at night */
    bool hardware_presence_wake;           /* movement in front of the panel wakes a dimmed display */
    int hardware_night_brightness_percent; /* 0..100, 0 = backlight off */
    int hardware_night_start_min;          /* minutes since midnight */
    int hardware_night_end_min;
    bool ota_update_check;        /* daily check for a newer release on GitHub */
    bool ota_include_prereleases; /* the check also offers pre-releases (release candidates) */
    bool ota_auto_install;        /* install a newer release by itself at night (net/auto_update_task.c); off by default */
} runtime_settings_t;

/** @brief Initialize a complete snapshot from firmware and board defaults without reading storage. */
void runtime_settings_set_defaults(runtime_settings_t *out);

/** @brief Convert a parsed hour and minute in range to minutes since midnight. */
bool runtime_settings_parse_hhmm(const char *text, int *out_minutes);
/** @brief Write HH:MM to the supplied buffer, using midnight for an invalid minute count. */
void runtime_settings_format_hhmm(int minutes, char *out, size_t out_size);

/** @brief Create the default settings file only if absent; preserve unreadable or damaged files. */
esp_err_t runtime_settings_init(void);

/** @brief Read and merge persisted public settings and their matching secrets.
 * @return ESP_OK on success. A supplied output is reset to defaults with
 *         passwords and tokens cleared on a storage or lock error; callers must check the error.
 */
esp_err_t runtime_settings_load(runtime_settings_t *out);
/** @brief Read the snapshot and file generation under the same lock. */
esp_err_t runtime_settings_load_revision(runtime_settings_t *out, uint32_t *revision);

/** @brief Save a full snapshot by publishing its public file after staging secrets.
 * @pre Call outside the display lock because persistence may wait for flash.
 */
esp_err_t runtime_settings_save(const runtime_settings_t *settings);
/** @brief Save only if the same revision is still current; return ESP_ERR_INVALID_STATE if it changed. */
esp_err_t runtime_settings_save_revision(const runtime_settings_t *settings, uint32_t revision);
/** @brief Check the public file budget without writing storage or staging credentials. */
esp_err_t runtime_settings_check_size(const runtime_settings_t *settings);

/** @brief Persist completion of optional HA setup without adding credentials. */
esp_err_t runtime_settings_skip_ha_setup(void);

/** @brief Load, edit, and save the latest snapshot under one settings lock.
 * @pre Call outside the display lock. The callback must not re-enter settings storage.
 * @param edit Callback that mutates the loaded snapshot.
 * @param context Borrowed context passed through to edit.
 * @param[out] result Caller-owned working snapshot; use it as committed state only on success.
 * @return ESP_OK when the edited snapshot was saved.
 */
esp_err_t runtime_settings_update(void (*edit)(runtime_settings_t *, void *), void *context, runtime_settings_t *result);
/** @return True when a station SSID is configured, regardless of connectivity. */
bool runtime_settings_has_wifi(const runtime_settings_t *settings);
/** @return True when both the Home Assistant URL and token are configured. */
bool runtime_settings_has_ha(const runtime_settings_t *settings);
/** @return True when MQTT is enabled and a broker host is configured. */
bool runtime_settings_has_mqtt(const runtime_settings_t *settings);
