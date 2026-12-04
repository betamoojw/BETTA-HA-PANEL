<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 camera and white flashes

On 2026-12-04 the operator of a [Waveshare 10.1-inch panel](../hardware/panel10.md)
reported intermittent full-screen flashes on Info. **The cause remains open.**
The tests below separate camera activity from the network dialog. No display
timings, operating clocks, permissions or saved settings were changed.

## Two separate observations

The earlier local video `info_page_flashing_white.mp4` contains 325 frames
at 30 fps. Its SHA-256 is
`59fa06d46bd273b137fffc20d4d92d638634f0d2b476889ec682f3568babad42`.
Its time origin is the first video frame. It cannot be aligned to the later boot log.

Windows Media Foundation decoded NV12 in memory. In the panel interior
(x 140–939, y 100–599 inclusive), median frame mean Y was 91.0 on the
8-bit scale. At frames 130, 168 and 299 (4.333, 5.600 and 9.967 s from
frame zero) it reached 208.3, 216.5 and 209.5. At least 99.4% of this
area reached Y ≥ 160. The off-panel strip (x 1100–1249, same rows)
stayed within 1.2 of its median of 45.6. Frames 205–206 show a weaker
brightening at 6.833–6.867 s. Exposure and rolling shutter limit optical timing.

The later COM24 test ran `dev` commit `ef393a48`, BIN prefix `570ec35e`.
The operator saw flashes stop with the Wi-Fi dialog open and resume on
closing it. Both camera pictures remained visible. Serial timestamps below
are host receipt times in seconds since reset.

| Time | Logged observation |
| --- | --- |
| 264.615, 375.973, 557.232 | I²C timeouts followed by camera control read failures. The first two also had GT911-driver touch read failures. Bus ownership unknown. |
| 709.020 / 709.397 | Info shown / software frame completed. All three timeouts preceded Info. |
| 876.173 | Network icon tapped. Dialog closure and individual flashes have no timestamps. |
| 961.227 | Two log lines for one failed 1,024,000-byte JPEG allocation, after the first flash report. Stream and outcome for that frame unknown. |

The 1,000.039 s log contains no DSI underrun, display lock timeout or
watchdog restart. Between 717.033 and 997.172 s there were 29 successful
HA camera HTTP headers spaced 9.931–10.167 s apart, including across
the dialog event. HTTP success alone cannot establish image presentation.

## Source review

- The [local camera](local-camera.md) worker fetches JPEG data, decodes into
  a separate buffer and frees the compressed copy. One pending frame moves
  under a mutex to the UI. The UI drops the previous LVGL cache entry,
  assigns the new descriptor and releases the old pixels. Cancellation
  releases the UI reference while the worker retains its own until exit.
  A failed decode does not publish a new image.
- The dashboard polls the [live feed](camera-streaming.md) every 200 ms.
  Normally a visible overlay stops that stream. Local fetches wait at least
  500 ms between iterations. The local JPEG demand expires after 4 s.
  Ambient sensing can continue. The independent HA snapshot timer stays at 10 s.
- Panel10 uses CPU rotation and two native RGB565 buffers. The last dirty
  region triggers a whole-frame submission. ESP-IDF 6.1.1 writes back the
  2,048,000-byte frame and selects the scanout buffer. The display waits
  for two subsequent DMA completions before reusing the old front, with a
  one-second deadline, then repairs the previous dirty bounds. No premature
  reuse or full-screen white fill was demonstrated.

The dialog changes both preview activity and composition. Camera traffic,
memory contention, delayed scanout and backlight changes remain hypotheses.
Software snapshots cannot verify LCD scanout or physical light output.

## Opt-in diagnostic

The diagnostic is **off by default**. The [firmware build](build.md) includes
it only when `BETTA_PANEL10_CAMERA_DIAG=1` at configure time and rejects
other board profiles with this option. Archive each build separately.
Reconfigure after changing the environment. Unsetting the flag alone cannot
change an existing BIN. The release packager checks the finished image.

```powershell
$env:BETTA_PANEL10_CAMERA_DIAG = '1'
.\scripts\build.ps1 panel10 reconfigure build
# Archive the diagnostic BIN, ELF and MAP before rebuilding.
Remove-Item Env:BETTA_PANEL10_CAMERA_DIAG
.\scripts\build.ps1 panel10 reconfigure build
```

The first good local camera frame on the active dashboard starts one timed
trial per feed instance. Full-screen viewers are excluded. The trial holds
automatic ambient adjustments at the current brightness, including on taps.
Dimming, sleep and explicit brightness changes take priority. Permissions
and camera configuration generations remain authoritative. A hidden feed,
loss of permission, another overlay or deletion ends the trial. A network
dialog also ends it before the resume phase.

## Optical trial procedure

1. Obtain approval before any device update. Verify the board and active
   slot, back up and verify Flash and user data, and keep the matching ELF.
   Verify the diagnostic BIN by hash and look for the startup banner.
   Leave the layout, camera, HA and assistant settings unchanged.
2. Use a static, non-private scene, stable illumination and a newly awakened
   panel with a single visible local feed. Disconnect other viewers and
   local consumers. Capture serial locally and
   observe the LCD. To time flashes without recording camera images, use
   a light sensor over a static dark header region and timestamp it against
   the serial receiver. Record clock alignment and uncertainty. Operator
   observations alone identify phases, not exact flash times.
3. Enter Info. Follow the logged phase markers. Use the sequence below
   and compare equal settled intervals. Allow at least five seconds after
   freeze or resume for in-flight requests and local JPEG demand to settle.

| Seconds from first frame | Local preview | Network dialog | Purpose |
| --- | --- | --- | --- |
| 0–20 | Running | Closed | Establish that the symptom occurs |
| 20–40 | Frozen on last frame | Closed | A. Remove preview updates alone |
| 40–60 | Running again | Closed | Verify fresh frames and repeat the baseline |
| 60–90 | Running | Open manually | B. Add the dialog alone |
| 90–120 | Running | Close manually | Repeat the baseline |

4. Confirm no local fetches or preview updates once A settles, and continuing updates during B.
   Verify the HA request cadence and constant backlight command throughout.
   Count flashes in each settled interval. Reject runs with dropped trace
   events, missing phase markers, unexpected backlight changes or a stalled
   stream. If the baseline does not flash, the comparison is inconclusive.
5. At 120 s ordinary behavior resumes. Stop sooner by leaving the page.
   Verify touch, both camera images and original settings. Recreate the
   feed to repeat. Obtain approval before restoring the normal firmware.
   A fix requires repeated flash-free observations on the physical LCD
   with both sources updating and the dialog closed.

## Reading the serial trace

Each `cam_diag` sample carries device microseconds since boot, an event
and two integers. Sort by device time. The writer runs outside the display
lock. The 32-slot queue never waits for space. Overflow reports lost records.
No pixels, camera URLs or JPEG files are logged by the diagnostic.

| Event | Values |
| --- | --- |
| `begin`, `backlight` | Last accepted brightness at start, or requested percentage and driver result |
| `freeze`, `resume`, `end`, `abort` | Elapsed LVGL milliseconds at a phase change, or final phase number |
| `network` | 1 on creation, 0 on deletion |
| `fetch`, `decode_fail`, `preview` | JPEG bytes and fetch status, failed decode length, or installed image width and height |
| `dpi_submit` | DMA sequence and count of bright samples on an 8 × 8 grid just before submission |
| `dpi_sample` | Latest DMA callback interval in µs and cumulative outlier count, sampled on submission |
| `dpi_interval` | First outstanding outlier end time modulo 2³² µs (reinterpret as unsigned), followed by interval in µs |
| `dpi_timeout`, `dpi_error` | Submitted and current sequence, or current sequence and driver error |

The programmed 80 MHz and 880 × 1326 total clocks imply 14.586 ms per
frame. Intervals outside 8–25 ms are diagnostic flags. They are reported
at the next submit and may be coalesced or missed at shutdown. Keep the
native DSI underrun messages. A rise in bright samples (approximate luma
≥ two thirds of full scale) suggests the submitted image itself brightened.
No rise cannot exclude changes between samples or after submission.
The trace adds overhead and cannot measure LCD timing or detect every flash.

## Offline results on Windows

Both builds used `ef393a48-dirty`, the same ESP-IDF 6.1.1, effective
sdkconfig, 43-component lock, variant manifest and partition table as
the COM24 baseline. A process-local version comparison normalized the
component manager's locked version to a string to avoid resolving newer
dependencies. BIN, matching ELF, MAP and checksums were archived locally.
The normal build ran last and contains no diagnostic trace.

| Image | BIN bytes | Free bytes in each OTA slot | Change in free space |
| --- | ---: | ---: | ---: |
| COM24 baseline | 6,755,472 | 60,272 | — |
| Normal | 6,755,472 | 60,272 | 0 |
| Diagnostic | 6,757,504 | 58,240 | −2,032 |

BIN SHA-256 checksums

```text
Normal      6bb3747cad2cc910acf857b09c3ea2927128a865427facb41e7c79edcc278c5e
Diagnostic  2e2b5d90afc0f459ad97f22d8d6d37c1c11cbc0eefafa8a1ae5fab949aebe7cb
```

- Focused host tests passed with Zig cc. They exercised frame ownership,
  dirty repair, display timeout, callback outliers, bright counts, brightness
  hold/release, explicit dim/off, camera output, cancellation, parsing,
  ambient sensing, touch and I²C recovery. The display and brightness cases
  run in `tools/test_host.sh`.
- SDL Panel10 `--regression controls` passed 71 camera checks normally
  and 170 with CMake options `-DSIM_VARIANT=panel10 -DBETTA_PANEL10_CAMERA_DIAG=ON`.
  Synthetic frames exercised both trial phases, teardown and permission
  revocation. With the diagnostic enabled, the HA tile requested a static
  local test image at 10 s intervals on the simulated clock.
  Both builds also passed 540 popup transition checks.
- This stage used no device. The subsequent COM24 trial used the diagnostic
  BIN only. The locally rebuilt normal BIN has no device coverage.

## COM24 diagnostic trial on 2026-12-04

**The operator saw no white flashes in the complete trial, including its
initial live baseline. The cause remains undetermined.** There was no
optical timing or brightness measurement. No screen or camera images were
captured. The earlier video and the previous positive observation are
independent of these results.

### Image identity and first attempt

The web identity, USB adapter, P4 revision 3.2 and boot selection matched
the original Panel10. The 32 MiB backup reused blocks only after checking
their device MD5 and reread changed blocks. The aggregate device MD5
matched the saved image. The archived application and slot were verified
by SHA-256. The layout, registry and installed font were also checked
against the mounted copy of storage.

Only `ota_0` at 0x20000 was programmed. The complete slot matched the
diagnostic BIN and the previous tail. A full device digest verified the
unchanged regions before reset. The bootloader offset, ELF prefix
`0e1dcb7a7`, `ef393a48-dirty`, diagnostic banner, valid OTA image and idle
updater all matched. Both images reported 17:03:47, so build time alone
could not distinguish them.

The first run aborted 32.135 s after its start when the page changed.
An I²C timeout and camera control error preceded entry into Info on that
boot. The page retained its feed instance. After archiving diagnostics,
one operator-approved editor restart recreated the feed. The first run
is excluded from the comparison.

### Complete run

Times are relative to the second run's `begin` at device time 56,861,683 µs.
The operator used computer tones to open and close the network dialog.
The boundaries below come from device events. The numeric samples in
each row cover 15 s starting 5 s after the boundary. The operator
reported no flashes across the five phases together. There are no
independently timed optical counts for the 15 s windows.

| Phase | Actual seconds | Fetches | Preview updates | Submissions | Bright points / 64 | Timed DMA outliers |
| --- | --- | ---: | ---: | ---: | --- | ---: |
| Live | 0–20.153 | 22 | 22 | 24 | 12–13 | 4 |
| Frozen | 20.153–40.161 | 0 | 0 | 2 | 12 | 0 |
| Resumed | 40.161–63.045 | 21 | 22 | 25 | 12–13 | 9 |
| Network open | 63.045–93.904 | 21 | 20 | 28 | 1 | 10 |
| Network closed | 93.904–120.178 | 22 | 22 | 23 | 12–13 | 9 |

- The full frozen phase had no fetches or preview updates. There was one
  timed DMA outlier outside its settled window. With Network open, the
  full phase had 39 preview updates. No live phase had a gap over 1.321 s.
- Initial brightness was 63%. No backlight command followed. Twelve HA
  camera HTTP 200 headers were 9.912–10.085 s apart by serial receipt time
  (median 10.002 s). This does not measure HA image rendering time.
- No dropped trace events, DSI underrun, display timeout, fetch or decode
  failure were reported during the complete trial. Across 179 submitted
  frames the grid never exceeded 14 bright points. The dialog darkens
  the composition. Sparse sampling cannot exclude optical flashes.
- The last DMA sample at 119.237 s counted 51 outliers. Of these records,
  45 intervals have individual timestamps, spanning 25.390–28.541 ms.
  The mailbox coalesces outliers between submissions. These are DMA
  callback delays. They do not count white frames.

The diagnostic alters processing load and holds automatic brightness.
One quiet baseline cannot show that either change prevented the symptom.
An informative follow-up needs a reproducible live baseline and an
optical marker aligned with device events, without filming private views.

### Restoration

After separate operator approval, a second 32 MiB backup was verified.
All eight storage files matched the first backup. Of 26 active NVS
keys, only `wifi_diag/last` and `reboot_log/ring` had changed between
the two backups. Neither partition was restored or cleared.

The original application and tail were restored from the first slot
backup. The entire 6,815,744-byte readback matched that slot byte for
byte. The full device digest before reset matched the expected result of
replacing only `ota_0`. SHA-256 checksums follow.

```text
Trial slot    9fe21c2e2e815a6774ec2a4ecf1531112ca2e1a33fb169d2c64e2c058210da11
Original BIN  570ec35e8efa297e810b39e5d0e79b93d7f3c04e49c68f4b2be22ee4a61d2c89
Restored slot 7e6af59bb01d1ca3c9e49ab7daeb6fc72d0d4227196af2f6215dcd7842b28532
```

Boot sequence advanced 288 → 289 (diagnostic) → 290 (manual restart)
→ 291 (original). The final boot logged ELF `081b66978` without the
diagnostic banner. Administrator login confirmed `ef393a48`, valid
`ota_0`, idle updater and C6 3.1.0. The panel returned to the Chinese
Living Room tab (`room_1`). No rollback or retained crash was observed.

Layout (10 pages, 61 widgets), 302 KNX objects, users, login protection,
camera, themes, paired assistant, wake settings and extended font matched
their initial reads. Only current time and Wi-Fi RSSI differed in the
settings response. Both chart bindings remained intact. Neither backup
contained local chart history samples to compare. No layout or settings
were saved, KNX controls sent or crash reports cleared.

## Offline review after the COM24 trial

A host test reproduced a blocked wake from 15% night brightness with
diagnostics active. Wake now bypasses the brightness hold even at nonzero
night levels. Wake, dim and display regressions passed.
Six packaging tests passed, including refusal of a stale diagnostic BIN.

Both review builds used ESP-IDF 6.1.1 and the same configuration, lock and
partitions. Normal and diagnostic sizes and slot margins were unchanged
from the table above. Neither build ran on COM24. Their BIN SHA-256 values are

```text
Normal      bb636493dc1aa8ada539dd89e80d3db8b64eaa364eced9d53a53923de27d589b
Diagnostic  65870fcf9c3e5472c5041be96929cb46d9468aef52de397183a20aa814588a03
```
