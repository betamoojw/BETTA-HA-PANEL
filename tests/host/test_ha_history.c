/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "ha/energy_timeline_model.h"
#include "ha/ha_history_reduce.h"
#include "util/history_feed_policy.h"

void test_history_feed_policy(void)
{
    history_feed_slot_t slots[HISTORY_FEED_MAX] = {0};
    history_feed_state_t st;
    history_feed_state_init(&st);
    const int64_t t0 = 1000000;

    history_feed_decision_t d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0);
    CHECK_INT(d.next, -1);                      /* nothing registered */
    slots[0] = (history_feed_slot_t){.used = true, .visible = false};
    slots[1] = (history_feed_slot_t){.used = true, .visible = true};
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0);
    CHECK_INT(d.next, 1);                       /* only a widget on screen is fetched, a never fetched one at once */
    slots[0].visible = true;
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0);
    CHECK_INT(d.next, 0);                       /* equal: the first one */

    /* one request at a time */
    st.inflight = 0; st.inflight_since_ms = t0;
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0 + 1000);
    CHECK_INT(d.next, -1); CHECK_INT(d.timed_out, -1);
    /* an unanswered request is forgotten after the timeout; the other widget goes next, not the failed one */
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0 + HISTORY_FEED_TIMEOUT_MS);
    CHECK_INT(d.timed_out, 0); CHECK_INT(d.next, 1);

    /* after an answer: fresh until the refresh interval, then due again */
    st.inflight = -1;
    slots[0].last_ok_ms = t0; slots[0].last_try_ms = t0;
    slots[1].last_ok_ms = t0 + 10; slots[1].last_try_ms = t0 + 10;
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0 + HISTORY_FEED_REFRESH_MS - 1);
    CHECK_INT(d.next, -1);
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0 + HISTORY_FEED_REFRESH_MS + 20);
    CHECK_INT(d.next, 0);                       /* both due: the older one first */

    /* a failed try pauses that widget */
    slots[0].last_try_ms = t0 + HISTORY_FEED_REFRESH_MS + 20;
    slots[1].last_try_ms = t0 + HISTORY_FEED_REFRESH_MS + 20;
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0 + HISTORY_FEED_REFRESH_MS + 20 + HISTORY_FEED_RETRY_MS - 1);
    CHECK_INT(d.next, -1);
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0 + HISTORY_FEED_REFRESH_MS + 20 + HISTORY_FEED_RETRY_MS);
    CHECK_INT(d.next, 0);
    /* a widget on a page that is not shown is left alone, whatever its age */
    slots[0].visible = false; slots[1].visible = false;
    d = history_feed_decide(slots, HISTORY_FEED_MAX, &st, t0 + 10 * HISTORY_FEED_REFRESH_MS);
    CHECK_INT(d.next, -1);
}

void test_history_reduce(void)
{
    ha_history_snapshot_t *snapshot = calloc(1, sizeof(*snapshot));
    CHECK(snapshot != NULL);
    if (snapshot == NULL) return;
    ha_history_reducer_t reducer;
    int64_t start = 1780000000, end = start + 86400;
    ha_history_reduce_init(&reducer, snapshot, false, start, end);
    CHECK(ha_history_reduce_feed(&reducer, "[[]]", 4));
    CHECK(snapshot->valid_count == 0);
    /* Offsets and fractional seconds are accepted across arbitrary read boundaries. */
    const char *history = "[[{\"state\":\"off\",\"last_changed\":\"2026-05-27T00:00:00+00:00\"},"
                          "{\"state\":\"on\",\"last_changed\":\"2026-05-27T12:00:00.123Z\"}]]";
    ha_history_reduce_init(&reducer, snapshot, false, 1779840000, 1780100000);
    for (size_t i = 0; i < strlen(history); i += 7) {
        size_t n = strlen(history) - i;
        if (n > 7) n = 7;
        CHECK(ha_history_reduce_feed(&reducer, history + i, n));
    }
    CHECK(snapshot->event_count == 2);
    CHECK(strcmp(ha_history_event_at(snapshot, 0)->state, "off") == 0);
    CHECK(strcmp(ha_history_event_at(snapshot, 1)->state, "on") == 0);
    CHECK(ha_history_event_at(snapshot, 2) == NULL);
    const char *numbers = "[[{\"state\":\"1.5\",\"last_changed\":\"2026-05-27T00:00:00Z\"},"
                          "{\"state\":\"2.5\",\"last_changed\":\"2026-05-27T00:01:00Z\"},"
                          "{\"state\":\"unavailable\",\"last_changed\":\"2026-05-27T00:02:00Z\"}]]";
    ha_history_reduce_init(&reducer, snapshot, true, 1779840000, 1780100000);
    CHECK(ha_history_reduce_feed(&reducer, numbers, strlen(numbers)));
    CHECK(snapshot->valid_count == 2);
    size_t populated = 0;
    for (size_t i = 0; i < HA_HISTORY_BUCKETS; i++) populated += snapshot->buckets[i].count;
    CHECK(populated == 2);

    /* A slow sensor: 10 at the start, 20 in bucket 9, unavailable in bucket 19, 30 in bucket 29. Empty
     * buckets keep the last value; the unavailable stretch stays a gap until the next number. */
    const char *slow = "[[{\"state\":\"10\",\"last_changed\":\"2026-05-28T20:26:40Z\"},"
                       "{\"state\":\"20\",\"last_changed\":\"2026-05-28T21:16:40Z\"},"
                       "{\"state\":\"unavailable\",\"last_changed\":\"2026-05-28T22:06:40Z\"},"
                       "{\"state\":\"30\",\"last_changed\":\"2026-05-28T22:56:40Z\"}]]";
    ha_history_reduce_init(&reducer, snapshot, true, start, end);
    CHECK(ha_history_reduce_feed(&reducer, slow, strlen(slow)));
    ha_history_reduce_finish(snapshot);
    CHECK(snapshot->valid_count == 3);
    CHECK(snapshot->buckets[0].count == 1 && snapshot->buckets[0].sum == 10.0f);
    CHECK(snapshot->buckets[5].count == 1 && snapshot->buckets[5].sum == 10.0f); /* carried */
    CHECK(snapshot->buckets[9].count == 1 && snapshot->buckets[9].sum == 20.0f && snapshot->buckets[10].sum == 20.0f);
    CHECK(snapshot->buckets[15].count == 1 && snapshot->buckets[15].sum == 20.0f);
    CHECK(snapshot->buckets[19].count == 0 && snapshot->buckets[20].count == 0 && snapshot->buckets[25].count == 0); /* a gap */
    CHECK(snapshot->buckets[29].count == 1 && snapshot->buckets[29].sum == 30.0f);
    CHECK(snapshot->buckets[100].count == 1 && snapshot->buckets[100].min == 30.0f);
    CHECK(snapshot->buckets[HA_HISTORY_BUCKETS - 1].sum == 30.0f);                /* to the end of the window */

    /* Nothing before the first value, nothing at all for a state history. */
    const char *late = "[[{\"state\":\"5\",\"last_changed\":\"2026-05-28T21:16:40Z\"}]]";
    ha_history_reduce_init(&reducer, snapshot, true, start, end);
    CHECK(ha_history_reduce_feed(&reducer, late, strlen(late)));
    ha_history_reduce_finish(snapshot);
    CHECK(snapshot->buckets[8].count == 0 && snapshot->buckets[9].count == 1 && snapshot->buckets[10].count == 1);
    ha_history_reduce_init(&reducer, snapshot, false, start, end);
    ha_history_reduce_finish(snapshot);
    CHECK(snapshot->buckets[10].count == 0);
    free(snapshot);
}

static void et_fill_slot(et_series_t *series, size_t slot, double import, double exported, double solar,
                         double charge, double discharge)
{
    for (int part = 0; part < ET_PARTS_PER_SLOT; part++) {
        const int64_t at = series->window_start + (int64_t)slot * ET_SLOT_SECONDS + part * ET_PART_SECONDS;
        et_add_part(series, ET_CH_GRID_IMPORT, at, import / 3.0);
        et_add_part(series, ET_CH_GRID_EXPORT, at, exported / 3.0);
        et_add_part(series, ET_CH_SOLAR, at, solar / 3.0);
        et_add_part(series, ET_CH_BATTERY_CHARGE, at, charge / 3.0);
        et_add_part(series, ET_CH_BATTERY_DISCHARGE, at, discharge / 3.0);
    }
}

static bool et_near(float a, float b) { return fabsf(a - b) < 1e-5f; }

void test_energy_timeline_model(void)
{
    static et_series_t series;
    const bool solar_grid[ET_CH_COUNT] = {true, true, true, false, false};
    const bool with_battery[ET_CH_COUNT] = {true, true, true, true, true};
    const int64_t now = 1780000123;
    et_series_init(&series, now, solar_grid);
    const int64_t current_slot = now - now % ET_SLOT_SECONDS;
    CHECK(series.window_start == current_slot - 95 * ET_SLOT_SECONDS);
    CHECK(series.window_start % ET_SLOT_SECONDS == 0);

    /* Window edges, alignment, resets and repeats. */
    CHECK(et_add_part(&series, ET_CH_GRID_IMPORT, series.window_start, 0.10));
    CHECK(!et_add_part(&series, ET_CH_GRID_IMPORT, series.window_start, 0.10));            /* repeat */
    CHECK(!et_add_part(&series, ET_CH_GRID_IMPORT, series.window_start - 300, 0.10));      /* before the window */
    CHECK(!et_add_part(&series, ET_CH_GRID_IMPORT, current_slot + ET_SLOT_SECONDS, 0.1));  /* after it */
    CHECK(!et_add_part(&series, ET_CH_GRID_IMPORT, series.window_start + 301, 0.10));      /* off the grid */
    CHECK(!et_add_part(&series, ET_CH_GRID_IMPORT, series.window_start + 300, -0.5));      /* a meter reset */
    CHECK(!et_add_part(&series, ET_CH_GRID_IMPORT, series.window_start + 300, NAN));
    CHECK(!et_add_part(&series, ET_CH_COUNT, series.window_start + 300, 0.1));

    /* A Home Assistant reply: milliseconds, a null change is a hole. */
    et_series_init(&series, now, solar_grid);
    char reply[512];
    snprintf(reply, sizeof(reply),
             "[{\"start\":%lld,\"change\":0.2},{\"start\":%lld,\"change\":null},{\"start\":%lld,\"change\":0.3},"
             "{\"start\":\"x\",\"change\":1}]",
             (long long)(current_slot * 1000), (long long)((current_slot + 300) * 1000),
             (long long)((current_slot + 600) * 1000));
    cJSON *points = cJSON_Parse(reply);
    CHECK(points != NULL && et_add_stats_json(&series, ET_CH_GRID_IMPORT, points) == 2);
    cJSON_Delete(points);
    et_slot_t slot;
    et_slot(&series, ET_SLOTS - 1, &slot);
    CHECK(slot.state == ET_SLOT_PARTIAL && et_near(slot.home_from_grid, 0.5f));
    et_slot(&series, 0, &slot);
    CHECK(slot.state == ET_SLOT_EMPTY && slot.home_from_grid == 0.0f);                   /* a gap, not a zero bar */
    CHECK(et_add_stats_json(&series, ET_CH_SOLAR, NULL) == 0);

    /* Solar 1.0, export 0.4, import 0.2: home 0.8, grid serves 0.2, solar 0.6, feed-in 0.4. */
    et_series_init(&series, now, solar_grid);
    et_fill_slot(&series, 10, 0.2, 0.4, 1.0, 0.0, 0.0);
    et_slot(&series, 10, &slot);
    CHECK(slot.state == ET_SLOT_COMPLETE && !slot.battery);
    CHECK(et_near(slot.home_kwh, 0.8f) && et_near(slot.home_from_solar, 0.6f) && et_near(slot.home_from_grid, 0.2f));
    CHECK(et_near(slot.export_from_solar, 0.4f) && et_near(slot.export_kwh, 0.4f) && et_near(slot.solar_kwh, 1.0f));
    et_totals_t totals;
    et_totals(&series, &totals);
    CHECK(totals.slots_with_data == 1 && totals.slots_partial == 0 && et_near(totals.home_kwh, 0.8f));
    CHECK(et_near(et_share(totals.home_from_solar, totals.home_kwh), 0.75f) && totals.estimated && !totals.battery);

    /* With a battery: solar 2.0, discharge 0.5, charge 0.8, export 0.6, no import.
     * home = 2.0 + 0.5 - 0.6 - 0.8 = 1.1, all from solar; the battery charges from solar; the rest of the
     * solar feeds in, and the discharge makes up the export. */
    et_series_init(&series, now, with_battery);
    et_fill_slot(&series, 20, 0.0, 0.6, 2.0, 0.8, 0.5);
    et_slot(&series, 20, &slot);
    CHECK(slot.battery && et_near(slot.home_kwh, 1.1f) && et_near(slot.home_from_solar, 1.1f));
    CHECK(et_near(slot.home_from_battery, 0.0f) && et_near(slot.home_from_grid, 0.0f));
    CHECK(et_near(slot.battery_from_solar, 0.8f) && et_near(slot.battery_from_grid, 0.0f));
    CHECK(et_near(slot.export_from_solar, 0.1f) && et_near(slot.export_from_battery, 0.5f));

    /* Evening: no sun, battery serves the home, import tops it up; grid also charges. */
    et_series_init(&series, now, with_battery);
    et_fill_slot(&series, 30, 0.5, 0.0, 0.0, 0.1, 0.6);
    et_slot(&series, 30, &slot);
    CHECK(et_near(slot.home_kwh, 1.0f) && et_near(slot.home_from_grid, 0.5f) && et_near(slot.home_from_battery, 0.5f));
    CHECK(et_near(slot.battery_from_grid, 0.0f) && et_near(slot.battery_from_solar, 0.0f)); /* the mismatch stays unassigned */
    et_series_init(&series, now, with_battery);
    et_fill_slot(&series, 30, 0.9, 0.0, 0.0, 0.5, 0.0);
    et_slot(&series, 30, &slot);
    CHECK(et_near(slot.home_kwh, 0.4f) && et_near(slot.home_from_grid, 0.4f) && et_near(slot.battery_from_grid, 0.5f));
    et_totals(&series, &totals);
    CHECK(totals.battery && totals.estimated && et_near(totals.charge_kwh, 0.5f) && et_near(totals.import_kwh, 0.9f));

    /* Only one battery meter: the battery is left out of the balance. */
    const bool half_battery[ET_CH_COUNT] = {true, false, false, true, false};
    et_series_init(&series, now, half_battery);
    et_fill_slot(&series, 5, 0.3, 0.0, 0.0, 9.0, 9.0);
    et_slot(&series, 5, &slot);
    CHECK(!slot.battery && et_near(slot.home_kwh, 0.3f) && slot.charge_kwh == 0.0f);

    /* Export larger than production (unsynchronised meters) never gives negative solar use. */
    et_series_init(&series, now, solar_grid);
    et_fill_slot(&series, 0, 0.0, 0.5, 0.3, 0.0, 0.0);
    et_slot(&series, 0, &slot);
    CHECK(slot.home_kwh == 0.0f && slot.home_from_solar == 0.0f && slot.export_from_solar <= 0.3f + 1e-6f);

    /* Grid only: everything is grid, and a solar meter that is not configured is ignored. */
    const bool grid_only[ET_CH_COUNT] = {true, false, false, false, false};
    et_series_init(&series, now, grid_only);
    et_fill_slot(&series, 0, 0.4, 0.0, 9.0, 0.0, 0.0);
    et_slot(&series, 0, &slot);
    CHECK(et_near(slot.home_from_grid, 0.4f) && slot.home_from_solar == 0.0f && slot.solar_kwh == 0.0f);
    et_totals(&series, &totals);
    CHECK(et_share(totals.home_from_solar, totals.home_kwh) == 0.0f && !totals.estimated);

    /* Grid import not configured: no slot has data. */
    const bool none[ET_CH_COUNT] = {false, true, true, false, false};
    et_series_init(&series, now, none);
    et_fill_slot(&series, 0, 0.4, 0.0, 0.0, 0.0, 0.0);
    et_slot(&series, 0, &slot);
    CHECK(slot.state == ET_SLOT_EMPTY);
    CHECK(et_share(1.0f, 0.0f) == 0.0f && et_share(2.0f, 1.0f) == 1.0f && et_share(-1.0f, 2.0f) == 0.0f);

    /* Forecast: 30-minute periods of average kW become 0.25 h slots. */
    et_series_init(&series, now, solar_grid);
    et_forecast_t forecast;
    char attrs[256];
    snprintf(attrs, sizeof(attrs), "{\"fc_t0\":%lld,\"fc_step\":1800,\"fc_kw\":[0,4.0,8.0,null,2.0]}",
             (long long)(series.window_start + 60 * ET_SLOT_SECONDS));
    CHECK(et_forecast_from_attrs(attrs, series.window_start, &forecast) && forecast.valid);
    CHECK(!forecast.has[59] && forecast.has[60] && et_near(forecast.kwh[60], 0.0f));
    CHECK(forecast.has[62] && et_near(forecast.kwh[62], 1.0f) && et_near(forecast.kwh[63], 1.0f)); /* 4 kW for 15 min */
    CHECK(et_near(forecast.kwh[64], 2.0f) && !forecast.has[66] && !forecast.has[67]);            /* the null period */
    CHECK(forecast.has[68] && !forecast.has[70]);                                                 /* past the series */
    CHECK(!et_forecast_from_attrs("{\"fc_kw\":[1]}", series.window_start, &forecast) && !forecast.valid);
    CHECK(!et_forecast_from_attrs("not json", series.window_start, &forecast) && !et_forecast_from_attrs(NULL, 0, &forecast));
}
