<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Panel10 I2C validation

COM24 hardware validation on 2026-11-24 of the bounded touch-I2C correction,
using the existing Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 LCD-X Rev3.2 panel
at `192.168.71.76`. The root cause and host fault-injection coverage are in
[Editor workspace validation](editor-workspace-validation.md#i2c-stall-follow-up).
The [December 4 follow-up](#december-4-follow-up) covers a different image
and separates the archived observations from the offline fixes.

## Firmware and baseline

The installed candidate is the previously built `panel10` image, application
stamp **Nov 24 2026 22:04:08**, source `999c432e-dirty`, v0.9.2, ESP-IDF 6.1.1.
It includes the Settings Inspector correction. No rebuild was performed for
this trial; the manifest's production-source and artifact hashes were checked.

- Application SHA256: `94654d4cc814b726400317a07855035be11ad4fd43ed45879788e2d043932175`.
- Matching ELF SHA256: `7c661ccb370b7b566ab1ca0b419041b1e32dfb4db59988085b30dba992283cbc`.
- Application size: 6,796,320 bytes; unchanged app slot: 6,815,744 bytes.

Before opening COM24, authenticated HTTP snapshots archived the layout,
settings, users, themes, languages, camera/KNX configuration, voice settings,
version/tasks, reboot history, OTA state and bounded log. Anonymous layout
access returned HTTP 401. The baseline was boot 256, valid `ota_0`, running
the **Nov 23 2026 23:24:18** application.

Both retained crash payloads were downloaded by ID and verified by SHA256:

- `e8799e408f4523523eb1153881b09dc66a29330db03b7d28be488c11284eaccf`.
- `6c527973acb732c21b187f8b06a602790d9db520a08a379210beaecbede34eeb`.

Their matching pre-fix ELF is `9a3b977259c376ebbc4ba2b2d4a10bac7ee3bfcafd63be52acf02a394f01419f`.
Offline GDB again located the LVGL touch read at GT911-compatible status
register `0x814e`, reaching `s_i2c_send_commands` with `ticks_to_wait=4294967295`.
These are pre-flash failures, not crashes of the corrected image. The reboot
history records previous runs of 128 and 1,484 seconds, in addition to the
original 135-second failure. No retained report was deleted.

The baseline has 9 pages and 41 widgets. Its settings are English,
`Asia/Shanghai`, 12-hour time, Glow, a flip-clock saver after 180 seconds,
and night mode disabled with a stored 23:00 start. Local camera output,
stream permission and advanced motion detection are already enabled;
the trial does not enable them or change any settings.

## Backup and application write

The identified ESP32-P4 flasher stub verified the installed partition table
and archived metadata/NVS, the 256 KiB coredump partition, all 19,529,728 bytes
of LittleFS and the complete previous application slot. Archive hashes were
checked against flash digests before writing. LittleFS was mounted read-only
on the host: the layout is 10,392 bytes and settings 1,472 bytes.

The backup contains **no `.grph` history files**, and the layout has no graph
widgets. Full storage preservation can be checked, but there are no chart
history samples for a per-record comparison.

Only `ota_0` at `0x20000` was written. The complete slot was read back before
booting: SHA256 `d4bba80a67a69d07c737c77f9ffdd06b41cda94c01adea1dbb149d2475adb38a`.
The application prefix exactly matches the pinned image. Metadata/NVS,
coredump, LittleFS, the inactive slot and the unwritten active-slot tail all
matched their pre-write digests. No partition table, bootloader, OTA selection
or device setting was written by the test tools.

## Startup and shared-bus observation

The serial capture lasted **365.017 seconds**, starting immediately before
the authorized reset. It contains one application load from `0x20000`, the
matching ELF prefix `7c661ccb3`, and no subsequent reset. HTTP confirmed the
new application stamp, boot 257, valid OTA state and safe mode disabled.
There is no rollback evidence.

| Event | Capture-relative time |
| --- | --- |
| Application loaded | 1.368 s |
| Splash / Wi-Fi initialization | 9.166 s |
| First network time synchronization and HTTP service | 19.047 s |
| Touch initialized | 19.048 s |
| Splash hidden | 21.834 s |
| OV5647 ready, 800 × 640 | 28.415 s |

These are software/log timings from the host's reset/capture start, not an
optically measured LCD first frame. The owner confirmed the Wi-Fi prompt and
normal transition to the dashboard. No video timing was taken.

The capture contains **zero** I2C NACK, I2C timeout, SCCB/STREAMON failure,
LVGL lock-timeout, task-watchdog trigger, UI-watchdog stall or panic/restart
messages. Eight successful status samples between capture seconds 40 and 300
reported zero-second LVGL/runtime heartbeat ages, camera ready/not failed and
valid motion sensing. Samples at 120, 135 and 150 seconds bracket the original
135-second failure. The earlier 128-second failure is covered too.

**Sampling exception:** the ninth HTTP status request, scheduled at capture
second 360 with a four-second client timeout, raised `TimeoutError`. The
serial capture contains no matching bus/watchdog failure. A subsequent full
snapshot at device uptime 383 seconds succeeded on the same boot with both
heartbeat ages zero. The cause of that individual HTTP timeout is unresolved;
the record does not describe all nine polls as successful or infer a Wi-Fi
disconnect from it.

Advanced motion sensing remained enabled throughout. Five additional status
reads at uptimes 238–299 seconds reported camera ready/not failed and live UI
heartbeats. The output sequence was zero while no image client was consuming
frames; it is not a motion-sampling counter. Later, two ordinary authenticated
camera snapshot reads at uptimes 1,072 and 1,076 seconds succeeded (57,113 and
54,157 bytes), with output sequence 1 → 6 and both heartbeat ages still zero.
Only frame hashes and status were kept, not indoor camera imagery.

The log also contains two hardware JPEG-header decode errors followed by the
existing software-decoder fallback, and periodic HA energy-preference request
warnings. These belong to HA cover/preferences handling, not the local camera
or touch-I2C path. They were recorded without expanding this trial into fixes
for those separate paths.

## Editor and preservation checks

Chrome loaded the installed editor directly from the panel and logged in as
the existing administrator. A browser-local saved location restored Settings.
The test deliberately held the **real** layout response for 1.983 seconds:
before, during and after that delay, both Layout inspector cards stayed hidden
and the Settings actions stayed visible. Three Layout/Settings round trips,
explicit rerender, Device/HA section selection and Reload Settings passed.
Returning to Layout retained the page, widget ID and selected widget content.
The loaded layout model was unchanged; there were no browser page errors.

Desktop (1280-pixel) and narrow (390-pixel) browser captures were saved. This
is a real-panel browser check with a controlled response delay, not proof of
a naturally occurring two-second network delay. No response data was mocked.
The Save action remained visible; no settings save was sent in this trial.
Earlier save-path and synthetic/local regression coverage remains in the
[preceding record](editor-workspace-validation.md).

The first screenshots at uptimes 223 and 226 seconds showed an open Wi-Fi
information popup, **not the screensaver**. The owner confirmed opening it
manually, closed it and let the unchanged 180-second idle interval elapse.
Those initial images are retained as popup evidence and not counted as a
successful flip-clock capture.

After that interval, two 1280 × 800 LVGL snapshots at uptimes 1,332 and
1,335 seconds show the centered flip clock, Tuesday, `2026/11/24` and PM,
with seconds advancing from 53 to 55. The owner separately confirmed normal
physical flipping, wake touch and page switching, without unintended control
activation. Software snapshots alone do not establish physical display/touch
behavior. Camera sensing remained enabled during these checks.

The final authenticated snapshot at uptime **1,404 seconds** still reported
boot 257, the pinned firmware, valid `ota_0`, HA authenticated and no additional
crash IDs. Both downloaded retained crash payloads exactly match their
pre-flash copies. The editor's warning banner refers to those old reports;
it is not evidence of a new crash in this trial.

Page/widget content, user/login protection, theme collections, languages,
camera/KNX configuration, license and voice configuration compared equal.
The final settings differed only in live `time.local_time`; the intermediate
post-window comparison also recorded a live `wifi.rssi_dbm` change. The
English/Shanghai/12-hour/Glow/180-second flip-clock configuration and stored
night settings above are unchanged. Only the authorized reset advanced the
boot counter. The final read-only check is additional evidence, not an
extension of the continuously recorded 365-second serial interval.

## Coverage limits

- No NACK, persistent-bus-busy condition or transfer timeout occurred in this
  hardware window. The finite wait, FSM/mutex release, gesture cancellation,
  allocation cleanup and post-fault refresh paths remain covered by the
  earlier host fault-injection tests, not by an induced physical bus fault.
- The configured 50 ms timeout is an IDF per-wait budget, not a measured
  end-to-end touch callback bound. No bus analyzer or electrical fault
  injection was used; the original NACK's physical cause remains unknown.
- This is one authorized start. It is not repeated-start or long-duration
  qualification and does not qualify other hardware variants.
- The isolated four-second HTTP sampling timeout remains unexplained.
- There were no per-record chart-history samples to compare.

The storage-preservation helper's 8 local regressions passed before the write.
Existing source/firmware regressions were not rerun because the exact archived
image was used without production changes. No firmware rebuild, crash-report
deletion, commit or push was performed.

## Evidence location

Private raw evidence remains in
`.local/validation/panel10-i2c-com24-2026-11-24/`.
It includes the pinned image/ELF, HTTP snapshots, retained crash payloads and
GDB stacks, raw partition backups, flash/readback results and serial logs.
It is excluded from Git because it contains device data.

`audit.json` checks the pinned image, whole-slot readback, protected-region
digests, logical comparisons, retained crash payloads and browser results.
`runtime-samples.json` preserves the failed 360-second poll as well as the eight
successful samples; `camera-output-check.json` covers the later actual frames.
`owner-confirmations.json`, `final-saver/` and `browser-workspace.json` separate
owner observations, LVGL captures and controlled browser checks. The older
`saver/` captures show the Wi-Fi popup and must not be reused as clock evidence.

## December 4 follow-up

The following observations come from the **2026-12-04 COM24** archive
(`.local/validation/com24-b76c0da`). The offline investigation did not connect
to the device. The installed `b76c0daa` application, built at 11:27:18, is
6,749,632 B with 66,112 B free per OTA slot. Its descriptor at offset 0xb0
matches ELF SHA-256
`d1a31c7160c1b46b5b4d181b9bc135c8b4eca1da07dda128e0c7fcc7756ecb60`
and the UART hash prefix.

### Shared bus

| UART elapsed | Device time | OV5647 stats error | Touch read error | Next successful light reading |
| --- | --- | --- | --- | --- |
| 101.120 s | 11:45:13.174 | Yes | Yes | 11:45:27.264 |
| 116.186 s | 11:45:28.239 | Yes | None logged | 11:45:48.622 |
| 273.046 s | 11:48:05.094 | Yes | Yes | 11:48:18.568 |
| Outside capture | 11:49:25.396 | Yes | None logged | 11:49:44.672 |

The first three events appear in both the 300.05 s UART capture and the
retained log. The fourth appears only in the retained log. Each coincides
with an SCCB register read failure for `V4L2_CID_CAMERA_STATS` (0x9a0929).
In the matching ELF, line 234 reports the GT9271 status read of register
0x814e at 0x48223b94 through the GT911-compatible driver. The ELF
places the SCCB read at 0x4819b7a8, the GT911 read at 0x48223b2e and
`s_i2c_synchronous_transaction` at 0x48297e9a. These are function entry
addresses. No sampled call stacks, bus owner or raw interrupt bits were logged.

ESP-IDF 6.1.1 serializes transfers. A peripheral timeout or arbitration loss
produces the same event. A failed transaction can return
`ESP_ERR_INVALID_RESPONSE` (0x108). Bus semaphore acquisition timeout takes
a separate path. The ISP and ambient sampler both request statistics, but
all four events fell between scheduled light samples. The ISP is the more
likely caller. The records do not establish which transfer triggered the
interrupt, an electrical cause or a deadlock. The previous firmware log
also contained master timeouts.

Touch polls every 10 ms with a 50 ms transaction setting. Camera SCCB uses
500 ms. IDF can apply these limits to successive waits and allows a separate
50 ms bus clear. They do not bound an entire scan or LVGL lock hold. Failed
transfers reset the controller and release the semaphore. A subsequent
transfer clears the bus if needed. An unknown touch scan holds a gesture
briefly, then cancels it after repeated failures until a clean release.
No bus timing or touch policy was changed.

No LVGL lock timeout or watchdog restart appeared in the UART window.
Later page frames and a network-icon tap at 11:49:27 corroborate recovery.
The operator confirmed touch wake and page switching. No physical latency
or missed-touch count was measured.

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
