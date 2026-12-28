/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <string.h>

#include "app_config.h"
#include "cJSON.h"
#include "ha/ha_auth_state.h"
#include "ha/ha_discovery_domains.h"
#include "ha/ha_display_precision.h"
#include "ha/ha_layout_entities.h"
#include "ha/ha_lock_state.h"
#include "ha/ha_room_registry.h"
#include "ha/ha_select_options.h"
#include "util/room_extra.h"

/* ---- layout-driven Home Assistant subscriptions ---------------------------------------------- */

static int s_layout_overflows = 0;

static void test_layout_overflow(size_t capacity, const char *entity_id)
{
    CHECK_INT((int)capacity, 2);
    CHECK(entity_id != NULL && entity_id[0] != '\0');
    s_layout_overflows++;
}

void test_ha_layout_entities(void)
{
    const char *layout_json =
        "{\"alerts\":[{\"entity_id\":\"binary_sensor.door\",\"camera_entity_id\":\"camera.entry\"}],"
        "\"pages\":["
        "{\"type\":\"house_dashboard\",\"house\":{\"rooms\":[{\"entity_id\":\"sensor.room\","
        "\"room_entities\":[\"light.room\",\"sensor.room\"]}]}},"
        "{\"type\":\"energy_dashboard\",\"energy\":{\"source\":\"manual_live\","
        "\"home_power_entity_id\":\"sensor.home_power\",\"solar_power_entity_id\":\"sensor.solar_power\","
        "\"battery_soc_entity_id\":\"sensor.battery_soc\"}},"
        "{\"type\":\"energy_dashboard\",\"energy\":{\"source\":\"home_assistant\","
        "\"home_power_entity_id\":\"sensor.ignored\",\"solar_power_entity_id\":\"sensor.ha_solar\","
        "\"battery_soc_entity_id\":\"sensor.ha_battery\"}},"
        "{\"widgets\":[{\"type\":\"weather_tile\",\"entity_id\":\"weather.home\","
        "\"secondary_entity_id\":\"sensor.outdoor\",\"forecast_today_entity_id\":\"sensor.forecast\","
        "\"room_entities\":[\"sensor.extra\",\"weather.home\"]},"
        "{\"type\":\"car\",\"entity_id\":\"sensor.car\",\"precond_entity_id\":\"switch.precond\"}]}]}";
    cJSON *layout = cJSON_Parse(layout_json);
    CHECK(layout != NULL);
    if (layout == NULL) {
        return;
    }
    char ids[20][APP_MAX_ENTITY_ID_LEN] = {{0}};
    ha_layout_entity_set_t set = {.ids = &ids[0][0], .capacity = 20};
    ha_layout_entities_collect(layout, &set);
    CHECK_INT((int)set.count, 15);
    CHECK(set.need_weather_forecast);
    CHECK(ha_layout_needs_ha_energy(layout));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "binary_sensor.door"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "camera.entry"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "light.room"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.home_power"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.ha_solar"));
    CHECK(!ha_layout_entities_contains(set.ids, set.count, "sensor.ignored"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.forecast"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.extra"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "switch.precond"));
    ha_layout_entities_add(&set, "weather.topbar");
    ha_layout_entities_add(&set, "sensor.stock_1");
    ha_layout_entities_add(&set, "weather.topbar");
    CHECK_INT((int)set.count, 17);
    cJSON_Delete(layout);

    layout = cJSON_Parse("{\"pages\":[{\"widgets\":[{\"type\":\"weather_tile\",\"entity_id\":\"weather.home\"}]}]}");
    ha_layout_entities_collect(layout, &set);
    CHECK(set.need_weather_forecast);
    CHECK_INT((int)set.count, 1);
    cJSON_Delete(layout);
    layout = cJSON_Parse("{\"pages\":[{\"type\":\"energy_dashboard\","
                         "\"energy\":{\"home_power_entity_id\":\"sensor.manual\"}}]}");
    CHECK(!ha_layout_needs_ha_energy(layout)); /* Missing source + manual IDs = manual_live. */
    ha_layout_entities_collect(layout, &set);
    CHECK_INT((int)set.count, 1);
    CHECK(!set.need_weather_forecast);
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.manual"));
    cJSON *energy_page = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(layout, "pages"), 0);
    cJSON *energy = cJSON_GetObjectItemCaseSensitive(energy_page, "energy");
    cJSON *source = cJSON_AddStringToObject(energy, "source", "manual_live");
    CHECK(!ha_layout_needs_ha_energy(layout));
    CHECK(cJSON_SetValuestring(source, "ha_energy") != NULL);
    CHECK(ha_layout_needs_ha_energy(layout));
    cJSON_Delete(layout);

    /* Stocks & ETFs: the first quote and the list after it. */
    layout = cJSON_Parse("{\"pages\":[{\"widgets\":[{\"type\":\"stock_quotes\",\"entity_id\":\"sensor.quote_a\","
                         "\"stock_entities\":[\"sensor.quote_b\",\"sensor.quote_c\"]}]}]}");
    ha_layout_entities_collect(layout, &set);
    CHECK_INT((int)set.count, 3);
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.quote_c"));
    cJSON_Delete(layout);

    /* Every widget ID slot must reach the HA subscription set. */
    const char *widget_keys[] = {
        "entity_id", "secondary_entity_id", "tertiary_entity_id",
        "forecast_today_entity_id", "forecast_tomorrow_entity_id", "forecast_day_3_entity_id",
        "forecast_day_4_entity_id", "forecast_day_5_entity_id", "forecast_day_6_entity_id", "forecast_day_7_entity_id", "precond_entity_id",
        "lock_entity_id", "interior_temp_entity_id",
    };
    layout = cJSON_CreateObject();
    cJSON *pages = cJSON_AddArrayToObject(layout, "pages");
    cJSON *page = cJSON_CreateObject();
    cJSON_AddItemToArray(pages, page);
    cJSON *widgets = cJSON_AddArrayToObject(page, "widgets");
    cJSON *widget = cJSON_CreateObject();
    cJSON_AddItemToArray(widgets, widget);
    for (size_t i = 0; i < sizeof(widget_keys) / sizeof(widget_keys[0]); i++) {
        char entity_id[32];
        snprintf(entity_id, sizeof(entity_id), "sensor.slot_%u", (unsigned)i);
        cJSON_AddStringToObject(widget, widget_keys[i], entity_id);
    }
    cJSON *room_entities = cJSON_AddArrayToObject(widget, "room_entities");
    cJSON_AddItemToArray(room_entities, cJSON_CreateString("sensor.room_extra"));
    ha_layout_entities_collect(layout, &set);
    CHECK_INT((int)set.count, 14);
    for (size_t i = 0; i < sizeof(widget_keys) / sizeof(widget_keys[0]); i++) {
        char entity_id[32];
        snprintf(entity_id, sizeof(entity_id), "sensor.slot_%u", (unsigned)i);
        CHECK(ha_layout_entities_contains(set.ids, set.count, entity_id));
    }
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.room_extra"));
    cJSON_Delete(layout);

    /* Bambu printer: every explicit binding reaches the subscription set, reads shared with the primary once. */
    layout = cJSON_Parse("{\"pages\":[{\"widgets\":[{\"type\":\"bambu_printer\",\"entity_id\":\"sensor.b_status\","
                         "\"nozzle_temp_entity_id\":\"sensor.b_nozzle\",\"bed_temp_entity_id\":\"sensor.b_bed\","
                         "\"progress_entity_id\":\"sensor.b_progress\",\"remaining_time_entity_id\":\"sensor.b_remaining\","
                         "\"pause_entity_id\":\"button.b_pause\",\"resume_entity_id\":\"button.b_resume\","
                         "\"stop_entity_id\":\"button.b_stop\",\"stage_entity_id\":\"sensor.b_stage\","
                         "\"job_name_entity_id\":\"sensor.b_status\"}]}]}");
    ha_layout_entities_collect(layout, &set);
    CHECK_INT((int)set.count, 9);
    CHECK(ha_layout_entities_contains(set.ids, set.count, "button.b_resume"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.b_remaining"));
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.b_stage"));
    cJSON_Delete(layout);

    layout = cJSON_Parse("{\"pages\":[{\"widgets\":[{\"type\":\"vacuum_tile\",\"entity_id\":\"vacuum.v\","
                         "\"battery_entity_id\":\"sensor.v_battery\"}]}]}");
    ha_layout_entities_collect(layout, &set);
    CHECK_INT((int)set.count, 2);
    CHECK(ha_layout_entities_contains(set.ids, set.count, "sensor.v_battery"));
    cJSON_Delete(layout);

    char limited[2][APP_MAX_ENTITY_ID_LEN] = {{0}};
    ha_layout_entity_set_t cap = {.ids = &limited[0][0], .capacity = 2, .on_overflow = test_layout_overflow};
    s_layout_overflows = 0;
    layout = cJSON_Parse("{\"alerts\":[{\"entity_id\":\"sensor.one\","
                         "\"camera_entity_id\":\"camera.two\"}],"
                         "\"pages\":[{\"widgets\":[{\"entity_id\":\"sensor.three\"}]}]}");
    ha_layout_entities_collect(layout, &cap);
    CHECK_INT((int)cap.count, 2);
    CHECK(!ha_layout_entities_contains(cap.ids, cap.count, "sensor.three"));
    CHECK_INT(s_layout_overflows, 1); /* the collector reports omitted entities rather than stopping silently */
    ha_layout_entities_add(&cap, "sensor.four");
    CHECK_INT(s_layout_overflows, 2);
    ha_layout_entities_add(&cap, "sensor.one"); CHECK_INT(s_layout_overflows, 2); /* a stored duplicate is not an overflow */
    cJSON_Delete(layout);

    char ordered_a[2][APP_MAX_ENTITY_ID_LEN] = {{0}};
    char ordered_b[2][APP_MAX_ENTITY_ID_LEN] = {{0}};
    ha_layout_entity_set_t a = {.ids = &ordered_a[0][0], .capacity = 2};
    ha_layout_entity_set_t b = {.ids = &ordered_b[0][0], .capacity = 2};
    ha_layout_entities_add(&a, "sensor.alpha");
    ha_layout_entities_add(&a, "sensor.beta");
    ha_layout_entities_add(&b, "sensor.beta");
    ha_layout_entities_add(&b, "sensor.alpha");
    CHECK(ha_layout_entities_signature(a.ids, a.count) == ha_layout_entities_signature(b.ids, b.count));
    CHECK_INT((int)ha_layout_entities_signature(NULL, 0), 0);
}

void test_ha_room_registry(void)
{
    /* Nothing read yet: an areas-only poll asks for the registry once and waits for it. */
    CHECK(!ha_room_registry_has_areas());
    CHECK(ha_room_registry_poll(true, false, 1000));
    CHECK(ha_room_registry_is_due());
    CHECK(ha_room_registry_begin(11, 12, 1000));
    CHECK(!ha_room_registry_is_due());
    CHECK(ha_room_registry_poll(true, false, 2000));
    CHECK(!ha_room_registry_handle_result(99, true, NULL));

    cJSON *areas = cJSON_Parse("[{\"name\":\"Kueche\",\"floor_id\":\"eg\",\"temperature_entity_id\":\"sensor.t\"},"
        "{\"name\":\"Garten\"},7]");
    cJSON *floors = cJSON_Parse("[{\"floor_id\":\"eg\",\"name\":\"Erdgeschoss\",\"level\":0}]");
    CHECK(ha_room_registry_handle_result(11, true, areas));
    CHECK(ha_room_registry_poll(true, false, 2000)); /* floors still due */
    CHECK(ha_room_registry_handle_result(12, true, floors));
    CHECK(!ha_room_registry_poll(true, false, 2000));
    CHECK(ha_room_registry_has_areas());
    CHECK(!ha_room_registry_handle_result(11, true, areas)); /* answered already */
    cJSON_Delete(areas);
    cJSON_Delete(floors);

    cJSON *root = cJSON_CreateObject();
    ha_room_registry_add_areas_json(root);
    cJSON *list = cJSON_GetObjectItemCaseSensitive(root, "areas");
    CHECK(cJSON_GetArraySize(list) == 2);
    cJSON *kitchen = cJSON_GetArrayItem(list, 0);
    CHECK(strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(kitchen, "floor")), "Erdgeschoss") == 0);
    CHECK(cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(kitchen, "floor_level")));
    CHECK(strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(kitchen, "temperature_entity_id")), "sensor.t") == 0);
    cJSON *garden = cJSON_GetArrayItem(list, 1);
    CHECK(strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(garden, "floor")), "") == 0);
    CHECK(cJSON_GetObjectItemCaseSensitive(garden, "floor_level") == NULL);
    cJSON_Delete(root);

    /* A refresh asks again; an answer lost with the connection stops blocking after the timeout. */
    CHECK(ha_room_registry_poll(true, true, 3000));
    CHECK(ha_room_registry_begin(21, 22, 3000));
    CHECK(ha_room_registry_poll(true, false, 3000 + HA_ROOM_REGISTRY_TIMEOUT_MS - 1));
    CHECK(!ha_room_registry_poll(true, false, 3000 + HA_ROOM_REGISTRY_TIMEOUT_MS));
    /* A failed send forgets the requests; a failed answer keeps the areas read before. */
    CHECK(ha_room_registry_begin(31, 32, 40000));
    ha_room_registry_cancel();
    CHECK(!ha_room_registry_handle_result(31, true, NULL));
    CHECK(!ha_room_registry_poll(false, true, 40000)); /* disconnected: no new request */
    CHECK(ha_room_registry_begin(41, 42, 50000));
    CHECK(ha_room_registry_handle_result(41, false, NULL));
    CHECK(ha_room_registry_has_areas());
}

static int s_precision_changes = 0;
static void test_precision_changed(const char *entity_id)
{
    (void)entity_id;
    s_precision_changes++;
}

void test_ha_display_precision(void)
{
    char out[32];
    /* Nothing known yet: the state is shown as it is. */
    CHECK(!ha_display_precision_format("sensor.power", "5.9518", out, sizeof(out)));
    CHECK(!ha_display_precision_is_due(0));

    /* Only numeric domains are asked for, in batches. */
    static char ids[20][APP_MAX_ENTITY_ID_LEN];
    memset(ids, 0, sizeof(ids));
    snprintf(ids[0], sizeof(ids[0]), "%s", "sensor.power");
    snprintf(ids[1], sizeof(ids[1]), "%s", "weather.home");
    snprintf(ids[2], sizeof(ids[2]), "%s", "sensor.solar");
    snprintf(ids[3], sizeof(ids[3]), "%s", "number.limit");
    snprintf(ids[4], sizeof(ids[4]), "%s", "sensor.plain");
    for (int i = 5; i < 20; i++) {
        snprintf(ids[i], sizeof(ids[i]), "sensor.extra_%d", i);
    }
    ha_display_precision_set_wanted(&ids[0][0], 20);
    CHECK(ha_display_precision_is_due(1000));
    cJSON *req = ha_display_precision_next_request(7, 1000);
    CHECK(req != NULL);
    CHECK(strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(req, "type")),
        "config/entity_registry/get_entries") == 0);
    CHECK_INT(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(req, "entity_ids")), HA_DISPLAY_PRECISION_BATCH);
    CHECK(strcmp(cJSON_GetStringValue(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(req, "entity_ids"), 1)),
        "sensor.solar") == 0);
    cJSON_Delete(req);
    CHECK(!ha_display_precision_is_due(1000)); /* waiting for the answer */

    /* A failed send asks for the same batch again. */
    ha_display_precision_cancel();
    req = ha_display_precision_next_request(8, 1000);
    CHECK_INT(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(req, "entity_ids")), HA_DISPLAY_PRECISION_BATCH);
    cJSON_Delete(req);
    CHECK(!ha_display_precision_handle_result(7, true, NULL, test_precision_changed));

    /* The user's display_precision wins over the integration's suggestion; no entry, no precision. */
    cJSON *result = cJSON_Parse("{\"sensor.power\":{\"options\":{\"sensor\":{\"suggested_display_precision\":2}}},"
        "\"sensor.solar\":{\"options\":{\"sensor\":{\"suggested_display_precision\":2,\"display_precision\":0}}},"
        "\"number.limit\":{\"options\":{}},\"sensor.plain\":null}");
    CHECK(ha_display_precision_handle_result(8, true, result, test_precision_changed));
    cJSON_Delete(result);
    /* every entity of the batch learned its integration ("other" without an entry), two also a precision */
    CHECK_INT(s_precision_changes, HA_DISPLAY_PRECISION_BATCH);
    CHECK_INT(ha_display_precision_get("sensor.power"), 2);
    CHECK_INT(ha_display_precision_get("sensor.solar"), 0);
    CHECK_INT(ha_display_precision_get("number.limit"), HA_DISPLAY_PRECISION_UNKNOWN);

    CHECK(ha_display_precision_format("sensor.power", "5.9518", out, sizeof(out)));
    CHECK(strcmp(out, "5.95") == 0);
    CHECK(ha_display_precision_format("sensor.solar", "8567.4", out, sizeof(out)));
    CHECK(strcmp(out, "8567") == 0);
    CHECK(ha_display_precision_format("sensor.power", "-0.001", out, sizeof(out)));
    CHECK(strcmp(out, "0.00") == 0);
    CHECK(!ha_display_precision_format("sensor.power", "unavailable", out, sizeof(out)));
    CHECK(!ha_display_precision_format("sensor.power", "5.9 kW", out, sizeof(out)));
    CHECK(!ha_display_precision_format("sensor.power", "", out, sizeof(out)));
    CHECK(!ha_display_precision_format("sensor.plain", "1.2345", out, sizeof(out)));

    /* The rest in a second batch; an unanswered one is skipped after the timeout. */
    CHECK(ha_display_precision_is_due(2000));
    req = ha_display_precision_next_request(9, 2000);
    CHECK_INT(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(req, "entity_ids")), 20 - 1 - HA_DISPLAY_PRECISION_BATCH);
    cJSON_Delete(req);
    CHECK(!ha_display_precision_is_due(2000 + HA_DISPLAY_PRECISION_TIMEOUT_MS - 1));
    CHECK(!ha_display_precision_is_due(2000 + HA_DISPLAY_PRECISION_TIMEOUT_MS));
    CHECK(!ha_display_precision_handle_result(9, true, NULL, test_precision_changed));

    /* A new layout asks again; an unchanged precision is not reported twice. A Home Assistant
     * without get_entries (error answer) stops the asking. */
    ha_display_precision_set_wanted(&ids[0][0], 1);
    req = ha_display_precision_next_request(10, 3000);
    cJSON_Delete(req);
    result = cJSON_Parse("{\"sensor.power\":{\"options\":{\"sensor\":{\"suggested_display_precision\":2}}}}");
    CHECK(ha_display_precision_handle_result(10, true, result, test_precision_changed));
    cJSON_Delete(result);
    CHECK_INT(s_precision_changes, HA_DISPLAY_PRECISION_BATCH);
    ha_display_precision_set_wanted(&ids[0][0], 20);
    req = ha_display_precision_next_request(11, 4000);
    cJSON_Delete(req);
    CHECK(ha_display_precision_handle_result(11, false, NULL, test_precision_changed));
    CHECK(!ha_display_precision_is_due(4000));
}

/* ---- entity discovery domains ---------------------------------------------------------------- */

void test_discovery_domains(void)
{
    CHECK(ha_discovery_domain_supported("light"));
    CHECK(ha_discovery_domain_supported("select"));
    CHECK(ha_discovery_domain_supported("any"));
    CHECK(ha_discovery_domain_supported("room"));
    CHECK(ha_discovery_domain_supported("input_select"));
    CHECK(ha_discovery_domain_supported("input_datetime"));
    CHECK(ha_discovery_domain_supported("time"));
    CHECK(ha_discovery_domain_supported("date"));
    CHECK(ha_discovery_domain_supported("datetime"));
    CHECK(!ha_discovery_domain_supported(NULL));
    CHECK(strcmp(ha_discovery_domain_or_default("nope"), "light") == 0);
    CHECK(strcmp(ha_discovery_domain_or_default("cover"), "cover") == 0);

    CHECK(ha_discovery_entity_matches("cover.garage", "cover"));
    CHECK(!ha_discovery_entity_matches("cover_x.garage", "cover"));
    CHECK(ha_discovery_entity_matches("light.a", "nope")); /* unknown domain falls back to light */
    CHECK(ha_discovery_entity_matches("input_boolean.guest", "any"));
    CHECK(ha_discovery_entity_matches("image.map", "any"));
    CHECK(!ha_discovery_entity_matches("input_boolean.guest", "room"));
    CHECK(ha_discovery_entity_matches("vacuum.robot", "room"));
    CHECK(!ha_discovery_entity_matches("automation.x", "any"));
    CHECK(!ha_discovery_entity_matches("", "any"));
    CHECK(!ha_discovery_entity_matches(NULL, "any"));

    char jinja[384]; /* as ha_client.c */
    CHECK(ha_discovery_domains_jinja("any", jinja, sizeof(jinja)));
    CHECK(strcmp(jinja, "['sensor','binary_sensor','light','cover','fan','climate','media_player','lock','alarm_control_panel','switch',"
                        "'input_boolean','weather','vacuum','camera','image','event','scene','script','button','input_button',"
                        "'todo','select','input_select','input_datetime','time','date','datetime']") == 0);
    CHECK(ha_discovery_domains_jinja("room", jinja, sizeof(jinja)));
    CHECK(strcmp(jinja, "['sensor','binary_sensor','light','cover','fan','climate','media_player','lock','switch',"
                        "'vacuum']") == 0);
    CHECK(!ha_discovery_domains_jinja("light", jinja, sizeof(jinja)));
    CHECK(!ha_discovery_domains_jinja("room", jinja, 20)); /* too small, no partial list */
}

/* ---- Home Assistant auth guard ---------------------------------------------------------------- */

void test_auth_state(void)
{
    ha_auth_state_reset();
    CHECK(!ha_auth_state_blocked());
    CHECK(strcmp(ha_auth_state_name(), "ok") == 0);
    CHECK(!ha_auth_state_report_http(200, false, true));
    CHECK(!ha_auth_state_report_http(500, false, true)); /* server errors are no failed logins */
    CHECK(!ha_auth_state_report_http(0, false, false));  /* no HTTP status (connect error) */
    CHECK(!ha_auth_state_blocked());

    /* Not admin: the template discovery stops, everything else keeps running. */
    CHECK(ha_auth_state_report_http(401, true, true));
    CHECK(!ha_auth_state_report_http(401, true, true)); /* logged once */
    CHECK(!ha_auth_state_blocked());
    CHECK(ha_auth_state_template_disabled());
    CHECK(strcmp(ha_auth_state_name(), "not_admin") == 0);

    /* A 401 on the template before the WebSocket authenticated is a rejected token. */
    ha_auth_state_reset();
    CHECK(ha_auth_state_report_http(401, true, false));
    CHECK(ha_auth_state_blocked());
    CHECK_INT(ha_auth_state_reason(), HA_AUTH_TOKEN_REJECTED);

    /* The first reason stays; later rejections change nothing. */
    CHECK(!ha_auth_state_report_http(403, false, true));
    CHECK(!ha_auth_state_report_ws_auth_invalid());
    CHECK_INT(ha_auth_state_reason(), HA_AUTH_TOKEN_REJECTED);

    ha_auth_state_reset();
    CHECK(ha_auth_state_report_http(403, false, false)); /* e.g. a WebSocket handshake after an IP ban */
    CHECK(strcmp(ha_auth_state_name(), "forbidden") == 0);
    CHECK(ha_auth_state_template_disabled());

    ha_auth_state_reset();
    CHECK(ha_auth_state_report_ws_auth_invalid());
    CHECK(strcmp(ha_auth_state_name(), "token_rejected") == 0);
    ha_auth_state_reset();

    /* An image URL with its own token (camera_proxy) or on a foreign host says nothing about the panel's token. */
    CHECK(!ha_auth_state_report_image_fetch(401, false));
    CHECK(!ha_auth_state_report_image_fetch(403, false));
    CHECK(!ha_auth_state_blocked());
    CHECK(!ha_auth_state_report_image_fetch(200, true));
    CHECK(!ha_auth_state_blocked());
    CHECK(ha_auth_state_report_image_fetch(401, true)); /* the panel's own token was sent and refused */
    CHECK_INT(ha_auth_state_reason(), HA_AUTH_TOKEN_REJECTED);
    ha_auth_state_reset();
    CHECK(ha_auth_state_report_image_fetch(403, true));
    CHECK_INT(ha_auth_state_reason(), HA_AUTH_FORBIDDEN);
    ha_auth_state_reset();
}

/* ---- select options ---------------------------------------------------------------------------- */

void test_select_options(void)
{
    static ha_select_options_t opts;
    ha_select_options_parse("{\"options\":[\"off\",\"now\",\"minpv\",\"pv\"],\"friendly_name\":\"Mode\"}", &opts);
    CHECK(!opts.missing);
    CHECK_INT((int)opts.count, 4);
    CHECK_INT(ha_select_options_find(&opts, "minpv"), 2);
    CHECK_INT(ha_select_options_find(&opts, "fast"), -1);

    ha_select_options_parse("{\"friendly_name\":\"Mode\"}", &opts); /* dropped with oversized attributes */
    CHECK(opts.missing);
    CHECK_INT((int)opts.count, 0);
    ha_select_options_parse("not json", &opts);
    CHECK(opts.missing);
    ha_select_options_parse(NULL, &opts);
    CHECK(opts.missing);

    /* Too long options are left out rather than shortened; non-strings are skipped; at most 24. */
    char json[2048];
    int n = snprintf(json, sizeof(json), "{\"options\":[\"%0*d\",1,\"ok\"", HA_SELECT_OPTION_LEN, 0);
    for (int i = 0; i < 30; i++) {
        n += snprintf(json + n, sizeof(json) - (size_t)n, ",\"o%d\"", i);
    }
    snprintf(json + n, sizeof(json) - (size_t)n, "]}");
    ha_select_options_parse(json, &opts);
    CHECK_INT((int)opts.count, HA_SELECT_MAX_OPTIONS);
    CHECK(strcmp(opts.option[0], "ok") == 0);

    CHECK(strcmp(ha_select_service_domain("input_select.guest_mode"), "input_select") == 0);
    CHECK(strcmp(ha_select_service_domain("select.evcc_mode"), "select") == 0);
    char payload[128];
    CHECK(ha_select_option_payload("select.evcc_mode", "a \"b\"", payload, sizeof(payload)));
    CHECK(strcmp(payload, "{\"entity_id\":\"select.evcc_mode\",\"option\":\"a \\\"b\\\"\"}") == 0);
    CHECK(!ha_select_option_payload("select.evcc_mode", "pv", payload, 10));
}

/* ---- lock state ---------------------------------------------------------------------------------- */

void test_lock_state(void)
{
    CHECK_INT(ha_lock_state_parse("locked"), HA_LOCK_LOCKED);
    CHECK_INT(ha_lock_state_parse("jammed"), HA_LOCK_JAMMED);
    CHECK_INT(ha_lock_state_parse("unavailable"), HA_LOCK_UNKNOWN);
    CHECK_INT(ha_lock_state_parse(NULL), HA_LOCK_UNKNOWN);
    CHECK(strcmp(ha_lock_tap_service(HA_LOCK_LOCKED), "unlock") == 0);
    CHECK(strcmp(ha_lock_tap_service(HA_LOCK_UNLOCKED), "lock") == 0);
    CHECK(strcmp(ha_lock_tap_service(HA_LOCK_OPEN), "lock") == 0);
    CHECK(strcmp(ha_lock_tap_service(HA_LOCK_JAMMED), "lock") == 0); /* retry securing it */
    CHECK(ha_lock_tap_service(HA_LOCK_UNLOCKING) == NULL);          /* moving: no second command */
    CHECK(ha_lock_tap_service(HA_LOCK_UNKNOWN) == NULL);
    CHECK(ha_lock_state_unsecured(HA_LOCK_OPEN));
    CHECK(ha_lock_state_unsecured(HA_LOCK_JAMMED));
    CHECK(!ha_lock_state_unsecured(HA_LOCK_LOCKED));
    CHECK(!ha_lock_state_unsecured(HA_LOCK_LOCKING));
    CHECK(ha_lock_supports_open("{\"supported_features\":1,\"friendly_name\":\"Door\"}"));
    CHECK(ha_lock_supports_open("{\"supported_features\":3}"));
    CHECK(!ha_lock_supports_open("{\"supported_features\":0}"));
    CHECK(!ha_lock_supports_open("{\"friendly_name\":\"Door\"}"));
    CHECK(!ha_lock_supports_open(NULL));
    CHECK(strcmp(ha_lock_state_key(HA_LOCK_OPENING), "lock.state.opening") == 0);
    CHECK(strcmp(ha_lock_state_key(HA_LOCK_UNKNOWN), "common.unknown") == 0);
}

void test_room_extra(void)
{
    room_extra_mode_t mode;
    CHECK(room_extra_mode_parse(NULL, &mode) && mode == ROOM_EXTRA_DEFAULT);
    CHECK(room_extra_mode_parse("", &mode) && mode == ROOM_EXTRA_DEFAULT);
    CHECK(room_extra_mode_parse("default", &mode) && mode == ROOM_EXTRA_DEFAULT);
    CHECK(room_extra_mode_parse("humidity", &mode) && mode == ROOM_EXTRA_HUMIDITY);
    CHECK(room_extra_mode_parse("cover", &mode) && mode == ROOM_EXTRA_COVER);
    CHECK(room_extra_mode_parse("media_player", &mode) && mode == ROOM_EXTRA_MEDIA_PLAYER);
    CHECK(!room_extra_mode_parse("lights", &mode) && mode == ROOM_EXTRA_DEFAULT && !room_extra_mode_parse("Cover", NULL));
    CHECK(strcmp(room_extra_mode_name(ROOM_EXTRA_MEDIA_PLAYER), "media_player") == 0 && strcmp(room_extra_mode_name(ROOM_EXTRA_DEFAULT), "default") == 0);
    CHECK(room_extra_entity_fits(ROOM_EXTRA_HUMIDITY, "sensor.bad_humidity") && !room_extra_entity_fits(ROOM_EXTRA_HUMIDITY, "climate.x"));
    CHECK(room_extra_entity_fits(ROOM_EXTRA_COVER, "cover.blind") && !room_extra_entity_fits(ROOM_EXTRA_COVER, "covers.blind"));
    CHECK(room_extra_entity_fits(ROOM_EXTRA_MEDIA_PLAYER, "media_player.tv") && !room_extra_entity_fits(ROOM_EXTRA_MEDIA_PLAYER, "media_player."));
    CHECK(room_extra_entity_fits(ROOM_EXTRA_DEFAULT, "anything") && room_extra_entity_fits(ROOM_EXTRA_DEFAULT, NULL));
    CHECK(!room_extra_entity_fits(ROOM_EXTRA_COVER, NULL));

    /* Cover: the next action follows the state, Stop only where supported, unknown states do nothing. */
    CHECK(room_extra_cover_action("closed", 0, true) == ROOM_ACTION_COVER_OPEN);
    CHECK(room_extra_cover_action("open", 0, true) == ROOM_ACTION_COVER_CLOSE);
    CHECK(room_extra_cover_action("opening", ROOM_COVER_FEAT_STOP, true) == ROOM_ACTION_COVER_STOP);
    CHECK(room_extra_cover_action("closing", 3, true) == ROOM_ACTION_NONE);            /* no STOP bit: disabled */
    CHECK(room_extra_cover_action("closing", 0, false) == ROOM_ACTION_COVER_STOP);     /* features unknown */
    CHECK(room_extra_cover_action("unavailable", 15, true) == ROOM_ACTION_NONE);
    /* two directions */
    CHECK(room_extra_cover_up("open", 70, 15, true) == ROOM_ACTION_COVER_OPEN && room_extra_cover_down("open", 70, 15, true) == ROOM_ACTION_COVER_CLOSE);
    CHECK(room_extra_cover_up("open", 100, 15, true) == ROOM_ACTION_NONE && room_extra_cover_down("open", 100, 15, true) == ROOM_ACTION_COVER_CLOSE);
    CHECK(room_extra_cover_up("open", -1, 15, true) == ROOM_ACTION_NONE); /* open without a position: already fully open */
    CHECK(room_extra_cover_up("closed", 0, 15, true) == ROOM_ACTION_COVER_OPEN && room_extra_cover_down("closed", 0, 15, true) == ROOM_ACTION_NONE);
    CHECK(room_extra_cover_up("opening", 30, 15, true) == ROOM_ACTION_COVER_STOP && room_extra_cover_down("opening", 30, 15, true) == ROOM_ACTION_COVER_CLOSE);
    CHECK(room_extra_cover_down("closing", 30, 15, true) == ROOM_ACTION_COVER_STOP && room_extra_cover_up("closing", 30, 15, true) == ROOM_ACTION_COVER_OPEN);
    CHECK(room_extra_cover_down("closing", 30, 3, true) == ROOM_ACTION_NONE);
    CHECK(room_extra_cover_up("unavailable", 50, 15, true) == ROOM_ACTION_NONE && room_extra_cover_down(NULL, 50, 15, true) == ROOM_ACTION_NONE);
    /* control row groups */
    CHECK(!room_group_is_on(0, 0) && !room_group_is_on(3, 0) && room_group_is_on(3, 1));
    CHECK(room_group_toggle_service(3, 1) != NULL && strcmp(room_group_toggle_service(3, 1), "turn_off") == 0);
    CHECK(strcmp(room_group_toggle_service(2, 0), "turn_on") == 0 && room_group_toggle_service(0, 0) == NULL);
    CHECK(room_cover_group_merge(ROOM_ACTION_NONE, ROOM_ACTION_COVER_OPEN) == ROOM_ACTION_COVER_OPEN);
    CHECK(room_cover_group_merge(ROOM_ACTION_COVER_STOP, ROOM_ACTION_COVER_CLOSE) == ROOM_ACTION_COVER_CLOSE);
    CHECK(room_cover_group_merge(ROOM_ACTION_COVER_CLOSE, ROOM_ACTION_COVER_STOP) == ROOM_ACTION_COVER_CLOSE);
    CHECK(room_cover_group_merge(ROOM_ACTION_COVER_STOP, ROOM_ACTION_NONE) == ROOM_ACTION_COVER_STOP);
    CHECK(room_cover_group_merge(ROOM_ACTION_NONE, ROOM_ACTION_NONE) == ROOM_ACTION_NONE);
    CHECK(room_extra_cover_action("unknown", 15, true) == ROOM_ACTION_NONE && room_extra_cover_action(NULL, 15, true) == ROOM_ACTION_NONE);

    /* Media player. */
    CHECK(room_extra_media_action("playing", ROOM_MEDIA_FEAT_PAUSE, true) == ROOM_ACTION_MEDIA_PAUSE);
    CHECK(room_extra_media_action("playing", ROOM_MEDIA_FEAT_PLAY, true) == ROOM_ACTION_NONE);
    CHECK(room_extra_media_action("paused", ROOM_MEDIA_FEAT_PLAY, true) == ROOM_ACTION_MEDIA_PLAY);
    CHECK(room_extra_media_action("idle", ROOM_MEDIA_FEAT_PLAY | ROOM_MEDIA_FEAT_PAUSE, true) == ROOM_ACTION_MEDIA_PLAY);
    CHECK(room_extra_media_action("idle", ROOM_MEDIA_FEAT_PAUSE, true) == ROOM_ACTION_NONE);
    CHECK(room_extra_media_action("off", 0xFFFF, true) == ROOM_ACTION_NONE && room_extra_media_action("unavailable", 0xFFFF, true) == ROOM_ACTION_NONE);
    CHECK(room_extra_media_action("paused", 0, false) == ROOM_ACTION_MEDIA_PLAY && room_extra_media_action("playing", 0, false) == ROOM_ACTION_MEDIA_PAUSE);

    CHECK(strcmp(room_action_domain(ROOM_ACTION_COVER_STOP), "cover") == 0 && strcmp(room_action_service(ROOM_ACTION_COVER_STOP), "stop_cover") == 0);
    CHECK(strcmp(room_action_service(ROOM_ACTION_COVER_OPEN), "open_cover") == 0 && strcmp(room_action_service(ROOM_ACTION_COVER_CLOSE), "close_cover") == 0);
    CHECK(strcmp(room_action_domain(ROOM_ACTION_MEDIA_PLAY), "media_player") == 0 && strcmp(room_action_service(ROOM_ACTION_MEDIA_PAUSE), "media_pause") == 0);
    CHECK(room_action_domain(ROOM_ACTION_NONE) == NULL && room_action_service(ROOM_ACTION_NONE) == NULL);
}
