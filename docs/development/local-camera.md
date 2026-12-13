<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Local camera

User setup: [Cameras](../cameras.md). The Waveshare LCD-X implementation adapts the
feature set of [BETTA-HA-PANEL-10-Guiton-JC8012P4A1C at 7668ebe6](https://github.com/betamoojw/BETTA-HA-PANEL-10-Guiton-JC8012P4A1C/tree/7668ebe60ed736c838e0ea5b565a5e77df0b0b2f).
The reference uses OV02C10 and different ISP controls. Its camera task and board
initialization are not installed alongside the LCD-X capture owner.

## Feature mapping

| Reference feature | LCD-X implementation |
| --- | --- |
| Camera enable and JPEG snapshot | Explicit image opt-in, `/api/camera/snapshot` |
| MJPEG output | Separate opt-in, `/api/camera/stream`, maximum 2 fps |
| Local preview | Browser 30-second preview; native Camera tile and full-screen view |
| Native/half size | Existing OV5647 800 × 640 capture; optional 400 × 320 output |
| JPEG quality, horizontal/vertical flips | Quality 10–95; output and motion-grid mirroring |
| Brightness, contrast, saturation, hue, white balance | Software RGB565 processing; sensor AE stays unchanged |
| Sharpening, denoise, shadows/highlights | Bounded software filtering/tone adjustments |
| Threshold, area, duration, cooldown, startup delay | Pure host-tested motion policy |
| Four motion zones and lighting suppression | Mirrored 16 × 16 luma grid; zone union and per-zone diagnostics |
| Four HA/IP cameras | Saved source registry; HA JPEG proxy or explicit HTTP(S) JPEG URL |
| Settings persistence | Separate atomic LittleFS file; editor backup/restore integration |
| Display rotation adaptation | LCD-X output follows applied native pose; cached frames and zone overlays follow it |

Software filters are equivalents of the reference controls, not identical ISP
algorithms or calibrated optical results. The reference's 1920 × 1080 / 960 × 540
OV02C10 modes and 32 × 32 motion grid are not claimed for OV5647. Higher resolution
would require a new sensor/ISP mode and bandwidth measurements on LCD-X.

## Capture and memory

`drivers/ambient_camera.c` remains the only owner of V4L2 `/dev/video0`, CSI/ISP,
and the two RGB565 capture buffers. It retains the shared BSP I2C bus and existing
core assignment used by the LCD-X display/camera DMA pair. Light calculation reads
the unadjusted grid and sensor exposure/gain. Advanced motion runs independently
of image output; Display policy still enforces approach/night-wake permissions.

`camera/camera_output.c` asks this owner for pictures on demand. Demand expires on
the device four seconds after the last picture request. A snapshot waits at most
three seconds and accepts only a fresh cache entry from the current configuration
generation. Disabling output rejects new requests; encoding results are checked
again before publishing. No frame is written to flash.

RGB transformation and JPEG hardware encoding run outside the display lock. At
native size, temporary RGB and encoded buffers require about 2 MiB in addition to
the two existing capture buffers and cached JPEG. Panel10 checks total free PSRAM
before trying the full JPEG allocation. The aligned allocator tests contiguity.
If the full buffer is unavailable, it tries the smaller estimate once at the same
quality. A failed or oversized encode cannot replace the last valid JPEG.
See the [offline timing and RGB565 replay](panel10-camera-trace-validation.md#offline-rgb565-replay).
One asynchronous HTTP image worker keeps the main server responsive.
Simultaneous image clients receive a busy response. Its stream ends on
disconnect, opt-out or repeated failure.

Native views reuse the bounded camera worker/mailbox and decoder described in
[Camera streaming](camera-streaming.md). `betta-camera:local` or a saved source ID
selects the new snapshot fetcher. They do not pass through the HA-origin URL builder.
Workers use PSRAM stacks and never call LVGL. UI timers check the output permission
without waiting on storage, cancel stale work and clear old frames on opt-out or
configuration changes. Hidden views and full-screen ownership retain existing rules.

`camera_output_rotation()` reads the atomic applied display pose, so a pending
rotation held by a popup does not turn the camera early. LCD-X native zero
(user rotation 90) is the raw-camera reference. RGB565 correction uses the inverse
of the applied native angle: native 90 needs image 270, and native 270 needs image
90. This compensates the sensor's physical turn when the owner turns the panel to
keep the UI upright. Rendering combines downsampling,
sensor-axis mirrors, image controls and rotation in one pass without another frame
buffer. Quarter turns swap JPEG dimensions. Cache lookup and encoder completion
reject frames from a different pose. IP/HA source images retain their own orientation.

Motion remains in mirrored sensor coordinates; rotation alone cannot create motion
or move a saved detection area. The browser rotates rectangle overlays and inversely
maps pointer selections. Snapshot `X-Camera-Rotation` describes the returned picture;
status/config expose `rotation_degrees`. Preview aspect ratio follows the image,
and rotation changes do not extend the preview deadline.

## OV5647 stream stop recovery

**COM24, 2026-12-13.** During the Panel10 popup retest
on `23d6e355`, the host serial clock recorded an I²C transaction timeout at 123.883 s.
The SCCB write and `ov5647_set_stream(339)` failed while stopping the sensor. The matching ELF
(`f3c561c25`) places the write to register `0x0100` at `0x48010d78`. This identifies the attempted
operation. The log cannot establish why the transfer timed out or identify a competing bus owner.
The timeout at 466.982 s and the two GT911 read errors that followed occurred in the next boot.

The driver printed `video->ops->stop=108` in hexadecimal. ESP-IDF 6.1.1 returned
`ESP_ERR_INVALID_RESPONSE` (0x108), which esp_video 2.6 maps to `EPERM`. Checking only
`ETIMEDOUT` would miss this case. The I²C error path releases the bus mutex. The video stop path
releases the controller mutex but returns before stopping CSI, draining the ISP and clearing the queues.
The stream remains marked as started.

The old worker treated this like any missed sample. Its next `STREAMON` failed, followed by 1,164
failed `QBUF 0` calls. Each attempted `REQBUFS` on the active stream. The 1,165 warnings spanned
124.158–417.696 s (median spacing 250 ms). Ambient light readings resumed after the planned restart.

**Recovery policy.** The shared capture task discards the failed burst, clears motion history and
invalidates the JPEG cache. It retries only `STREAMOFF` after delays of 25, 100 and 500 ms. These
delays exclude driver time. The existing 500 ms SCCB transfer setting stays unchanged. Cleanup
continues even when a sensor test expires. A successful stop lets the driver release the controller
and reset its queues. The next requested burst uses the original buffers and a fresh motion baseline.

After three failed retries the task pauses sampling. It retains the descriptor and two buffers
because DMA may still own them. A new camera test or a settings generation change permits another
bounded stop sequence before capture can resume. No code closes the live device or resets the shared bus.

**Offline checks.** The host test runs the production task with simulated time and V4L2 failures.
Before the fix, one failed stop reproduced the 1 / 1,164 / 1,165 counts over the selected polling window.
The fixed worker made zero busy starts, duplicate queues or buffer resets in all four cases.

| Injected condition | Result |
| --- | --- |
| One failed stop | First retry recovered. Only the next complete burst published. |
| Three failed stops | Third retry recovered after 625 ms of simulated delay. |
| Sensor test expired at the failed stop | Cleanup succeeded without another burst or publication. |
| Persistent failure, then a new camera test after the fault cleared | Four total attempts before the pause. Stop succeeded before resampling. |

Host checks also covered output ownership, camera configuration, light sensing, touch and three I²C
fault tests. The Panel10 simulator passed 70 camera lifecycle checks and four CTests covering display
lock recovery, popups and both settings clocks. SDL uses synthetic frames and does not drive CSI.

### COM24 camera retest

**Panel10, P4 v3.2, 2026-12-13.** The [recovery image](panel10-dual-camera-validation.md#panel10-builds)
booted from `ota_0` at `0x20000`. The previous application matched `23d6e355`. The full 32 MiB backup
used device-checked blocks and a whole-chip MD5 comparison. LittleFS matched the HTTP inventory.
Only the active application was written. Readback matched all 6,815,744 slot bytes including the
original tail. Both outside ranges and the entire expected flash image matched separate device digests
before reset. Boot 330 reported `15:04:23`, ELF prefix `edfa8988b`, valid OTA state and no fallback.

| Region | SHA-256 |
| --- | --- |
| Application | `84a936af42bd1ee484a944107ac97c04263ccb7202b334d0f7c3b6cedc04281d` |
| Slot readback | `c412f1293bf48c5b66802a241bf776799aeb94911db0837e14a1f141df886902` |

**Stop recovery remains unverified on hardware.** Across 1,275.959 s of continuous serial capture
there were 58 luma samples (median gap 21.581 s, maximum 21.876 s). There were no logged stop failures,
stop retries, pause messages, failed `QBUF` calls or busy buffer setup warnings. The old 1,165 warnings
followed a failed stop in a different run. Only the host fault tests above exercised all three retries,
the pause after exhaustion and the absence of invalid `STREAMON`, `QBUF` and `REQBUFS` calls.
No faults were forced on COM24. Hardware follow-up needs a natural stop failure and subsequent
sampling and preview without a restart.

**Physical display.** The owner confirmed splash, Wi-Fi initialization, dashboard and touch navigation.
The saved Info page contained an alarm and a slider. With permission we temporarily restored just the
two camera tiles from the 2026-11-29 COM24 layout. Both images froze. The owner saw full-screen white
flashes and black patches, still saw artifacts with the Wi-Fi dialog open and reported occasional
flashes after closing it and returning to the living room. **The display check failed.** After
removing both temporary tiles, the owner saw no more flashes on a regular page. This observation
does not isolate either camera, the LCD or the backlight as the cause.
See [Panel10 dual-camera validation](panel10-dual-camera-validation.md) for the offline
reproduction, buffer ownership checks and the next physical comparison.

**Camera evidence.** Times below are host serial seconds from reset. The panel clock adjusted after boot.
Info was visible from 106.639 to 281.471 s. The Wi-Fi tap was logged at 216.888 s. The local live
worker was present in eight task samples, absent at 228.271–258.368 s and present again at 273.412 s.
An overlay pauses that feed by design. The separate HA snapshot path logged 17 HTTP 200 headers
9.985–10.016 s apart. None of these observations establishes a physical frame change or pinpoints a flash.

At 429.610 s, after the original layout had been restored, an SCCB transaction failed while reading
`V4L2_CID_CAMERA_STATS` (`0x9a0929`, `get_ext_ctrl=108`). Luma was logged again at 437.972 s.
At 687.582 s an I²C timeout accompanied two GT911 read errors. The next luma sample arrived at 696.840 s.
Two later local JPEGs decoded at 640 × 800 with different pixels. No camera images were saved.

At 1,031.557 s the driver reported a busy bus and a software timeout. Eight bus clears failed,
with six more GT911 read errors. The matching ELF places the SCCB call for register `0x4800` at
`0x48010d22`. The line 332 error, `video->ops->start=103` (hex) and `STREAMON failed` at 1,031.746 s
identify the **start** path. The next luma sample arrived at 1,041.046 s. Another local JPEG request
at 1,095.167 s returned 200 and decoded at 640 × 800 without rebooting. The bus owner is unknown.

**Other physical checks.** The owner saw the screen brighten and dim with room lighting. Luma
changed from 6.0 to 86.5 to 5.5. The ambient limit changed from 10% to 71% to 10%. These are
software values. The flip clock, touch wake and subsequent one-tap response were normal.
Voice wake, Chinese question and answer, sound and exit also worked.
Two local wake events and six I²S disable errors for an already disabled channel were logged.
The initial clock sync timed out but the final clock was valid. HA logged 21 failed energy
preference requests. No causal link between these messages and the display failure was established.

**Memory.** Eighty task snapshots at roughly 15 s intervals all reported valid light data.
The table gives sampled minima and the final authenticated inventory at 1,211 s uptime, in bytes.

| Metric | Sampled minimum | Final inventory |
| --- | ---: | ---: |
| Internal free heap | 85,203 | 130,191 |
| Largest internal free block | 41,984 | 71,680 |
| Free PSRAM | 3,646,104 | 7,609,720 |

The allocator's internal low-water mark was 65,316 bytes. A separate JPEG display capture after
layout restoration logged 3,365,312 bytes free in PSRAM and a 3,014,656-byte largest block.
Minimum remaining stack in bytes was 2,972 for `ambient_cam`, 6,164 for the local `ha_camera`
worker, 13,192 for LVGL and 8,288 for HTTP.

**Restoration.** Layout, camera configuration, themes, users and 302 KNX objects matched the
original HTTP responses byte for byte. Both chart bindings remained among 59 widgets on 10 pages.
There were no local history samples to compare. Only time and Wi-Fi signal varied in the settings
response. Login protection, pairing, wake, Chinese font and HA connection remained intact. The KNX
send counter stayed at zero. Neither inventory listed a retained crash.

## Configuration and API

`camera/camera_config.c` validates types, ranges, zones, IDs and URLs. The store
publishes a new generation only after `atomic_file_write()` succeeds. Startup
defaults do not create a file or overwrite a damaged file. Existing runtime
settings, layouts, themes, language, rotation and local backup files are untouched.

`/littlefs/cameras.json` contains local settings plus four source records. Passwords
are retained by stable ID when omitted; changing a credential's destination clears
it. The device file contains the configured secret, like other local credentials;
API reads and downloaded panel backups redact it. A backup restored to a new device
therefore needs its source passwords entered again.

| Route | Purpose |
| --- | --- |
| GET/PUT `/api/camera/config` | Settings, capability flags and defaults; PUT saves a partial local update or replaces the source list |
| GET/PUT `/api/cameras` | Alias for the same settings document |
| GET `/api/camera/status` or `/api/camera/motion` | Scalar status, test countdown and per-zone diagnostics |
| GET `/api/camera/snapshot?id=local` | Built-in JPEG; a saved ID selects that source |
| GET `/api/camera/stream` | Built-in MJPEG, requiring both output switches |
| POST `/api/camera/test` | Existing 30-second sensor test, no request body |

All routes use `http_guard_handle`; the guard's authentication and activity
accounting are unchanged. Status polling can therefore count as editor activity;
close the Cameras page before testing idle wake behaviour. Image responses are
`no-store`. Source HTTP requests reject redirects, cap JPEGs at 1 MiB, validate
complete JPEG markers and bound reads. HA credentials are used only for its
configured proxy; other URLs receive only their own optional Basic credentials.
Only panel10 enables built-in JPEG output. Other variants keep their existing
sensor behaviour and can use saved external sources.

## Checks

- Host tests: config validation/defaults/password handling, motion zones/debounce,
  image transforms, actual ambient driver, output gating/expiry, credential isolation,
  malformed JPEGs, stream cancellation and memory ownership.
- Web tests: real editing events to saved JSON, reload/reset, source tile binding,
  opt-in defaults, preview expiry and backup round trips.
- `tools/check_camera_editor.py`: real browser, synthetic local server, controls
  within their own groups at 1440 and 390 pixels; optional `--output` captures.
- LVGL `--regression controls`: native camera/full-screen lifecycle and clearing
  pictures when output is disabled, using synthetic frames.
- ESP-IDF 6.1 `panel10` build. None of these checks establishes physical capture
  quality, sustained frame rate, DMA coexistence or device stability with output on.

Before hardware acceptance, preserve settings/layout/backups, confirm source stamp
and valid OTA state, then exercise manual output opt-in, both sizes, stream stop,
image controls, each zone, IP/HA source authentication and source removal. Recheck
light/approach/night wake with output both off and on, and record internal heap,
camera task stack, watchdog and crash status. Preserve English, Classic Emoji and
the owner's current screen/touch orientation; confirm physical behaviour with the owner.

On 2026-10-28, the COM24 LCD-X unit passed four-angle JPEG decoding at both sizes
and three MJPEG frames per angle. The real browser followed all four output sizes
and stopped its preview after 30.33 seconds without extending the deadline.
The app-only build (`6298ed52-dirty`, image SHA256 prefix `f4e0f933`) ran from
`ota_1` with valid OTA state; its served editor bundle matched the build byte for
byte. Settings, layout, voice preferences and recorded local backups were preserved.
The only restart in this trial was the expected OTA restart, with no retained crash.
The output regression also checks source-pixel corners after sensor-pose correction:
identical frame dimensions cannot distinguish an upright image from an inverted one.
The owner confirmed upright, correctly proportioned pictures at all four display
angles after the correction, then restored the 90-degree setting. Its layout
projection matched the pre-update 90-degree layout exactly.

The same build passed the built-in snapshot/live tile and full-screen trial at
display setting 90. The owner confirmed pictures, orientation, touch and two
open/close cycles. Page hiding stopped the image worker and capture demand;
returning restarted them. The temporary page was removed and the six original
pages matched the backup. The 485-second trial had no reboot or retained crash;
resource readings and scope are in [Camera streaming](camera-streaming.md).
