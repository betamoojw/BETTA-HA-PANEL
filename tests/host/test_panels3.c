/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "app_config.h"
#include "net/update_check_parse.h"
#include "layout/widget_types.h"
#include "ui/nav_layout.h"
#include "ui/text_scale.h"

static void test_panels3_release_asset(const char *variant)
{
    const char *releases =
        "[{\"tag_name\":\"v0.9.3\",\"assets\":["
        "{\"name\":\"betta86-ha-panel-v0.9.3-panels3-ws4.ota.bin\","
        "\"browser_download_url\":\"https://example.invalid/waveshare.ota.bin\","
        "\"digest\":\"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"},"
        "{\"name\":\"betta86-ha-panel-v0.9.3-panels3.factory.bin\","
        "\"browser_download_url\":\"https://example.invalid/guition.factory.bin\"},"
        "{\"name\":\"betta86-ha-panel-v0.9.3-panel4.ota.bin\","
        "\"browser_download_url\":\"https://example.invalid/p4.ota.bin\"}]},"
        "{\"tag_name\":\"v0.9.2\",\"assets\":["
        "{\"name\":\"betta86-ha-panel-v0.9.2-panels3.ota.bin\","
        "\"browser_download_url\":\"https://example.invalid/betta86-ha-panel-v0.9.2-panels3.ota.bin\","
        "\"digest\":\"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}]}]";
    update_check_release_t release;
    assert(update_check_parse_releases(releases, strlen(releases), variant, false, "v0.9.1", 0, &release));
#if CONFIG_APP_PANEL_S3_WS4
    assert(release.found && release.newer && strcmp(release.tag, "v0.9.3") == 0);
    assert(strcmp(release.asset_url, "https://example.invalid/waveshare.ota.bin") == 0);
#else
    assert(release.found && release.newer && strcmp(release.tag, "v0.9.2") == 0);
    assert(strcmp(release.asset_url, "https://example.invalid/betta86-ha-panel-v0.9.2-panels3.ota.bin") == 0);
#endif
    assert(strcmp(release.asset_sha256, "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef") == 0);
}

int main(void)
{
    _Static_assert(APP_SCREEN_WIDTH == 480 && APP_SCREEN_HEIGHT == 480, "S3 display");
    _Static_assert(APP_CONTENT_BOX_HEIGHT == 360, "S3 dashboard");
    _Static_assert(APP_MAX_PAGES == 5, "S3 page policy");
    _Static_assert(APP_HA_MAX_ENTITIES == 512 && APP_HA_MAX_STATES == 512, "S3 memory policy");
    const char *variant = update_check_variant_for_project(APP_NAME);
#if CONFIG_APP_PANEL_S3_WS4
    assert(strcmp(APP_NAME, "betta-ha-panel-s3-ws4") == 0);
    assert(strcmp(APP_BOARD_DESCRIPTION, "Waveshare ESP32-S3-Touch-LCD-4") == 0);
    assert(variant && strcmp(variant, "panels3-ws4") == 0);
#else
    assert(strcmp(APP_NAME, "betta-ha-panel-s3") == 0);
    assert(variant && strcmp(variant, "panels3") == 0);
#endif
    test_panels3_release_asset(variant);
    assert(text_scale_build_board() == TEXT_BOARD_S3);
    assert(text_scale_floor_px(TEXT_BOARD_S3) == 16);
    assert(nav_layout_max_pages(480) == APP_MAX_PAGES);
    const char *complex[] = {"wallbox_evcc", "bambu_printer", "weather_3day", "solar_forecast",
        "media_player", "car_widget", "energy_timeline", "vacuum_tile", "todo_list", "sonos_favorites"};
    for (unsigned i = 0; i < sizeof(complex) / sizeof(complex[0]); ++i) {
        widget_size_limits_t limits = widget_type_size_limits(complex[i]);
        assert(limits.min_w <= 456 && limits.min_h <= 336);
        assert(limits.max_w <= 480 && limits.max_h <= 360);
    }
    assert(widget_type_size_limits("wallbox_evcc").min_h == 320);
    int titles[NAV_MAX_TABS];
    for (int i = 0; i < NAV_MAX_TABS; i++) titles[i] = 400;
    for (int count = 1; count <= APP_MAX_PAGES; count++) {
        for (int selected = -1; selected < count; selected++) {
            nav_layout_t layout;
            nav_layout_compute(&layout, 480, count, selected, titles);
            for (int i = 0; i < count; i++) {
                assert(layout.tab[i].x >= NAV_MARGIN);
                assert(layout.tab[i].x + layout.tab[i].w <= 480 - NAV_MARGIN);
                if (i) assert(layout.tab[i].x >= layout.tab[i-1].x + layout.tab[i-1].w + NAV_GAP);
            }
        }
    }
    printf("PASS: %s geometry, memory limits, OTA identity, fonts and navigation\n", variant);
    return 0;
}
