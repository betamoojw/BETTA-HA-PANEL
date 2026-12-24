<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Panel10 I2C validation

**2026-11-24 · COM24** · Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 LCD-X Rev3.2 at `192.168.71.76`.
This trial checked the firmware with bounded touch-I2C waits.
[Editor workspace validation](editor-workspace-validation.md#i2c-stall-follow-up) covers the stall
and host fault injection. The [December 4 follow-up](#december-4-follow-up) distinguishes a
different installed image from subsequent offline fixes. The
[December 24 startup trace](panel10-touch-startup-validation.md) covers eight consecutive touch read failures.

## Firmware and baseline

The archived `panel10` image **Nov 24 2026 22:04:08** (`999c432e-dirty`, v0.9.2, ESP-IDF 6.1.1)
included the Settings Inspector fix. The trial verified production sources and artifacts against
the manifest without rebuilding.

- Application SHA256: `94654d4cc814b726400317a07855035be11ad4fd43ed45879788e2d043932175`.
- Matching ELF SHA256: `7c661ccb370b7b566ab1ca0b419041b1e32dfb4db59988085b30dba992283cbc`.
- Application size: 6,796,320 bytes in an unchanged app slot of 6,815,744 bytes.

Before opening COM24, authenticated HTTP reads archived layout, settings, users, themes, languages,
camera/KNX and voice configuration, version/tasks, reboot history, OTA state and the bounded log.
Anonymous layout access returned HTTP 401. Boot 256 ran **Nov 23 2026 23:24:18** in valid `ota_0`.

The two pre-flash crash payloads were downloaded by ID, verified by SHA256 and retained on the device.

- `e8799e408f4523523eb1153881b09dc66a29330db03b7d28be488c11284eaccf`.
- `6c527973acb732c21b187f8b06a602790d9db520a08a379210beaecbede34eeb`.

The pre-fix ELF matched `9a3b977259c376ebbc4ba2b2d4a10bac7ee3bfcafd63be52acf02a394f01419f`.
Offline GDB again traced the LVGL touch read of GT911-compatible status register `0x814e` to
`s_i2c_send_commands` with `ticks_to_wait=4294967295`. Reboot history added runs of 128 and
1,484 seconds to the original 135-second failure. All preceded the correction.

The baseline had 9 pages and 41 widgets. The panel used English, `Asia/Shanghai`, 12-hour time,
Glow and a flip clock after 180 seconds. Night mode was off with a stored 23:00 start. Local camera
output, stream permission and advanced motion detection were already on. Settings stayed unchanged.

## Backup and application write

The ESP32-P4 flasher stub verified the installed partition table and archived metadata/NVS,
the 256 KiB coredump partition, all 19,529,728 bytes of LittleFS and the entire previous app slot.
Archive hashes matched flash digests before writing. The host mounted LittleFS read-only and found
a layout of 10,392 bytes and settings of 1,472 bytes. With **no `.grph` history files** or graph widgets,
the trial could verify full storage preservation but had no individual chart samples to compare.

Only `ota_0` at `0x20000` was written. Before boot, the full-slot readback had SHA256
`d4bba80a67a69d07c737c77f9ffdd06b41cda94c01adea1dbb149d2475adb38a`.
Its prefix matched the pinned application. Metadata/NVS, coredump, LittleFS, inactive slot and
unwritten active-slot tail matched pre-write digests. The tools left the partition table,
bootloader, OTA selection and settings untouched.

## Startup and shared-bus observation

Serial capture began just before the authorized reset and lasted **365.017 seconds**. It showed
one load from `0x20000`, matching ELF prefix `7c661ccb3` and no further reset. HTTP confirmed
the new stamp, boot 257, valid OTA state and safe mode off. No rollback was evident.

| Event | Capture-relative time |
| --- | --- |
| Application loaded | 1.368 s |
| Splash / Wi-Fi initialization | 9.166 s |
| First network time synchronization and HTTP service | 19.047 s |
| Touch initialized | 19.048 s |
| Splash hidden | 21.834 s |
| OV5647 ready, 800 × 640 | 28.415 s |

Times come from host logs relative to reset/capture start. The owner confirmed the Wi-Fi prompt
and normal transition to the dashboard. No video or optical first-frame timing was available.

Serial logged **zero** I2C NACKs, I2C timeouts, SCCB/STREAMON failures, LVGL lock timeouts,
task-watchdog triggers, UI-watchdog stalls or panics/restarts. Eight status samples between
capture seconds 40 and 300 showed both LVGL/runtime heartbeat ages at zero, camera ready without
failure and valid motion sensing. Samples at 120, 135 and 150 seconds bracketed the previous
135-second failure and covered the earlier 128-second event.

**Sampling exception.** The ninth HTTP poll at capture second 360 hit the four-second client
timeout (`TimeoutError`). No matching bus or watchdog failure appeared on serial. At 383 seconds
of uptime a full snapshot succeeded on the same boot with both heartbeat ages zero. The cause
remains unknown. This timeout alone cannot establish a Wi-Fi disconnect.

Advanced motion sensing stayed enabled. Five more reads at uptimes 238–299 seconds showed a
ready camera without failure and live UI heartbeats. The output sequence stayed at zero without
an image client. It does not count motion samples. Two authenticated camera snapshots
at uptimes 1,072 and 1,076 seconds returned 57,113 and 54,157 bytes. Output advanced 1 → 6 and
both heartbeat ages stayed zero. Only frame hashes and status were retained.

The HA cover path logged two hardware JPEG-header decode errors followed by software fallback.
Periodic HA energy-preference requests also raised warnings. Both paths were separate from the
local camera and touch-I2C investigation and were left unchanged.

## Editor and preservation checks

Chrome logged in to the panel editor with the existing administrator account. Browser-local
navigation restored Settings. Holding the **real** layout response for 1.983 seconds kept both
Layout inspector cards hidden and Settings actions visible before, during and after the delay.
Three Layout/Settings round trips, explicit rerender, Device/HA selection and Reload Settings
passed. Layout retained the page, widget ID, selected content and model. No page errors occurred.

Desktop (1280-pixel) and narrow (390-pixel) captures used unmodified responses with a controlled
delay. Natural two-second latency was unverified. Save stayed visible without a settings write.
The [preceding record](editor-workspace-validation.md) covers saving and synthetic/local regressions.

- At uptimes 223 and 226 seconds the first screenshots showed a **Wi-Fi information popup**.
  The owner confirmed opening it manually, closed it and waited the unchanged 180-second idle
  interval. These captures count only as popup evidence.
- Two 1280 × 800 LVGL snapshots at uptimes 1,332 and 1,335 seconds showed a centered flip clock,
  Tuesday, `2026/11/24`, PM and seconds advancing from 53 to 55. The owner independently confirmed
  physical flipping, touch wake and page switching without unintended control activation.
  Camera sensing remained enabled. Snapshots alone cannot verify display or touch behavior.

At **1,404 seconds** of uptime the final authenticated read still showed boot 257, the pinned
firmware, valid `ota_0`, HA authenticated and no new crash IDs. Both retained payloads matched
their pre-flash copies exactly. The editor warning referred to these old reports.

Page/widget content, user/login protection, themes, languages, camera/KNX settings, license and
voice configuration matched. Only live `time.local_time` differed in final settings. An intermediate
comparison also saw `wifi.rssi_dbm` change. English/Shanghai/12-hour/Glow, the 180-second flip clock
and stored night settings were intact. Only the authorized reset advanced the boot counter.
The final read-only check fell outside the continuous 365-second serial window.

## Coverage limits

- Hardware saw no NACK, persistent busy bus or transfer timeout. Earlier host fault injection
  covered finite waits, FSM/mutex release, gesture cancellation, allocation cleanup and refresh
  after a fault.
- The 50 ms IDF budget applies per wait. End-to-end touch callback time was unmeasured.
  No bus analyzer or electrical fault injection was used. The original NACK's physical cause is unknown.
- One authorized start leaves repeated starts, long runs and other hardware variants unqualified.
- The four-second HTTP timeout remains unexplained. No chart history samples were available.

The storage-preservation helper passed 8 local regressions before writing. The trial reused the
unchanged archived image, so existing source/firmware regressions were not repeated. There was
no rebuild, crash-report deletion, commit or push.

## Evidence location

`.local/validation/panel10-i2c-com24-2026-11-24/` holds the pinned image/ELF, HTTP snapshots,
crash payloads, GDB stacks, partition backups, flash/readback results and serial logs outside Git
because they contain device data.

- `audit.json` checks the image, full-slot readback, protected-region digests, logical comparisons,
  retained crash payloads and browser results.
- `runtime-samples.json` includes the failed 360-second poll and eight successes.
  `camera-output-check.json` covers the later frames.
- `owner-confirmations.json`, `final-saver/` and `browser-workspace.json` separate physical observations,
  LVGL captures and controlled browser checks. The older `saver/` captures show only the Wi-Fi popup.

## December 4 follow-up

Offline analysis used the **2026-12-04 COM24** archive (`.local/validation/com24-b76c0da`) without
device access. The installed `b76c0daa` build at 11:27:18 was 6,749,632 B with 66,112 B free per OTA
slot. The descriptor at offset 0xb0 matched the UART hash prefix and ELF SHA-256
`d1a31c7160c1b46b5b4d181b9bc135c8b4eca1da07dda128e0c7fcc7756ecb60`.

### Shared bus

| UART elapsed | Device time | OV5647 stats error | Touch read error | Next successful light reading |
| --- | --- | --- | --- | --- |
| 101.120 s | 11:45:13.174 | Yes | Yes | 11:45:27.264 |
| 116.186 s | 11:45:28.239 | Yes | None logged | 11:45:48.622 |
| 273.046 s | 11:48:05.094 | Yes | Yes | 11:48:18.568 |
| Outside capture | 11:49:25.396 | Yes | None logged | 11:49:44.672 |

The 300.05 s UART capture and retained log share the first three events. Only the retained log
shows the fourth. All four coincide with an SCCB read failure for `V4L2_CID_CAMERA_STATS` (0x9a0929).
In the matching ELF, line 234 reports the GT9271 status read of register 0x814e at 0x48223b94
through the GT911-compatible driver. Function entries were 0x4819b7a8 for the SCCB read,
0x48223b2e for the GT911 read and 0x48297e9a for `s_i2c_synchronous_transaction`. No sampled
call stacks, bus owner or raw interrupt bits were logged.

ESP-IDF 6.1.1 serializes transfers. Peripheral timeouts and arbitration loss produce the same
event. Failed transactions can return `ESP_ERR_INVALID_RESPONSE` (0x108). Bus semaphore timeouts
take a separate path. The ISP and ambient sampler both request statistics. All four events fell
between scheduled light samples, making the ISP the likelier caller. The triggering transfer,
electrical cause and possible deadlock remain unconfirmed. The previous firmware also logged
master timeouts.

Touch polls every 10 ms with a 50 ms transaction setting. Camera SCCB uses 500 ms. IDF can apply
each limit to successive waits and allows a separate 50 ms bus clear. Neither bounds a complete scan
or LVGL lock hold. Failed transfers reset the controller and release the semaphore. The next transfer
clears the bus if needed. An unknown touch scan briefly holds the gesture. Repeated failures cancel
it until a clean release. Bus timing and touch policy stayed unchanged.

UART showed no LVGL lock timeout or watchdog restart. Later page frames and a network-icon tap at
11:49:27 corroborate recovery. The operator confirmed touch wake and page switching. No physical
latency or missed-touch count was measured.

### Three image paths

- **Remote camera stills.** At 20.759 and 20.776 s the hardware parser
  rejected the same downloaded JPEG before and after metadata removal.
  Software decoding was attempted. At 28.217 s the local OV5647 was detected.
  In the later retained log, 24 more downloads produced 48 parser errors
  and 10 explicit software out-of-memory failures. Display success for the
  other 14 and the startup image is unconfirmed. The original headers are
  unavailable. SOF1 and SOF2 reproduce the hardware limitation and now go
  directly to stb on P4. Baseline and MJPEG paths retain their existing behavior.
- **Local camera output.** The log contains 32 failed 1,089,536 B JPEG
  output allocations. An 800 × 640 frame now permits one 321,536 B fallback
  buffer, still needs 1,024,000 B of RGB input, and rejects an oversized
  result. After encoding, the cache shrinks to the actual length when possible.
- **LCD screenshots.** Three PNG attempts failed at zero-based band 19.
  The largest free block was 75,776 B for a 122,880 B request. Early free
  PSRAM was 2,610,460 B, below the 3,072,000 B raw frame alone. Three JPEG
  scratch allocations of 1 MiB failed. A later PNG succeeded with a
  761,916 µs display lock hold. Changes in available PSRAM and the operator's
  change of wake word do not establish causation. See the
  [revised capture budgets](screenshot-resources.md#panel10-memory-model).

### Offline checks and remaining measurements

Windows host tests passed for the IDF bus event, NACK/busy, semaphore timeout,
reset, release, subsequent read and gesture recovery. The ambient control
failure test resumed sampling. The camera output and JPEG parser suites
passed 2,540 and 3,345 checks respectively. The three JPEG band tests and
five adapter tests passed. Four CTests passed, including lock recovery and
three screenshot cases. The 1280 × 800 case compared four real LVGL
compositions with and without lossless packing.

Host screenshot runs passed 353 cases with LVGL LZ4, also under UBSan,
353 with the test codec, 269 without JPEG and 311 without LZ4.
With a 2,610,460 B budget, measured application buffer peaks were 1,287,752 B
for PNG and 2,336,328 B for JPEG with simulated hardware. Both later saved
screenshots round-tripped pixel for pixel. The failed frames were not saved.

Windows built `panel10` at `b76c0daa-dirty` with ESP-IDF 6.1.1.
Only the temporary component manager copy needed a like-for-like version
comparison for offline resolution. Ninja used response files. All 43 component
entries, the dependency lock, effective sdkconfig and partition table matched.
The BIN is **6,755,392 B** (+5,760 B), leaving **60,352 B** per 6,815,744 B
OTA slot. SHA-256 is
`1cbcfc99dc94034a49b3927abad06d029566df49a77511968091cb6c269a4439`.
The BIN, matching ELF, MAP and digests are in `.local/validation/panel10-b76c0da-offline`.

On hardware, correlate task and transfer timing with an SDA/SCL trace before
changing bus parameters. With camera and voice active, check image updates,
JPEG decoding, compact-capture lock time, HTTP stack headroom, touch latency
and recovery after a failed screenshot. Software decoding can still exhaust
PSRAM. No hardware result above qualifies the offline candidate.
