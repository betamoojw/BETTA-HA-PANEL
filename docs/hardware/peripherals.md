<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 Cpt_Kirk | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Cameras and chimes

These are driver and hardware-validation notes. For the controls themselves, see
[Display and brightness](../display.md) and [notification sounds](../notifications.md#sound).

## Ambient camera

On paneljc the built-in OV02C10 is used as a light and presence sensor, never for image recording or streaming:
short bursts of frames (40 for a light reading every 20 s, 8
for movement about every 1.3 s while the display is dimmed), a 16x16 luma grid,
exposure and gain; PSRAM for two 1288x728 RGB565 buffers (about 3.8 MB), a 6 KB task.
The sensor's SCCB shares the touch I2C bus (GPIO 7/8). The camera is only opened while
"automatic brightness", "wake on approach", advanced motion or a temporary test is enabled. The calibration is rough (dark
room about -6.3, a phone light in front of the lens about -5.7, daylight in the study about
-4.65); `ambient_light_percent()` in `ambient_camera_policy.c` maps -6.3 / -4.6 to 10..100 %.

Tab5 uses its SC2356 through the SC202CS sensor driver and the M5Stack BSP camera power and I2C setup. It shares the duty-cycled luma and presence logic and supports the same Settings controls, but starts with both camera options off. In one ST7121/ESP32-P4 v1.3 trial on 2026-10-05, the room-light reading changed from about 89% to 27–28% when the lens was covered and returned to about 89% when uncovered. Broader brightness calibration, presence wake and long-term I2C/touch coexistence remain pending.

LCD-X (`panel10`) uses its OV5647 front camera on the BSP-owned GPIO7/8 I2C
bus, with no separate reset or power-down GPIO, matching Waveshare's camera
example. The esp_video 2.6.0 pipeline converts 800×640 RAW8 to two RGB565 buffers totalling 2,048,000
bytes in PSRAM. Runtime sensing starts off; the task opens the camera only on
an enabled automation, advanced motion, a 30-second test or explicit picture demand.
The OV5647's internal AEC/AGC keeps
image brightness steady, so the driver reads actual exposure/gain statistics
instead of treating its exposure-target control as a shutter measurement.
The current light curve comes from JC measurements; wider LCD-X calibration is
pending. The [2026-10-27 device trial](panel10.md#validation-status-and-next-checks)
passed light response, approach/night wake and test expiry on the firmware tested then;
it does not qualify the updated camera dependencies. Long-term touch/audio
coexistence remains unverified. Night wake needs visible light for frame differences.

The ambient task stays on the core that initialized the display. IDF 6.1 binds
CSI and DSI DMA to one private interrupt group; starting CSI on another core
failed with `ESP_ERR_INVALID_STATE` on the v3.2 panel. After a failed stream
start, `REQBUFS` clears queued buffers so a later retry does not fail at `QBUF`.

`GET /api/version` reports camera readiness, capture failure, fresh motion and
light statistics. The test API rejects unsupported/unavailable cameras; a failed
capture invalidates motion. The 30-second deadline is protected across tasks and
cannot be extended by repeated start requests or sensitivity edits. Frames stay
in volatile PSRAM. Automation exposes scalar sensing results; LCD-X has separate,
default-off JPEG/MJPEG output through the same capture owner. See
[Local camera](../development/local-camera.md) for its image controls, motion zones,
resource bounds and pending hardware checks.

## Optional chime output

Current builds enable chimes on LCD-4B, ETH-2RO and Tab5. The JC ES8311 path is
present but disabled by `APP_PANELJC_AUDIO=0`; it does not expose Sound settings.
The Waveshare LCD-4B and LCD-X manufacturer guides identify external-speaker
connectors. Guition's JC datasheet likewise labels a **Speaker Interface** on
the internal PCB; it does not establish an integrated loudspeaker. An audio
codec or amplifier alone does not establish that a speaker is fitted. Tab5 has
a built-in 1 W speaker, as specified by [M5Stack](https://docs.m5stack.com/en/core/Tab5).
Tab5 uses the BSP's ES8388 codec and shared I2C setup. A test chime played on 2026-10-05; the default
volume is 60%, with sound off and night mute on by default.

For standalone LCD-4B and optional JC chimes, `main/drivers/audio_out.c` uses the
touch I2C bus (GPIO7 SDA / GPIO8 SCL) and I2S MCLK13, BCLK12, LRCK10 and DOUT9. DIN11 is unused.
The amplifier enable is GPIO53 on the 4B and GPIO20 on the JC, including JC v2. Amplifier enable
follows codec startup and silent frames; synthesized tones have attack/release ramps. Stop
lowers PA, closes/deletes all codec interfaces and deletes the I2S channel. The codec library
requires stereo I2S slots, so the mono samples are duplicated into both slots.

The P4 manifests pin `esp_codec_dev` 1.6.2, including the local 4B, LCD-X and Tab5 BSP overrides.
LCD-X panel10 reserves its ES8311/ES7210 and I2S channel for the persistent
[AI Assistant audio owner](../development/xiaozhi-ai.md). Its independent chime
path remains disabled; a transient codec owner would disrupt wake detection
or conversation. It does not expose Sound settings.

Both ETH-2RO profiles share the assistant's codec and I2S channels with chimes.
A chime in wake standby leaves microphone capture running and restores muted
playback when finished. Starting a conversation interrupts a chime. The driver
rejects new chimes while the assistant reserves the speaker.
The [main board schematic, page 1](https://files.waveshare.com/wiki/ESP32-P4-WIFI6-Touch-LCD-4B/ESP32-P4-WIFI6-Touch-LCD-4B.pdf#page=1)
and [Waveshare BSP](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/blob/6453df39ae1235e994f3fd5aeedb0fc4dd9fa6db/examples/factory/components/esp32_p4_wifi6_touch_lcd_4b/include/bsp/esp32_p4_wifi6_touch_lcd_4b.h#L35-L45)
confirm the 4B pin assignments above. DIN11 receives ES7210 SDOUT1/TDMOUT.
MIC1 and MIC2 are acoustic inputs. MIC3 receives the attenuated ES8311 output
before the NS4150B amplifier. The assistant selects MIC1 and MIC3 in TDM slots 0 and 1.
See the outstanding [ETH-2RO audio checks](panel86.md#audio-checks).

On 2026-09-28, the 4B completed 50 consecutive API test requests at 10% volume after the
I2S startup fix. The log showed 51 successful codec opens including the initial 40% test,
no audio/I2C errors, and no steady heap decline between requests. Night mute suppressed a
notification while active; disabling it allowed a notification tone (one further codec open).
This checks the driver path, not audible output. Speaker output, touch/camera coexistence and
pop suppression remain unverified; JC hardware tests remain pending. See
[notifications.md](../notifications.md#sound) for controls.
