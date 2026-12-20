/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Host tests: pure logic that runs on the development machine without a device (tools/test_host.sh).
 * A minimal runner, no framework: CHECK() counts failures, main() returns non-zero if there are any.
 */
#include "test_runner.h"

#include <time.h>

int host_checks;
int host_failures;

/* Only this executable's calendar is fixed; monotonic deadlines remain real. */
time_t host_test_time(time_t *out)
{
    const time_t now = 1792058400; /* Thursday 2026-10-15 */
    if (out != NULL) *out = now;
    return now;
}

int main(void)
{
    test_display_policy();
    test_json_number_u32();
    test_cover_guard();
    test_cover_scale();
    test_settings_validate();
    test_atomic_file();
    test_history_reduce();
    test_distance_units();
    test_energy_timeline_model();
    test_room_extra();
    CHECK(test_datetime_value());
    CHECK(test_timestamp_format());
    CHECK(test_sensor_value());
    CHECK(test_quote());
    test_lock_state();
    test_select_options();
    test_settings_restart();
    test_auth_state();
    test_discovery_domains();
    test_ui_style_registry();
    test_matte_titles();
    test_brightness();
    test_layout();
    test_entity_ids();
    test_alerts();
    test_ha_attrs_fallback();
    test_iso_time_and_forecast_series();
    test_ha_attr_serializers();
    test_ha_layout_entities();
    test_ha_room_registry();
    test_ha_display_precision();
    test_setup_passphrase();
    test_url_decode();
    test_weather_value_parser();
    test_chime();
    test_wifi_signal_level();
    test_update_check();
    test_ui_watchdog();
    test_ota_chip_rev();
    test_history_feed_policy();
    test_ota_health();
    test_auto_update();
    test_auto_update_state();
    test_sha256_soft();
    test_chart_scale();
    test_reboot_log();
    test_net_watchdog();
    test_nav_layout();
    test_boot_guard();
    printf("%d checks, %d failed\n", host_checks, host_failures);
    return host_failures == 0 ? 0 : 1;
}
