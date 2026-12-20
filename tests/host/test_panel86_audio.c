/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise Panel10 wake/dialog transitions and ETH-2RO chime ownership.
 * Codec operations and the DMA drain delay are simulated. */
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <string.h>
#include "drivers/audio_out.h"
#include "xiaozhi/xiaozhi_audio.h"
#include "xiaozhi/xiaozhi_spectrum.h"

#define ESP_CODEC_DEV_OK ESP_OK
#define ESP_CODEC_DEV_MAKE_CHANNEL_MASK(n) (1 << (n))
#define pdMS_TO_TICKS(n) (n)
typedef struct { int sample_rate, channel, bits_per_sample, channel_mask; } esp_codec_dev_sample_info_t;
typedef struct { bool active; int opens, closes, volume; } codec_t;
static codec_t out, in, *speaker, *mic, *mic_codec;
typedef struct { bool is_enabled; size_t total_dma_buf_size; } i2s_chan_info_t;
typedef i2s_chan_info_t *i2s_chan_handle_t;
static i2s_chan_info_t output_channel = {true, 512}, input_channel = {false, 1024};
static i2s_chan_handle_t tx = &output_channel, rx = &input_channel;
static bool opened, recording;
static atomic_bool output_audible, writing;
static bool unguarded_format;
static int idle_stops;
#if CONFIG_APP_PANEL_86_ETH_2RO
static atomic_bool reserved;
static pthread_mutex_t chime_lock = PTHREAD_MUTEX_INITIALIZER;
static int writes, samples_written, drains;
static const int16_t tone[513] = {[0] = 123, [256] = -456, [512] = 789};
static bool wait_for_assistant;
#endif

enum error_point { NONE, INIT, OPEN, VOLUME, WRITE, GAIN, MUTE, CHANNEL_INFO, CHANNEL_STOP };
static enum error_point fault;

esp_err_t xiaozhi_codec_i2s_disable(i2s_chan_handle_t channel);

static esp_err_t i2s_channel_get_info(i2s_chan_handle_t channel, i2s_chan_info_t *info)
{
    assert(channel == rx || channel == tx);
    if (fault == CHANNEL_INFO) return ESP_FAIL;
    *info = *channel;
    return ESP_OK;
}

static esp_err_t i2s_channel_disable(i2s_chan_handle_t channel)
{
    if (!channel) return ESP_ERR_INVALID_ARG;
    if (!channel->is_enabled) {
        ++idle_stops;
        return ESP_ERR_INVALID_STATE;
    }
    if (fault == CHANNEL_STOP) return ESP_FAIL;
    channel->is_enabled = false;
    return ESP_OK;
}

static esp_err_t initialize(void)
{
    if (fault == INIT) return ESP_FAIL;
    if (!speaker) {
        speaker = &out;
        mic = mic_codec = &in;
    }
    return ESP_OK;
}

static int esp_codec_dev_open(codec_t *dev, const esp_codec_dev_sample_info_t *info)
{
    assert(!dev->active && !atomic_load(&writing));
    assert(info->sample_rate == 16000 && info->bits_per_sample == 16);
    assert(dev == speaker ? info->channel == 1 : (info->channel == 4 && info->channel_mask == 3));
    /* esp_codec_dev 1.6.2 stops the channel again on every format change,
     * then can fail codec setup after enabling I2S and marking it open. */
    i2s_chan_handle_t channel = dev == speaker ? tx : rx;
    if (unguarded_format) (void)i2s_channel_disable(channel);
    else assert(xiaozhi_codec_i2s_disable(channel) == ESP_OK);
    assert(!channel->is_enabled);
    channel->is_enabled = true;
    dev->active = true;
    dev->opens++;
    return fault == OPEN ? ESP_FAIL : ESP_OK;
}

static int esp_codec_dev_close(codec_t *dev)
{
    assert(dev->active && !atomic_load(&writing));
    i2s_chan_handle_t channel = dev == speaker ? tx : rx;
    assert(channel->is_enabled && xiaozhi_codec_i2s_disable(channel) == ESP_OK);
    assert(!channel->is_enabled);
    dev->active = false;
    dev->closes++;
    return ESP_OK;
}

static int esp_codec_dev_set_out_vol(codec_t *dev, int volume)
{
    assert(dev == speaker && dev->active && !atomic_load(&writing));
    if (fault == (volume ? VOLUME : MUTE)) return ESP_FAIL;
    dev->volume = volume;
    return ESP_OK;
}

static int xiaozhi_audio_configure_input_gain(codec_t *dev)
{
    assert(dev == mic && dev->active);
    return fault == GAIN ? ESP_FAIL : ESP_OK;
}

static int esp_codec_dev_read(codec_t *dev, int16_t *pcm, int bytes)
{
    assert(dev == mic && dev->active && bytes == 4);
    pcm[0] = 7;
    pcm[1] = 9;
    return ESP_OK;
}

#if CONFIG_APP_PANEL_86_ETH_2RO
static int esp_codec_dev_write(codec_t *dev, int16_t *pcm, int bytes)
{
    assert(dev == speaker && dev->active && dev->volume == 100);
    assert(bytes > 0 && bytes <= 512 && bytes % 2 == 0);
    assert(samples_written + bytes / 2 <= 513);
    assert(pcm != tone + samples_written);
    assert(memcmp(pcm, tone + samples_written, bytes) == 0);
    memset(pcm, 0, bytes); /* Codec software volume can modify every input sample. */
    writes++;
    samples_written += bytes / 2;
    if (wait_for_assistant) {
        /* Coordinate at the first write without relying on a sleep. The Python
         * runner bounds this test if either participant stops responding. */
        atomic_store(&writing, true);
        while (!atomic_load(&reserved)) {}
        atomic_store(&writing, false);
    }
    return fault == WRITE ? ESP_FAIL : ESP_OK;
}

static void vTaskDelay(int ticks) { assert(ticks >= 96); drains++; }
#endif
void xiaozhi_spectrum_init(void) {}
void xiaozhi_spectrum_clear(xiaozhi_spectrum_source_t source) { (void)source; }

#include "firmware.inc"

static void test_codec_stop(void)
{
    i2s_chan_info_t other = {false, 512};
    assert(xiaozhi_codec_i2s_disable(NULL) == ESP_ERR_INVALID_ARG);
    assert(xiaozhi_codec_i2s_disable(&other) == ESP_ERR_INVALID_STATE);
    rx->total_dma_buf_size = 0;
    assert(xiaozhi_codec_i2s_disable(rx) == ESP_ERR_INVALID_STATE);
    rx->total_dma_buf_size = 1024;
    assert(xiaozhi_codec_i2s_disable(rx) == ESP_OK);
    fault = CHANNEL_INFO;
    assert(xiaozhi_codec_i2s_disable(rx) == ESP_FAIL);
    fault = CHANNEL_STOP;
    assert(xiaozhi_codec_i2s_disable(tx) == ESP_FAIL && tx->is_enabled);
    fault = NONE;
}

#if CONFIG_APP_PANEL_86_ETH_2RO
static bool cancel_after_write(void) { return writes > 0; }

static esp_err_t play(bool (*cancel)(void))
{
    writes = samples_written = drains = 0;
    return audio_out_play(tone, 513, 100, cancel);
}

static void replay(void)
{
    assert(play(NULL) == ESP_OK);
    assert(writes == 3 && samples_written == 513 && drains == 1);
    assert(out.volume == 0 && !xiaozhi_audio_output_audible());
}

static void test_standalone(void)
{
    assert(audio_out_available());
    assert(audio_out_play(NULL, 1, 50, NULL) == ESP_ERR_INVALID_ARG);
    assert(audio_out_play(tone, 0, 50, NULL) == ESP_ERR_INVALID_ARG);
    assert(audio_out_play(tone, 1, -1, NULL) == ESP_ERR_INVALID_ARG);
    assert(audio_out_play(tone, 1, 101, NULL) == ESP_ERR_INVALID_ARG);
    assert(xiaozhi_audio_open(-1) == ESP_ERR_INVALID_ARG);
    assert(xiaozhi_audio_open(81) == ESP_ERR_INVALID_ARG);
    assert(!speaker && !atomic_load(&reserved));

    assert(play(cancel_after_write) == ESP_OK);
    assert(writes == 1 && samples_written == 256 && drains == 1);
    assert(!out.active && out.volume == 0 && !in.opens && !rx->is_enabled);
    replay();
    assert(!out.active && out.opens == out.closes);
    const enum error_point failures[] = {INIT, OPEN, VOLUME, WRITE, MUTE};
    for (size_t i = 0; i < sizeof(failures) / sizeof(failures[0]); i++) {
        fault = failures[i];
        assert(play(NULL) == ESP_FAIL);
        assert(!out.active && !in.active);
        fault = NONE;
        replay();
    }

    assert(xiaozhi_audio_open(0) == ESP_OK);
    fault = OPEN;
    assert(xiaozhi_audio_mic(true) == ESP_FAIL && !in.active && !rx->is_enabled);
    fault = GAIN;
    assert(xiaozhi_audio_mic(true) == ESP_FAIL && !in.active);
    xiaozhi_audio_close(); /* Worker cleanup after a failed capture start. */
    fault = NONE;
    replay();
}

static void *play_thread(void *unused)
{
    (void)unused;
    assert(play(NULL) == ESP_OK);
    return NULL;
}

static pthread_t start_chime(void)
{
    pthread_t thread;
    wait_for_assistant = true;
    assert(pthread_create(&thread, NULL, play_thread, NULL) == 0);
    while (!atomic_load(&writing)) {}
    return thread;
}

static void check_interruption(pthread_t thread)
{
    assert(pthread_join(thread, NULL) == 0);
    wait_for_assistant = false;
    assert(writes == 1 && samples_written == 256 && drains == 1);
}

static void test_session_without_wake(void)
{
    /* A standalone chime must close its speaker before the new session opens it. */
    int opens = out.opens, closes = out.closes;
    pthread_t thread = start_chime();
    assert(xiaozhi_audio_open(0) == ESP_OK);
    check_interruption(thread);
    assert(out.active && out.opens == opens + 2 && out.closes == closes + 1);
    assert(!xiaozhi_audio_output_audible() && play(NULL) == ESP_ERR_INVALID_STATE);
    xiaozhi_audio_close();
    replay();
}

static void test_wake_standby_and_session(void)
{
    assert(xiaozhi_audio_open(0) == ESP_OK && xiaozhi_audio_mic(true) == ESP_OK);
    assert(play(NULL) == ESP_ERR_INVALID_STATE && !writes);
    xiaozhi_audio_allow_chimes();
    int mic_opens = in.opens, speaker_opens = out.opens;
    replay();
    fault = WRITE;
    assert(play(NULL) == ESP_FAIL && writes == 1 && out.volume == 0);
    fault = NONE;
    replay();
    assert(in.active && in.opens == mic_opens && out.active && out.opens == speaker_opens);

    pthread_t thread = start_chime();
    /* Wake capture continues while a chime owns the speaker. */
    int16_t pcm[2] = {0};
    assert(xiaozhi_audio_read(pcm, 1) == ESP_OK && pcm[0] == 7 && pcm[1] == 9);
    assert(audio_out_play(tone, 513, 100, NULL) == ESP_ERR_INVALID_STATE);
    /* These calls mirror the worker's transition out of wake standby. */
    assert(xiaozhi_audio_mic(false) == ESP_OK);
    assert(xiaozhi_audio_open(80) == ESP_OK);
    check_interruption(thread);
    assert(out.active && out.opens == speaker_opens && out.volume == 80 && xiaozhi_audio_output_audible());
    assert(play(NULL) == ESP_ERR_INVALID_STATE && !writes && out.volume == 80);
    assert(xiaozhi_audio_open(0) == ESP_OK && !xiaozhi_audio_output_audible());
    assert(play(NULL) == ESP_ERR_INVALID_STATE && !writes);
    xiaozhi_audio_close();
    replay();
    assert(!out.active && !in.active && out.opens == out.closes && in.opens == in.closes);
}

int main(void)
{
    test_codec_stop();
    test_standalone();
    test_session_without_wake();
    test_wake_standby_and_session();
    return 0;
}
#else
int main(void)
{
    test_codec_stop();
    /* Panel10 starts both channels before opening the muted wake listener. */
    rx->is_enabled = true;
    assert(xiaozhi_audio_open(0) == ESP_OK && xiaozhi_audio_mic(true) == ESP_OK);
    for (int cycle = 0; cycle < 3; ++cycle) {
        unguarded_format = cycle == 0; /* Replay the original codec calls once. */
        idle_stops = 0;
        assert(xiaozhi_audio_mic(false) == ESP_OK && tx->is_enabled && !rx->is_enabled);
        assert(xiaozhi_audio_open(60) == ESP_OK && xiaozhi_audio_mic(true) == ESP_OK);
        assert(xiaozhi_audio_output_audible() && idle_stops == (unguarded_format ? 1 : 0));
        xiaozhi_audio_close();
        assert(!tx->is_enabled && !rx->is_enabled);
        assert(xiaozhi_audio_open(0) == ESP_OK && xiaozhi_audio_mic(true) == ESP_OK);
        assert(idle_stops == (unguarded_format ? 3 : 0));
        int16_t pcm[2];
        assert(xiaozhi_audio_read(pcm, 1) == ESP_OK && !xiaozhi_audio_output_audible());
    }
    xiaozhi_audio_close();
    assert(in.opens == in.closes && out.opens == out.closes);
    return 0;
}
#endif
