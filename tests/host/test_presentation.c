/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <math.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "drivers/display_policy.h"
#include "settings/brightness_model.h"
#include "ui/nav_layout.h"
#include "ui/theme/matte_title.h"
#include "ui/theme/ui_style_registry.h"
#include "ui/widgets/weather_condition_icon.h"
#include "ui/widgets/weather_value_parse.h"
#include "util/chart_scale.h"
#include "util/cover_guard.h"
#include "util/cover_scale.h"
#include "util/distance_units.h"

/* ---- brightness model ------------------------------------------------------------------------ */

void test_brightness(void)
{
    CHECK_INT(brightness_clamp_level(0), 1);
    CHECK_INT(brightness_clamp_level(-7), 1);
    CHECK_INT(brightness_clamp_level(55), 55);
    CHECK_INT(brightness_clamp_level(150), 100);
    CHECK_INT(brightness_clamp_night(-5), 0);
    CHECK_INT(brightness_clamp_night(0), 0);
    CHECK_INT(brightness_clamp_night(120), 100);

    /* The order night <= dimmed <= active is enforced, the lower levels follow. */
    brightness_levels_t l = {20, 27, 10};
    brightness_levels_normalize(&l);
    CHECK_INT(l.active, 20);
    CHECK_INT(l.dimmed, 20);
    CHECK_INT(l.night, 10);

    l = (brightness_levels_t){100, 50, 60};
    brightness_levels_normalize(&l);
    CHECK_INT(l.dimmed, 50);
    CHECK_INT(l.night, 50);

    l = (brightness_levels_t){0, 0, 0};
    brightness_levels_normalize(&l);
    CHECK_INT(l.active, 1);
    CHECK_INT(l.dimmed, 1);
    CHECK_INT(l.night, 0); /* night may be off */

    l = (brightness_levels_t){200, -3, 999};
    brightness_levels_normalize(&l);
    CHECK_INT(l.active, 100);
    CHECK_INT(l.dimmed, 1);
    CHECK_INT(l.night, 1);

    /* Room light scaling: proportional, never below 5 % (or the level itself when lower). */
    CHECK_INT(brightness_scale_for_room_light(80, 100), 80);
    CHECK_INT(brightness_scale_for_room_light(80, 10), 8);
    CHECK_INT(brightness_scale_for_room_light(75, 50), 38); /* 37.5 rounds up */
    CHECK_INT(brightness_scale_for_room_light(30, 10), 5);  /* 3 -> floor 5 */
    CHECK_INT(brightness_scale_for_room_light(3, 10), 3);   /* level lower than the floor */
    CHECK_INT(brightness_scale_for_room_light(1, 10), 1);
    CHECK_INT(brightness_scale_for_room_light(50, 250), 50); /* factor above 100 % is capped */
    CHECK_INT(brightness_scale_for_room_light(50, -20), 5);  /* negative factor counts as 0 */

    /* Modes: night is as configured (also 0), active and dimmed follow the room light. */
    const brightness_levels_t set = {80, 30, 10};
    CHECK_INT(brightness_resolve(&set, BRIGHTNESS_MODE_ACTIVE, 100), 80);
    CHECK_INT(brightness_resolve(&set, BRIGHTNESS_MODE_DIMMED, 100), 30);
    CHECK_INT(brightness_resolve(&set, BRIGHTNESS_MODE_NIGHT, 100), 10);
    CHECK_INT(brightness_resolve(&set, BRIGHTNESS_MODE_ACTIVE, 20), 16);
    CHECK_INT(brightness_resolve(&set, BRIGHTNESS_MODE_DIMMED, 20), 6);
    CHECK_INT(brightness_resolve(&set, BRIGHTNESS_MODE_NIGHT, 20), 10); /* night is not scaled */
    const brightness_levels_t off = {80, 30, 0};
    CHECK_INT(brightness_resolve(&off, BRIGHTNESS_MODE_NIGHT, 10), 0);
    CHECK_INT(brightness_resolve(NULL, BRIGHTNESS_MODE_ACTIVE, 100), 100);
}

/* ---- weather widget value parser ------------------------------------------------------------- */

void test_weather_value_parser(void)
{
    CHECK_INT(weather_icon_codepoint_for_key(NULL), 0);
    CHECK_INT(weather_icon_codepoint_for_key("unknown"), 0);
    CHECK_INT(weather_icon_codepoint_for_key("sunny"), 0xF0599);
    CHECK_INT(weather_icon_codepoint_for_key("rainy"), 0xF0597);
    CHECK_INT(weather_icon_codepoint_for_key("clear-night"), 0xF0594);
    CHECK_INT(weather_icon_codepoint_for_key("lightning-rainy"), 0xF067E);
    float number = 0;
    int integer = 0;
    char text[16] = {0};

    CHECK(weather_parse_float_token(" 21.5 C", &number));
    CHECK(number == 21.5f);
    CHECK(!weather_parse_float_token("  ", &number));
    CHECK(!weather_parse_float_token(NULL, &number));
    CHECK(weather_parse_int_token(" 45%", &integer));
    CHECK_INT(integer, 45);
    CHECK(!weather_parse_int_token("n/a", &integer));

    cJSON *attrs = cJSON_Parse("{\"temperature\":21.5,\"humidity\":\"45\",\"unit\":\"\\u00b0C\"}");
    CHECK(weather_json_item_to_float(cJSON_GetObjectItemCaseSensitive(attrs, "temperature"), &number));
    CHECK(number == 21.5f);
    CHECK(weather_json_item_to_int(cJSON_GetObjectItemCaseSensitive(attrs, "humidity"), &integer));
    CHECK_INT(integer, 45);
    CHECK(!weather_json_item_to_float(cJSON_GetObjectItemCaseSensitive(attrs, "missing"), &number));
    cJSON_Delete(attrs);

    const char *raw = "{\"temperature\":21.5,\"humidity\":\"45\",\"unit\":\"C\"}";
    CHECK(weather_extract_raw_number_attr(raw, "temperature", &number));
    CHECK(number == 21.5f);
    CHECK(weather_extract_raw_int_attr(raw, "humidity", &integer));
    CHECK_INT(integer, 45);
    CHECK(weather_extract_raw_string_attr(raw, "unit", text, sizeof(text)));
    CHECK(strcmp(text, "C") == 0);
    CHECK(!weather_extract_raw_string_attr(raw, "missing", text, sizeof(text)));
}

void test_chart_scale(void)
{
    chart_scale_t s;
    chart_scale_nice(266.0f, 9618.0f, 4, &s); /* a household's load over a day */
    CHECK(s.min == 0.0f && s.max == 10000.0f && s.step == 2500.0f && s.intervals == 4 && s.decimals == 0);
    chart_scale_nice(24.5f, 27.3f, 4, &s);
    CHECK(s.min == 24.0f && s.max == 28.0f && s.step == 1.0f && s.intervals == 4 && s.decimals == 0);
    chart_scale_nice(0.0f, 100.0f, 4, &s);
    CHECK(s.min == 0.0f && s.max == 100.0f && s.step == 25.0f && s.decimals == 0);
    chart_scale_nice(0.11f, 0.19f, 4, &s);
    CHECK(s.min <= 0.11f && s.max >= 0.19f && s.decimals >= 2 && s.decimals <= 3);
    chart_scale_nice(-201.6f, 50.0f, 4, &s); /* a range across zero keeps a tick at zero */
    CHECK(s.min <= -201.6f && s.max >= 50.0f && fabsf(s.min / s.step - roundf(s.min / s.step)) < 1e-3f);
    chart_scale_nice(33.4f, 33.4f, 4, &s); /* a flat series still gets a range around it */
    CHECK(s.min < 33.4f && s.max > 33.4f && s.intervals >= 1);
    chart_scale_nice(0.0f, 0.0f, 4, &s);
    CHECK(s.max > s.min);
    chart_scale_nice(5.0f, 1.0f, 99, &s); /* reversed input and an oversized wish are tamed */
    CHECK(s.intervals >= 1 && s.intervals <= CHART_SCALE_MAX_INTERVALS);

    char text[24];
    CHECK(strcmp(chart_scale_format(text, sizeof(text), 2500.0f, 0, "W"), "2500 W") == 0);
    CHECK(strcmp(chart_scale_format(text, sizeof(text), -0.04f, 1, ""), "0.0") == 0);
    CHECK(strcmp(chart_scale_format(text, sizeof(text), -201.6f, 1, "W"), "-201.6 W") == 0);
    char unit[12];
    chart_scale_unit_of("506 W", unit, sizeof(unit)); CHECK(strcmp(unit, "W") == 0);
    chart_scale_unit_of("33.4 %", unit, sizeof(unit)); CHECK(strcmp(unit, "%") == 0);
    chart_scale_unit_of("25.7 \xC2\xB0" "C", unit, sizeof(unit)); CHECK(strcmp(unit, "\xC2\xB0" "C") == 0);
    chart_scale_unit_of("12", unit, sizeof(unit)); CHECK(unit[0] == '\0');
    chart_scale_unit_of("12 kWh 4", unit, sizeof(unit)); CHECK(unit[0] == '\0');
    chart_scale_unit_of(NULL, unit, sizeof(unit)); CHECK(unit[0] == '\0');
}

void test_nav_layout(void)
{
    nav_layout_t l;
    int title[NAV_MAX_TABS];
    for (int i = 0; i < NAV_MAX_TABS; i++) title[i] = 80; /* "Old School" at 16 px is about 90 */

    /* a single page is centered */
    nav_layout_compute(&l, 720, 1, 0, title);
    CHECK(!l.compact && l.count == 1 && l.tab[0].x + l.tab[0].w / 2 == 360);
    int long_title[NAV_MAX_TABS] = {200};
    nav_layout_compute(&l, 720, 1, 0, long_title);
    CHECK(l.tab[0].w >= NAV_TAB_OVERHEAD + 200 && l.tab[0].w <= 360);

    /* five pages on the 4-inch panel: full tabs left to right, in order, inside the margins, never overlapping */
    nav_layout_compute(&l, 720, 5, 0, title);
    CHECK(!l.compact && l.count == 5);
    for (int i = 0; i < 5; i++) {
        CHECK(l.tab[i].show_title && l.tab[i].w >= (i == 0 ? NAV_HOME_MIN_W : NAV_FULL_TAB_MIN_W));
        CHECK(l.tab[i].x >= NAV_MARGIN && l.tab[i].x + l.tab[i].w <= 720 - NAV_MARGIN);
        if (i > 0) CHECK(l.tab[i].x >= l.tab[i - 1].x + l.tab[i - 1].w + NAV_GAP);
    }
    /* equal tabs when the first title fits an equal share, never narrower than title + overhead (no dots in the first tab) */
    int arbeits[NAV_MAX_TABS];
    for (int i = 0; i < NAV_MAX_TABS; i++) arbeits[i] = 112; /* "Arbeitszimmer" at 16 px */
    nav_layout_compute(&l, 1280, 5, 0, arbeits);
    CHECK(!l.compact);
    for (int i = 1; i < 5; i++) CHECK_INT(l.tab[i].w, l.tab[0].w);
    CHECK(l.tab[0].w >= NAV_TAB_OVERHEAD + 112);
    CHECK(l.tab[0].x >= NAV_MARGIN && l.tab[4].x + l.tab[4].w <= 1280 - NAV_MARGIN);
    for (int i = 1; i < 5; i++) CHECK(l.tab[i].x == l.tab[i - 1].x + l.tab[i - 1].w + NAV_GAP);
    /* a long first title that does not fit an equal share: the first tab grows to fit it, the rest stay equal */
    arbeits[0] = 150;
    nav_layout_compute(&l, 720, 4, 0, arbeits);
    CHECK(!l.compact && l.tab[0].w > l.tab[1].w);
    CHECK(l.tab[0].w >= NAV_TAB_OVERHEAD + 150 && l.tab[0].w <= 720 / 3);
    for (int i = 2; i < 4; i++) CHECK_INT(l.tab[i].w, l.tab[1].w);
    /* any first title up to the cap keeps title + overhead */
    for (int tw = 20; tw <= 200; tw += 20) {
        int one[NAV_MAX_TABS];
        for (int i = 0; i < NAV_MAX_TABS; i++) one[i] = 60;
        one[0] = tw;
        nav_layout_compute(&l, 1280, 4, 0, one);
        CHECK(!l.compact && l.tab[0].w >= (NAV_TAB_OVERHEAD + tw < NAV_HOME_MIN_W ? NAV_HOME_MIN_W : NAV_TAB_OVERHEAD + tw));
    }
    /* one page more than fits with titles: compact, the shown page keeps its title */
    nav_layout_compute(&l, 720, 6, 2, title);
    CHECK(l.compact && l.count == 6);
    for (int i = 0; i < 6; i++) {
        CHECK(l.tab[i].show_title == (i == 2));
        CHECK(l.tab[i].w >= NAV_COMPACT_MIN_W && l.tab[i].x >= NAV_MARGIN && l.tab[i].x + l.tab[i].w <= 720 - NAV_MARGIN);
        if (i > 0) CHECK(l.tab[i].x >= l.tab[i - 1].x + l.tab[i - 1].w + NAV_GAP);
    }
    CHECK(l.tab[2].w > l.tab[0].w);
    /* the page limit of both panels fits at the worst case: a title that needs the widest tab, any page shown */
    int widest[NAV_MAX_TABS];
    for (int i = 0; i < NAV_MAX_TABS; i++) widest[i] = 400;
    const int max4 = nav_layout_max_pages(720), max10 = nav_layout_max_pages(1280);
    CHECK_INT(max4, 8);
    CHECK(max10 >= 12);
    CHECK(APP_MAX_PAGES <= nav_layout_max_pages(APP_SCREEN_WIDTH)); /* the page limit of this build fits its own bar */
    for (int shown = 0; shown < max4; shown++) {
        nav_layout_compute(&l, 720, max4, shown, widest);
        for (int i = 0; i < max4; i++) {
            CHECK(l.tab[i].x >= NAV_MARGIN && l.tab[i].x + l.tab[i].w <= 720 - NAV_MARGIN);
            if (i > 0) CHECK(l.tab[i].x >= l.tab[i - 1].x + l.tab[i - 1].w + NAV_GAP);
        }
    }
    for (int shown = 0; shown < max10; shown++) {
        nav_layout_compute(&l, 1280, max10, shown, widest);
        CHECK(l.tab[max10 - 1].x + l.tab[max10 - 1].w <= 1280 - NAV_MARGIN);
    }
    /* no page shown (a page of a window): all icons */
    nav_layout_compute(&l, 720, 8, -1, title);
    CHECK(l.compact);
    for (int i = 0; i < 8; i++) CHECK(!l.tab[i].show_title);
    /* where compact begins */
    CHECK(nav_layout_full_pages(720, 80) >= 5 && nav_layout_full_pages(720, 80) < max4);
    CHECK(nav_layout_full_pages(1280, 80) >= 7 && nav_layout_full_pages(1280, 80) < max10);
    nav_layout_compute(&l, 720, 0, 0, NULL);
    CHECK(l.count == 0);
    nav_layout_compute(&l, 720, 99, 0, title); /* clamped */
    CHECK(l.count == NAV_MAX_TABS);
}

void test_matte_titles(void)
{
    char out[80];
    matte_title_uppercase(out, sizeof(out), "Küche Straße 21.5°C");
    CHECK(strcmp(out, "KÜCHE STRASSE 21.5°C") == 0);
    matte_title_uppercase(out, sizeof(out), "één ijssel 75 %");
    CHECK(strcmp(out, "ÉÉN IJSSEL 75 %") == 0);
    matte_title_uppercase(out, 5, "äpfel");
    CHECK(strcmp(out, "ÄPF") == 0);
    matte_title_uppercase(out, 2, "°");
    CHECK(strcmp(out, "") == 0);
}

/* The style ID contract of ui_style_registry.h: supported IDs round-trip, anything else (also a
 * removed style) falls back to Flat, and a new device starts with Glow. */
void test_ui_style_registry(void)
{
    ui_style_kind_t kind;
    CHECK(strcmp(ui_style_name(UI_STYLE_DEFAULT), "glow") == 0);
    CHECK(strcmp(ui_style_name(UI_STYLE_FALLBACK), "flat") == 0);
    CHECK_INT((int)ui_style_count(), 4);
    for (size_t i = 0; ui_style_at(i, &kind); i++) {
        ui_style_kind_t again = UI_STYLE_FALLBACK;
        CHECK(ui_style_lookup(ui_style_name(kind), &again));
        CHECK_INT(again, kind);
    }
    CHECK(!ui_style_at(ui_style_count(), &kind));

    CHECK(!ui_style_lookup("removed_style", &kind));
    CHECK_INT(kind, UI_STYLE_FALLBACK);
    CHECK(strcmp(ui_style_name(ui_style_from_name("removed_style")), "flat") == 0);
    CHECK(!ui_style_lookup("", &kind));
    CHECK(!ui_style_lookup("Glow", &kind));
    CHECK(!ui_style_lookup(NULL, &kind));
    CHECK_INT(kind, UI_STYLE_FALLBACK);
    CHECK(ui_style_lookup("matte", NULL));
}

void test_distance_units(void)
{
    double value = 66000.0;
    CHECK(distance_to_km("m", &value) && fabs(value - 66.0) < 1e-9);
    value = 100.0;
    CHECK(distance_to_km("mi", &value) && fabs(value - 160.9344) < 1e-6);
    value = 195.0;
    CHECK(distance_to_km("km", &value) && value == 195.0);
    value = 195.0;
    CHECK(distance_to_km("", &value) && distance_to_km(NULL, &value) && value == 195.0);
    value = 5.0;
    CHECK(!distance_to_km("kWh", &value) && value == 5.0 && !distance_to_km("m", NULL));

    char out[32];
    CHECK(distance_readout_km("distance", "m", "66000.0", out, sizeof(out)) && strcmp(out, "66 km") == 0);
    CHECK(distance_readout_km("distance", "m", "66450", out, sizeof(out)) && strcmp(out, "66.5 km") == 0);
    CHECK(distance_readout_km("distance", "m", "1000", out, sizeof(out)) && strcmp(out, "1 km") == 0);
    CHECK(distance_readout_km("distance", "m", "-2500", out, sizeof(out)) && strcmp(out, "-2.5 km") == 0);
    CHECK(!distance_readout_km("distance", "m", "999.9", out, sizeof(out)));       /* a real short distance stays */
    CHECK(!distance_readout_km("distance", "km", "66", out, sizeof(out)));
    CHECK(!distance_readout_km("temperature", "m", "66000", out, sizeof(out)));   /* only the distance class */
    CHECK(!distance_readout_km(NULL, "m", "66000", out, sizeof(out)));
    CHECK(!distance_readout_km("distance", "m", "unavailable", out, sizeof(out)));
    CHECK(!distance_readout_km("distance", "m", "66000", out, 0));
}

static uint16_t rgb565_of(uint32_t r, uint32_t g, uint32_t b)
{
    return (uint16_t)(((r & 0xF8U) << 8) | ((g & 0xFCU) << 3) | (b >> 3));
}

void test_cover_scale(void)
{
    uint32_t sum[16 * 4];
    uint16_t cnt[16];
    cover_box_t box;
    uint16_t dst[16];
    uint8_t alpha[16];

    /* shrinking only, sane sizes */
    CHECK(!cover_box_init(&box, 4, 4, 8, 8, sum, cnt));
    CHECK(!cover_box_init(&box, 0, 4, 2, 2, sum, cnt));
    CHECK(!cover_box_init(&box, 4, 4, 0, 2, sum, cnt));
    CHECK(!cover_box_init(&box, 4000, 4000, 1, 1, sum, cnt)); /* 16 million samples per pixel */

    /* 4x4 -> 2x2: each output pixel is the mean of a 2x2 block */
    CHECK(cover_box_init(&box, 4, 4, 2, 2, sum, cnt));
    uint8_t row_a[4 * 3] = {0, 0, 0, 200, 200, 200, 40, 40, 40, 240, 240, 240};
    uint8_t row_b[4 * 3] = {0, 0, 0, 200, 200, 200, 40, 40, 40, 240, 240, 240};
    CHECK(!cover_box_add_rgb24_row(&box, row_a));
    CHECK(cover_box_add_rgb24_row(&box, row_b));
    CHECK_INT((int)cover_box_ready_row(&box), 0);
    cover_box_take_rgb565_row(&box, dst, alpha);
    CHECK_INT(dst[0], rgb565_of(100, 100, 100));
    CHECK_INT(dst[1], rgb565_of(140, 140, 140));
    CHECK_INT(alpha[0], 255);
    CHECK(!cover_box_add_rgb24_row(&box, row_a));
    CHECK(cover_box_add_rgb24_row(&box, row_b));
    CHECK_INT((int)cover_box_ready_row(&box), 1);
    cover_box_take_rgb565_row(&box, dst, NULL);
    CHECK(!cover_box_add_rgb24_row(&box, row_a)); /* rows past the end are ignored */

    /* a one-pixel line survives averaging with its weight (nearest would drop or double it) */
    CHECK(cover_box_init(&box, 8, 1, 2, 1, sum, cnt));
    uint8_t line[8 * 3] = {0};
    line[2 * 3] = line[2 * 3 + 1] = line[2 * 3 + 2] = 255; /* one white pixel in the first half */
    CHECK(cover_box_add_rgb24_row(&box, line));
    cover_box_take_rgb565_row(&box, dst, NULL);
    CHECK_INT(dst[0], rgb565_of(64, 64, 64)); /* 255 / 4 */
    CHECK_INT(dst[1], 0);

    /* a ratio that is not an integer: 5 -> 2 columns splits 3 + 2, every source pixel is used once */
    CHECK(cover_box_init(&box, 5, 5, 2, 2, sum, cnt));
    CHECK_INT(cnt[0] + cnt[1], 5);
    CHECK(cnt[0] >= 2 && cnt[1] >= 2);
    uint8_t flat[5 * 3];
    memset(flat, 90, sizeof(flat));
    int completed = 0;
    for (int y = 0; y < 5; y++) {
        if (cover_box_add_rgb24_row(&box, flat)) {
            uint16_t px[2];
            cover_box_take_rgb565_row(&box, px, NULL);
            CHECK_INT(px[0], rgb565_of(90, 90, 90));
            CHECK_INT(px[1], rgb565_of(90, 90, 90));
            CHECK_INT((int)cover_box_ready_row(&box), completed);
            completed++;
        }
    }
    CHECK_INT(completed, 2);

    /* alpha: transparent pixels do not tint the colour, partial coverage lowers alpha */
    CHECK(cover_box_init(&box, 2, 1, 1, 1, sum, cnt));
    uint8_t rgba[2 * 4] = {255, 0, 0, 255, 0, 255, 0, 0}; /* opaque red, transparent green */
    CHECK(cover_box_add_rgba_row(&box, rgba));
    cover_box_take_rgb565_row(&box, dst, alpha);
    CHECK_INT(dst[0], rgb565_of(255, 0, 0));
    CHECK_INT(alpha[0], 128);

    /* RGB565 input: expansion and repacking are lossless for a uniform colour */
    CHECK(cover_box_init(&box, 4, 2, 2, 1, sum, cnt));
    uint16_t px565[4];
    for (int i = 0; i < 4; i++) px565[i] = rgb565_of(200, 100, 50);
    CHECK(!cover_box_add_rgb565_row(&box, px565));
    CHECK(cover_box_add_rgb565_row(&box, px565));
    cover_box_take_rgb565_row(&box, dst, alpha);
    CHECK_INT(dst[0], px565[0]);
    CHECK_INT(dst[1], px565[0]);

    /* 1:1 is the identity */
    CHECK(cover_box_init(&box, 3, 1, 3, 1, sum, cnt));
    uint8_t ident[3 * 3] = {10, 20, 30, 100, 110, 120, 200, 210, 220};
    CHECK(cover_box_add_rgb24_row(&box, ident));
    cover_box_take_rgb565_row(&box, dst, NULL);
    CHECK_INT(dst[1], rgb565_of(100, 110, 120));
    CHECK_INT(dst[2], rgb565_of(200, 210, 220));
}

void test_cover_guard(void)
{
    const char *base = "http://192.0.2.19:8123";
    CHECK(cover_url_on_origin("http://192.0.2.19:8123", base));
    CHECK(cover_url_on_origin("http://192.0.2.19:8123/api/camera_proxy/camera.x", base));
    CHECK(cover_url_on_origin("http://192.0.2.19:8123?a=1", base));
    CHECK(!cover_url_on_origin("http://192.0.2.19:81234/x", base));          /* other port */
    CHECK(!cover_url_on_origin("http://192.0.2.19:8123.evil.example/x", base)); /* other host */
    CHECK(!cover_url_on_origin("http://192.0.2.19:8123@evil.example/x", base)); /* userinfo trick */
    CHECK(!cover_url_on_origin("https://192.0.2.19:8123/x", base));          /* other scheme */
    CHECK(!cover_url_on_origin("https://i.scdn.co/image/abc", base));
    CHECK(!cover_url_on_origin("http://192.0.2.19:8123/x", ""));
    CHECK(!cover_url_on_origin(NULL, base) && !cover_url_on_origin("x", NULL));

    /* PNG chunk bounds: 4 length + 4 type + data + 4 CRC, no wrap-around with a 32-bit size_t */
    CHECK(cover_png_chunk_fits(8, 33, 13));          /* IHDR: 8 + 12 + 13 = 33 */
    CHECK(!cover_png_chunk_fits(8, 32, 13));
    CHECK(cover_png_chunk_fits(8, 20, 0));
    CHECK(!cover_png_chunk_fits(8, 19, 0));
    CHECK(!cover_png_chunk_fits(30, 20, 0));         /* pos beyond len */
    CHECK(!cover_png_chunk_fits(8, 1000, 0xFFFFFFF5u)); /* 0xFFFFFFF5 + 12 wraps to 1 in 32 bits */
    CHECK(!cover_png_chunk_fits(8, 1000, 0xFFFFFFFFu));
    CHECK(cover_png_chunk_fits(0, 100, 88));

    CHECK(cover_image_size_ok(640, 640, 3000U * 3000U));
    CHECK(!cover_image_size_ok(0, 640, 100) && !cover_image_size_ok(640, 0, 100));
    CHECK(!cover_image_size_ok(65536, 65536, 3000U * 3000U)); /* 2^32 pixels must not wrap to 0 */
    CHECK(cover_image_size_ok(3000, 3000, 3000U * 3000U));
    CHECK(!cover_image_size_ok(3001, 3000, 3000U * 3000U));
}

void test_display_policy(void)
{
    display_policy_t p;
    display_policy_init(&p, 80, 30, 300000);
    const display_policy_env_t idle = {false, false, 0};
    const display_policy_env_t night = {false, true, 5};
    const display_policy_env_t saver = {true, false, 0};

    /* no room-light limit: the levels as configured */
    CHECK_INT(display_policy_wake_level(&p), 80);
    CHECK_INT(display_policy_dim_level(&p, &idle), 30);
    CHECK_INT(display_policy_dim_level(&p, &night), 5); /* night mode replaces the dim level, even 0 = off */
    const display_policy_env_t night_off = {false, true, 0};
    CHECK_INT(display_policy_dim_level(&p, &night_off), 0);

    /* room light: active and dimmed scale, night does not; the floor of 5 % holds */
    display_policy_set_ambient(&p, 50);
    CHECK_INT(display_policy_wake_level(&p), 40);
    CHECK_INT(display_policy_dim_level(&p, &idle), 15);
    CHECK_INT(display_policy_dim_level(&p, &night), 5);
    display_policy_set_ambient(&p, 10);
    CHECK_INT(display_policy_wake_level(&p), 8);
    CHECK_INT(display_policy_dim_level(&p, &idle), 5);   /* 3 would fall under the floor */
    display_policy_set_ambient(&p, 250);                 /* clamped to 100 */
    CHECK_INT(p.ambient_limit_percent, 100);
    display_policy_set_ambient(&p, -3);
    CHECK_INT(p.ambient_limit_percent, 0);
    display_policy_set_ambient(&p, 100);

    /* a change of the room light: awake or dimmed level, hands off at night and under the screen protection */
    CHECK_INT(display_policy_ambient_level(&p, &idle), 80);
    p.dimmed = true;
    CHECK_INT(display_policy_ambient_level(&p, &idle), 30);
    CHECK_INT(display_policy_ambient_level(&p, &night), -1);
    CHECK_INT(display_policy_ambient_level(&p, &saver), -1);
    p.dimmed = false;

    /* waiting to be woken: dimmed, protected, or sitting at the night level */
    CHECK(!display_policy_is_dimmed(&p, &idle, 80));
    CHECK(display_policy_is_dimmed(&p, &saver, 80));
    CHECK(display_policy_is_dimmed(&p, &night, 5));
    CHECK(display_policy_is_dimmed(&p, &night, 0));
    CHECK(!display_policy_is_dimmed(&p, &night, 40)); /* night mode on, but touched awake */
    p.dimmed = true;
    CHECK(display_policy_is_dimmed(&p, &idle, 30));

    /* configuration from the settings: clamped levels and timeout */
    display_policy_configure(&p, 150, 0, 1);
    CHECK_INT(p.active_percent, 100);
    CHECK_INT(p.dim_percent, 1);
    CHECK_INT((int)p.dim_timeout_ms, 5000);
    display_policy_configure(&p, 60, 20, 99999);
    CHECK_INT(p.active_percent, 60);
    CHECK_INT(p.dim_percent, 20);
    CHECK_INT((int)p.dim_timeout_ms, 3600000);
    display_policy_configure(&p, 60, 20, 120);
    CHECK_INT((int)p.dim_timeout_ms, 120000);
    CHECK_INT(display_policy_clamp_percent(-1), 0);
    CHECK_INT(display_policy_clamp_percent(101), 100);
    CHECK_INT(display_policy_clamp_percent(42), 42);
}
