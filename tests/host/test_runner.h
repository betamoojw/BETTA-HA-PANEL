/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#pragma once

#include <stdbool.h>
#include <stdio.h>

extern int host_checks;
extern int host_failures;

#define CHECK(cond)                                                           \
    do {                                                                      \
        host_checks++;                                                        \
        if (!(cond)) {                                                        \
            host_failures++;                                                  \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);            \
        }                                                                     \
    } while (0)

#define CHECK_INT(actual, expected)                                                                   \
    do {                                                                                              \
        const int a_ = (actual);                                                                      \
        const int e_ = (expected);                                                                    \
        host_checks++;                                                                                \
        if (a_ != e_) {                                                                               \
            host_failures++;                                                                          \
            printf("FAIL %s:%d: %s is %d, expected %d\n", __FILE__, __LINE__, #actual, a_, e_);       \
        }                                                                                             \
    } while (0)

bool test_energy_timeline_colors(void);
bool test_sensor_value(void);
bool test_datetime_value(void);
bool test_quote(void);
bool test_timestamp_format(void);

/* test_layout_validation.c */
void test_layout(void);
void test_entity_ids(void);
void test_alerts(void);
void test_chime(void);

/* test_ha_attributes.c */
void test_iso_time_and_forecast_series(void);
void test_ha_attrs_fallback(void);
void test_ha_attr_serializers(void);

/* test_ha_entities.c */
void test_ha_layout_entities(void);
void test_ha_room_registry(void);
void test_ha_display_precision(void);
void test_discovery_domains(void);
void test_auth_state(void);
void test_select_options(void);
void test_lock_state(void);
void test_room_extra(void);

/* test_ha_history.c */
void test_history_feed_policy(void);
void test_history_reduce(void);
void test_energy_timeline_model(void);

/* test_presentation.c */
void test_brightness(void);
void test_weather_value_parser(void);
void test_chart_scale(void);
void test_nav_layout(void);
void test_matte_titles(void);
void test_ui_style_registry(void);
void test_distance_units(void);
void test_cover_scale(void);
void test_cover_guard(void);
void test_display_policy(void);

/* test_updates.c */
void test_update_check(void);
void test_auto_update(void);
void test_sha256_soft(void);
void test_auto_update_state(void);
void test_ota_chip_rev(void);
void test_ota_health(void);

/* test_watchdogs.c */
void test_boot_guard(void);
void test_net_watchdog(void);
void test_reboot_log(void);
void test_ui_watchdog(void);

/* test_settings.c */
void test_setup_passphrase(void);
void test_url_decode(void);
void test_wifi_signal_level(void);
void test_settings_restart(void);
void test_atomic_file(void);
void test_settings_validate(void);
void test_json_number_u32(void);
