<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 camera polling on COM24

**2026-12-13 · Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1, P4 v3.2 · Default build.**
The owner observed no full-screen white flash, black patch or unexpected freeze
with the local preview, the Home Assistant (HA) snapshot or both. Each camera
combination was checked first without periodic task queries and then with them.
This run passed the visual check. The cause of the earlier flashes remains open.

## Installation

The authenticated editor, Wi-Fi identity, USB identity, P4 eFuse MAC and flash
geometry matched the previous [COM24 trace run](panel10-camera-trace-validation.md).
The active slot was valid `ota_0` running `95ea54ad` (16:19:39). The old slot matched
its archived readback byte for byte. The 32 MiB backup combined 3,276,800 newly
read serial bytes with blocks verified against the device. Per-block and complete
device MD5, disk readback and the LittleFS inventory passed.

Only `ota_0` at `0x20000` was written. The 6,815,744-byte serial readback matched
the 6,764,208-byte BIN and all 51,536 original tail bytes. Before reset, the
prefix, suffix and whole-chip device MD5 values matched the expected image.

| Local evidence | SHA-256 |
| --- | --- |
| Pre-flash backup | `6e416b4da32f5a76d1804057df90afa72ede74d80a87901a1e782b152e85f4e5` |
| Original slot | `2c5317e8cc72858ade24da17879515d39c6e1714567d7a0f6a5ad7ff16adfe05` |
| Installed BIN | `c17a0aab85d5d0925d9a4deaf96fdae72a9551eefc06b94b85bfa6bd6c725bd0` |
| Matching ELF | `1ec3ed884831ef90fd102a231a8b3f1527d21359d8fbac9825a144beae40c2e9` |
| New slot readback | `109dcdd835d423b411d9d8eaf1cc4d09dfd5c2374fdc4e82cbaca41945a5ba3d` |
| Expected post-write flash | `b9cf79fc54c708f6283e2ce98d79ae3a27c212db6fd8725bd79af1051d36635e` |

Capture started at 18:49:35 UTC+8. The bootloader selected `0x20000`.
The serial ELF prefix
`1ec3ed884` matched the image descriptor and archived ELF. The API reported
v0.9.2, `81be2d48-dirty`, build 18:19:40, valid `ota_0`, idle OTA and C6 3.1.0.
The served editor bundle matched the build. The owner confirmed the color logo,
Wi-Fi initialization and dashboard.

This hash identifies the tested working build, which also included pending
editor and dialog changes. It does not identify a camera-only checkout.

## Camera comparison

The original Info page contained only an alarm and a slider. Each temporary
layout kept these and every other widget. Only the two previously verified
camera tiles were added in different combinations. The test changed no camera
settings. No screenshots, mirror sessions or camera recordings were used.

Times below are host seconds since reset, bounded by page events, sampler
markers and the layout readback. They include settling time. The operator's
actual viewing time was not timed. The sampler requests `/api/version?tasks=1`
roughly every ten seconds. A single startup inventory preceded A. The layout
checks and the HA snapshot timer are independent of periodic task sampling.

| Window | Seconds | Polls | HA HTTP 200 | Physical result |
| --- | ---: | ---: | ---: | --- |
| A · Original Info | 87.670–123.798 | 0 | 0 | No flash, black patch or stutter |
| B–D · Local only | 177.283–241.497 | 0 | 0 | Live motion, expected pause under Wi-Fi popup, resumed on close |
| B–D · Local only | 292.269–362.513 | 7 | 0 | Same behavior, all three stages stable |
| E · HA only | 413.195–455.690 | 0 | 4 | Updated normally |
| E · HA only | 455.690–512.115 | 6 | 6 | Kept updating with the page left open |
| F · Both | 570.060–663.969 | 0 | 10 | Both updated, local paused under popup and resumed |
| F · Both | 663.969–732.750 | 7 | 6 | Same behavior with sampling active |
| G · Restored living room | 776.685–816.531 | 0 | 0 | Stable, Wi-Fi opened and closed on the first touch |

The Wi-Fi taps occurred at 197.653 and 325.619 s for local only and at
596.962 and 701.175 s for both. There is no serial close marker. In the sampled
local run the viewer task was present before the tap, absent at 330.172 and
340.205 s and present again at 350.236 and 360.270 s. In the sampled dual run
it was absent at the last three polls after the tap. The owner confirmed
resumption before leaving the page. The HA timer continued across both popups.

HA-only response spacing was 9.995–10.122 s without task polling and
9.980–10.242 s with it. With both tiles, the ranges were 9.994–10.048 s
and 9.996–10.008 s respectively. Two headers at 397.074 and 554.314 s
preceded page entry and are excluded. HTTP success does not prove display.

Within each sampled camera window, requests started 10.019–10.039 s apart.
All 20 requests succeeded in 25–94 ms and the LVGL runtime counter advanced.
Sampled minima were 5,035,316 bytes free PSRAM, 137,023 bytes free internal
RAM and 94,208 bytes for the largest internal block. Minimum reported stack
margins were 2,972 bytes for `ambient_cam`, 6,148 for `ha_camera`, 14,440 for
LVGL and 8,420 for HTTP. No periodic readings were taken in the off windows.

## Serial evidence

Capture lasted 1,342.688 s. The last line arrived at 1,321.187 s. There was
one boot, 61 luma readings (longest gap 21.745 s) and no logged stream-stop
failure, buffer setup warning, JPEG failure, allocation failure, DPI error,
underrun, watchdog reset or panic. All 76 periodic status reads across the
session succeeded. The camera reported ready with valid light and motion
data throughout those samples. The slowest query took 1.639 s after restoration.

Six I²C timeouts occurred outside the camera tile runs. The first preceded
the first layout change. Five followed the original layout readback, two of
them during G. The camera continued ambient sensing without a visible tile.
The GT9271 uses the GT911 driver. Three timeouts coincided with four touch read
errors in total. Two coincided with sensor control reads. Panel I/O TX alone
does not identify a touch read. The bus lock owner remains unknown.

| Timeout (s) | Concurrent errors | Next luma (s) |
| ---: | --- | ---: |
| 145.646 | SCCB sensor control read, ID `0x9a0929` | 158.895 |
| 776.761 | Same control read and panel I/O TX | 781.715 |
| 798.415 | Panel I/O TX/RX and one GT911 read | 803.287 |
| 1,076.452 | Panel I/O RX and two GT911 reads | 1,083.756 |
| 1,236.206 | Panel I/O TX | 1,256.408 |
| 1,242.694 | Panel I/O TX/RX and one GT911 read | 1,256.408 |

Three I²S disable calls reported a channel not yet enabled around voice use.
The owner heard the response normally. The 22 HA energy preference warnings
were separate from the 28 successful camera response headers.

## Restoration

Four layout PUTs returned HTTP 200 and exact readbacks of 60, 60, 61 and
59 widgets. The final readback at 776.685 s matched the original layout
(`b19c338c25a08838a570b2cfd550be1bbcebd9d205320b0eb6965863181dd499`).
Two derived room tiles account for the higher widget count in the UI log.
The original camera settings remained in place. No HA or KNX control was sent.

Startup and final reads both showed boot 333, up from 332. After serial close
the API reported 1,367 s uptime, valid OTA and no safe mode. There was no
rollback or retained crash. The final audit matched all 10 pages, two graph
bindings, the 302-object KNX registry, enabled state and camera configuration.
Automatic KNX initial reads were off and the send count remained zero.
There were no local graph history samples in the backup to compare.

The login challenge remained active. Users, language, themes, license, pairing,
voice wake and installed Chinese font matched the pre-flash snapshot. The only
difference in settings was local time. HA was connected and MQTT stayed off.

The owner saw the screen brighten and dim with the room light. The light limit
went from 65% at 803.287 s to 87% at 846.443 s and back to 69% at 868.024 s.
These are software values. The owner also confirmed wake-word activation,
complete Chinese text on both sides, clear speech and exit. The log recorded
local detection at 888.504 s and listening at 889.237 s.

The owner confirmed the centered flip clock, time, date and moving seconds.
Presence detection woke the display at 1,099.513 s. That first wake was
automatic. In this build, `api_version.c` reports `weather` for any active
saver other than off or pages, including the clock. The actual clock style
was checked on the panel. The owner confirmed a second wake by one touch
without activating a control. Samples at 1,287.809 and 1,297.836 s bracket
the transition back to active. There was no second presence wake in that interval.

## Resource checks

The archived local, HA and dual layouts matched byte for byte across
`8553abc2`, `95ea54ad` and `c17a0aab`. Only the earlier trace recorded
individual frame events. It counted 130 live swaps and releases and 22 still
swaps and releases. The default build cannot provide these counts.

The camera-only Windows review used the changes against `81be2d48` without
the other pending UI edits. All 12 native targets passed. The 167 worker
checks included closing the viewer during decode, leaving a frame unconsumed
and exhausting three copy attempts. Each case ended with zero outstanding
worker allocations and mutexes. The [stop recovery tests](local-camera.md#ov5647-stream-stop-recovery)
kept capture buffers allocated while CSI could own them. No stop failure
occurred during this hardware run.

Three touch and I²C tests passed against ESP-IDF 6.1.1 and the patched touch
adapter. At 90° and 270° the Panel10 simulator passed 124 camera checks per
orientation with synthetic images. Nine selected CTests passed, including
display lock recovery, page changes and popup teardown. These checks cannot
measure the light emitted by the panel.

## Interpretation

The preceding [default](panel10-dual-camera-validation.md#com24-default-build-retest)
and [trace](panel10-camera-trace-validation.md#observations-and-counters)
runs reproduced flashing. Here the same layout bytes were used. The new
default build avoids a per-frame heap walk and skips a redundant copy on
fully covered updates. The [host replay](panel10-camera-trace-validation.md#offline-rgb565-replay)
measures software copies and pixels only.

These short, sequential observations cannot isolate either change. Polling did
not reproduce the fault in these windows. This image has no DMA interval or
JPEG stage trace. No optical timestamps, PSRAM bandwidth counters or direct
per-frame display timing were available. A rare recurrence remains possible.
