/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "layout/layout_validate.h"
#include "layout/widget_types.h"
#include "util/entity_id.h"
#include "util/notification_parse.h"

/* ---- layout validation ----------------------------------------------------------------------- */

/* A one-widget layout; `body` is the widget JSON without braces. */
static int validate_widget(const char *body, layout_validation_result_t *result)
{
    char json[1024];
    snprintf(json, sizeof(json),
        "{\"version\":1,\"pages\":[{\"id\":\"p1\",\"title\":\"T\",\"widgets\":[{\"id\":\"w1\",%s}]}]}", body);
    layout_validation_clear(result);
    return layout_validate_json(json, result) ? 1 : 0;
}

static void expect_valid(const char *label, const char *body)
{
    layout_validation_result_t r;
    const int ok = validate_widget(body, &r);
    host_checks++;
    if (!ok) {
        host_failures++;
        printf("FAIL %s should be valid: %s\n", label, r.count > 0 ? r.messages[0] : "(no message)");
    }
}

static void expect_invalid(const char *label, const char *body, const char *message_part)
{
    layout_validation_result_t r;
    const int ok = validate_widget(body, &r);
    host_checks++;
    if (ok) {
        host_failures++;
        printf("FAIL %s should be rejected\n", label);
        return;
    }
    if (message_part != NULL) {
        bool found = false;
        for (uint16_t i = 0; i < r.count; i++) {
            if (strstr(r.messages[i], message_part) != NULL) {
                found = true;
            }
        }
        host_checks++;
        if (!found) {
            host_failures++;
            printf("FAIL %s: no message contains \"%s\" (first: %s)\n", label, message_part,
                r.count > 0 ? r.messages[0] : "(none)");
        }
    }
}

void test_layout(void)
{
    layout_validation_result_t r;
    layout_validation_clear(&r);
    CHECK(!layout_validate_json("{\"version\":2,\"pages\":[]}", &r));
    layout_validation_clear(&r);
    CHECK(!layout_validate_json("not json", &r));

    /* the Energy page's detail presentation: popup (default, not stored) or side; anything else is refused */
    {
        const char *tpl = "{\"version\":1,\"pages\":[{\"id\":\"e1\",\"title\":\"E\",\"type\":\"energy_dashboard\","
                          "\"widgets\":[],\"energy\":{\"source\":\"ha_energy\",\"details\":%s}}]}";
        const char *values[] = {"\"side\"", "\"popup\"", "\"wide\"", "1", "null"};
        const bool accepted[] = {true, true, false, false, false};
        for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
            char json[256];
            snprintf(json, sizeof(json), tpl, values[i]);
            layout_validation_clear(&r);
            const bool ok = layout_validate_json(json, &r);
            if (ok != accepted[i]) { host_failures++; printf("FAIL energy.details %s: validator said %d\n", values[i], (int)ok); }
        }
    }

    const char *rect = "\"rect\":{\"x\":0,\"y\":0,\"w\":290,\"h\":200}";
    const char *row = "\"rect\":{\"x\":0,\"y\":0,\"w\":260,\"h\":90}"; /* binary and contact tiles are at most 160 px high */
    char body[1024];

#define W(fmt, ...) (snprintf(body, sizeof(body), fmt, __VA_ARGS__), body)
    expect_valid("light tile", W("\"type\":\"light_tile\",\"title\":\"L\",\"entity_id\":\"light.a\",%s", rect));
    expect_valid("alarm tile actions", W("\"type\":\"alarm_tile\",\"title\":\"A\",\"entity_id\":\"alarm_control_panel.a\",\"alarm_actions\":[\"arm_home\"],%s", rect));
    expect_invalid("alarm tile bad action", W("\"type\":\"alarm_tile\",\"title\":\"A\",\"entity_id\":\"alarm_control_panel.a\",\"alarm_actions\":[\"trigger\"],%s", rect), "alarm_actions");
    expect_valid("sensor format", W("\"type\":\"sensor\",\"title\":\"S\",\"entity_id\":\"sensor.a\",\"sensor_format\":\"relative\",%s", rect));
    expect_valid("sensor duration format", W("\"type\":\"sensor\",\"title\":\"S\",\"entity_id\":\"sensor.a\",\"sensor_format\":\"clock\",%s", rect));
    expect_invalid("sensor bad format", W("\"type\":\"sensor\",\"title\":\"S\",\"entity_id\":\"sensor.a\",\"sensor_format\":\"iso\",%s", rect), "sensor_format");
    expect_invalid("sensor empty format", W("\"type\":\"sensor\",\"title\":\"S\",\"entity_id\":\"sensor.a\",\"sensor_format\":\"\",%s", rect), "sensor_format");
    expect_valid("sensor unit", W("\"type\":\"sensor\",\"title\":\"S\",\"entity_id\":\"sensor.a\",\"sensor_unit\":\"degree\",%s", rect));
    expect_invalid("sensor bad unit", W("\"type\":\"sensor\",\"title\":\"S\",\"entity_id\":\"sensor.a\",\"sensor_unit\":\"kW\",%s", rect), "sensor_unit");
    expect_invalid("sensor empty unit", W("\"type\":\"sensor\",\"title\":\"S\",\"entity_id\":\"sensor.a\",\"sensor_unit\":\"\",%s", rect), "sensor_unit");
    expect_invalid("unknown type", W("\"type\":\"nope\",\"title\":\"L\",\"entity_id\":\"light.a\",%s", rect), NULL);
    expect_invalid("light tile with a sensor", W("\"type\":\"light_tile\",\"title\":\"L\",\"entity_id\":\"sensor.a\",%s", rect), "must be light.*");
    expect_invalid("button with a light", W("\"type\":\"button\",\"title\":\"B\",\"entity_id\":\"light.a\",%s", rect), "must be switch.* or media_player.*");
    expect_invalid("too small",
        "\"type\":\"light_tile\",\"title\":\"L\",\"entity_id\":\"light.a\",\"rect\":{\"x\":0,\"y\":0,\"w\":10,\"h\":10}", NULL);

    const char *forecast_rect = "\"rect\":{\"x\":0,\"y\":0,\"w\":320,\"h\":300}";
    expect_valid("forecast days", W("\"type\":\"weather_tile\",\"weather_view\":\"days\",\"entity_id\":\"weather.a\",%s", forecast_rect));
    expect_valid("legacy forecast type", W("\"type\":\"weather_3day\",\"entity_id\":\"weather.a\",%s", forecast_rect));
    expect_valid("auto forecast", W("\"type\":\"weather_tile\",\"entity_id\":\"weather.a\",\"forecast_days\":0,%s", forecast_rect));
    expect_valid("six days", W("\"type\":\"weather_tile\",\"entity_id\":\"weather.a\",\"forecast_days\":6,%s", forecast_rect));
    expect_valid("seven days", W("\"type\":\"weather_tile\",\"entity_id\":\"weather.a\",\"forecast_days\":7,%s", forecast_rect));
    expect_valid("solar seven days with day 6 and 7", W("\"type\":\"solar_forecast\",\"entity_id\":\"sensor.a\",\"forecast_day_6_entity_id\":\"sensor.d6\",\"forecast_day_7_entity_id\":\"sensor.d7\",\"forecast_days\":7,%s", forecast_rect));
    expect_invalid("solar day 7 needs a sensor", W("\"type\":\"solar_forecast\",\"entity_id\":\"sensor.a\",\"forecast_day_7_entity_id\":\"light.d7\",%s", forecast_rect), "forecast_day_7_entity_id");
    expect_invalid("fractional days", W("\"type\":\"weather_tile\",\"entity_id\":\"weather.a\",\"forecast_days\":2.5,%s", forecast_rect), "forecast_days");
    expect_invalid("too many days", W("\"type\":\"weather_tile\",\"entity_id\":\"weather.a\",\"forecast_days\":8,%s", forecast_rect), "forecast_days");
    expect_invalid("string days", W("\"type\":\"weather_tile\",\"entity_id\":\"weather.a\",\"forecast_days\":\"auto\",%s", forecast_rect), "forecast_days");
    expect_invalid("bad alignment", W("\"type\":\"solar_forecast\",\"entity_id\":\"sensor.a\",\"align_forecast\":1,%s", forecast_rect), "align_forecast");
    /* Binary tile: door look, and the legacy contact tile. */
    expect_valid("binary door look",
        W("\"type\":\"binary_tile\",\"title\":\"D\",\"entity_id\":\"binary_sensor.d\",\"display_mode\":\"door\",%s", row));
    expect_valid("binary event", W("\"type\":\"binary_tile\",\"title\":\"B\",\"entity_id\":\"event.b\",%s", row));
    expect_invalid("binary bad display mode",
        W("\"type\":\"binary_tile\",\"title\":\"D\",\"entity_id\":\"binary_sensor.d\",\"display_mode\":\"bogus\",%s", row),
        "display_mode");
    expect_valid("legacy contact tile", W("\"type\":\"contact_tile\",\"title\":\"D\",\"entity_id\":\"binary_sensor.d\",%s", row));
    expect_valid("contact history", W("\"type\":\"contact_tile\",\"title\":\"D\",\"entity_id\":\"binary_sensor.d\",\"history_popup\":true,%s", row));
    expect_invalid("history must be boolean", W("\"type\":\"binary_tile\",\"title\":\"D\",\"entity_id\":\"binary_sensor.d\",\"history_popup\":\"yes\",%s", row), "history_popup");
    expect_invalid("history on unsupported tile", W("\"type\":\"scene_tile\",\"title\":\"D\",\"entity_id\":\"scene.d\",\"history_popup\":true,%s", row), "history_popup");

    /* Energy timeline: statistic ids of energy counters, grid import required, scales up to a whole page. */
    const char *timeline_rect = "\"rect\":{\"x\":0,\"y\":0,\"w\":320,\"h\":220}";
    expect_valid("energy timeline",
        W("\"type\":\"energy_timeline\",\"title\":\"T\",\"entity_id\":\"sensor.imp\",\"secondary_entity_id\":\"sensor.exp\","
          "\"tertiary_entity_id\":\"sensor.sun\",%s", timeline_rect));
    CHECK(test_energy_timeline_colors());
    expect_valid("energy timeline grid only", W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",%s", timeline_rect));
    expect_valid("energy timeline full page",
        W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"rect\":{\"x\":0,\"y\":0,\"w\":%d,\"h\":%d}",
          APP_CONTENT_BOX_WIDTH, APP_CONTENT_BOX_HEIGHT));
    expect_invalid("energy timeline without grid import", W("\"type\":\"energy_timeline\",%s", timeline_rect), "grid import");
    expect_invalid("energy timeline export not a sensor",
        W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"secondary_entity_id\":\"light.x\",%s", timeline_rect), "grid export");
    expect_valid("energy timeline with battery and forecast",
        W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"battery_charge_entity_id\":\"sensor.c\","
          "\"battery_discharge_entity_id\":\"sensor.d\",\"battery_soc_entity_id\":\"sensor.soc\","
          "\"forecast_today_entity_id\":\"sensor.fc\",%s", timeline_rect));
    expect_valid("energy timeline nested rings",
        W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"style_variant\":\"nested\",%s", timeline_rect));
    expect_invalid("energy timeline unknown look",
        W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"style_variant\":\"donut\",%s", timeline_rect),
        "default|nested");
    expect_invalid("energy timeline half a battery",
        W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"battery_charge_entity_id\":\"sensor.c\",%s", timeline_rect),
        "go together");
    expect_invalid("energy timeline soc not a sensor",
        W("\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"battery_soc_entity_id\":\"light.x\",%s", timeline_rect),
        "battery_soc_entity_id");
    expect_invalid("energy timeline too small",
        "\"type\":\"energy_timeline\",\"entity_id\":\"sensor.imp\",\"rect\":{\"x\":0,\"y\":0,\"w\":200,\"h\":150}", NULL);

    /* Stocks & ETFs: up to eight sensors, its options. */
    const char *stock_rect = "\"rect\":{\"x\":0,\"y\":0,\"w\":300,\"h\":200}";
    expect_valid("stock quotes list", W("\"type\":\"stock_quotes\",\"entity_id\":\"sensor.a\",\"stock_entities\":"
        "[\"sensor.b\",\"sensor.c\"],\"stock_view\":\"grid\",\"stock_period\":\"ytd\",\"stock_delta\":\"both\","
        "\"stock_ticker\":true,%s", stock_rect));
    expect_invalid("stock quotes nine", W("\"type\":\"stock_quotes\",\"entity_id\":\"sensor.a\",\"stock_entities\":"
        "[\"sensor.b\",\"sensor.c\",\"sensor.d\",\"sensor.e\",\"sensor.f\",\"sensor.g\",\"sensor.h\",\"sensor.i\"],%s", stock_rect),
        "at most 7");
    expect_invalid("stock quotes not a sensor", W("\"type\":\"stock_quotes\",\"entity_id\":\"sensor.a\",\"stock_entities\":"
        "[\"light.b\"],%s", stock_rect), "stock_entities");
    expect_invalid("stock quotes period", W("\"type\":\"stock_quotes\",\"entity_id\":\"sensor.a\",\"stock_period\":\"max\",%s",
        stock_rect), "stock_period");
    expect_invalid("stock quotes view", W("\"type\":\"stock_quotes\",\"entity_id\":\"sensor.a\",\"stock_view\":\"tiles\",%s",
        stock_rect), "stock_view");
    expect_invalid("stock quotes ticker", W("\"type\":\"stock_quotes\",\"entity_id\":\"sensor.a\",\"stock_ticker\":1,%s",
        stock_rect), "stock_ticker");
    expect_invalid("stock quotes without a quote", W("\"type\":\"stock_quotes\",%s", stock_rect), NULL);

    /* Room card extra field: old layouts, valid choices, and every way to get it wrong. */
    const char *room_rect = "\"rect\":{\"x\":0,\"y\":0,\"w\":240,\"h\":140}";
    expect_valid("room card without an extra field", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",%s", room_rect));
    expect_valid("room card default extra", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_extra_mode\":\"default\",%s", room_rect));
    expect_valid("room card humidity", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_entities\":[\"sensor.h\"],"
                                       "\"room_extra_mode\":\"humidity\",\"room_extra_entity_id\":\"sensor.h\",%s", room_rect));
    expect_valid("room card cover on the primary entity", W("\"type\":\"room_tile\",\"entity_id\":\"cover.c\","
                                       "\"room_extra_mode\":\"cover\",\"room_extra_entity_id\":\"cover.c\",%s", room_rect));
    expect_valid("room card media player", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_entities\":[\"light.l\",\"media_player.tv\"],"
                                       "\"room_extra_mode\":\"media_player\",\"room_extra_entity_id\":\"media_player.tv\",%s", room_rect));
    expect_invalid("room card unknown extra mode", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_extra_mode\":\"lights\",%s", room_rect),
                   "room_extra_mode must be");
    expect_invalid("room card extra without entity", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_extra_mode\":\"cover\",%s", room_rect),
                   "room_extra_entity_id is required");
    expect_invalid("room card wrong domain", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_entities\":[\"light.l\"],"
                                       "\"room_extra_mode\":\"cover\",\"room_extra_entity_id\":\"light.l\",%s", room_rect), "does not fit");
    expect_invalid("room card extra not on the card", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_entities\":[\"sensor.h\"],"
                                       "\"room_extra_mode\":\"humidity\",\"room_extra_entity_id\":\"sensor.other\",%s", room_rect),
                   "must be the room");
    expect_invalid("room card extra mode not a string", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_extra_mode\":3,%s", room_rect),
                   "room_extra_mode must be");
    expect_valid("room card controls on", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_entities\":[\"light.l\"],\"room_controls\":true,%s", room_rect));
    expect_invalid("room card controls not a boolean", W("\"type\":\"room_tile\",\"entity_id\":\"sensor.t\",\"room_controls\":\"yes\",%s", room_rect),
                   "room_controls must be true or false");

    /* The same fields on the rooms of a house dashboard page. */
    {
        layout_validation_result_t hr;
        const char *good = "{\"version\":1,\"pages\":[{\"id\":\"h\",\"type\":\"house_dashboard\",\"title\":\"H\",\"house\":{\"rooms\":["
            "{\"name\":\"Kitchen\",\"entity_id\":\"sensor.t\",\"room_entities\":[\"cover.c\"],"
            "\"room_extra_mode\":\"cover\",\"room_extra_entity_id\":\"cover.c\"},"
            "{\"name\":\"Old room\",\"entity_id\":\"sensor.t2\"}]}}]}";
        layout_validation_clear(&hr);
        host_checks++;
        if (!layout_validate_json(good, &hr)) { host_failures++; printf("FAIL house rooms with an extra field: %s\n", hr.count ? hr.messages[0] : "?"); }
        const char *bad = "{\"version\":1,\"pages\":[{\"id\":\"h\",\"type\":\"house_dashboard\",\"title\":\"H\",\"house\":{\"rooms\":["
            "{\"name\":\"Kitchen\",\"entity_id\":\"sensor.t\",\"room_extra_mode\":\"cover\",\"room_extra_entity_id\":\"cover.absent\"}]}}]}";
        layout_validation_clear(&hr);
        host_checks++;
        if (layout_validate_json(bad, &hr) || hr.count == 0 || strstr(hr.messages[0], "must be the room") == NULL) {
            host_failures++;
            printf("FAIL a house room's extra entity outside the card is rejected (%d: %s)\n", (int)hr.count, hr.count ? hr.messages[0] : "-");
        }
    }

    /* Fan tile may be tall (large look). */
    const int tall_height = APP_CONTENT_BOX_HEIGHT < 420 ? APP_CONTENT_BOX_HEIGHT : 420;
    snprintf(body, sizeof(body),
        "\"type\":\"fan_tile\",\"title\":\"F\",\"entity_id\":\"fan.f\",\"rect\":{\"x\":0,\"y\":0,\"w\":340,\"h\":%d}",
        tall_height);
    expect_valid("large fan", body);

    /* Car tile extras: pre-conditioning, lock status, interior temperature. */
    char car[256];
    snprintf(car, sizeof(car),
        "\"type\":\"car_widget\",\"title\":\"C\",\"entity_id\":\"sensor.soc\",\"rect\":{\"x\":0,\"y\":0,\"w\":330,\"h\":%d}",
        tall_height);
    expect_valid("car without extras", W("%s", car));
    expect_valid("car with all extras",
        W("%s,\"precond_entity_id\":\"climate.c\",\"lock_entity_id\":\"binary_sensor.l\",\"interior_temp_entity_id\":\"sensor.t\"", car));
    expect_valid("car precond select", W("%s,\"precond_entity_id\":\"select.seat\"", car));
    expect_valid("car lock entity", W("%s,\"lock_entity_id\":\"lock.door\"", car));
    expect_invalid("car precond wrong domain", W("%s,\"precond_entity_id\":\"sensor.x\"", car), "precond_entity_id");
    expect_invalid("car lock wrong domain", W("%s,\"lock_entity_id\":\"light.x\"", car), "lock_entity_id");
    expect_invalid("car temp wrong domain", W("%s,\"interior_temp_entity_id\":\"switch.x\"", car), "interior_temp_entity_id");

    /* Vacuum tile: optional battery sensor and the long-press history popup. */
    char vac[256];
    snprintf(vac, sizeof(vac),
        "\"type\":\"vacuum_tile\",\"title\":\"V\",\"entity_id\":\"vacuum.v\",\"rect\":{\"x\":0,\"y\":0,\"w\":300,\"h\":%d}", tall_height);
    expect_valid("vacuum with a battery sensor", W("%s,\"battery_entity_id\":\"sensor.v_battery\"", vac));
    expect_valid("vacuum with an empty battery sensor", W("%s,\"battery_entity_id\":\"\"", vac));
    expect_valid("vacuum with history on long press", W("%s,\"history_popup\":true", vac));
    expect_invalid("vacuum battery must be a sensor", W("%s,\"battery_entity_id\":\"light.v\"", vac), "battery_entity_id");
    expect_invalid("vacuum battery must be a string", W("%s,\"battery_entity_id\":7", vac), "battery_entity_id");

    /* Bambu printer: ten explicit bindings, sensors for readings and buttons for the three actions. */
    char bambu[256];
    snprintf(bambu, sizeof(bambu),
        "\"type\":\"bambu_printer\",\"title\":\"P\",\"entity_id\":\"sensor.p_status\",\"rect\":{\"x\":0,\"y\":0,\"w\":360,\"h\":%d}",
        tall_height);
    expect_valid("bambu without bindings", W("%s", bambu));
    expect_valid("bambu with every binding",
        W("%s,\"nozzle_temp_entity_id\":\"sensor.n\",\"bed_temp_entity_id\":\"sensor.b\",\"progress_entity_id\":\"sensor.p\","
          "\"remaining_time_entity_id\":\"sensor.r\",\"pause_entity_id\":\"button.a\",\"resume_entity_id\":\"button.b\","
          "\"stop_entity_id\":\"button.c\",\"stage_entity_id\":\"sensor.s\",\"job_name_entity_id\":\"sensor.j\"", bambu));
    expect_valid("bambu empty optional binding", W("%s,\"stage_entity_id\":\"\"", bambu));
    expect_invalid("bambu pause must be a button", W("%s,\"pause_entity_id\":\"switch.a\"", bambu), "pause_entity_id");
    expect_invalid("bambu nozzle must be a sensor", W("%s,\"nozzle_temp_entity_id\":\"button.a\"", bambu), "nozzle_temp_entity_id");
    expect_invalid("bambu binding must be a string", W("%s,\"bed_temp_entity_id\":5", bambu), "bed_temp_entity_id");
    expect_invalid("bambu action buttons must differ",
        W("%s,\"pause_entity_id\":\"button.a\",\"stop_entity_id\":\"button.a\"", bambu), "three different buttons");
    expect_invalid("bambu rejects a status of the wrong domain",
        W("\"type\":\"bambu_printer\",\"entity_id\":\"light.p\",\"rect\":{\"x\":0,\"y\":0,\"w\":360,\"h\":%d}", tall_height), "entity");
    expect_invalid("bambu too small", "\"type\":\"bambu_printer\",\"entity_id\":\"sensor.p\",\"rect\":{\"x\":0,\"y\":0,\"w\":300,\"h\":300}", "size");

    expect_valid("graph from the Recorder", W("\"type\":\"graph\",\"entity_id\":\"sensor.a\",\"graph_ha_history\":true,%s", rect));
    expect_invalid("graph recorder flag must be boolean", W("\"type\":\"graph\",\"entity_id\":\"sensor.a\",\"graph_ha_history\":1,%s", rect), "graph_ha_history");
    expect_valid("name hidden", W("\"type\":\"light_tile\",\"entity_id\":\"light.a\",\"show_name\":false,%s", rect));
    expect_invalid("name visibility must be boolean", W("\"type\":\"light_tile\",\"entity_id\":\"light.a\",\"show_name\":0,%s", rect), "show_name");
    const char *name_cases[] = {"{}", "{\"type\":\"sensor\",\"sensor_show_label\":false}",
        "{\"type\":\"sensor\",\"sensor_show_label\":false,\"show_name\":true}",
        "{\"type\":\"gauge\",\"sensor_show_label\":false}", "{\"show_name\":false}",
        "{\"type\":\"weather_tile\"}", "{\"type\":\"weather_tile\",\"show_name\":true}"};
    const bool name_expected[] = {true, false, true, true, false, false, true};
    for (unsigned i = 0; i < 7; i++) {
        cJSON *name = cJSON_Parse(name_cases[i]);
        CHECK(widget_show_name(name) == name_expected[i]);
        cJSON_Delete(name);
    }
    CHECK(widget_type_supports_name("gauge"));
    CHECK(widget_type_supports_name("datetime_tile"));
    CHECK(!widget_type_supports_name("unknown"));

    /* Linear gauge LED blocks: gauge_segment_count within GAUGE_SEGMENT_COUNT_MIN..MAX. */
    const char *gauge = "\"type\":\"gauge\",\"title\":\"G\",\"entity_id\":\"sensor.g\",\"style_variant\":\"linear\","
                        "\"gauge_bar_style\":\"segmented\",\"rect\":{\"x\":0,\"y\":0,\"w\":160,\"h\":300}";
    expect_valid("gauge default segments", W("%s", gauge));
    expect_valid("gauge 30 segments", W("%s,\"gauge_segment_count\":30", gauge));
    expect_valid("gauge 4 segments", W("%s,\"gauge_segment_count\":4", gauge));
    expect_invalid("gauge 31 segments", W("%s,\"gauge_segment_count\":31", gauge), "gauge_segment_count");
    expect_invalid("gauge 3 segments", W("%s,\"gauge_segment_count\":3", gauge), "gauge_segment_count");
    expect_invalid("gauge fractional segments", W("%s,\"gauge_segment_count\":12.5", gauge), "gauge_segment_count");
    expect_invalid("gauge segments as text", W("%s,\"gauge_segment_count\":\"20\"", gauge), "gauge_segment_count");
    const char *gauge_h = "\"type\":\"gauge\",\"title\":\"G\",\"entity_id\":\"sensor.g\",\"style_variant\":\"horizontal\","
                          "\"rect\":{\"x\":0,\"y\":0,\"w\":300,\"h\":100}";
    expect_valid("horizontal gauge", W("%s", gauge_h));
    expect_valid("horizontal gauge with 20 blocks", W("%s,\"gauge_bar_style\":\"segmented\",\"gauge_segment_count\":20", gauge_h));
    expect_invalid("gauge unknown style",
        W("\"type\":\"gauge\",\"title\":\"G\",\"entity_id\":\"sensor.g\",\"style_variant\":\"diagonal\",%s", rect),
        "style_variant");
#undef W
}

/* ---- entity ids and notification actions ----------------------------------------------------- */

void test_entity_ids(void)
{
    CHECK(entity_id_valid("light.kitchen_1"));
    CHECK(!entity_id_valid("light"));
    CHECK(!entity_id_valid("light."));
    CHECK(!entity_id_valid(".kitchen"));
    CHECK(!entity_id_valid("light.kitchen.extra"));
    CHECK(!entity_id_valid("Light.kitchen"));
    CHECK(!entity_id_valid("light.kit chen"));
    CHECK(!entity_id_valid(NULL));

    /* The id goes into a JSON service call: quotes, commas and braces must never pass. */
    CHECK(!entity_id_valid("light.x\",\"brightness\":255,\"a\":\"b"));
    CHECK(!entity_id_valid("light.a,switch.b"));
    CHECK(!entity_id_valid("light.a}"));

    CHECK(entity_id_action_allowed("button.doorbell"));
    CHECK(entity_id_action_allowed("lock.front_door"));
    CHECK(entity_id_action_allowed("script.lights_off"));
    CHECK(!entity_id_action_allowed("automation.night"));
    CHECK(!entity_id_action_allowed("climate.heater"));
    CHECK(!entity_id_action_allowed("homeassistant.turn_on"));
    CHECK(!entity_id_action_allowed("lock.front_door\"}"));

    app_notification_t n = {0};
    strcpy(n.action_entity_id, "lock.front_door");
    strcpy(n.action_label, "Open");
    strcpy(n.camera_entity_id, "camera.door");
    notification_sanitize_entities(&n);
    CHECK(strcmp(n.action_entity_id, "lock.front_door") == 0 && strcmp(n.camera_entity_id, "camera.door") == 0);
    strcpy(n.action_entity_id, "automation.x");
    strcpy(n.camera_entity_id, "sensor.x");
    notification_sanitize_entities(&n);
    CHECK(n.action_entity_id[0] == '\0' && n.action_label[0] == '\0' && n.camera_entity_id[0] == '\0');

    /* action_service: "open" unlatches a lock; only unlock/open, and only for a lock. */
    app_notification_t *parsed = NULL;
    const char *err = NULL;
    const char *open_json = "{\"message\":\"Ding\",\"action_entity_id\":\"lock.front_door\",\"action_service\":\"open\"}";
    CHECK(notification_parse_json(open_json, strlen(open_json), &parsed, &err));
    CHECK(parsed != NULL && parsed->action_open);
    free(parsed);
    parsed = NULL;
    const char *plain_json = "{\"message\":\"Ding\",\"action_entity_id\":\"lock.front_door\"}";
    CHECK(notification_parse_json(plain_json, strlen(plain_json), &parsed, &err));
    CHECK(parsed != NULL && !parsed->action_open);
    free(parsed);
    parsed = NULL;
    const char *bad_service = "{\"message\":\"Ding\",\"action_entity_id\":\"lock.front_door\",\"action_service\":\"lock\"}";
    CHECK(!notification_parse_json(bad_service, strlen(bad_service), &parsed, &err) && err != NULL);
    const char *not_lock = "{\"message\":\"Ding\",\"action_entity_id\":\"button.gate\",\"action_service\":\"open\"}";
    CHECK(!notification_parse_json(not_lock, strlen(not_lock), &parsed, &err) && parsed == NULL);

    /* Fields are cut at a character boundary: with 61 ASCII bytes a 3-byte heart does not fit the 63-byte title. */
    char long_json[1200];
    for (int pad = 59; pad <= 64; pad++) {
        char ascii[80];
        memset(ascii, 'a', (size_t)pad);
        ascii[pad] = '\0';
        snprintf(long_json, sizeof(long_json), "{\"message\":\"m\",\"title\":\"%s\xE2\x9D\xA4\"}", ascii);
        CHECK(notification_parse_json(long_json, strlen(long_json), &parsed, &err) && parsed != NULL);
        if (parsed != NULL) {
            const size_t room = sizeof(parsed->title) - 1U;
            const size_t keep = (size_t)pad + 3U <= room ? (size_t)pad + 3U : ((size_t)pad < room ? (size_t)pad : room);
            CHECK(strlen(parsed->title) == keep);
            /* never a lone lead or continuation byte at the end */
            const unsigned char last = (unsigned char)parsed->title[keep - 1U];
            CHECK(last == 'a' || last == 0xA4);
        }
        free(parsed);
        parsed = NULL;
    }
    /* 4-byte emoji in the message field: 767 ASCII bytes plus U+1F600 keep only the ASCII. */
    {
        static char big[1000];
        static char json[1100];
        memset(big, 'b', 767);
        strcpy(big + 767, "\xF0\x9F\x98\x80");
        snprintf(json, sizeof(json), "{\"message\":\"%s\"}", big);
        CHECK(notification_parse_json(json, strlen(json), &parsed, &err) && parsed != NULL);
        CHECK(parsed != NULL && strlen(parsed->message) == 767);
        free(parsed);
        parsed = NULL;
    }
    /* A sequence that does not fit is left out as a whole (heart + FE0F, flag, skin tone), in every display field. */
    {
        static const char *const seqs[] = {
            "\xE2\x9D\xA4\xEF\xB8\x8F", "\xF0\x9F\x87\xA9\xF0\x9F\x87\xAA", "\xF0\x9F\x91\x8D\xF0\x9F\x8F\xBD"};
        static char pad[800];
        static char json[2000];
        for (size_t q = 0; q < sizeof(seqs) / sizeof(seqs[0]); q++) {
            const size_t len = strlen(seqs[q]);
            for (size_t cut = 1; cut < len; cut++) { /* `cut` bytes of the sequence would still fit */
                const struct { const char *key; size_t room; } fields[] = {{"title", 63}, {"message", 767}, {"action_label", 23}};
                for (size_t f = 0; f < 3; f++) {
                    const size_t n = fields[f].room - cut;
                    memset(pad, 'a', n);
                    pad[n] = '\0';
                    if (strcmp(fields[f].key, "message") == 0) {
                        snprintf(json, sizeof(json), "{\"message\":\"%s%s\"}", pad, seqs[q]);
                    } else {
                        snprintf(json, sizeof(json), "{\"message\":\"m\",\"%s\":\"%s%s\"%s}", fields[f].key, pad, seqs[q],
                                 strcmp(fields[f].key, "action_label") == 0 ? ",\"action_entity_id\":\"lock.front_door\"" : "");
                    }
                    CHECK(notification_parse_json(json, strlen(json), &parsed, &err) && parsed != NULL);
                    if (parsed != NULL) {
                        const char *got = strcmp(fields[f].key, "message") == 0 ? parsed->message
                                          : strcmp(fields[f].key, "title") == 0 ? parsed->title
                                                                                : parsed->action_label;
                        CHECK(strlen(got) == n);
                        CHECK(strspn(got, "a") == n);
                    }
                    free(parsed);
                    parsed = NULL;
                }
            }
        }
    }
}

static int validate_layout_alerts(const char *alerts_json, layout_validation_result_t *result)
{
    char json[1024];
    snprintf(json, sizeof(json),
        "{\"version\":1,\"alerts\":%s,\"pages\":[{\"id\":\"p1\",\"title\":\"T\",\"widgets\":[]}]}", alerts_json);
    layout_validation_clear(result);
    return layout_validate_json(json, result) ? 1 : 0;
}

void test_alerts(void)
{
    layout_validation_result_t r;
    CHECK(validate_layout_alerts("[{\"entity_id\":\"event.bell\",\"action_entity_id\":\"button.open\",\"camera_entity_id\":\"camera.door\"}]", &r));
    CHECK(!validate_layout_alerts("[{\"entity_id\":\"event.bell\",\"action_entity_id\":\"automation.x\"}]", &r));
    CHECK(!validate_layout_alerts("[{\"entity_id\":\"event.bell\",\"action_entity_id\":\"light.x\\\",\\\"a\\\":1\"}]", &r));
    CHECK(!validate_layout_alerts("[{\"entity_id\":\"bad id\"}]", &r));
    CHECK(!validate_layout_alerts("[{\"entity_id\":\"event.a\",\"camera_entity_id\":\"light.a\"}]", &r));
    CHECK(!validate_layout_alerts("[{\"entity_id\":\"event.a\"},{\"entity_id\":\"event.b\"},{\"entity_id\":\"event.c\"},{\"entity_id\":\"event.d\"},{\"entity_id\":\"event.e\"}]", &r));
    CHECK(!validate_layout_alerts("{}", &r));
}

void test_chime(void)
{
    chime_kind_t kind = CHIME_NONE;
    CHECK(chime_kind_parse("chime", &kind) && kind == CHIME_DOORBELL);
    CHECK(chime_kind_parse("notify", &kind) && kind == CHIME_NOTIFY);
    CHECK(chime_kind_parse("none", &kind) && kind == CHIME_NONE);
    CHECK(!chime_kind_parse("other", &kind));
    CHECK(!chime_kind_parse(NULL, &kind));
    CHECK(!chime_should_play(false, false, false, 100));
    CHECK(!chime_should_play(true, true, true, 50));
    CHECK(chime_should_play(true, false, true, 50));
    CHECK(chime_should_play(true, true, false, 50));
    CHECK(!chime_should_play(true, false, false, 0));
    CHECK_INT(chime_synth_samples(CHIME_DOORBELL), 19200);
    CHECK_INT(chime_synth_samples(CHIME_NOTIFY), 4800);
    CHECK_INT(chime_synth_samples(CHIME_NONE), 0);
    int16_t pcm[19200];
    chime_synth_render(CHIME_DOORBELL, 0, pcm, 19200);
    int peak = 0; long energy = 0;
    for (size_t i = 0; i < 19200; i++) { int a = abs(pcm[i]); if (a > peak) peak = a; energy += a; }
    CHECK(peak > 18000 && peak <= 26000);
    CHECK(energy > 3000000);
    CHECK_INT(pcm[0], 0); CHECK_INT(pcm[7999], 0); CHECK_INT(pcm[8000], 0); CHECK_INT(pcm[19199], 0);
    int16_t chunk[257]; chime_synth_render(CHIME_DOORBELL, 7980, chunk, 257);
    CHECK(memcmp(chunk, pcm + 7980, sizeof(chunk)) == 0);
    chime_synth_render(CHIME_NOTIFY, 0, pcm, 4802);
    CHECK_INT(pcm[0], 0); CHECK_INT(pcm[4799], 0); CHECK_INT(pcm[4800], 0); CHECK_INT(pcm[4801], 0);
    app_notification_t *n = NULL; const char *err = NULL;
    const char *json = "{\"message\":\"Bell\",\"sound\":\"chime\"}";
    CHECK(notification_parse_json(json, strlen(json), &n, &err));
    CHECK(n && n->sound == CHIME_DOORBELL && n->remember); free(n);
    json = "{\"message\":\"Silent\"}";
    CHECK(notification_parse_json(json, strlen(json), &n, &err));
    CHECK(n && n->sound == CHIME_NONE); free(n);
    json = "{\"message\":\"Bad\",\"sound\":true}";
    CHECK(!notification_parse_json(json, strlen(json), &n, &err));
    json = "{\"message\":\"Bad\",\"sound\":\"loud\"}";
    CHECK(!notification_parse_json(json, strlen(json), &n, &err));
    layout_validation_result_t result;
    CHECK(validate_layout_alerts("[{\"entity_id\":\"event.bell\",\"sound\":\"chime\"}]", &result));
    CHECK(!validate_layout_alerts("[{\"entity_id\":\"event.bell\",\"sound\":\"wrong\"}]", &result));
}
