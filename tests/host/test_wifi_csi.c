/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Repeatable channel profiles, not measurements from a physical room. */
#include "net/wifi_csi_detector.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void frame(wifi_csi_detector_t *d, uint32_t ms, int variation, int scale, int sensitivity)
{
    int8_t iq[CSI_LLTF_BYTES] = {0};
    /* The profile is flat at rest. Motion transfers energy between two groups of tones. */
    for (int i = 2; i < 64; i++)
    {
        iq[i * 2] = (int8_t) ((40 + (i < 32 ? variation : -variation)) * scale);
    }
    iq[0] = (int8_t) ms;
    iq[3] = INT8_MIN;
    wifi_csi_sample(d, iq, ms, sensitivity);
}

static uint32_t warmup(wifi_csi_detector_t *d, uint32_t ms, int sensitivity)
{
    for (int i = 0; i < CSI_WARMUP; i++)
    {
        frame(d, ms, 0, i % 2 + 1, sensitivity);
        assert(d->score == 0);
        assert(wifi_csi_state(d, ms, 5) == (i + 1 < CSI_WARMUP ? CSI_CALIBRATING : CSI_IDLE));
        ms += 125;
    }
    return ms;
}

/* A one-second ACK cadence requires two independent changes. A single
 * extreme impulse must not move the reference and cast a return vote. */
static void slow_motion(void)
{
    wifi_csi_detector_t d = {0};
    uint32_t now = warmup(&d, UINT32_MAX - 5000, 5);
    frame(&d, now += 1000, 39, 1, 5);
    for (int i = 0; i < 6; i++)
    {
        frame(&d, now += 1000, 0, 1, 5);
        assert(wifi_csi_state(&d, now, 30) == CSI_IDLE);
    }
    frame(&d, now += 1000, 6, 1, 5);
    assert(wifi_csi_state(&d, now, 30) == CSI_IDLE);
    frame(&d, now += 1000, 0, 1, 5);
    assert(wifi_csi_state(&d, now, 30) == CSI_IDLE);
    frame(&d, now += 1000, -6, 1, 5);
    assert(wifi_csi_state(&d, now, 30) == CSI_MOTION);
    assert(wifi_csi_state(&d, now + 2000, 30) == CSI_WAITING);
    d = (wifi_csi_detector_t) {0};
    now = warmup(&d, 0, 1);
    for (int i = 0; i < 8; ++i)
    {
        frame(&d, now += 1000, i % 2 ? 5 : -5, 1, 1);
        assert(wifi_csi_state(&d, now, 30) == CSI_IDLE);
    }
}

/* A single strong outlier must not turn normal 8 Hz jitter into a
 * sequence of above-threshold changes as the reference recovers. */
static void fast_outlier(void)
{
    for (int spike = 0; spike <= 1; ++spike)
    {
        wifi_csi_detector_t d = {0};
        for (int i = 0; i < 80; ++i)
        {
            uint32_t now = 125U * i;
            int variation = i % 2 ? 1 : -2;
            frame(&d, now, spike && i == 40 ? 39 : variation, 1, 5);
            if (i >= CSI_WARMUP)
            {
                assert(wifi_csi_state(&d, now, 30) == CSI_IDLE);
                assert((d.score >= d.threshold) == (spike && i == 40));
            }
        }
    }
}

/* A short burst of copies represents one reading. Keep the first vote
 * until the next burst, but don't confirm a single burst and its return. */
static void grouped_motion(void)
{
    for (int copies = 1; copies <= 8; ++copies)
    {
        wifi_csi_detector_t motion = {0}, impulse = {0};
        uint32_t group_ms = UINT32_MAX - 24500U;
        for (int s = 0; s < 48; ++s, group_ms += 1000U)
        {
            for (int i = 0; i < copies; ++i)
            {
                uint32_t now = group_ms + 125U * i;
                frame(&motion, now, s < 24 ? 0 : (s % 2 ? -16 : 16), 1, 5);
                frame(&impulse, now, s == 24 ? 39 : 0, 1, 5);
                if (s >= 24)
                {
                    assert(wifi_csi_state(&motion, now, 30) == (s == 24 ? CSI_IDLE : CSI_MOTION));
                    assert(wifi_csi_state(&impulse, now, 30) == CSI_IDLE);
                }
            }
        }
        /* The old vote has expired, even with continuous duplicate frames. */
        frame(&impulse, group_ms, 16, 1, 5);
        assert(wifi_csi_state(&impulse, group_ms, 30) == CSI_IDLE);
        frame(&impulse, group_ms + 1000, -16, 1, 5);
        assert(wifi_csi_state(&impulse, group_ms + 1000, 30) == CSI_MOTION);
    }
}

/* At 8 Hz the next change can be one to three frames after the
 * one-second tick. A quiet tick must preserve the spacing of changes. */
static void uneven_groups(void)
{
    for (int copies = 9; copies <= 11; ++copies)
    {
        for (int jitter = -1; jitter <= 1; ++jitter)
        {
            wifi_csi_detector_t d = {0};
            uint32_t now = warmup(&d, UINT32_MAX - 3500U, 5);
            for (int group = 0; group < 12; ++group)
            {
                const uint32_t start = now;
                for (int i = 0; i < copies; ++i)
                {
                    /* Small variations in time and amplitude stay in the same group. */
                    frame(&d, now, (group % 2 ? -16 : 16) + jitter * (i % 2), 1, 5);
                    assert(d.confirmed == (group != 0));
                    if (group)
                    {
                        assert(d.motion_ms == start);
                    }
                    now += 125 + (i % 2 ? jitter : -jitter);
                }
            }
        }
    }
}

static void slow_vote_spacing(void)
{
    for (unsigned interval = 499; interval <= 501; ++interval)
    {
        wifi_csi_detector_t d = {0};
        uint32_t now = warmup(&d, UINT32_MAX - 3200U, 5);
        frame(&d, now, 16, 1, 5);
        frame(&d, now += interval, -16, 1, 5);
        assert(d.confirmed == (interval >= 500));
        frame(&d, now += interval, 16, 1, 5);
        assert(d.confirmed && d.motion_ms == now);
    }
}

/* Guard the reference until the first vote expires, then learn a
 * stationary new scene and continue recognizing independent changes. */
static void repeated_outlier(void)
{
    const unsigned intervals[] = {125, 499, 500, 1000};
    for (unsigned k = 0; k < sizeof(intervals) / sizeof(intervals[0]); ++k)
    {
        const unsigned interval = intervals[k];
        for (int copies = 1; copies <= 12; ++copies)
        {
            wifi_csi_detector_t exact = {0};
            uint32_t now = warmup(&exact, UINT32_MAX - 3600U, 5);
            wifi_csi_detector_t jitter = exact;
            for (int i = 0; i < copies + 8; ++i, now += interval)
            {
                frame(&exact, now, i < copies ? 39 : 0, 1, 5);
                frame(&jitter, now, i < copies ? 39 - i % 2 : 0, 1, 5);
                assert(wifi_csi_state(&exact, now, 5) == CSI_IDLE);
                assert(wifi_csi_state(&jitter, now, 5) == CSI_IDLE);
            }
        }
        wifi_csi_detector_t d = {0};
        uint32_t now = warmup(&d, 0, 5);
        for (int i = 0; i < 64; ++i, now += interval)
        {
            frame(&d, now, 30, 1, 5);
            assert(wifi_csi_state(&d, now, 5) == CSI_IDLE);
        }
        assert(d.score == 0);
        frame(&d, now, -12, 1, 5);
        frame(&d, now += interval, 12, 1, 5);
        frame(&d, now += interval, -12, 1, 5);
        assert(wifi_csi_state(&d, now, 5) == CSI_MOTION);
    }
}

int main(void)
{
    wifi_csi_detector_t d = {0};
    slow_motion();
    fast_outlier();
    grouped_motion();
    uneven_groups();
    slow_vote_spacing();
    repeated_outlier();
    int8_t empty[CSI_LLTF_BYTES] = {0};
    assert(!wifi_csi_has_signal(empty));
    assert(!wifi_csi_sample(&d, empty, 0, 5));
    assert(wifi_csi_state(&d, 0, 5) == CSI_WAITING);
    int8_t borderline[CSI_LLTF_BYTES] = {0};
    for (int i = 2; i < 24; ++i)
    {
        borderline[2 * i] = 2;
        borderline[2 * i + 1] = 1;
    }
    assert(wifi_csi_has_signal(borderline));
    assert(wifi_csi_sample(&d, borderline, 0, 5));
    borderline[4] = borderline[5] = 0;
    assert(!wifi_csi_has_signal(borderline));
    assert(!wifi_csi_sample(&d, borderline, 1, 5));
    d = (wifi_csi_detector_t) {0};
    uint32_t now = warmup(&d, 0, 5);
    /* One spurious change and immediate return to normal must not wake. */
    frame(&d, now, 35, 1, 5);
    for (int i = 0; i < 15; i++)
    {
        now += 125;
        frame(&d, now, 0, 1, 5);
        assert(wifi_csi_state(&d, now, 5) == CSI_IDLE);
    }
    for (int i = 0; i < 3; i++)
    {
        now += 125;
        frame(&d, now, i % 2 ? -20 : 20, 1, 5);
        assert(wifi_csi_state(&d, now, 5) == (i == 2 ? CSI_MOTION : CSI_IDLE));
    }
    assert(wifi_csi_activity(CSI_MOTION, false, false, false));
    assert(!wifi_csi_activity(CSI_MOTION, true, false, false));
    assert(wifi_csi_activity(CSI_PRESENT, true, true, false));
    assert(!wifi_csi_activity(CSI_PRESENT, true, true, true));
    assert(!wifi_csi_activity(CSI_IDLE, false, true, false));
    assert(!wifi_csi_activity(CSI_CALIBRATING, false, true, false));

    for (int i = 0; i < 16; i++)
    {
        now += 125;
        frame(&d, now, 0, 1, 5);
    }
    assert(wifi_csi_state(&d, now, 5) == CSI_PRESENT);
    for (int i = 0; i < 30; i++)
    {
        now += 125;
        frame(&d, now, 0, 1, 5);
    }
    assert(wifi_csi_state(&d, now, 5) == CSI_IDLE);
    assert(wifi_csi_state(&d, now + 2000, 5) == CSI_WAITING);
    frame(&d, now + 2050, 12, 1, 5);
    assert(wifi_csi_state(&d, now + 2050, 5) == CSI_CALIBRATING);

    for (int sensitivity = 1; sensitivity <= 10; sensitivity += 9)
    {
        d = (wifi_csi_detector_t) {0};
        now = warmup(&d, UINT32_MAX - 3200, sensitivity);
        for (int i = 0; i < 6; i++)
        {
            frame(&d, now, i % 2 ? -5 : 5, 1, sensitivity);
            now += 125;
        }
        assert(wifi_csi_state(&d, now, 300) == (sensitivity == 1 ? CSI_IDLE : CSI_MOTION));
        assert(wifi_csi_state(&d, now + 2100, 300) == CSI_WAITING);
    }
    /* A gap that starts and ends between worker snapshots counts exactly once,
     * even across a 32-bit timer wrap. A long outage does not add phantom resets. */
    d = (wifi_csi_detector_t) {0};
    frame(&d, UINT32_MAX - 999, 0, 1, 5);
    frame(&d, 1000, 0, 1, 5);
    assert(d.gap_resets == 1 && d.samples == 1);
    assert(wifi_csi_state(&d, 3000, 30) == CSI_WAITING && d.gap_resets == 2);
    assert(wifi_csi_state(&d, 60000, 30) == CSI_WAITING && d.gap_resets == 2);
    puts("Wi-Fi CSI calibration, motion, presence, stale input, timer wrap and display policy passed");
    return 0;
}
