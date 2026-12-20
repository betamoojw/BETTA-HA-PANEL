<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# AI Assistant

[kruzio1985's Guition port](https://github.com/kruzio1985/BETTA-HA-PANEL-10-Guiton-JC8012P4A1C/tree/7668ebe60ed736c838e0ea5b565a5e77df0b0b2f/main/xiaozhi)
(commit `7668ebe60ed736c838e0ea5b565a5e77df0b0b2f`) derives from Cpt_Kirk/ForgeUI. This integration
reimplements its activation POSTs, WebSocket v3 hello and 60 ms mono Opus frames using local board pins
and UI-task LVGL calls.

[AI Assistant resources](xiaozhi-resources.md#custom-wake-recognition) · [AI Assistant session policy](assistant-session.md).

## Runtime

`CONFIG_APP_FEATURE_VOICE_ASSISTANT` selects `panel10`, `panel86-v1` and `panel86-v3`, linking
`78/esp-opus` 1.0.5 and `espressif/esp-sr` 2.4.7. Other boards report voice as unsupported.
SDL never calls the hardware assistant.

- `main/xiaozhi/xiaozhi.c` runs pairing, connections and Opus on a core-0 worker. HTTP and touch callbacks
  queue commands. The WebSocket event task assembles bounded frames. Queue waits check stop every 50 ms
  and fail after a five-second stall. Capture startup discards stale speech but services queued MCP requests
  so initialize/tools/list alongside hello or TTS/stop still works. Disconnect drops the entire old session.
- The shared MCP dispatcher in `main/knx/knx_mcp.c` handles pure JSON-RPC dispatch, schema validation and
  bounded `tools/list` pagination. It lists Common device tools, configured [KNX objects](knx.md) and
  User Only tools in order. A list request with
  `withUserTools: true` exposes annotated user tools and enables calls for that initialized connection.
  See [AI Assistant MCP tools](xiaozhi-mcp-tools.md).
- `main/xiaozhi/xiaozhi_mcp_tools.c` provides saved volume, brightness and theme, device/system status,
  display geometry, reboot and HTTPS OTA on voice-capable boards.
- `xiaozhi_audio.c` uses BSP pins and the touch I²C bus for ES8311 output and ES7210 input at 16 kHz.
  Wake and manual capture use MIC1. ESP-SR uses MIC3 as the full-duplex playback reference. ETH-2RO also
  routes [chimes](../hardware/peripherals.md#optional-chime-output) through this driver.
- `xiaozhi_duplex.c` runs independent core-0 capture and playback tasks with bounded queues. The worker sends
  cleaned microphone PCM to Opus and queues decoded replies, waiting up to 150 ms for space. Both paths stop
  before codecs close or buffers are released.
- `xiaozhi_tx.c` bounds the outgoing FIFO. See [TLS retries and queue ordering](components.md#websocket-tls-ownership).
- `xiaozhi_ui.c` reads nonblocking status snapshots on a UI timer. A child root owns the timer and controls.
  Cleaning or deleting the dashboard destroys both and requests disconnect. The persistent screen cannot own
  that cleanup callback because layout reloads delete only its children. Network tasks never call LVGL.
- `xiaozhi_api.c` guards GET/POST `/api/xiaozhi`, bounds JSON commands and returns status, pairing code
  and latest transcript without credentials.
- `components/webui/www/js/xiaozhi.js` saves immediately, scopes reset, supports pointer and keyboard
  push-to-talk and cancels on page exit.

Enabling alone makes no cloud request. Explicit pairing uses HTTPS with the certificate bundle and lasts
up to 180 seconds. WebSocket endpoints require WSS. Activation and WebSocket headers use the P4 base MAC
and persistent UUID over Ethernet and Wi-Fi. Pairing commits URL and token in one NVS blob under `xiaozhi`.
Flash writes use the shared OTA gate. Disabling may wait for a bounded network call.

The view tracks how it opened. A header click sends `dialog` to start the backend timer without connecting
or capturing. Talk stays visible even with a ready detector. Press starts capture, release or press loss
ends it. When paired and separately enabled, local wake detection runs while idle. A wake event starts a
hands-free cloud session. Manual and alternating capture stop within 60 seconds. Realtime capture continues
across replies until idle timeout or explicit cancellation.

Codec storage, PCM, receive frames and queued payloads use PSRAM. The worker uses a 32 KiB internal stack
for NVS writes and Opus encoding. It starts on first use or at boot if enabled. Even when idle it stays
allocated until reboot. Measure its stack margin and combined TLS/display load on hardware.

## Checks

- Run the `knx_mcp` host test, `node --test tests/webui/xiaozhi.test.mjs`, the full web test glob,
  `python tools/check_web.py`, font/catalog checks and serial builds of affected profiles.
- Run `ctest --test-dir build/simulator/paneljc -R xiaozhi-view-lifecycle`. Simulator target
  `betta-xiaozhi-test` checks timer cleanup in the production LVGL overlay across 100 enabled/disabled
  rebuilds and screen deletion. At five geometries it checks manual and wake controls, press/release/cancel
  and manual reopening after voice timeout. It uses neither cloud nor audio.
- On hardware verify off-by-default privacy, pairing, hold/release, speaker reply, disabling during pairing
  or listening, reconnect and screen stability. Full duplex also needs speech during playback, reference
  activity, interruption, silence without self-interruption, queue/stack diagnostics and cancellation during
  simultaneous capture/playback. Builds and screenshots alone cannot establish hardware behavior.

COM24 results cover LCD-X only. See [ETH-2RO v1.3 Ethernet results](panel86-voice-validation.md)
and [remaining audio checks](../hardware/panel86.md#audio-checks).

**Disabled overlay, 2026-10-24.** COM24 reports for ELF `70f4464c0` traced a crash before HA startup to a
stale overlay timer accessing deleted controls after dashboard cleanup, even with the assistant disabled.
Child-root ownership passed 100 real-LVGL rebuilds and screen deletion, then a `panel10` build and app-only
stub flash (ELF `329ee66bf`). Protected storage checksums matched and English was retained. Existing HA
credentials worked. Three layout saves and Chinese language switches completed without a new crash.
The owner confirmed stable output and touch. This verified disabled-overlay lifetime only.

**Manual opening, 2026-10-26.** The regression reproduced hidden Talk in the old view and passed with
per-view origin tracking across wake readiness changes, a later wake during manual use, both emoji styles,
100 rebuilds and five geometries. All 337 browser tests, web integrity and strict docs passed.
The retained local `panel10` build from `45ef89dd-dirty` measured 6,729,040 bytes, ELF SHA256
`6368e9c87cdd69325c63a3a89fd39e008b85bef0c72b962281706da2976e349c`.

The authorized COM24 trial on 2026-10-26 used a fresh `45ef89dd-dirty` build of the same changes,
app SHA256 `1c0d98a59ca24252fa7f1312ef2745a4ca45a5df61ebe6480bbc715d92b695cd`,
ELF SHA256 `fbb8522cf9504e7de0492a14c58b9b3f8a1772ef670cbb46bdff977b7e304442`.
App-only P4 stub flash, readback and preboot metadata/NVS, coredump and complete LittleFS checksums passed.
Boot ELF, source stamp and valid OTA state matched.

- Device snapshots and API transitions agreed. Header opening showed Hold to talk and Ready without cloud
  capture despite an enabled, ready detector. Manual press/release yielded recognition and a reply. A later
  wake hid Talk and resumed listening after the reply. The owner confirmed both paths, replies, idle
  auto-close and Talk returning on header reopen.
- At 511 seconds a read-only check found no unexpected reboot or new crash. Settings, layout, palettes, all
  30 KNX objects and Chinese font metadata matched baseline except the retained, owner-confirmed change to
  the digital clock screensaver. English, Classic Emoji, 180-degree rotation, volume 60, active brightness 75
  and the Classic palette remained set.

**Header state, 2026-10-26.** The `panel10` build from `45ef89dd-dirty` measured 6,729,296 bytes,
ELF SHA256 `298677784b29a2365b4386583e9a7abe12e70a9327f7193faa38aa40ba11fa41`.
Five-geometry LVGL lifecycle and strict docs passed. The authorized COM24 app-only stub flash passed readback
and protected-region checksums. Boot ELF, source/build stamp and valid OTA state matched.

- Screenshots showed the active palette on manual open. Another header click, Close and the unchanged
  30-second timeout each restored identical idle icon pixels. A wake showed the same highlight without Talk.
  The panel recognized speech and returned a Chinese reply. Auto-close restored the idle icon. The owner confirmed
  both paths, highlighting and restoration, replies, touch and normal output.
- At 333 seconds the boot sequence was unchanged with no crash report. Settings, layout, themes, KNX
  configuration and Chinese font metadata matched baseline, including English, Classic Emoji, 180-degree
  rotation and the digital clock screensaver.

Both COM24 trials preserved local backups. Neither resolved the earlier intermittent full-screen white flashes.

## Local wake-up and emotions

In [feat/knx_ip revision 9cb04bc9](https://github.com/betamoojw/xiaozhi-esp32/tree/9cb04bc9fd2f441af5952793d8fdd00581bb2000),
`main/audio/wake_words/esp_wake_word.cc`, `main/application.cc` and `main/display/lcd_display.cc` provide
the reference for direct WakeNet detection, auto listening and `llm.emotion`. This project serializes
sessions and uses local themes and fonts.

`xiaozhi_wake.c` owns WakeNet and manual-session VAD. ES7210 supplies 16 kHz MIC1 to the mono detector.
The second slot carries playback reference. Full duplex processes both ADC slots separately.

- Idle samples feed only local detection, which pauses during cloud sessions. Capture closes before cloud
  handshake and restarts at `listen/start`, excluding queued wake audio.
- Disconnect releases the detector. It restarts after a short rearm delay. Failed initialization preserves
  manual Talk and retries after 30 seconds.
- Disable/reset closes audio and frees the model. The disabled option creates no wake task or model.

`tools/pack_xiaozhi_model.py` packs `wn9_nihaoxiaozhi` from the pinned dependency into application rodata.
`srmodel_load` reads it directly. OTA carries the matching model without a model partition, LittleFS migration
or separate flash. Espressif's dependency supplies model and inference licensing. Other boards still lack microphone
drivers for the assistant despite shared UI and protocol settings.

NVS `wake` defaults to false. The `xiaozhi` namespace and saved `dialog_timeout` remain for compatibility.
Silence expiry stays at 30 seconds even after bounded legacy `timeout` commands. The worker publishes dialogue
generations and remaining audio time. Only the UI task updates LVGL. [Session policy](assistant-session.md)
defines farewell, silence and fault precedence. STT and the latest TTS sentence stay separate alongside the
original `text` API field. Unknown emotions use neutral. Classic Emoji use bounded hero sizing. Otto Robot is the default.

## Full-duplex conversations

In [upstream main at a73e9a7e](https://github.com/betamoojw/xiaozhi-esp32/tree/a73e9a7e266e3196d1368ba46c30bee0d81f0a64),
`main/application.cc` and `main/audio/engines/afe_audio_engine.cc` provide the protocol reference.
Hands-free duplex sends `listen/start` with `mode: realtime` and uploads microphone audio throughout TTS.
Local VAD renews activity without sending aborts. The server detects speech. Nonempty STT during TTS or
playback flushes the old reply and blocks it until the next TTS start. Manual press/release uses `manual`.
Disabling duplex restores `auto`.

Pinned ESP-SR direct AEC uses `AEC_MODE_FD_LOW_COST`, MIC1 at 24 dB and the attenuated hardware reference
on MIC3 at 24 dB. It uses neither server AEC nor its timestamp protocol. Gain writes check the codec callback
directly because the generic wrapper masks errors. Audio initialization, queue or processing failures end
the session to prevent uploading untreated simultaneous capture and playback.

NVS `xiaozhi/duplex` defaults to true while the assistant defaults off. Guarded `duplex` accepts 0/1, ends
the conversation and saves the preference without starting capture. Disable/re-enable retains it. Reset restores the default.

`GET /api/xiaozhi` reports `duplex_enabled`, `duplex_active`, `speaking`, `audio_tx_frames`, `audio_rx_frames`,
`audio_tx_during_playback`, `barge_ins`, `aec_frames`, `aec_playback_frames`, `audio_capture_drops`,
`aec_ref_peak_max_playback`, input/reference/clean peaks, processing time and capture/playback stack margins.
No audio is retained. `barge_ins` counts recognized turns canceling an active reply or remaining playback.
Recognition after playback drains leaves it unchanged if the reply has ended.
See the [acoustic acceptance baseline](xiaozhi-acceptance.md#acceptance-and-limits).

## Otto Robot assets

All 21 animations come from MIT-licensed
[`txp666/otto-emoji-gif-component` 1.4.0](https://components.espressif.com/components/txp666/otto-emoji-gif-component/versions/1.4.0/readme),
at revision `4279001383c2b1a39ed0457b14759e7c87537941`. Attribution and the original license remain in
`main/ui/assets/otto/`. Preparation reduces frames to 96 × 96 (387,465 bytes total), preserving timing
and expression sequences. The manifest records source and output hashes. Builds verify and embed GIFs
with Python's standard library. Only regeneration from the pinned upstream archive needs Pillow.

Only the three voice profiles enable LVGL GIF decoding and embed these assets in application rodata.
OTA slots and filesystem stay unchanged. Guarded `/api/xiaozhi/emoji?emotion=happy` serves identical
bytes to browsers and maps unknown names to neutral.

NVS `xiaozhi/emoji` stores 0 (Otto) or 1 (Classic). Missing or invalid values and Reset select Otto.
Disable/re-enable retains the choice. Web `emoji` commands and deferred native System Settings saves share
a bounded setter outside the display lock. Emoji-only saves leave runtime settings untouched and allocate
no audio worker. Seven built-in languages name both styles.

Visible Otto dialogues use one decoder. Only emotion changes replace its source. Polling the same emotion
does not restart it. Close, timeout, disable or Classic selection removes the decoder and timer. Decode
failure falls back to Classic. Frames never extend voice idle time. Both styles share the popup palette,
text areas and state/pairing labels.

Local checks on 2026-10-25 covered saved controls, reset, manual fallback, 100 LVGL rebuilds, five geometries,
all 21 GIF decoders, native settings and 1280/390-pixel editor layouts. All 322 browser tests, web/catalog/font
checks and strict docs passed. Acoustic behavior required device checks. The ESP-IDF 6.1 trial image from
`b2b399c6-dirty` measured 6,634,960 bytes, ELF SHA256
`59076286c6b598c3eba6a1e65ca28ce16d67e6539f37193f29862cbde0661455`.

## Otto COM24 trial

On 2026-10-25 the owner authorized flashing this image to the Waveshare LCD-X ESP32-P4 v3.2 on COM24.
The supported stub backed up the previous app slot, wrote only `ota_0` and verified the app digest.
Preboot comparisons showed byte-identical metadata/NVS, coredump and the full 18.625 MiB LittleFS region.
Boot ELF prefix `59076286c`, running source and timestamp matched. OTA was valid and Home Assistant authenticated.

- All 21 served GIFs matched maintained hashes. Web selection of Classic survived reload and appeared in the
  native dialogue and System Settings. On-panel Otto selection stayed a draft until Save, then both API and
  web showed Otto. English and 180-degree rotation remained set.
- The owner's manual trial produced recognized text and a cloud reply with monitored listening/speaking/ready transitions.
  The owner reported no wake response in the first hands-free trial. Disabling wake then crashed at
  `WakeNet9 model_clean` according to the matching ELF. ESP-SR 2.4.7 P4 disassembly showed `clean` walking nine
  layer pointers while create/destroy managed six. The fault occurred at index 6.

The wrapper now releases and recreates the detector without `clean`, validates mono format and selects MIC1 without
averaging in playback reference. Host tests cover repeated rearm, partial initialization failures, format
rejection and reference exclusion. API counters report frames, hits, input peaks and inference time without
retaining audio. Counters alone cannot establish acoustic wake recognition.

The corrected `panel10` image from `dev` at `b2b399c6-dirty` carried runtime stamp `Oct 25 2026 08:20:59`.
It measured 6,635,424 bytes, leaving 180,320 bytes free in the existing OTA slot.
ELF SHA256 `e6b1c370a6a0518fbdaed2ece5d60e6e278693afcd1602131ed9bc88fe8b28ff`,
app SHA256 `f167e354a005251b4ec324620a99a60078b77563ef9c71ac12d3057d66048675`.

- The app-only stub reflash preserved protected storage digests. Running source/build stamp, boot ELF, valid OTA
  and all 21 GIF hashes matched. Native settings and LVGL dialogue regressions passed.
- Four enable/capture/disable cycles completed without reboot or new report. Monitoring then recorded five local
  wake hits, cloud recognition and replies, and changing emotions. The owner confirmed hands-free wake, replies,
  Otto animation, idle auto-close and stable physical output.
- Across 225 samples in 491 seconds there were no poll errors, unexpected reboots or new crash reports.
  This bounded trial leaves all-day acoustics and stability unverified.
- Read-only checks at 843 seconds confirmed English, 180-degree rotation, layout, themes, pairing and the original
  wake-off preference. The owner chose Classic Emoji. At 954 seconds a read-only check confirmed Classic, English,
  180-degree rotation, unchanged settings/layout/themes and no new crash. Both preference snapshots, the original
  crash report and all local firmware/data backups were retained.

The capture exposed a pre-existing limitation. Characters outside the compact built-in CJK subset can
appear as boxes in Chinese replies on the LCD. Browser fonts showed the full transcript.
UI catalog checks cannot prove unrestricted reply coverage. See
[AI Assistant resources](xiaozhi-resources.md) for the subsequent transcript resource and HTTP connection-budget fix.
