/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 BetaMoojw
 * ES8311 output / ES7210 input. Pins come from the selected Waveshare BSP.
 * TDM routing follows BoxAudioCodec in betamoojw/xiaozhi-esp32 a73e9a7e.
 */
/** @file
 * @brief Assistant codec ownership and microphone and speaker I/O.
 */
#include "xiaozhi_audio.h"
#include "xiaozhi_audio_gain.h"
#include "xiaozhi_spectrum.h"
#include <stdatomic.h>
#include <stdbool.h>
#if CONFIG_APP_PANEL_86_ETH_2RO
#  include "bsp/esp32_p4_wifi6_touch_lcd_4b.h"
#  include "freertos/FreeRTOS.h"
#  include "freertos/task.h"
#  include "util/chime_synth.h"
#  include <pthread.h>
#  include <string.h>
_Static_assert(BSP_AUDIO_TDM_SLOT_FL == 0 && BSP_AUDIO_TDM_SLOT_RE == 1, "Expected MIC1 and playback reference");
_Static_assert(CHIME_SAMPLE_RATE == 16000, "Chimes must match the shared speaker rate");
#  define ASSISTANT_ADC_MASK BSP_AUDIO_ES7210_CONNECTED_MIC_MASK
#else
#  include "bsp/esp32_p4_wifi6_touch_lcd_x.h"
#  define ASSISTANT_ADC_MASK (ES7210_SEL_MIC1 | ES7210_SEL_MIC2 | ES7210_SEL_MIC3 | ES7210_SEL_MIC4)
#endif
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "driver/i2s_std.h"
#include "driver/i2s_tdm.h"
#include "esp_log.h"

static esp_codec_dev_handle_t speaker, mic;
static bool opened, recording;
static atomic_bool output_audible;
static i2s_chan_handle_t tx, rx;
static const audio_codec_data_if_t *data_if;
static const audio_codec_gpio_if_t *gpio_if;
static const audio_codec_ctrl_if_t *speaker_ctrl, *mic_ctrl;
static const audio_codec_if_t *speaker_codec, *mic_codec;

#if CONFIG_APP_PANEL_86_ETH_2RO
/* Only the assistant worker changes the reservation. Requesting it interrupts
 * the chime between writes. Joining that writer prevents a late volume reset
 * or codec close from silencing a session. Neither path runs under LVGL. */
static pthread_mutex_t chime_lock = PTHREAD_MUTEX_INITIALIZER;
static atomic_bool reserved;

/** @brief Stop an owned stream for codec reconfiguration, including after close.
 *
 * esp_codec_dev serializes format changes and calls disable unconditionally.
 * A configured channel that has already stopped is ready for reconfiguration.
 */
esp_err_t xiaozhi_codec_i2s_disable(i2s_chan_handle_t channel)
{
    if (channel && (channel == rx || channel == tx))
    {
        i2s_chan_info_t info;
        esp_err_t err = i2s_channel_get_info(channel, &info);
        if (err != ESP_OK)
        {
            return err;
        }
        if (!info.is_enabled && info.total_dma_buf_size)
        {
            return ESP_OK;
        }
    }
    return i2s_channel_disable(channel);
}

static bool reserve_speaker(void)
{
    if (!atomic_exchange(&reserved, true))
    {
        if (pthread_mutex_lock(&chime_lock) != 0)
        {
            atomic_store(&reserved, false);
            return false;
        }
        pthread_mutex_unlock(&chime_lock);
    }
    return true;
}

void xiaozhi_audio_allow_chimes(void)
{
    atomic_store(&reserved, false);
}
#endif

static void release_partial_init(void)
{
    if (mic)
    {
        esp_codec_dev_delete(mic);
    }
    if (speaker)
    {
        esp_codec_dev_delete(speaker);
    }
    mic = speaker = NULL;
    if (mic_codec)
    {
        audio_codec_delete_codec_if(mic_codec);
    }
    if (speaker_codec)
    {
        audio_codec_delete_codec_if(speaker_codec);
    }
    mic_codec = speaker_codec = NULL;
    if (mic_ctrl)
    {
        audio_codec_delete_ctrl_if(mic_ctrl);
    }
    if (speaker_ctrl)
    {
        audio_codec_delete_ctrl_if(speaker_ctrl);
    }
    mic_ctrl = speaker_ctrl = NULL;
    if (gpio_if)
    {
        audio_codec_delete_gpio_if(gpio_if);
    }
    if (data_if)
    {
        audio_codec_delete_data_if(data_if);
    }
    gpio_if = NULL;
    data_if = NULL;
    if (rx)
    {
#if !CONFIG_APP_PANEL_86_ETH_2RO
        (void) i2s_channel_disable(rx);
#endif
        (void) i2s_del_channel(rx);
        rx = NULL;
    }
    if (tx)
    {
        (void) i2s_channel_disable(tx);
        (void) i2s_del_channel(tx);
        tx = NULL;
    }
}

/** @brief Create the audio interfaces once and release partial state on failure.
 *
 * The stream open/close operations reuse these interfaces across sessions.
 */
static esp_err_t initialize(void)
{
    if (speaker && mic)
    {
        return ESP_OK;
    }
    if (bsp_i2c_init() != ESP_OK || !bsp_i2c_get_handle())
    {
        return ESP_FAIL;
    }
    /* The BSP's ordinary stereo input exposes acoustic MIC1/MIC2. Both boards
     * connect ES8311 OUTP/OUTN to ES7210 MIC3 for AEC. Four-slot
     * I2S TDM orders ADC1, ADC3, ADC2, ADC4: select slots 0 and 1 below. */
    i2s_chan_config_t channels = I2S_CHANNEL_DEFAULT_CONFIG(CONFIG_BSP_I2S_NUM, I2S_ROLE_MASTER);
    channels.auto_clear = true;
    channels.dma_desc_num = 6;
#if CONFIG_APP_PANEL_86_ETH_2RO
    channels.dma_frame_num = 256; /* Keep 16-bit mono buffers aligned to the 64-byte cache line. */
#else
    channels.dma_frame_num = 240;
#endif
    esp_err_t err = i2s_new_channel(&channels, &tx, &rx);
    if (err != ESP_OK)
    {
        goto error;
    }
    const i2s_std_config_t out = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = BSP_I2S_MCLK, .bclk = BSP_I2S_SCLK, .ws = BSP_I2S_LCLK, .dout = BSP_I2S_DOUT, .din = I2S_GPIO_UNUSED}};
    const i2s_tdm_config_t in = {
        .clk_cfg = I2S_TDM_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = I2S_TDM_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO,
                                                        I2S_TDM_SLOT0 | I2S_TDM_SLOT1 | I2S_TDM_SLOT2 | I2S_TDM_SLOT3),
        .gpio_cfg = {.mclk = BSP_I2S_MCLK, .bclk = BSP_I2S_SCLK, .ws = BSP_I2S_LCLK, .dout = I2S_GPIO_UNUSED, .din = BSP_I2S_DSIN}};
    if ((err = i2s_channel_init_std_mode(tx, &out)) != ESP_OK || (err = i2s_channel_init_tdm_mode(rx, &in)) != ESP_OK ||
        (err = i2s_channel_enable(tx)) != ESP_OK)
    {
        goto error;
    }
#if !CONFIG_APP_PANEL_86_ETH_2RO
    /* On ETH-2RO only the microphone codec open starts RX. A standalone chime must leave it stopped. */
    if ((err = i2s_channel_enable(rx)) != ESP_OK)
    {
        goto error;
    }
#endif
    audio_codec_i2s_cfg_t data = {.port = CONFIG_BSP_I2S_NUM, .tx_handle = tx, .rx_handle = rx};
    data_if = audio_codec_new_i2s_data(&data);
    gpio_if = audio_codec_new_gpio();
    audio_codec_i2c_cfg_t ctrl = {.port = BSP_I2C_NUM, .addr = ES8311_CODEC_DEFAULT_ADDR, .bus_handle = bsp_i2c_get_handle()};
    speaker_ctrl = audio_codec_new_i2c_ctrl(&ctrl);
    ctrl.addr = ES7210_CODEC_DEFAULT_ADDR;
    mic_ctrl = audio_codec_new_i2c_ctrl(&ctrl);
    if (!data_if || !gpio_if || !speaker_ctrl || !mic_ctrl)
    {
        err = ESP_ERR_NO_MEM;
        goto error;
    }
    es8311_codec_cfg_t output = {.ctrl_if = speaker_ctrl,
                                 .gpio_if = gpio_if,
                                 .codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC,
                                 .pa_pin = BSP_POWER_AMP_IO,
                                 .use_mclk = true,
                                 .hw_gain = {.pa_voltage = 5.0, .codec_dac_voltage = 3.3}};
    speaker_codec = es8311_codec_new(&output);
    es7210_codec_cfg_t input = {.ctrl_if = mic_ctrl, .mic_selected = ASSISTANT_ADC_MASK};
    mic_codec = es7210_codec_new(&input);
    if (!speaker_codec || !mic_codec)
    {
        err = ESP_FAIL;
        goto error;
    }
    esp_codec_dev_cfg_t device = {.dev_type = ESP_CODEC_DEV_TYPE_OUT, .codec_if = speaker_codec, .data_if = data_if};
    speaker = esp_codec_dev_new(&device);
    device.dev_type = ESP_CODEC_DEV_TYPE_IN;
    device.codec_if = mic_codec;
    mic = esp_codec_dev_new(&device);
    if (!speaker || !mic)
    {
        err = ESP_ERR_NO_MEM;
        goto error;
    }
    ESP_LOGI("xiaozhi_audio", "TDM input: MIC1 + MIC3 playback reference");
    return ESP_OK;
error:
    release_partial_init();
    return err;
}

static esp_err_t open_speaker(int volume)
{
    esp_err_t err = initialize();
    if (err != ESP_OK)
    {
        return err;
    }
    if (!opened)
    {
        esp_codec_dev_sample_info_t info = {.sample_rate = 16000, .channel = 1, .bits_per_sample = 16};
        if (esp_codec_dev_open(speaker, &info) != ESP_CODEC_DEV_OK)
        {
            /* The codec can mark a stream open before its hardware enable fails. */
            (void) esp_codec_dev_close(speaker);
            return ESP_FAIL;
        }
        opened = true;
    }
    if (esp_codec_dev_set_out_vol(speaker, volume) != ESP_CODEC_DEV_OK)
    {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t xiaozhi_audio_open(int volume)
{
    if (volume < 0 || volume > 80)
    {
        return ESP_ERR_INVALID_ARG;
    }
#if CONFIG_APP_PANEL_86_ETH_2RO
    if (!reserve_speaker())
    {
        return ESP_FAIL;
    }
#endif
    xiaozhi_spectrum_init();
    esp_err_t err = open_speaker(volume);
    if (err == ESP_OK)
    {
        atomic_store(&output_audible, volume > 0);
    }
    return err;
}

#if CONFIG_APP_PANEL_86_ETH_2RO
esp_err_t xiaozhi_audio_chime(const int16_t *pcm, size_t samples, int volume, bool (*cancel)(void))
{
    if (!pcm || !samples || volume < 0 || volume > 100)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (pthread_mutex_trylock(&chime_lock) != 0)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (atomic_load(&reserved))
    {
        pthread_mutex_unlock(&chime_lock);
        return ESP_ERR_INVALID_STATE;
    }
    /* A wake listener keeps the input open and the speaker at zero volume.
     * Borrow only the speaker. Never reconfigure the active capture stream. */
    bool standby = opened;
    esp_err_t err = open_speaker(volume);
    int16_t chunk[256];
    while (err == ESP_OK && samples && !atomic_load(&reserved) && !(cancel && cancel()))
    {
        size_t n = samples < 256 ? samples : 256;
        memcpy(chunk, pcm, n * sizeof(*pcm)); /* Codec software volume may modify the buffer. */
        err = xiaozhi_audio_write(chunk, (int) n);
        pcm += n;
        samples -= n;
    }
    if (opened)
    {
        /* Let the six 256-frame DMA buffers drain before returning the muted speaker. */
        vTaskDelay(pdMS_TO_TICKS(100));
        if (esp_codec_dev_set_out_vol(speaker, 0) != ESP_CODEC_DEV_OK)
        {
            err = ESP_FAIL;
        }
        if (!standby)
        {
            if (esp_codec_dev_close(speaker) != ESP_CODEC_DEV_OK)
            {
                err = ESP_FAIL;
            }
            opened = false;
        }
    }
    pthread_mutex_unlock(&chime_lock);
    return err;
}
#endif

esp_err_t xiaozhi_audio_mic(bool on)
{
#if CONFIG_APP_PANEL_86_ETH_2RO
    if (!reserve_speaker())
    {
        return ESP_FAIL;
    }
#endif
    if (!mic)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (on == recording)
    {
        return ESP_OK;
    }
    if (on)
    {
        esp_codec_dev_sample_info_t info = {.sample_rate = 16000,
                                            .channel = 4,
                                            .bits_per_sample = 16,
                                            .channel_mask = ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0) | ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1)};
        if (esp_codec_dev_open(mic, &info) != ESP_CODEC_DEV_OK)
        {
            (void) esp_codec_dev_close(mic);
            return ESP_FAIL;
        }
        /* Gain masks address physical ADCs, not their interleaved TDM slots.
         * The board attenuates the electrical reference before MIC3. Restore
         * its level for AEC's far-end detector; 0 dB left audible residual
         * echo in the COM24 trial. 24 dB keeps headroom at output volume 80. */
        if (xiaozhi_audio_configure_input_gain(mic_codec) != ESP_CODEC_DEV_OK)
        {
            (void) esp_codec_dev_close(mic);
            return ESP_FAIL;
        }
    }
    else
    {
        if (esp_codec_dev_close(mic) != ESP_CODEC_DEV_OK)
        {
            return ESP_FAIL;
        }
        xiaozhi_spectrum_clear(XZ_SPECTRUM_MIC);
    }
    recording = on;
    return ESP_OK;
}

esp_err_t xiaozhi_audio_read(int16_t *stereo, int frames)
{
    if (!recording)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (!stereo || frames <= 0 || frames > 1920)
    {
        return ESP_ERR_INVALID_ARG;
    }
    return esp_codec_dev_read(mic, stereo, frames * 4) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

esp_err_t xiaozhi_audio_write(int16_t *mono, int samples)
{
    if (!opened)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (!mono || samples <= 0 || samples > 1920)
    {
        return ESP_ERR_INVALID_ARG;
    }
    return esp_codec_dev_write(speaker, mono, samples * 2) == ESP_CODEC_DEV_OK ? ESP_OK : ESP_FAIL;
}

bool xiaozhi_audio_output_audible(void)
{
    return atomic_load(&output_audible);
}

void xiaozhi_audio_close(void)
{
#if CONFIG_APP_PANEL_86_ETH_2RO
    if (!reserve_speaker())
    {
        return;
    }
#endif
    xiaozhi_spectrum_clear(XZ_SPECTRUM_MIC);
    xiaozhi_spectrum_clear(XZ_SPECTRUM_SPEAKER);
    if (recording)
    {
        xiaozhi_audio_mic(false);
    }
    if (opened)
    {
        esp_codec_dev_close(speaker);
    }
    opened = false;
    atomic_store(&output_audible, false);
#if CONFIG_APP_PANEL_86_ETH_2RO
    xiaozhi_audio_allow_chimes();
#endif
}
