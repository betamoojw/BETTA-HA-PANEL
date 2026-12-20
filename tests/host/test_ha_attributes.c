/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "ha/ha_attr_serialize.h"
#include "ha/ha_attrs_compact.h"
#include "util/iso_time.h"

/* ---- generic attributes_json overflow fallback ------------------------------------------------ */

/* A ~13 KB Solcast-forecast-like attributes object: real fields plus a large filler value standing
 * in for hourly forecast data, similar in shape to the sensor that originally found this bug (see
 * the "solar-forecast-attrs-truncation-plan" development note). */
static cJSON *build_oversized_attrs(void)
{
    cJSON *attrs = cJSON_CreateObject();
    cJSON_AddStringToObject(attrs, "device_class", "energy");
    cJSON_AddStringToObject(attrs, "unit_of_measurement", "kWh");
    cJSON_AddStringToObject(attrs, "friendly_name", "Solcast PV Forecast Today");

    char *filler = (char *)malloc(13000);
    if (filler != NULL) {
        memset(filler, 'a', 12999);
        filler[12999] = '\0';
        cJSON_AddStringToObject(attrs, "detailedHourly", filler);
        free(filler);
    }
    return attrs;
}

void test_iso_time_and_forecast_series(void)
{
    int64_t at = 0;
    int64_t utc = 0, local = 0, frac = 0;
    CHECK(iso_time_parse("2026-09-28T22:00:00Z", &utc));
    CHECK(iso_time_parse("2026-09-29T00:00:00+02:00", &local) && local == utc);
    CHECK(iso_time_parse("2026-09-28T22:00:00.250Z", &frac) && frac == utc);
    CHECK(iso_time_parse("2026-09-28T17:30:00-04:30", &at) && at == utc);
    CHECK(!iso_time_parse("2026-13-01T00:00:00Z", &at) && !iso_time_parse("yesterday", &at) && !iso_time_parse(NULL, &at));
    CHECK(!iso_time_parse("2026-09-28T22:00:00+25:00", &at));

    /* Solcast-style attributes far bigger than attributes_json: only the compact series and the audited keys stay. */
    cJSON *attrs = cJSON_CreateObject();
    cJSON_AddStringToObject(attrs, "unit_of_measurement", "kWh");
    cJSON_AddStringToObject(attrs, "friendly_name", "Forecast today");
    cJSON *series = cJSON_AddArrayToObject(attrs, "detailedForecast");
    for (int i = 0; i < 48; i++) {
        cJSON *item = cJSON_CreateObject();
        char start[40];
        snprintf(start, sizeof(start), "2026-09-29T%02d:%02d:00+02:00", i / 2, (i % 2) * 30);
        cJSON_AddStringToObject(item, "period_start", start);
        cJSON_AddNumberToObject(item, "pv_estimate", i == 26 ? 7.3699 : 0.0);
        cJSON_AddNumberToObject(item, "pv_estimate10", 1.0);
        cJSON_AddItemToArray(series, item);
    }
    cJSON *padding = cJSON_AddArrayToObject(attrs, "detailedHourly");
    for (int i = 0; i < 300; i++) cJSON_AddItemToArray(padding, cJSON_CreateString("0123456789012345678901234567890123456789"));
    char out[APP_HA_ATTRS_MAX_LEN];
    CHECK(ha_attrs_build_generic_overflow_fallback(attrs, out, sizeof(out)));
    cJSON *kept = cJSON_Parse(out);
    CHECK(kept != NULL);
    if (kept != NULL) {
        int64_t first = 0;
        CHECK(iso_time_parse("2026-09-29T00:00:00+02:00", &first));
        CHECK((int64_t)cJSON_GetObjectItemCaseSensitive(kept, "fc_t0")->valuedouble == first);
        CHECK((int)cJSON_GetObjectItemCaseSensitive(kept, "fc_step")->valuedouble == 1800);
        cJSON *kw = cJSON_GetObjectItemCaseSensitive(kept, "fc_kw");
        CHECK(cJSON_GetArraySize(kw) == 48 && fabs(cJSON_GetArrayItem(kw, 26)->valuedouble - 7.37) < 1e-9);
        CHECK(cJSON_GetObjectItemCaseSensitive(kept, "detailedForecast") == NULL);
        CHECK(strcmp(cJSON_GetObjectItemCaseSensitive(kept, "unit_of_measurement")->valuestring, "kWh") == 0);
        cJSON_Delete(kept);
    }
    /* An uneven series is not compacted (better nothing than shifted values). */
    cJSON_DeleteItemFromArray(series, 10);
    CHECK(ha_attrs_build_generic_overflow_fallback(attrs, out, sizeof(out)));
    kept = cJSON_Parse(out);
    CHECK(kept != NULL && cJSON_GetObjectItemCaseSensitive(kept, "fc_kw") == NULL);
    cJSON_Delete(kept);
    cJSON_Delete(attrs);
}

void test_ha_attrs_fallback(void)
{
    /* Oversized attrs (~13 KB): the object itself does not fit APP_HA_ATTRS_MAX_LEN (1280), so this is
     * exactly the case ha_client.c calls the fallback for once its own verbatim copy overflows. */
    cJSON *big = build_oversized_attrs();
    char out[APP_HA_ATTRS_MAX_LEN];
    memset(out, 0xAA, sizeof(out)); /* poison: a bug that leaves bytes untouched must not look valid */
    bool kept_any = ha_attrs_build_generic_overflow_fallback(big, out, sizeof(out));
    CHECK(kept_any);
    CHECK(strlen(out) < sizeof(out)); /* still null-terminated well inside the buffer */

    cJSON *parsed = cJSON_Parse(out); /* valid JSON: the whole point of this fallback */
    CHECK(parsed != NULL);
    if (parsed != NULL) {
        cJSON *dc = cJSON_GetObjectItemCaseSensitive(parsed, "device_class");
        cJSON *unit = cJSON_GetObjectItemCaseSensitive(parsed, "unit_of_measurement");
        cJSON *name = cJSON_GetObjectItemCaseSensitive(parsed, "friendly_name");
        CHECK(cJSON_IsString(dc) && strcmp(dc->valuestring, "energy") == 0);
        CHECK(cJSON_IsString(unit) && strcmp(unit->valuestring, "kWh") == 0);
        CHECK(cJSON_IsString(name) && strcmp(name->valuestring, "Solcast PV Forecast Today") == 0);
        /* The oversized field that caused the overflow is deliberately not in the audited field set. */
        CHECK(cJSON_GetObjectItemCaseSensitive(parsed, "detailedHourly") == NULL);
        cJSON_Delete(parsed);
    }
    cJSON_Delete(big);

    /* A normal, small attributes object (e.g. a plain temperature sensor): still produces valid JSON
     * with the fields present, so a caller does not need special-case logic for "was this the
     * overflow path or not" -- it never actually reaches this function in that case (ha_client.c only
     * calls it once its own copy overflowed), but the function's own behavior is unconditional. */
    cJSON *small = cJSON_CreateObject();
    cJSON_AddStringToObject(small, "unit_of_measurement", "\xc2\xb0" "C");
    cJSON_AddStringToObject(small, "friendly_name", "Living Room Temperature");
    char out2[APP_HA_ATTRS_MAX_LEN];
    CHECK(ha_attrs_build_generic_overflow_fallback(small, out2, sizeof(out2)));
    cJSON *parsed2 = cJSON_Parse(out2);
    CHECK(parsed2 != NULL);
    if (parsed2 != NULL) {
        cJSON *unit = cJSON_GetObjectItemCaseSensitive(parsed2, "unit_of_measurement");
        CHECK(cJSON_IsString(unit) && strcmp(unit->valuestring, "\xc2\xb0" "C") == 0);
        cJSON_Delete(parsed2);
    }
    cJSON_Delete(small);

    /* None of the four audited fields present: falls back to "{}", not an empty/garbage buffer. */
    cJSON *none = cJSON_CreateObject();
    cJSON_AddStringToObject(none, "some_other_field", "value");
    char out3[APP_HA_ATTRS_MAX_LEN];
    memset(out3, 0xAA, sizeof(out3));
    CHECK(!ha_attrs_build_generic_overflow_fallback(none, out3, sizeof(out3)));
    CHECK(strcmp(out3, "{}") == 0);
    cJSON_Delete(none);

    /* Defensive callers: NULL/non-object input and a too-small buffer never crash or leave garbage. */
    char out4[APP_HA_ATTRS_MAX_LEN];
    memset(out4, 0xAA, sizeof(out4));
    CHECK(!ha_attrs_build_generic_overflow_fallback(NULL, out4, sizeof(out4)));
    CHECK(strcmp(out4, "{}") == 0);

    cJSON *has_fields = cJSON_CreateObject();
    cJSON_AddStringToObject(has_fields, "device_class", "energy");
    char tiny[4]; /* too small even for {"device_class":"energy"} */
    memset(tiny, 0xAA, sizeof(tiny));
    CHECK(!ha_attrs_build_generic_overflow_fallback(has_fields, tiny, sizeof(tiny)));
    CHECK(strcmp(tiny, "{}") == 0);
    cJSON_Delete(has_fields);
}

/* ---- Home Assistant attribute serializers --------------------------------------------------- */

void test_ha_attr_serializers(void)
{
    typedef bool (*serializer_t)(cJSON *, char *, size_t);
    const struct {
        serializer_t serialize;
        const char *input;
        const char *kept;
        const char *dropped;
    } cases[] = {
        {ha_client_serialize_weather_attrs_compact,
         "{\"temperature\":21,\"humidity\":45,\"unused\":123}", "temperature", "unused"},
        {ha_client_serialize_climate_attrs_compact,
         "{\"target_temperature\":22,\"hvac_action\":\"heating\",\"unused\":123}", "temperature", "unused"},
        {ha_client_serialize_media_player_attrs_compact,
         "{\"volume_level\":0.4,\"media_title\":\"Track\",\"unused\":123}", "media_title", "unused"},
        {ha_client_serialize_sonos_favorites_attrs_compact,
         "{\"items\":{\"one\":\"Station\"},\"unused\":123}", "items", "unused"},
        {ha_client_serialize_light_attrs_compact,
         "{\"brightness\":128,\"effect_list\":[\"A\",\"B\"],\"unused\":123}", "brightness", "unused"},
        {ha_client_serialize_cover_attrs_compact,
         "{\"current_position\":50,\"unused\":123}", "current_position", "unused"},
        {ha_client_serialize_cover_attrs_compact,
         "{\"device_class\":\"shutter\",\"unused\":123}", "device_class", "unused"},
        {ha_client_serialize_media_player_attrs_compact,
         "{\"device_class\":\"speaker\",\"unused\":123}", "device_class", "unused"},
        {ha_client_serialize_fan_attrs_compact,
         "{\"percentage\":80,\"unused\":123}", "percentage", "unused"},
        {ha_client_serialize_image_attrs_compact,
         "{\"entity_picture\":\"/image\",\"unused\":123}", "entity_picture", "unused"},
        {ha_client_serialize_alarm_attrs_compact,
         "{\"supported_features\":7,\"code_format\":\"number\",\"changed_by\":\"x\"}", "code_format", "changed_by"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        cJSON *src = cJSON_Parse(cases[i].input);
        char out[APP_HA_ATTRS_MAX_LEN] = {0};
        CHECK(src != NULL);
        if (src == NULL) {
            continue;
        }
        CHECK(cases[i].serialize(src, out, sizeof(out)));
        cJSON *parsed = cJSON_Parse(out);
        CHECK(cJSON_IsObject(parsed));
        if (cJSON_IsObject(parsed)) {
            CHECK(cJSON_GetObjectItemCaseSensitive(parsed, cases[i].kept) != NULL);
            CHECK(cJSON_GetObjectItemCaseSensitive(parsed, cases[i].dropped) == NULL);
        }
        cJSON_Delete(parsed);
        cJSON_Delete(src);
    }

    /* The media-player widget's shuffle and repeat buttons read these two attributes. */
    cJSON *player = cJSON_Parse("{\"shuffle\":true,\"repeat\":\"one\",\"supported_features\":294912,\"unused\":1}");
    char out[APP_HA_ATTRS_MAX_LEN] = {0};
    CHECK(ha_client_serialize_media_player_attrs_compact(player, out, sizeof(out)));
    cJSON *compact_player = cJSON_Parse(out);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(compact_player, "shuffle")));
    CHECK(strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(compact_player, "repeat")), "one") == 0);
    CHECK_INT((int)cJSON_GetObjectItemCaseSensitive(compact_player, "supported_features")->valuedouble, 294912);
    cJSON_Delete(compact_player);
    cJSON_Delete(player);

    cJSON *light = cJSON_Parse("{\"brightness\":128,\"effect_list\":[\"A\"]}");
    CHECK(ha_client_serialize_light_attrs_compact(light, out, sizeof(out)));
    cJSON *compact_light = cJSON_Parse(out);
    CHECK(cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(compact_light, "effect_list")));
    CHECK_INT(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(compact_light, "effect_list")), 1);
    cJSON_Delete(compact_light);
    cJSON_Delete(light);

    cJSON *weather = cJSON_Parse(
        "{\"temperature\":21,\"forecast_daily\":["
        "{\"date\":\"2026-09-25\",\"native_temperature\":20,\"unused\":1},"
        "{\"date\":\"2026-09-26\",\"temperature\":19}]}");
    CHECK(ha_client_serialize_weather_attrs_compact(weather, out, sizeof(out)));
    cJSON *compact_weather = cJSON_Parse(out);
    cJSON *forecast = cJSON_GetObjectItemCaseSensitive(compact_weather, "forecast");
    CHECK_INT(cJSON_GetArraySize(forecast), 2);
    cJSON *first = cJSON_GetArrayItem(forecast, 0);
    CHECK(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(first, "datetime")));
    CHECK(cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(first, "temperature")));
    CHECK(cJSON_GetObjectItemCaseSensitive(first, "unused") == NULL);
    cJSON_Delete(compact_weather);
    cJSON_Delete(weather);

    cJSON *response = cJSON_Parse(
        "{\"response\":{\"service_response\":{\"weather.home\":{\"forecast\":["
        "{\"datetime\":\"2026-09-25\",\"temperature\":20,\"unused\":1}]}}}}");
    cJSON *found = ha_client_find_compact_weather_forecast(response, "weather.home");
    CHECK_INT(cJSON_GetArraySize(found), 1);
    CHECK(cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(found, 0), "unused") == NULL);
    cJSON_Delete(found);
    cJSON_Delete(response);

    strcpy(out, "{\"humidity\":50}");
    CHECK(!ha_client_weather_attrs_has_forecast_json(out));
    cJSON *new_forecast = cJSON_Parse("[{\"datetime\":\"2026-09-25\"}]");
    CHECK(ha_client_append_compact_forecast_to_attrs_json(out, sizeof(out), new_forecast));
    CHECK(ha_client_weather_attrs_has_forecast_json(out));
    found = ha_client_extract_compact_forecast_from_attrs_json(out);
    CHECK_INT(cJSON_GetArraySize(found), 1);
    cJSON_Delete(found);
    char tiny[17] = "{\"humidity\":50}";
    new_forecast = cJSON_Parse("[{\"datetime\":\"2026-09-25\"}]");
    CHECK(!ha_client_append_compact_forecast_to_attrs_json(tiny, sizeof(tiny), new_forecast));
    CHECK(strcmp(tiny, "{\"humidity\":50}") == 0);

    cJSON *seven = cJSON_CreateObject();
    cJSON *seven_items = cJSON_AddArrayToObject(seven, "forecast");
    for (int i = 0; i < 8; i++) {
        cJSON *day = cJSON_CreateObject();
        cJSON_AddNumberToObject(day, "temperature", i);
        cJSON_AddItemToArray(seven_items, day);
    }
    found = ha_client_find_compact_weather_forecast(seven, "weather.home");
    CHECK_INT(cJSON_GetArraySize(found), 7);
    cJSON_Delete(found);
    cJSON_Delete(seven);

    char report[1024] = "Wetterbericht **12:00 Uhr**\n\nHeute ist es heiter.\n\n";
    size_t report_len = strlen(report);
    memset(report + report_len, 'x', 450);
    report[report_len + 450] = '\0';
    strcat(report, "\n\nDetaillierter Wetterablauf\nHeute scheint die Sonne.");
    cJSON *report_attrs = cJSON_CreateObject();
    cJSON_AddStringToObject(report_attrs, "data", report);
    CHECK(ha_client_attrs_is_weather_report(report_attrs));
    CHECK(ha_client_serialize_weather_report_compact(report_attrs, out, sizeof(out)));
    cJSON *compact_report = cJSON_Parse(out);
    CHECK(cJSON_IsString(cJSON_GetObjectItemCaseSensitive(compact_report, "s")));
    CHECK(cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(compact_report, "d")));
    CHECK(strcmp(cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(compact_report, "d"), "4")->valuestring,
                 "Heute scheint die Sonne.") == 0);
    cJSON_Delete(compact_report);
    cJSON_Delete(report_attrs);
}
