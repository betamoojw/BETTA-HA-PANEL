/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Compare the shape of successive training-field magnitude profiles, independently of receiver gain.
 */
#include "net/wifi_csi_detector.h"
#include <math.h>
#include <stdlib.h>

#define CSI_SPARSE_MS 500U

/** @brief Drop votes and history after a sampling gap. */
static void expire_samples(wifi_csi_detector_t *d, uint32_t now)
{
    if (d->samples && now - d->last_ms >= CSI_STALE_MS)
    {
        *d = (wifi_csi_detector_t) {.gap_resets = d->gap_resets + 1};
    }
}

/** @brief Skip DC, guard tones and the first word, which can be invalid on S3. */
static int tone_offset(int i)
{
    return 2 * (i < 24 ? i + 2 : i + 15);
}

/* Only borderline frames need a square root. The fast bound below
 * guarantees both components are below 48, so the Q10 square fits in
 * 32 bits. Round to nearest, using the same cutoff in both tasks. */
static unsigned magnitude_q10(unsigned square)
{
    unsigned root = 0;
    unsigned remainder = square << 20;
    for (unsigned bit = 1U << 30; bit; bit >>= 2)
    {
        if (remainder >= root + bit)
        {
            remainder -= root + bit;
            root = (root >> 1) + bit;
        }
        else
        {
            root >>= 1;
        }
    }
    return root + (remainder > root);
}

bool wifi_csi_has_signal(const int8_t iq[CSI_LLTF_BYTES])
{
    int lower = 0, upper = 0;
    for (int i = 0; i < CSI_TONES; ++i)
    {
        int offset = tone_offset(i);
        const int x = abs(iq[offset]), y = abs(iq[offset + 1]);
        const int axis = 256 * (x > y ? x : y);
        const int diagonal = 181 * (x + y);
        lower += axis > diagonal ? axis : diagonal;
        upper += x + y;
        if (lower >= CSI_TONES * 256)
        {
            return true;
        }
    }
    if (upper < CSI_TONES)
    {
        return false;
    }
    unsigned sum = 0;
    for (int i = 0; i < CSI_TONES; ++i)
    {
        int offset = tone_offset(i);
        int x = iq[offset], y = iq[offset + 1];
        if (x || y)
        {
            sum += magnitude_q10(x * x + y * y);
        }
    }
    return sum >= CSI_TONES * 1024;
}

bool wifi_csi_sample(wifi_csi_detector_t *d, const int8_t iq[CSI_LLTF_BYTES], uint32_t now_ms, int sensitivity)
{
    if (!wifi_csi_has_signal(iq))
    {
        return false;
    }
    expire_samples(d, now_ms);
    float profile[CSI_TONES];
    float total = 0;
    for (int i = 0; i < CSI_TONES; i++)
    {
        int offset = tone_offset(i);
        int im = iq[offset], re = iq[offset + 1];
        profile[i] = sqrtf((float) (im * im + re * re));
        total += profile[i];
    }

    /* Half the L1 distance of two unit-sum vectors is in [0,1]. A slowly
     * following reference responds to sustained changes, including a walk
     * across the link, while a fixed new scene eventually becomes quiet. */
    const bool sparse = d->samples && now_ms - d->last_ms >= CSI_SPARSE_MS;
    const int margin = 13 - sensitivity;
    const int offset = sparse ? (3 * margin + 2) / 4 : margin;
    d->threshold = (uint8_t) fminf(100, d->noise + offset + 0.5f);
    float delta = 0, step = 0;
    for (int i = 0; i < CSI_TONES; i++)
    {
        float magnitude = profile[i] / total;
        if (!d->samples)
        {
            d->reference[i] = magnitude;
        }
        float change = magnitude - d->reference[i];
        delta += fabsf(change);
        step += fabsf(magnitude - d->previous[i]);
        d->previous[i] = magnitude;
    }
    d->last_ms = now_ms;
    d->score = (uint8_t) (50.0f * delta + 0.5f);
    bool hold_reference = false;
    if (d->samples < CSI_WARMUP)
    {
        d->samples++;
        d->reading_ms = d->change_ms = now_ms;
        d->noise += ((float) d->score - d->noise) / d->samples;
    }
    else
    {
        const bool changed = 150.0f * step >= d->threshold;
        const bool moving = d->score >= d->threshold && changed;
        d->votes = ((d->votes << 1) | moving) & 0x1f;
        /* Sparse frames and one-second quiet ticks age the slow window.
         * Only real changes restart the spacing check. Otherwise a change
         * just after a quiet tick would erase the preceding vote. */
        if (sparse || changed || now_ms - d->reading_ms >= 1000U)
        {
            if (changed)
            {
                if (now_ms - d->change_ms < CSI_SPARSE_MS)
                {
                    d->slow_votes = 0;
                }
                d->change_ms = now_ms;
            }
            d->slow_votes = ((d->slow_votes << 1) | moving) & 0x0f;
            d->reading_ms = now_ms;
        }
        const bool pair = __builtin_popcount((unsigned) d->slow_votes) >= 2;
        if (moving && (pair || __builtin_popcount((unsigned) d->votes) >= 3))
        {
            d->motion_ms = now_ms;
            d->confirmed = true;
        }
        else if (d->slow_votes && !pair)
        {
            /* Copies can age a lone vote without invalidating it. Hold
             * the reference until the vote expires so the return to
             * normal cannot score against the spike. A new static scene
             * then enters the baseline through the usual smoothing. */
            hold_reference = true;
        }
        else if (!d->votes)
        {
            d->noise += ((float) d->score - d->noise) / 64;
        }
    }
    if (!hold_reference)
    {
        for (int i = 0; i < CSI_TONES; ++i)
        {
            d->reference[i] += (d->previous[i] - d->reference[i]) * 0.25f;
        }
    }
    d->threshold = (uint8_t) fminf(100, d->noise + offset + 0.5f);
    return true;
}

wifi_csi_state_t wifi_csi_state(wifi_csi_detector_t *d, uint32_t now_ms, int hold_seconds)
{
    expire_samples(d, now_ms);
    if (!d->samples)
    {
        return CSI_WAITING;
    }
    if (d->samples < CSI_WARMUP)
    {
        return CSI_CALIBRATING;
    }
    if (d->confirmed)
    {
        uint32_t elapsed = now_ms - d->motion_ms;
        if (elapsed < (uint32_t) hold_seconds * 1000U)
        {
            return elapsed < 1000U ? CSI_MOTION : CSI_PRESENT;
        }
        d->confirmed = false;
    }
    return CSI_IDLE;
}

bool wifi_csi_activity(wifi_csi_state_t state, bool night, bool night_wake, bool preview)
{
    return (state == CSI_MOTION || state == CSI_PRESENT) && (!night || night_wake) && !preview;
}
