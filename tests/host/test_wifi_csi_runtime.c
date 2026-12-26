/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Execute the native capture callback, worker and public status with a fake station. */
#include <stdio.h>
#include "../../main/net/wifi_csi.c"
#include "../../main/net/wifi_csi_probe.c"

static void worker_and_ui(bool enabled)
{
    wifi_csi_tick(enabled);
    if (!deferred_wake) wifi_csi_display_tick(NULL);
}


static wifi_csi_info_t frame = {.mac = {1, 2, 3, 4, 5, 6}, .len = CSI_LLTF_BYTES};

static void expect_state(const char *state)
{
    cJSON *root = cJSON_CreateObject();
    assert(wifi_csi_add_status_json(root));
    cJSON *status = cJSON_GetObjectItemCaseSensitive(root, "wifi_csi_status");
    assert(!strcmp(cJSON_GetObjectItemCaseSensitive(status, "state")->valuestring, state));
    assert(cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(status, "valid_frames")));
    assert(cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(status, "sample_rate_hz")));
    cJSON_Delete(root);
}

static double metric(const char *name)
{
    cJSON *root = cJSON_CreateObject();
    assert(wifi_csi_add_status_json(root));
    cJSON *obj = cJSON_GetObjectItemCaseSensitive(root, "wifi_csi_status");
    cJSON *field = cJSON_GetObjectItemCaseSensitive(obj, name);
    assert(cJSON_IsNumber(field));
    double value = field->valuedouble;
    cJSON_Delete(root);
    return value;
}

static void batch(bool motion)
{
    int8_t iq[CSI_LLTF_BYTES] = {0};
    frame.buf = iq;
    for (int i = 0; i < 4; i++)
    {
        clock_us += 125000;
        int amplitude = motion ? (i % 2 ? 20 : -20) : 0;
        for (int j = 0; j < CSI_LLTF_BYTES; j += 2)
        {
            iq[j] = (int8_t) (40 + (j < 64 ? amplitude : -amplitude));
        }
        receive(NULL, &frame);
    }
    frame.buf = NULL;
    worker_and_ui(true);
}

/* A new DHCP lease can change the route while the BSSID stays the same. */
static void gateway_renewal(void)
{
    assert(probe_target == 123);
    int before = gateway_reads;
    for (int i = 0; i < 10; i++)
    {
        clock_us += 50000;
        worker_and_ui(true);
    }
    assert(gateway_reads == before + 1 && sessions == 1 && !stops);
    gateway = 456;
    clock_us += 500000;
    worker_and_ui(true);
    assert(probes == 2 && stops == 1 && probe_target == 456);

    gateway = 0;
    clock_us += 500000;
    worker_and_ui(true);
    assert(radio && !probe_target && probes == 2 && stops == 2);
    gateway = 789;
    fail_ping = true;
    clock_us += 500000;
    worker_and_ui(true);
    assert(radio && !probe_target && sessions == 3);
    fail_ping = false;
    gateway = 987;
    clock_us += 9999000;
    worker_and_ui(true);
    assert(!probe_target && sessions == 3);
    clock_us += 1000;
    worker_and_ui(true);
    assert(probe_target == 987 && probes == 3 && sessions == 4);
}

/* No status reads during capture. Empty fields must not consume the 80 ms
 * slot, including when the invalid first word is the only non-zero data. */
static void quiet_capture(void)
{
    int8_t empty[CSI_LLTF_BYTES] = {127, -128, 127, -128};
    int8_t good[CSI_LLTF_BYTES];
    memset(good, 20, sizeof(good));
    double before = metric("valid_frames");
    double weak = metric("weak_frames");
    double sent = metric("probe_sent");
    double replies = metric("probe_replies");
    for (unsigned i = 0; i < 64; i++)
    {
        clock_us += 120000;
        frame.buf = empty;
        receive(NULL, &frame);
        clock_us += 5000;
        frame.buf = good;
        receive(NULL, &frame);
        if (i % 4 == 3) worker_and_ui(true);
    }
    expect_state("idle");
    assert(metric("valid_frames") == before + 64 && metric("weak_frames") == weak + 64);
    assert(metric("last_sample_age_ms") == 0 && metric("sample_rate_hz") == 8);
    /* Advancing the test clock alone never runs a background ping task. */
    assert(metric("probe_sent") == sent && metric("probe_replies") == replies);
    assert(metric("gap_resets") == 1 && metric("max_gap_ms") >= 2500);
    receive(NULL, &frame);
    assert(metric("rate_limited") == 1);
    for (int i = 0; i < SAMPLE_COUNT + 1; ++i)
    {
        clock_us += 100000;
        receive(NULL, &frame);
    }
    worker_and_ui(true);
    assert(metric("samples_dropped") == 1);
    frame.buf = NULL;
}

static void probe_recovery(void)
{
    int count = sessions;
    block_reply = true;
    double replies = metric("probe_replies");
    busy_socket = true;
    const double sent = metric("probe_sent");
    notify = true;
    int64_t start = clock_us;
    wifi_csi_probe_wait();
    assert(clock_us == start);
    for (unsigned i = 0; i < 8; ++i) {
        wifi_csi_probe_wait();
        assert(clock_us == start + (i+1)*500000);
        frame.buf = (int8_t[CSI_LLTF_BYTES]) {0};
        memset(frame.buf, 20, CSI_LLTF_BYTES);
        receive(NULL, &frame);
        worker_and_ui(true);
    }
    frame.buf = NULL;
    assert(unrelated && metric("probe_sent") == sent + 32);
    assert(sessions == count && metric("probe_replies") == replies);
    expect_state("idle");
    busy_socket = block_reply = false;
    stall_ping = true;
    for (unsigned i = 0; i < 6; ++i) {
        wifi_csi_probe_wait();
        worker_and_ui(true);
    }
    assert(!probe_target && metric("probe_failures") == 1);
    stall_ping = false;
    for (unsigned i = 0; i < 19; ++i) batch(false);
    assert(!probe_target && sessions == count);
    batch(false);
    assert(probe_target == gateway && sessions == count + 1);
    wifi_csi_probe_wait();
    worker_and_ui(true);
    assert(metric("probe_replies") == replies + 4 && metric("probe_sessions") == 2);
    expect_state("idle");
}

/* ACKs have no source field. Reject other receivers and never mix
 * different frame types or carry votes over to the next baseline. */
static void station_ack(void)
{
    assert(ack_enabled);
    uint8_t header[10] = {0xd4};
    wifi_csi_info_t ack = {.hdr = header, .len = CSI_LLTF_BYTES, .rx_ctrl = {.sig_len = 14}};
    int8_t profile[CSI_LLTF_BYTES];
    memset(profile, 20, sizeof(profile));
    ack.buf = profile;
    clock_us += 125000;
    receive(NULL, &ack);
    assert(metric("sta_acks") == 0);
    memset(ack.dmac, 2, sizeof(ack.dmac));
    header[0] = 0xc4;
    receive(NULL, &ack);
    assert(metric("sta_acks") == 0);
    header[0] = 0xd4;
    /* A Guition in a quiet room delivered one eligible ACK per second,
     * even while it received eight gateway ping replies per second. */
    for (int i = 0; i < 4; i++)
    {
        clock_us += 1062000;
        receive(NULL, &ack);
        worker_and_ui(true);
    }
    assert(metric("sta_acks") == 4);
    expect_state("calibrating");
    double before = metric("valid_frames");
    batch(true);
    assert(metric("valid_frames") == before);
    for (int i = 0; i < 24; i++)
    {
        clock_us += 125000;
        receive(NULL, &ack);
        if (i % 4 == 3) worker_and_ui(true);
    }
    expect_state("idle");
    clock_us += 1500000;
    batch(false);
    expect_state("calibrating");
}

/* Replay the two failure patterns from review. Do not depend on a page
 * refresh to keep the worker running or to report a source change. */
static void source_regression(runtime_settings_t *settings)
{
    settings->wifi_csi.enabled = true;
    settings->wifi_csi.hold_seconds = 30;
    wifi_csi_configure(settings);
    worker_and_ui(true);
    uint8_t header[10] = {0xd4};
    int8_t good[CSI_LLTF_BYTES], weak[CSI_LLTF_BYTES] = {0};
    memset(good, 20, sizeof(good));
    memset(weak + 4, 1, 48); /* L1 = 48, Euclidean sum = 24*sqrt(2). */
    wifi_csi_info_t ack = {.hdr = header, .buf = good, .len = sizeof(good), .rx_ctrl = {.sig_len = 14}};
    memset(ack.dmac, 2, sizeof(ack.dmac));
    for (int i = 0; i < 480; i++)
    {
        clock_us += 120000;
        frame.buf = weak;
        receive(NULL, &frame);
        clock_us += 5000;
        frame.buf = good;
        receive(NULL, &frame);
        if (i % 32 < 4) receive(NULL, &ack);
        if (i % 4 == 3) worker_and_ui(true);
    }
    frame.buf = NULL;
    expect_state("idle");
    assert(metric("valid_frames") == 480 && metric("weak_frames") == 480 && metric("sta_acks") == 60);
    assert(metric("calibration_samples") == 24 && !metric("rate_limited") && !metric("calibration_resets"));
    assert(!metric("source_switches") && !metric("gap_resets"));
    /* A screensaver may restore its brightness after a delayed UI timer. */
    brightness = 15;
    deferred_wake = true;
    batch(true);
    expect_state("motion");
    assert(metric("wake_requests") == 1 && metric("actual_screen_wakes") == 0);
    batch(false);
    batch(false);
    batch(false);
    clock_us += 100000;
    wifi_csi_display_tick(ui_display_protection_wake_motion);
    assert(brightness == 100 && metric("actual_screen_wakes") == 1 && metric("wake_latency_ms") == 1600);
    deferred_wake = false;
    /* Only ACKs remain. Keep the old hold but never mix the profiles. */
    for (int i = 0; i < 12; ++i)
    {
        clock_us += 125000;
        receive(NULL, &ack);
        if (i % 4 == 3) worker_and_ui(true);
    }
    /* Close the final timestamp so a lone standby can take over even if
     * no further callbacks arrive. The original hold must not restart. */
    clock_us += 1000;
    worker_and_ui(true);
    expect_state("present");
    assert(metric("calibration_samples") == 9 && metric("source_switches") == 1);
    assert(metric("calibration_resets") == 0 && metric("gap_resets") == 0);
    for (int i = 0; i < 29; ++i)
    {
        clock_us += 1000000;
        receive(NULL, &ack);
        worker_and_ui(true);
    }
    expect_state("idle");
    assert(metric("wake_requests") == 1 && metric("motion_events") == 1);
    assert(metric("actual_screen_wakes") == 1);
    /* A separate action raises the backlight before the UI runs. It must
     * not be credited to the new interval, even inside the old 1.5 s window. */
    brightness = 15;
    deferred_wake = true;
    for (int i = 0; i < 4; ++i)
    {
        clock_us += 125000;
        for (int j = 0; j < CSI_LLTF_BYTES; j += 2)
            good[j] = (int8_t) (40 + ((i % 2) == (j < 64) ? 32 : -32));
        receive(NULL, &ack);
    }
    worker_and_ui(true);
    assert(metric("wake_requests") == 2);
    clock_us += 500000;
    brightness = 100;
    wifi_csi_display_tick(NULL);
    deferred_wake = false;
    assert(metric("actual_screen_wakes") == 1 && metric("wake_latency_ms") == 1600);
    /* A real outage still clears presence and resets only once. */
    clock_us += 2000000;
    worker_and_ui(true);
    worker_and_ui(true);
    expect_state("waiting");
    assert(metric("calibration_resets") == 1 && metric("gap_resets") == 1);
    settings->wifi_csi.enabled = false;
    wifi_csi_configure(settings);
    busy_socket = true;
    wifi_csi_probe_wait();
    assert(!opened && probes == stops);
    worker_and_ui(true);
    busy_socket = false;
    bad_bind = true;
    settings->wifi_csi.enabled = true;
    wifi_csi_configure(settings);
    worker_and_ui(true);
    assert(!opened && probes == stops && metric("probe_failures") == 1 && !metric("probe_sessions"));
    bad_bind = false;
    settings->wifi_csi.enabled = false;
    wifi_csi_configure(settings);
    worker_and_ui(true);
    assert(!allocated && !radio);
}

/* Replay quiet mixed traffic and a brief crossing which only the faster
 * stream samples. The two sources deliberately have different baselines. */
static void mixed_sources(runtime_settings_t *settings, bool fast_ack, bool intermittent, int interval)
{
    settings->wifi_csi.enabled = true;
    wifi_csi_configure(settings);
    wifi_csi_station_changed(frame.mac);
    worker_and_ui(true);
    uint8_t header[10] = {0xd4};
    int8_t iq[CSI_LLTF_BYTES] = {0};
    wifi_csi_info_t ack = {.hdr = header, .buf = iq, .len = sizeof(iq), .rx_ctrl = {.sig_len = 14}};
    memset(ack.dmac, 2, sizeof(ack.dmac));
    frame.buf = iq;
    int idle = 0;
    brightness = 15;
    night = false;
    for (int ms = 0; ms < 60000; ++ms)
    {
        clock_us += 1000;
        bool slow = intermittent ? ms % 4000 == 3890 : ms % 1000 == 20;
        bool fast = ms % interval == 0 && (intermittent ? ms % 4000 < 2500 : ms >= (fast_ack ? 125 : 5000));
        if (slow || fast)
        {
            bool use_ack = fast ? fast_ack : !fast_ack;
            int shift = use_ack ? 9 : -9;
            if (fast && !intermittent && ms >= 42500 && ms < 42500 + 4 * interval)
                shift += (ms / interval) % 2 ? 22 : -22;
            for (int j = 0; j < CSI_LLTF_BYTES; j += 2)
                iq[j] = (int8_t)(40 + (j < 64 ? shift : -shift));
            receive(NULL, use_ack ? &ack : &frame);
        }
        if (ms % 500 == 499)
        {
            worker_and_ui(true);
            idle += s_status.state == CSI_IDLE;
            if (ms < 42500) assert(!s_status.motion_events);
        }
    }
    frame.buf = NULL;
    printf("fast_ack=%d intermittent=%d valid=%.0f switches=%.0f resets=%.0f idle=%d motion=%.0f bright=%d\n",
           fast_ack, intermittent, metric("valid_frames"), metric("source_switches"),
           metric("calibration_resets"), idle, metric("motion_events"), brightness);
    assert(!metric("samples_dropped") && !metric("gap_resets") && !metric("calibration_resets"));
    assert(metric("source_switches") <= 1);
    if (intermittent)
    {
        assert(idle >= 110 && !metric("motion_events") && brightness == 15);
        expect_state("idle");
    }
    else
    {
        assert(metric("sample_rate_hz") == 1000.0 / interval && metric("motion_events") == 1 && brightness == 100);
        assert(metric("actual_screen_wakes") == 1);
    }
    settings->wifi_csi.enabled = false;
    wifi_csi_configure(settings);
    worker_and_ui(true);
}

/* Both streams start warm at 8 Hz. Data stops as the crossing begins.
 * Confirm on standby before promotion. Do not revive an older event. */
static void warm_takeover(runtime_settings_t *settings, bool fresh)
{
    settings->wifi_csi.enabled = true;
    wifi_csi_configure(settings);
    wifi_csi_station_changed(frame.mac);
    worker_and_ui(true);
    uint8_t header[10] = {0xd4};
    int8_t iq[CSI_LLTF_BYTES] = {0};
    wifi_csi_info_t ack = {.hdr = header, .buf = iq, .len = sizeof(iq), .rx_ctrl = {.sig_len = 14}};
    memset(ack.dmac, 2, sizeof(ack.dmac));
    frame.buf = iq;
    brightness = 15;
    for (int i = 0; i < 100; ++i)
    {
        clock_us += 125000;
        for (int j = 0; j < CSI_LLTF_BYTES; j += 2) iq[j] = 40;
        if (i < 80) receive(NULL, &frame);
        const int start = fresh ? 80 : 48;
        if (i >= start && i < start + 3)
        {
            for (int j = 0; j < CSI_LLTF_BYTES; j += 2)
                iq[j] = (int8_t)(40 + ((i % 2) == (j < 64) ? 23 : -23));
        }
        receive(NULL, &ack);
        if (i % 4 == 3) worker_and_ui(true);
    }
    frame.buf = NULL;
    assert(metric("source_switches") == 1 && !metric("calibration_resets") && !metric("samples_dropped"));
    assert(metric("motion_events") == fresh && metric("actual_screen_wakes") == fresh);
    assert(brightness == (fresh ? 100 : 15));
    settings->wifi_csi.enabled = false;
    wifi_csi_configure(settings);
    worker_and_ui(true);
}

/* Exercise the real callback, network worker and one-second UI cadence.
 * A standby crossing must survive a pause, never a simultaneous active
 * stream, and must not restart the hold when the peer takes over later. */
static void standby_crossing(runtime_settings_t *settings, int period, int pause, bool ack_active, bool jitter, bool ack_first)
{
    settings->wifi_csi.enabled = true;
    settings->wifi_csi.sensitivity = 5;
    wifi_csi_configure(settings);
    wifi_csi_station_changed(frame.mac);
    worker_and_ui(true);
    int8_t data[CSI_LLTF_BYTES] = {0}, iq[CSI_LLTF_BYTES] = {0};
    uint8_t header[10] = {0xd4};
    wifi_csi_info_t ack = {.hdr = header, .buf = iq, .len = sizeof(iq), .rx_ctrl = {.sig_len = 14}};
    memset(ack.dmac, 2, sizeof(ack.dmac));
    frame.buf = data;
    for (int j = 0; j < CSI_LLTF_BYTES; j += 2) data[j] = 40;
    brightness = 15;
    const bool expected = pause >= 500 || ack_active;
    uint32_t confirmation = 0;
    for (int t = -32000; t < 5000; ++t)
    {
        clock_us += 1000;
        const bool data_due = jitter ? (t + 200) % (t < 0 ? 499 : 500) == 0 : t % 125 == 0;
        const bool send_data = !ack_active && data_due && (t < 0 || t >= pause);
        if (send_data && !ack_first) receive(NULL, &frame);
        if (t % period == 0)
        {
            const int amplitude = period == 500 ? 7 : 23;
            const int shift = t >= 0 && t < (period == 500 ? 1000 : 500) ? (t / period % 2 ? -amplitude : amplitude) : 0;
            for (int j = 0; j < CSI_LLTF_BYTES; j += 2) iq[j] = (int8_t)(40 + (j < 64 ? shift : -shift));
            receive(NULL, &ack);
        }
        if (send_data && ack_first) receive(NULL, &frame);
        if ((t + 1) % 500 == 0) wifi_csi_tick(true);
        if ((t + 1) % 1000 == 0) wifi_csi_display_tick(NULL);
        if (t == -1) assert(!s_status.motion_events && s_status.calibration_samples == CSI_WARMUP);
        if (t == 999)
        {
            assert(brightness == (expected ? 100 : 15));
            confirmation = s_status.last_motion_ms;
        }
    }
    assert(s_status.last_motion_ms == confirmation);
    assert(metric("motion_events") == expected && metric("wake_requests") == expected);
    assert(metric("actual_screen_wakes") == expected && !metric("gap_resets") && !metric("samples_dropped"));
    if (!ack_active) assert(metric("source_switches") == (pause >= 2000));
    frame.buf = NULL;
    settings->wifi_csi.enabled = false;
    wifi_csi_configure(settings);
    worker_and_ui(true);
}

/* At 2 Hz a single extra ACK just before the oldest pair expires must not
 * promote a standby signal solely because it won a same-ms callback race.
 * Exercise either source as the incumbent, including a worker tick between
 * callbacks. Keep the standby confirmation recent enough to expose a wake. */
static void selection_boundary(bool active_ack, int lead_ms, bool standby_first, bool split)
{
    runtime_settings_t settings = {.wifi_csi = wifi_csi_settings_defaults()};
    settings.wifi_csi.enabled = true;
    wifi_csi_configure(&settings);
    wifi_csi_station_changed(frame.mac);
    worker_and_ui(true);
    uint8_t header[10] = {0xd4};
    int8_t flat[CSI_LLTF_BYTES] = {0}, iq[CSI_LLTF_BYTES] = {0};
    wifi_csi_info_t ack = {.hdr = header, .len = sizeof(iq), .rx_ctrl = {.sig_len = 14}};
    memset(ack.dmac, 2, sizeof(ack.dmac));
    ack.buf = active_ack ? flat : iq;
    frame.buf = active_ack ? iq : flat;
    wifi_csi_info_t *active = active_ack ? &ack : &frame;
    wifi_csi_info_t *standby = active_ack ? &frame : &ack;
    for (int j = 0; j < CSI_LLTF_BYTES; j += 2) flat[j] = 40;
    brightness = 15;
    for (int t = -20000; t <= 3000; ++t)
    {
        clock_us += 1000;
        /* Establish the incumbent first, then warm its peer at the same rate. */
        bool primary = t % 500 == 0;
        bool peer = t >= -17000 && ((t % 500 == 0 && t != 0) || t == -lead_ms || t == -125);
        bool first = t == 0 && standby_first;
        if (primary && !first) receive(NULL, active);
        if (split && t == 0 && !first) wifi_csi_tick(true);
        if (peer)
        {
            int shift = t == -1000 ? 7 : (t == -500 || t == -125) ? -7 : 0;
            for (int j = 0; j < CSI_LLTF_BYTES; j += 2) iq[j] = (int8_t)(40 + (j < 64 ? shift : -shift));
            receive(NULL, standby);
        }
        if (split && t == 0 && first) wifi_csi_tick(true);
        if (primary && first) receive(NULL, active);
        if ((t + 100) % 500 == 0) worker_and_ui(true);
        if (t == -1) assert(s_status.using_ack == active_ack && s_status.calibration_samples == CSI_WARMUP);
    }
    worker_and_ui(true);
    assert(!metric("source_switches") && s_status.using_ack == active_ack);
    assert(!metric("motion_events") && !metric("wake_requests") && !metric("actual_screen_wakes") && brightness == 15);
    assert(!metric("gap_resets") && !metric("samples_dropped"));
    frame.buf = NULL;
    settings.wifi_csi.enabled = false;
    wifi_csi_configure(&settings);
    worker_and_ui(true);
}

int main(void)
{
    assert(wifi_csi_available());
    runtime_settings_t settings = {.wifi_csi = wifi_csi_settings_defaults()};
    wifi_csi_configure(&settings);
    wifi_csi_station_changed(frame.mac);
    online = true;
    worker_and_ui(true);
    expect_state("off");
    assert(!radio && !probes);
    settings.wifi_csi.enabled = true;
    wifi_csi_configure(&settings);
    worker_and_ui(false);
    expect_state("off");
    assert(!radio && !probes);

    assert(!allocation_attempts);
    fail_psram = true;
    worker_and_ui(true);
    expect_state("error");
    assert(!allocated && !radio && !probes);
    fail_psram = false;
    clock_us += 9999000;
    worker_and_ui(true);
    assert(allocation_attempts == 1 && !radio && !probes);
    clock_us += 1000;
    busy = true;
    worker_and_ui(true);
    assert(!radio && !probes);
    busy = false;
    fail_radio = true;
    worker_and_ui(true);
    expect_state("error");
    fail_radio = false;
    worker_and_ui(true);
    assert(allocated == 1 && radio && receive && probes == 1);
    gateway_renewal();
    frame.mac[0]++;
    batch(true);
    frame.mac[0]--;
    frame.len--;
    batch(true);
    frame.len++;
    frame.rx_ctrl.rx_state = 1;
    batch(true);
    frame.rx_ctrl.rx_state = 0;
    expect_state("waiting");
    assert(metric("valid_frames") == 0 && metric("last_sample_age_ms") == -1);
    assert(metric("samples_rejected") == 12 && metric("other_bssid") == 4 && metric("invalid_frames") == 8);
    assert(metric("probe_failures") == 1);
    batch(false);
    expect_state("calibrating");
    for (int i = 1; i < 6; i++) batch(false);
    expect_state("idle");
    assert(!wakes);
    night = true;
    batch(true);
    expect_state("motion");
    assert(!wakes);
    night = false;
    preview = true;
    batch(true);
    assert(!wakes);
    preview = false;
    batch(true);
    assert(wakes == 1);
    assert(metric("night_wake_blocked") == 1 && metric("wake_requests") == 1 && metric("actual_screen_wakes") == 1);
    assert(metric("motion_events") == 1 && metric("last_motion_age_ms") == 0);
    clock_us += 2500000;
    worker_and_ui(true);
    assert(wakes == 1);
    expect_state("waiting");
    assert(metric("gap_resets") == 1 && metric("last_sample_age_ms") == 2500);
    quiet_capture();

    online = false;
    wifi_csi_station_changed(NULL);
    assert(metric("valid_frames") == 0 && metric("gap_resets") == 0 && metric("last_motion_age_ms") == -1);
    batch(true);
    assert(!allocated && !radio && stops == 3 && wakes == 1 && !probe_target);
    online = true;
    night = true;
    settings.wifi_csi.night_wake = true;
    wifi_csi_configure(&settings);
    wifi_csi_station_changed(frame.mac);
    worker_and_ui(true);
    assert(probes == 4 && probe_target == gateway);
    for (int i = 0; i < 6; i++) batch(false);
    batch(true);
    assert(wakes == 2);
    clock_us += 2500000;
    worker_and_ui(true);
    for (int i = 0; i < 6; i++) batch(false);
    probe_recovery();
    station_ack();
    settings.wifi_csi.enabled = false;
    wifi_csi_configure(&settings);
    batch(true);
    expect_state("off");
    assert(!ack_enabled && !allocated && !radio && stops == 5 && wakes == 2 && !probe_target);
    batch(true); /* A late driver callback cannot use the released queue. */
    assert(!allocated && !s_count && wakes == 2);
    source_regression(&settings);
    clock_us = ((int64_t) UINT32_MAX - 12000) * 1000;
    mixed_sources(&settings, true, false, 125);
    mixed_sources(&settings, true, false, 400);
    mixed_sources(&settings, false, false, 125);
    mixed_sources(&settings, true, true, 125);
    warm_takeover(&settings, true);
    warm_takeover(&settings, false);
    for (int order = 0; order < 2; ++order)
    {
        standby_crossing(&settings, 500, 0, true, false, order);
        standby_crossing(&settings, 500, 0, false, false, order);
        standby_crossing(&settings, 500, 0, false, true, order);
        standby_crossing(&settings, 500, 500, false, false, order);
        standby_crossing(&settings, 500, 2500, false, false, order);
        standby_crossing(&settings, 125, 0, false, false, order);
        standby_crossing(&settings, 125, 500, false, false, order);
    }
    for (int active = 0; active < 2; ++active)
    {
        selection_boundary(active, -1, false, false);
        selection_boundary(active, 1, false, false);
        for (int order = 0; order < 2; ++order)
        {
            selection_boundary(active, 0, order, false);
            selection_boundary(active, 0, order, true);
        }
    }
    puts("Wi-Fi CSI radio, station, telemetry and wake lifecycle passed");
    return 0;
}
