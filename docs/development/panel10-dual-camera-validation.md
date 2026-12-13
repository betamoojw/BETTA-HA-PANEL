<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 dual-camera validation

**2026-12-13 · Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1.** The physical display failed
on COM24 with `84a936af`. Offline tests reproduced loss of the last picture and redundant
work. The cause of the full-screen flash and the simultaneous stall remains open.
The [default build retest](#com24-default-build-retest) reproduced flashing with
either camera alone on `8553abc2`. The [COM24 trace run](panel10-camera-trace-validation.md)
on `95ea54ad` reproduced flashing even with the local viewer paused.
The [polling comparison](panel10-camera-polling-validation.md) on `c17a0aab`
passed the same visual checks with task queries off and on.

## COM24 evidence

The [camera retest](local-camera.md#com24-camera-retest) used the
[`84a936af` baseline](#panel10-builds). Times use host serial timestamps from
reset over 1,275.959 s. The panel clock
adjusted during boot. The owner reported phases, without optical timestamps.

| Window | Physical observation | Archived software evidence |
| --- | --- | --- |
| Info, 106.639–281.471 s | Both tiles froze, with white flashes across the screen and black patches. | Temporary local live tile at (20, 230), 630 × 430. HA still at (670, 230), 600 × 430. There were 17 HTTP 200 headers between 116.573 and 276.621 s, 9.985–10.016 s apart. An earlier fetch outside Info is excluded. |
| Wi-Fi tap at 216.888 s | Artifacts continued with the popup open. | The live worker was present in eight samples before the pause, absent in the samples at 228.271, 243.318 and 258.368 s and present again at 273.412 s. HA continued on its own timer. |
| Return to the living room and layout restoration | Occasional flashes on the ordinary page. No further flashes reported there after removing the two tiles. | Original 59 widgets restored by 371.816 s. Later local JPEG checks decoded 640 × 800 images, including two with different pixels. |

The HTTP headers establish transport progress. They give no frame identity, decode or scanout
confirmation. The later local decodes were outside the failure window. No image was retained.
The display log contains no matching underrun or snapshot decode error in that window.

- In 12 Info samples the minima were 140,803 bytes free internally, 81,920 bytes for the
  largest internal block and 3,646,104 bytes free in PSRAM. The largest PSRAM block was
  unmeasured then. The 3,014,656-byte block reported later belongs to a separate capture
  after restoration. Sampling cannot exclude short allocation failures or fragmentation.
- The ambient limit was 10%. The reported output went from 10% to 7% while dimmed and
  back to 10% by 228.271 s. No optical trace ties a flash to a backlight command.
- The SCCB statistics error at 429.610 s, GT911 read errors at 687.582 s and the busy
  bus at 1,031.557 s all followed restoration. The last cluster included a **start**
  failure. Luma returned at 437.972, 696.840 and 1,041.046 s respectively.
  No stop failure, stop retry or buffer setup warning occurred. The bus owner is unknown.

## Reproduced paths and changes

1. The nonblocking policy read treated a busy camera store like a revoked output.
   With the same generation this stopped the local worker and cleared a valid RGB565 image.
   The simulator failed the visible-picture and worker check before the fix. A busy tick
   now keeps the last frame without taking or starting another. A changed generation or
   revoked output still clears it. A covering popup still suspends the live worker.
2. The local worker polled every 500 ms against a 1,500 ms cache. A delayed consumer
   left a full mailbox, then the old worker delivered the same publication again.
   The worker now checks the mailbox before fetching. A per-viewer cursor compares
   the publication number under the JPEG cache lock and advances on successful decode.
   Unchanged fresh JPEGs require no copy or decode. A failed copy or decode can retry.
   Ordinary snapshot clients keep their existing behavior.
3. A transient still-picture failure hid the previous image behind an empty tile.
   A failed refresh now shows the existing error label over the last valid picture.
   A first failure shows only the placeholder and error. A successful refresh replaces
   the picture and clears the notice. Unavailable entities and disabled sources clear
   their pictures. Stale callbacks cannot restore an old binding.

The capture task reads CSI pixels before returning its buffer. The compressed cache owns
its JPEG. A viewer copies it under the cache mutex, decodes outside it and frees the copy.
Only one decoded frame can wait for the UI. On replacement the UI drops the old LVGL
cache entry, swaps or detaches the descriptor and releases the old pixels. Cancellation
and last-reference cleanup also release untaken frames. There is no new frame queue,
display-lock wait, image downscaling or frame-rate cap. Three consecutive worker failures
still end that stream. Reopening or showing it again starts another worker.

## Display timing and open hypotheses

Panel10 uses CPU rotation with two 204,800-pixel partial draw buffers and two
2,048,000-byte RGB565 display buffers. LVGL software draw, disabled image caching and
the framebuffer-pointer path in ESP-IDF 6.1.1 keep PPA and a separate DMA2D copy out
of this presentation path. The DPI driver writes back the framebuffer cache and
selects the buffer for DMA. Before reusing the old front, the next write waits for two
later frame completions, then repairs the previous dirty bounds unless the first write
fully covers them. A one-second deadline and error quarantine protect against
premature reuse. A completion is not optical VSYNC.

The configured JD9365 timing of 80 MHz over 880 × 1,326 total clocks gives roughly
14.59 ms per scan and 140 MB/s of active RGB565 payload. This is a calculation.
CSI, JPEG, CPU rotation, cache writeback and LCD scanout share memory traffic.
The run lacks bandwidth counters, DMA gap timestamps and optical measurements.
Neither PSRAM contention, a physical display timing error nor a backlight transient
has been established. Display timings, memory clocks, brightness policy and OV5647
stop recovery are unchanged.

## Offline regression

Windows, native host builds with Zig cc and SDL/LVGL with synthetic images only.
The host checks use the same sources and stubs as `tools/test_host.sh`.
The old camera worker failed the duplicate-publication check. The old UI failed the
unchanged-generation busy-store check. The previous still regression expected a hidden
image on refresh failure. It now requires visible pixels **and** a failure notice.

| Case | Result |
| --- | --- |
| No tile, local only, HA only, both | Passed. Zero workers at rest. The 1280 × 800 simulator used the two COM24 rectangles with a 640 × 800 RGB565 pattern and two fixture snapshots. Rendered stripe hashes changed on refresh. |
| Busy store and overlay | Passed. Busy ticks kept the same picture and worker. A top-layer overlay stopped the local worker and preserved its frame. The independent HA timer changed the still. Closing the overlay resumed local updates. |
| Navigation and revocation | Passed. Four rapid hide/show cycles, page and popup transitions, disable while busy, HA unavailable, reactivation and deletion. No worker remained after teardown. |
| Failure and recovery | Passed. Injected missing decoder/allocation results at the simulator boundary. The next valid result refreshed both tiles. Separate host tests failed a JPEG copy and a decode, delayed consumption, retried, checked three-failure exhaustion and checked cancellation and release. |
| Display buffers | Passed with trace off and on. Delayed callbacks, partial repair, stale wakeups, racing completion, timeout and failed submission did not permit early reuse. The trace test covered bounded overflow and deferred logging. |

All 13 host targets passed, including camera worker (157 checks), output (2,545),
source (54), configuration (281), touch (86), display rotation and timing, and
four stop-recovery cases. Three additional touch/I²C tests passed.
The fixed-clock `betta-widget-sim --regression controls` run passed 124 camera checks,
388 controls checks and 2,391 popup checks. The 11 selected CTests passed, including
screen settings on both clocks, three BMP captures, page and popup transitions,
1280 × 800 clock, reply font, voice view and Panel10 lock recovery.
These tests do not emulate CSI traffic, physical DSI output or optical brightness.

## Panel10 builds

Windows, ESP-IDF 6.1.1, `dev` at `81be2d48` plus the working changes.
The effective sdkconfig, Panel10 dependency lock and binary partition table matched
the COM24 archive byte for byte. Both slots are 6,815,744 bytes at `0x20000` and
`0x6a0000`. The BIN descriptor's ELF hash matched each archived ELF.
Times below are the embedded application stamps. Incremental builds retained the
15:04:22 IDF descriptor time. Identify the image by hash.

| Image | Stamp | BIN bytes | Delta | Free per slot |
| --- | --- | ---: | ---: | ---: |
| COM24 baseline | 15:04:23 | 6,763,792 | 0 | 51,952 |
| COM24 default retest | 16:26:00 | 6,764,208 | +416 | 51,536 |
| COM24 diagnostic run | 16:19:39 | 6,765,376 | +1,584 | 50,368 |

| Image | BIN SHA-256 |
| --- | --- |
| COM24 baseline | `84a936af42bd1ee484a944107ac97c04263ccb7202b334d0f7c3b6cedc04281d` |
| Default | `8553abc27e10320b04311f4b1d59edf3568d24046816dc92db3dbb9624b0b11b` |
| Trace | `95ea54ad175528e1594a99c047bfb79d4d8d41866f5a22b55b1bd465ab8025f2` |

The default ELF has no trace functions. Static DRAM (.data 33,455 and .bss 101,840 bytes)
and aligned IRAM text (81,408 bytes) match the baseline. The opt-in build adds 536 bytes
of static DRAM and 256 bytes of aligned IRAM. The worker uses a 32-bit sequence and a
temporary candidate in the existing task. No extra task, framebuffer or retained JPEG copy
was added. The error label uses a background style. The retest below reports sampled
heap and task stack margins. Peak bandwidth was not measured.

## Optional trace

Only `panel10` accepts the build opt-in. Use the standard Windows script from the
repository root with ESP-IDF 6.1.1 active. Explicitly reconfigure when changing modes.

```powershell
$env:BETTA_PANEL10_CAMERA_TRACE = '1'
./scripts/build.ps1 panel10 reconfigure build
# Archive that image before returning to the normal build.
Remove-Item -LiteralPath Env:BETTA_PANEL10_CAMERA_TRACE
./scripts/build.ps1 panel10 reconfigure build
```

The `p10_trace` record carries the low 32 bits of boot microseconds (wrap about
71.6 minutes), an event and two integers. No pixels, URLs or credentials are captured.
A 32-entry internal ring drains at most four entries per UI iteration outside the
display lock. The ISR never prints. Dropped entries are counted. Treat missing intervals
as inconclusive, especially if a fatal driver error prevents a drain.
See the [follow-up stage markers](panel10-camera-trace-validation.md#follow-up-builds) for the additional fields after `95ea54ad`.

| Event | Interpretation |
| --- | --- |
| `published`, `decoded`, `miss` | Local publication sequence and settings generation, decoded custom frame with local flag and sequence, or consecutive failures and fetch result. An OK fetch can still fail decoding. |
| `live_busy`, `pause`, `still_miss` | Generation and whether a picture was retained for the live policy miss, pause or snapshot failure. |
| `live_swap`, `still_swap`, `live_free`, `still_free` | Replacement dimensions and retirement of UI-owned pixels. The tags distinguish live from still. |
| `submit`, `reuse` | Frame-completion counter at submission and dirty bounding-box area, then submission and current counters on reuse. |
| `dma_gap`, `dpi_error`, `dpi_timeout` | Callback spacing below 7 ms or above 25 ms, driver submit error or reuse timeout. Check IDF underrun messages separately. A gap alone does not establish an underrun. |
| `backlight` | Requested percentage and result for a changed setting. |

## COM24 default build retest

**2026-12-13, 16:50 UTC+8 · Display check failed.** The owner saw full-screen white
flashes with either single tile and again with both. The simultaneous freeze and
black patches seen with `84a936af` did not recur in this dual run. Tracing was off
during this test. No camera photographs, screenshots or video were collected.

### Installation and preservation

Wi-Fi and USB identification, eFuse MAC, P4 v3.2 and 32 MiB flash matched.
The authenticated export covered settings, users, layout, camera configuration,
KNX and diagnostics. No retained dumps were present. The 32 MiB backup combined
655,360 fresh serial bytes with previously archived blocks verified against the
device. The full MD5 matched. The extracted application matched `84a936af`.
LittleFS checks covered the layout, settings, KNX and installed font.
KNX initial reads were not configured.

Only the active `ota_0` was programmed at `0x20000`. The 6,815,744-byte serial readback
matched the default BIN above followed by all 51,536 original tail bytes. Device MD5
checks matched both outside regions separately and the expected whole flash before
reset. The following SHA-256 values identify the local archives and comparison image.

| Region | SHA-256 |
| --- | --- |
| Before, whole flash | `e31d66b147b8cf0c21e611490173faa4c78dc3dfa07b6e0b8fa4fbb66d493ed2` |
| Before, ota_0 | `c412f1293bf48c5b66802a241bf776799aeb94911db0837e14a1f141df886902` |
| After, ota_0 readback | `d9ad3444cac382aed1c3c4f8dd17b8bdb78e8ba086ec7eca91e821c43224684a` |
| Expected whole flash after programming | `bcf622e2e0f27d92fffbcf527933eb135ae82fd31898c9d65c61753e5089bbbb` |

Serial boot selected `0x20000` and reported ELF prefix `5b95eecfe`, matching the
embedded hash and archived ELF. The API reported `81be2d48-dirty`, `16:26:00`, a valid
`ota_0`, idle OTA and no safe mode. Boot sequence advanced once from 330 to 331.
The owner saw the color logo, Wi-Fi initialization and dashboard.

### Physical comparison

Times are host seconds from reset. Windows follow page, layout and worker events.
There was no optical timing. Refresh settings, automatic brightness and 1280 × 800
resolution stayed unchanged.

| Phase | Evidence window (s) | Physical report | Software evidence |
| --- | --- | --- | --- |
| A · Original Info | 291.761–337.123 | No flashes, patches or stutter | No local viewer or HA image headers |
| B · Local only | 395.704–411.902 | More than ten flashes, picture kept updating, no patches or freeze | One live worker sample, no HA image headers or display errors |
| C · HA only | 532.081–589.992 | Flashing. Count, black patches and freshness unconfirmed | No sampled live worker. Six HTTP 200 headers, 9.995–10.008 s apart |
| D · Both before popup | 652.731–700.016 | Flashing, no black patches or joint freeze | Five live samples, five HTTP 200 headers |
| E · Wi-Fi popup | Tap 700.016, worker absent at 704.279 and 714.322 | No flash seen | HA headers at 701.977 and 711.981 s. Local pause expected |
| F · Both after resume | 724.365–800.669 | Flashing, no black patches or joint freeze | Eight live samples with advancing CPU time and seven HA headers |
| G · Living room | 800.669–813.023 | No further flash reported | Local worker absent at 804.788 s |
| H · Original layout | Restored by 816.629 | No flashes or black patches. Wi-Fi popup responded on first touch | Original bytes matched. No further camera HTTP headers |

B and E were shorter than 30 seconds. Closing the popup had no independent timestamp.
The local worker resumed between 714.322 and 724.365 s. A prefetch, a second HA-only
visit at 614.182 s and the transition at 721.990 s fall outside the main windows.
D began during a layout rebuild on Info. Software brightness varied with dimming.
These windows establish neither a flash rate nor a protective effect of the popup.

### Serial and memory evidence

COM24 recorded 1,230.749 s, 652 lines through 1,224.771 s and a single startup.
There were 26 HA camera HTTP 200 headers, including transitions. None establishes a
successful display update. All 119 task samples reported a ready sensor and valid light
and motion data. LVGL CPU time advanced between samples. The 56 reported luma values
had a median spacing of 21.579 s and a maximum gap of 21.791 s.

- At 458.685 s, 46.783 s after leaving B, an I²C timeout preceded a panel I/O RX
  error and a GT911 read failure. Luma returned at 460.551 s.
- At 753.216 s in F, another timeout preceded two panel I/O TX errors with no
  GT911 read failure. HA returned HTTP 200 at 761.989 s, luma at 762.595 s and
  live worker CPU time kept advancing. Neither bus owner was identified.
- No stop failure, stop retry, buffer setup warning, allocation or JPEG failure,
  display timeout, underrun or panic was logged. Stop recovery was not exercised.
  The 21 HA energy preference warnings were separate. Three I²S calls tried
  to disable inactive channels during voice use, after the camera comparison.

During D–F the minima across 15 samples were 140,595 bytes of free internal RAM,
96,256 bytes for its largest free block and 4,600,412 bytes of free PSRAM.
Free PSRAM reached 7,018,964 bytes ten seconds after that low. During voice use,
free internal RAM and its largest block reached sample lows of 85,843 and 46,080
bytes. Minimum reported stack headroom in bytes was 6,156 for `ha_camera`, 2,972
for `ambient_cam`, 13,192 for LVGL and 8,620 for HTTP. Sampling could miss short peaks
and did not report the largest free PSRAM block.

### Restoration and decision

Four layout PUTs returned 200 and matched their readbacks (60, 60, 61, 59 widgets).
Runtime counts include two extra House room tiles. All 10 original pages, both graph
bindings and the 302-object registry matched. There were no stored graph history
samples to compare. Layout, camera settings, KNX configuration, users, language,
license and themes matched byte for byte. Settings differed only in time and RSSI.
Login protection, pairing, wake word, font, HA, automatic brightness and MQTT state
were preserved. No HA or KNX control was sent. The final KNX sent counter was zero.
Boot sequence remained 331 with valid `ota_0`, no rollback and no retained dumps.

After restoration the owner confirmed one-touch popup operation, voice wake,
Chinese question and answer, audio and exit. The flip clock showed the correct time,
date and moving seconds. One touch woke the panel without activating a control.
Serial logged network taps at 864.104 and 878.991 s, local wake at 889.682 s
and listening at 890.448 s. Voice returned to ready.

**Decision.** Either tile alone reproduced flashing. Ambient capture still ran
without a live viewer. B preceded both timeouts. The cause remains open.
The [subsequent diagnostic run](panel10-camera-trace-validation.md) used its own
phase labels. Its Wi-Fi popup comparison used the local tile alone.

## COM24 comparison protocol

1. Obtain approval for the selected image and temporary layout. Verify identity, running
   slot, image, a recoverable backup and chart history first. Preserve every existing
   widget and binding. Stop if changing the layout could lose history. Use a controlled
   network if startup triggers KNX reads. Do not record camera pictures.
2. Use the same geometry, rotation, room light, automatic
   brightness, HA interval and a changing scene for each camera. Compare no camera,
   local alone, HA alone and both. Wait at least five seconds for each transition to
   settle. Observe at least 30 seconds and three expected HA updates where applicable.
3. With both present compare Wi-Fi popup closed, open and closed again. The live tile
   should hold its last image behind the popup and refresh again after closing.
   The HA still should keep refreshing. Switch away, back, then away again.
   Restore and compare the original layout, history and settings. Observe the regular
   page again. Stop on discomfort. Do not induce bus faults or memory pressure.
4. For each phase count full-screen flashes, black patches and unexpected freezes
   separately. Record worker presence, free and largest internal/PSRAM blocks, task
   stack minima, capture progress and display errors. If needed, repeat with the
   opt-in build under separate approval. Compare swap/free events with submit/reuse,
   DMA gaps, underruns and backlight changes. Without synchronized optical timing,
   report the physical phase only. Trace loss or an unchanging source limits attribution.
5. Pass requires zero flashes, black patches or unexpected stalls in every phase,
   both pictures advancing when expected, no stale image after revocation, no display
   errors or progressive buffer loss, and normal touch, automatic brightness, voice,
   screen saver and wake. Record an intermittent failure even if the next phase passes.
   A clean run does not establish a cause. Keep naturally untriggered faults open.
