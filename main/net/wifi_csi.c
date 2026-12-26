/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Receive channel measurements from the associated AP and renew display activity on motion.
 */
#include "net/wifi_csi.h"

#if APP_WIFI_CSI
#  include "cJSON.h"
#  include "net/wifi_csi_detector.h"
#  include "settings/runtime_settings.h"
#  include <string.h>
#  if defined(WIFI_CSI_TEST)
#    include "wifi_csi_test_platform.h"
#  else
#    include "drivers/display_init.h"
#    include "esp_heap_caps.h"
#    include "esp_netif.h"
#    include "esp_timer.h"
#    include "freertos/FreeRTOS.h"
#    include "net/wifi_mgr.h"
#    include "settings/night_mode.h"
#    include "ui/ui_display_protection.h"
#    if APP_WIFI_CSI_NATIVE
#      include "esp_wifi.h"
#    else
#      include "net/wifi_csi_peer.h"
#    endif
#  endif
#  include "net/wifi_csi_probe.h"

/* Each source can occupy seven 80 ms slots in a 500 ms worker interval. */
#  define PROFILE_COUNT (1 + APP_WIFI_CSI_NATIVE)
#  define SAMPLE_COUNT  (8 * PROFILE_COUNT)

typedef struct
{
    uint32_t ms;
    int8_t iq[CSI_LLTF_BYTES];
    bool ack;
} sample_t;

/* Per-association counters. The callback only writes rx_stats_t under s_lock.
 * The network worker publishes the rest as one snapshot at the end of a tick. */
typedef struct
{
    uint32_t invalid, foreign, weak, limited, dropped;
    uint32_t acks, last_ack_ms;
    uint8_t ack_run;
} rx_stats_t;

typedef struct
{
    wifi_csi_state_t state;
    int score, threshold;
    uint32_t valid, weak, last_ms, max_gap_ms, gap_resets;
    uint32_t rate_start, rate_frames, rate_tenths;
    uint32_t motion_events, last_motion_ms;
    uint32_t source_switches, calibration_resets, calibration_samples;
    uint32_t wake_requests, night_wake_blocked;
    uint32_t standby, last_any_ms;
    bool holding, requesting, blocked, using_ack, live;
    wifi_csi_probe_stats_t probe;
} status_t;

/* Keep both baselines and their recent arrival times in PSRAM. Never
 * merge votes, thresholds or normalized profiles across frame types. */
typedef struct
{
    wifi_csi_detector_t detector;
    uint32_t recent[CSI_WARMUP];
    unsigned next;
} profile_t;

typedef struct
{
    sample_t queue[SAMPLE_COUNT];
    profile_t profiles[PROFILE_COUNT];
} capture_buffer_t;

typedef struct
{
    uint32_t count, request_ms, latency_ms;
    bool pending, credited, saver;
} wake_t;

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static wifi_csi_settings_t s_options;
static uint8_t s_bssid[6];
static bool s_associated;
static uint32_t s_epoch, s_last_ms[PROFILE_COUNT];
static wake_t s_wake;
static sample_t *s_queue;
static unsigned s_head, s_count;
static status_t s_status;
static rx_stats_t s_rx;

static uint32_t now_ms(void)
{
    return (uint32_t) (esp_timer_get_time() / 1000);
}

static void invalidate_locked(void)
{
    s_epoch++;
    for (unsigned i = 0; i < PROFILE_COUNT; ++i)
    {
        s_last_ms[i] = now_ms() - 80;
    }
    s_wake = (wake_t) {0};
    s_rx = (rx_stats_t) {0};
    s_count = 0;
    s_queue = NULL;
    s_status = (status_t) {.state = s_options.enabled ? CSI_WAITING : CSI_OFF};
}

void wifi_csi_configure(const runtime_settings_t *settings)
{
    portENTER_CRITICAL(&s_lock);
    if (!wifi_csi_settings_equal(&s_options, &settings->wifi_csi))
    {
        s_options = settings->wifi_csi;
        invalidate_locked();
    }
    portEXIT_CRITICAL(&s_lock);
}

void wifi_csi_station_changed(const uint8_t *bssid)
{
#  if APP_WIFI_CSI_HOSTED
    wifi_csi_peer_reset();
#  endif
    portENTER_CRITICAL(&s_lock);
    invalidate_locked();
    s_associated = bssid != NULL;
    if (bssid)
    {
        memcpy(s_bssid, bssid, sizeof(s_bssid));
    }
    portEXIT_CRITICAL(&s_lock);
}

#  if APP_WIFI_CSI_NATIVE
/* Short ACKs have a receiver, but no transmitter address. Only consider a
 * sustained stream of replies to this STA, never an unrelated receiver.
 * Do not mix ACK and data profiles in a single calibration. */
static uint8_t s_sta_mac[6];

static bool qualify_ack(uint32_t now)
{
    const uint32_t elapsed = now - s_rx.last_ack_ms;
    if (elapsed >= CSI_STALE_MS)
    {
        s_rx.ack_run = 0;
    }
    if (s_rx.ack_run && elapsed < 80)
    {
        s_rx.limited++;
        return false;
    }
    s_rx.last_ack_ms = now;
    s_rx.acks++;
    if (s_rx.ack_run < 4)
    {
        s_rx.ack_run++;
    }
    return s_rx.ack_run >= 4;
}
#  endif

static void receive_measurement(const uint8_t mac[6], const int8_t *iq, size_t length, bool ack)
{
    /* Do the borderline integer norm outside the radio critical section. */
    const bool valid = mac && iq && length >= CSI_LLTF_BYTES;
    const bool usable = valid && wifi_csi_has_signal(iq);
    portENTER_CRITICAL(&s_lock);
    /* Assign timestamps in queue order so a closed millisecond stays closed. */
    const uint32_t now = now_ms();
    if (!s_queue)
    {
        portEXIT_CRITICAL(&s_lock);
        return;
    }
    if (!valid)
    {
        s_rx.invalid++;
    }
#  if APP_WIFI_CSI_NATIVE
    else if (ack && memcmp(mac, s_sta_mac, sizeof(s_sta_mac)))
    {
        s_rx.foreign++;
    }
#  endif
    else if (!ack && memcmp(mac, s_bssid, sizeof(s_bssid)))
    {
        s_rx.foreign++;
    }
    else if (!usable)
    {
        s_rx.weak++;
    }
#  if APP_WIFI_CSI_NATIVE
    else if (ack && !qualify_ack(now))
    {
        /* A second PHY profile must not affect the active baseline. */
        portEXIT_CRITICAL(&s_lock);
        return;
    }
#  endif
    else if (now - s_last_ms[ack] < 80)
    {
        s_rx.limited++;
    }
    else if (s_count == SAMPLE_COUNT)
    {
        s_rx.dropped++;
    }
    else
    {
        sample_t *sample = &s_queue[(s_head + s_count++) % SAMPLE_COUNT];
        sample->ms = s_last_ms[ack] = now;
        sample->ack = ack;
        memcpy(sample->iq, iq, sizeof(sample->iq));
    }
    portEXIT_CRITICAL(&s_lock);
}

void wifi_csi_receive(const uint8_t mac[6], const int8_t *iq, size_t length)
{
    receive_measurement(mac, iq, length, false);
}

static bool dequeue(sample_t *sample, uint32_t epoch, const wifi_csi_detector_t *active, bool using_ack)
{
    portENTER_CRITICAL(&s_lock);
    bool available = s_count && s_epoch == epoch;
#  if APP_WIFI_CSI_NATIVE
    /* Each source contributes at most one sample per millisecond. Count
     * the incumbent first when both callbacks share a timestamp, even if
     * the worker ran between them. Never wait under the radio lock. */
    if (available && s_queue[s_head].ack != using_ack)
    {
        const uint32_t stamp = s_queue[s_head].ms;
        const unsigned next = (s_head + 1) % SAMPLE_COUNT;
        if (s_count > 1 && s_queue[next].ms == stamp)
        {
            *sample = s_queue[next];
            s_queue[next] = s_queue[s_head];
            s_head = next;
            s_count--;
            portEXIT_CRITICAL(&s_lock);
            return true;
        }
        if (s_count == 1 && active->samples && active->last_ms != stamp && stamp - active->last_ms < CSI_STALE_MS && stamp == now_ms())
        {
            available = false;
        }
    }
#  else
    (void) active;
    (void) using_ack;
#  endif
    if (available)
    {
        *sample = s_queue[s_head];
        s_head = (s_head + 1) % SAMPLE_COUNT;
        s_count--;
    }
    portEXIT_CRITICAL(&s_lock);
    return available;
}

#  if APP_WIFI_CSI_NATIVE
static void receive_native(void *ctx, wifi_csi_info_t *data)
{
    (void) ctx;
    if (data && !data->rx_ctrl.rx_state)
    {
        /* 802.11 control subtype ACK. Its only address is the receiver. */
        const bool ack = data->hdr && (data->rx_ctrl.sig_len == 10 || data->rx_ctrl.sig_len == 14) && data->hdr[0] == 0xd4;
        receive_measurement(ack ? data->dmac : data->mac, data->buf, data->len, ack);
    }
    else
    {
        wifi_csi_receive(NULL, NULL, 0);
    }
}

static bool native_capture(bool enable, uint32_t epoch)
{
    static bool running;
    static uint32_t started;
    if (running == enable && (!enable || epoch == started))
    {
        return true;
    }
    if (!wifi_mgr_csi_lock())
    {
        return false;
    }
    if (running)
    {
        esp_err_t err = esp_wifi_set_csi(false);
        if (err != ESP_OK && err != ESP_ERR_WIFI_NOT_STARTED && err != ESP_ERR_WIFI_NOT_INIT)
        {
            wifi_mgr_csi_unlock();
            return false;
        }
        running = false;
        if (!enable && err == ESP_OK)
        {
            const wifi_csi_config_t off = {.lltf_en = true};
            esp_wifi_set_csi_config(&off);
        }
    }
    if (enable)
    {
        /* Enable ACK measurements only for our station. Do not enable
         * promiscuous reception or inspect frame payloads. */
        uint8_t sta[6];
        wifi_csi_config_t config = {.lltf_en = true, .htltf_en = true, .stbc_htltf2_en = true, .channel_filter_en = true};
        if (esp_wifi_get_mac(WIFI_IF_STA, sta) == ESP_OK)
        {
            portENTER_CRITICAL(&s_lock);
            memcpy(s_sta_mac, sta, sizeof(s_sta_mac));
            portEXIT_CRITICAL(&s_lock);
            config.dump_ack_en = true;
        }
        running = esp_wifi_set_csi_config(&config) == ESP_OK && esp_wifi_set_csi_rx_cb(receive_native, NULL) == ESP_OK &&
                  esp_wifi_set_csi(true) == ESP_OK;
        if (!running && config.dump_ack_en)
        {
            config.dump_ack_en = false;
            esp_wifi_set_csi_config(&config);
        }
        started = epoch;
    }
    wifi_mgr_csi_unlock();
    return running == enable;
}
#  endif

bool wifi_csi_available(void)
{
#  if APP_WIFI_CSI_NATIVE
    return true;
#  else
    return wifi_csi_peer_available();
#  endif
}

bool wifi_csi_epoch_current(uint32_t epoch)
{
    portENTER_CRITICAL(&s_lock);
    const bool current = s_epoch == epoch && s_queue != NULL;
    portEXIT_CRITICAL(&s_lock);
    return current;
}

#  if APP_WIFI_CSI_NATIVE
static unsigned recent_samples(const profile_t *profile, uint32_t now)
{
    unsigned count = 0;
    for (unsigned i = 0; i < profile->detector.samples; i++)
    {
        count += now - profile->recent[i] < CSI_STALE_MS;
    }
    return count;
}

/* Require a warm standby and a substantial rate advantage. A sustained
 * replacement may also take over during a pause. One stray AP packet
 * cannot evict a calibrated source just before its next burst. */
static bool prefer_standby(const profile_t *active, const profile_t *standby, uint32_t now)
{
    const unsigned available = recent_samples(standby, now);
    const unsigned current = recent_samples(active, now);
    if (!current)
    {
        return true;
    }
    if (now - active->detector.last_ms >= 1500 && available >= 8)
    {
        return true;
    }
    return standby->detector.samples >= CSI_WARMUP && (active->detector.samples < CSI_WARMUP || available >= current + current / 2 + 1);
}
#  endif

static void note_gap(status_t *status, uint32_t now)
{
    if (status->live && now - status->last_any_ms >= CSI_STALE_MS)
    {
        status->gap_resets++;
        status->holding = status->live = false;
    }
}

/* A warm standby may confirm a short crossing just before takeover.
 * Import only a fresh confirmation newer than the last accepted one.
 * Keep its original timestamp, never renew a hold by replaying it. */
static void accept_motion(status_t *status, const wifi_csi_detector_t *d, uint32_t now)
{
    const uint32_t age = now - d->motion_ms;
    if (!d->confirmed || age >= 1000 || (status->holding && age >= now - status->last_motion_ms))
    {
        return;
    }
    if (!status->motion_events || d->motion_ms - status->last_motion_ms >= 1000)
    {
        status->motion_events++;
    }
    status->last_motion_ms = d->motion_ms;
    status->holding = true;
}

#  if APP_WIFI_CSI_NATIVE
/* A fast stream can miss an entire crossing before the rate comparison
 * promotes its peer. Only bridge a pause with a fresh, independently
 * confirmed event from after the last active sample. A normally slow
 * station needs a longer silence, so interleaved traffic stays isolated. */
static void bridge_pause(status_t *status, const profile_t *active, const profile_t *standby, uint32_t now)
{
    const wifi_csi_detector_t *peer = &standby->detector;
    if (active->detector.samples < CSI_WARMUP || !peer->confirmed)
    {
        return;
    }
    /* Frames stamped in the same millisecond can arrive in either order.
     * If both landed at the return boundary, measure the preceding pause. */
    const bool simultaneous = active->detector.last_ms == now && peer->motion_ms == now;
    const unsigned last = (active->next + CSI_WARMUP - 1 - simultaneous) % CSI_WARMUP;
    const uint32_t pause = now - active->recent[last];
    if (pause < 500 || pause >= CSI_STALE_MS || now - peer->motion_ms >= pause)
    {
        return;
    }
    /* Require at least 1.5 mean sampling intervals. Counting packets in
     * a fixed window would mistake 499/500 ms jitter for a fast stream. */
    const unsigned fourth = (last + CSI_WARMUP - 3) % CSI_WARMUP;
    const uint32_t three_intervals = active->recent[last] - active->recent[fourth];
    if (2 * pause >= three_intervals)
    {
        accept_motion(status, peer, now);
    }
}
#  endif

static void process_samples(capture_buffer_t *buffer, status_t *status, uint32_t epoch, const wifi_csi_settings_t *options)
{
    sample_t sample;
    profile_t *active = &buffer->profiles[status->using_ack];
    for (int i = 0; i < SAMPLE_COUNT && dequeue(&sample, epoch, &active->detector, status->using_ack); i++)
    {
        profile_t *incoming = &buffer->profiles[sample.ack];
#  if APP_WIFI_CSI_NATIVE
        /* Evaluate before a returning active packet overwrites last_ms. */
        if (incoming == active)
        {
            bridge_pause(status, active, &buffer->profiles[!status->using_ack], sample.ms);
        }
#  endif
        wifi_csi_detector_t *d = &incoming->detector;
        const uint32_t resets = d->gap_resets;
        if (!wifi_csi_sample(d, sample.iq, sample.ms, options->sensitivity))
        {
            status->weak++;
            continue;
        }
        if (d->samples == 1)
        {
            incoming->next = 0;
        }
        incoming->recent[incoming->next] = sample.ms;
        incoming->next = (incoming->next + 1) % CSI_WARMUP;
        note_gap(status, sample.ms);
        status->last_any_ms = sample.ms;
        status->live = true;
#  if APP_WIFI_CSI_NATIVE
        if (active != incoming)
        {
            if (!prefer_standby(active, incoming, sample.ms))
            {
                status->standby++;
                bridge_pause(status, active, incoming, sample.ms);
                continue;
            }
            status->source_switches += status->valid != 0;
            status->calibration_resets += active->detector.samples && sample.ms - active->detector.last_ms >= CSI_STALE_MS;
            active = incoming;
            status->using_ack = sample.ack;
        }
        else
#  endif
        {
            status->calibration_resets += d->gap_resets - resets;
        }
        if (status->valid && sample.ms - status->last_ms > status->max_gap_ms)
        {
            status->max_gap_ms = sample.ms - status->last_ms;
        }
        status->valid++;
        status->last_ms = sample.ms;
        accept_motion(status, d, sample.ms);
    }
    const uint32_t now = now_ms();
    note_gap(status, now);
#  if APP_WIFI_CSI_NATIVE
    bridge_pause(status, active, &buffer->profiles[!status->using_ack], now);
#  endif
    for (unsigned i = 0; i < PROFILE_COUNT; ++i)
    {
        wifi_csi_detector_t *d = &buffer->profiles[i].detector;
        const bool had_samples = d->samples != 0;
        wifi_csi_state(d, now, options->hold_seconds);
        status->calibration_resets += d == &active->detector && had_samples && !d->samples;
    }
#  if APP_WIFI_CSI_NATIVE
    if (!active->detector.samples && status->live)
    {
        status->using_ack = !status->using_ack;
        active = &buffer->profiles[status->using_ack];
        status->source_switches++;
        status->last_ms = active->detector.last_ms;
        accept_motion(status, &active->detector, now);
    }
#  endif
    const wifi_csi_detector_t *d = &active->detector;
    status->calibration_samples = d->samples;
    status->state = !d->samples ? CSI_WAITING : d->samples < CSI_WARMUP ? CSI_CALIBRATING : CSI_IDLE;
    const uint32_t age = now - status->last_motion_ms;
    status->holding = status->holding && status->live && age < (uint32_t) options->hold_seconds * 1000U;
    if (status->holding)
    {
        status->state = age < 1000 ? CSI_MOTION : CSI_PRESENT;
    }
    status->score = d->score;
    status->threshold = d->threshold;
    const uint32_t elapsed = now - status->rate_start;
    if (elapsed >= 2000)
    {
        status->rate_tenths = ((status->valid - status->rate_frames) * 10000U + elapsed / 2) / elapsed;
        status->rate_frames = status->valid;
        status->rate_start = now;
    }
}

/* Publish a level-triggered request. The UI task owns both the saver and
 * the actual wake. It can service a delayed request while the hold is live,
 * without attributing unrelated brightness changes to the detector. */
static void display_activity(status_t *status, bool connected, bool night_wake)
{
    const bool night = night_mode_active();
    const bool preview = ui_display_brightness_test_percent() >= 0;
    const bool allowed = connected && wifi_csi_activity(status->state, night, night_wake, preview);
    const bool blocked = connected && status->holding && night && !night_wake && !preview;
    status->night_wake_blocked += blocked && !status->blocked;
    status->blocked = blocked;
    status->wake_requests += allowed && !status->requesting;
    status->requesting = allowed;
}

void wifi_csi_display_tick(void (*dismiss_saver)(void))
{
    const uint32_t now = now_ms();
    const bool night = night_mode_active();
    const bool preview = ui_display_brightness_test_percent() >= 0;
    portENTER_CRITICAL(&s_lock);
    const uint32_t epoch = s_epoch;
    const uint32_t request = s_status.wake_requests;
    const bool apply = s_wake.pending && s_status.requesting && now - s_status.last_any_ms < CSI_STALE_MS &&
                       now - s_status.last_motion_ms < (uint32_t) s_options.hold_seconds * 1000U &&
                       wifi_csi_activity(s_status.state, night, s_options.night_wake, preview);
    s_wake.pending = false;
    portEXIT_CRITICAL(&s_lock);
    if (!apply)
    {
        return;
    }

    const int before = display_get_brightness_percent();
    if (dismiss_saver)
    {
        dismiss_saver();
    }
    else
    {
        display_note_activity();
    }
    if (before < 0 || display_get_brightness_percent() <= before)
    {
        return;
    }
    const uint32_t completed = now_ms();
    portENTER_CRITICAL(&s_lock);
    if (s_epoch == epoch && s_status.wake_requests == request && !s_wake.credited)
    {
        s_wake.count++;
        s_wake.credited = true;
        s_wake.saver = dismiss_saver != NULL;
        s_wake.latency_ms = completed - s_wake.request_ms;
    }
    portEXIT_CRITICAL(&s_lock);
}

void wifi_csi_tick(bool station_enabled)
{
    static capture_buffer_t *buffer;
    static uint32_t processed_epoch, retry_ms;
    static bool retry_pending;
    portENTER_CRITICAL(&s_lock);
    const wifi_csi_settings_t options = s_options;
    status_t status = s_status;
    const uint32_t epoch = s_epoch;
    const bool associated = s_associated;
    portEXIT_CRITICAL(&s_lock);

    const bool connected = station_enabled && associated && wifi_mgr_is_connected();
    const bool requested = connected && options.enabled;
    if (requested && !buffer && (!retry_pending || (int32_t) (now_ms() - retry_ms) >= 0))
    {
        buffer = heap_caps_calloc(1, sizeof(*buffer), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        retry_pending = !buffer;
        retry_ms = now_ms() + 10000;
    }
    bool capture = requested && buffer;
    bool ok = !requested || buffer;
#  if APP_WIFI_CSI_NATIVE
    ok = native_capture(capture, epoch) && ok;
#  else
    wifi_csi_peer_tick(connected, capture);
    capture = capture && wifi_csi_peer_sampling();
#  endif
    capture = capture && ok;
    wifi_csi_probe_update(capture, epoch, &status.probe);
    if (buffer && (!capture || processed_epoch != epoch))
    {
        memset(buffer->profiles, 0, sizeof(buffer->profiles));
        status.using_ack = status.live = false;
        status.holding = status.requesting = status.blocked = false;
        status.calibration_samples = 0;
        processed_epoch = epoch;
        status.rate_start = now_ms();
        status.rate_frames = status.valid;
        status.rate_tenths = 0;
    }
    status.state = options.enabled && station_enabled ? CSI_WAITING : CSI_OFF;
    status.score = status.threshold = 0;
    if (capture)
    {
        process_samples(buffer, &status, epoch, &options);
        display_activity(&status, wifi_csi_epoch_current(epoch) && wifi_mgr_is_connected(), options.night_wake);
    }
    else if (!ok && connected && options.enabled)
    {
        status.state = CSI_ERROR;
    }

    portENTER_CRITICAL(&s_lock);
    const bool current = epoch == s_epoch;
    if (current)
    {
        s_queue = capture ? buffer->queue : NULL;
        if (!capture)
        {
            s_count = 0;
        }
        if (status.wake_requests != s_status.wake_requests)
        {
            s_wake.credited = false;
            s_wake.request_ms = now_ms();
        }
        s_wake.pending = capture && status.requesting;
        s_status = status;
    }
    portEXIT_CRITICAL(&s_lock);
    /* Either this tick or an epoch change has detached the callback queue. */
    if (!requested)
    {
        if (buffer)
        {
            heap_caps_free(buffer);
            buffer = NULL;
        }
        retry_pending = false;
    }
}

bool wifi_csi_add_status_json(cJSON *root)
{
    static const char *const names[] = {"off", "waiting", "calibrating", "idle", "motion", "present", "error"};
    portENTER_CRITICAL(&s_lock);
    const status_t status = s_status;
    const rx_stats_t rx = s_rx;
    const wake_t wake = s_wake;
    const uint32_t epoch = s_epoch;
    portEXIT_CRITICAL(&s_lock);
    const uint32_t now = now_ms();
    cJSON *object = cJSON_AddObjectToObject(root, "wifi_csi_status");
    return object && cJSON_AddStringToObject(object, "state", names[status.state]) &&
           cJSON_AddNumberToObject(object, "score", status.score) && cJSON_AddNumberToObject(object, "threshold", status.threshold) &&
           cJSON_AddNumberToObject(object, "epoch", epoch) && cJSON_AddNumberToObject(object, "valid_frames", status.valid) &&
           cJSON_AddNumberToObject(object, "sample_rate_hz", status.rate_tenths / 10.0) &&
           cJSON_AddNumberToObject(object, "last_sample_age_ms", status.valid ? (double) (now - status.last_ms) : -1.0) &&
           cJSON_AddNumberToObject(object, "max_gap_ms", status.max_gap_ms) &&
           cJSON_AddNumberToObject(object, "gap_resets", status.gap_resets) &&
           cJSON_AddNumberToObject(object, "samples_rejected", rx.invalid + rx.foreign + rx.weak + status.weak) &&
           cJSON_AddNumberToObject(object, "invalid_frames", rx.invalid) && cJSON_AddNumberToObject(object, "other_bssid", rx.foreign) &&
           cJSON_AddNumberToObject(object, "weak_frames", rx.weak + status.weak) &&
           cJSON_AddNumberToObject(object, "rate_limited", rx.limited) && cJSON_AddNumberToObject(object, "samples_dropped", rx.dropped) &&
           cJSON_AddNumberToObject(object, "sta_acks", rx.acks) && cJSON_AddBoolToObject(object, "using_sta_acks", status.using_ack) &&
           cJSON_AddNumberToObject(object, "standby_frames", status.standby) &&
           cJSON_AddNumberToObject(object, "probe_sent", status.probe.sent) &&
           cJSON_AddNumberToObject(object, "probe_replies", status.probe.replies) &&
           cJSON_AddNumberToObject(object, "probe_failures", status.probe.failures) &&
           cJSON_AddNumberToObject(object, "probe_sessions", status.probe.sessions) &&
           cJSON_AddNumberToObject(object, "source_switches", status.source_switches) &&
           cJSON_AddNumberToObject(object, "calibration_resets", status.calibration_resets) &&
           cJSON_AddNumberToObject(object, "calibration_samples", status.calibration_samples) &&
           cJSON_AddNumberToObject(object, "wake_requests", status.wake_requests) &&
           cJSON_AddNumberToObject(object, "night_wake_blocked", status.night_wake_blocked) &&
           cJSON_AddNumberToObject(object, "actual_screen_wakes", wake.count) &&
           cJSON_AddStringToObject(object, "wake_source",
                                   !wake.count  ? "none"
                                   : wake.saver ? "csi_saver"
                                                : "csi_backlight") &&
           cJSON_AddNumberToObject(object, "wake_latency_ms", wake.count ? (double) wake.latency_ms : -1.0) &&
           cJSON_AddNumberToObject(object, "motion_events", status.motion_events) &&
           cJSON_AddNumberToObject(object, "last_motion_age_ms", status.motion_events ? (double) (now - status.last_motion_ms) : -1.0);
}

#else

bool wifi_csi_available(void)
{
    return false;
}

void wifi_csi_configure(const struct runtime_settings *settings)
{
    (void) settings;
}

bool wifi_csi_add_status_json(cJSON *root)
{
    (void) root;
    return true;
}
#endif
