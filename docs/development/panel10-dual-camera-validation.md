<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 dual-camera validation

**2026-12-13 · Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1.** On COM24 (`84a936af`) the display
flashed and both tiles froze. Offline tests reproduced picture loss and redundant work.
The physical cause remains open. Flashes recurred with either tile alone in the
[default build retest](#com24-default-build-retest) (`8553abc2`) and with the local viewer paused
in the [COM24 trace run](panel10-camera-trace-validation.md) (`95ea54ad`). The
[polling comparison](panel10-camera-polling-validation.md) (`c17a0aab`) passed with task queries off and on.

## COM24 evidence

The [camera retest](local-camera.md#com24-camera-retest) on the [`84a936af` baseline](#panel10-builds)
ran for 1,275.959 s. Times use host serial timestamps from reset because the panel clock
adjusted during boot. The owner identified phases without optical timing.

| Window | Physical observation | Archived software evidence |
| --- | --- | --- |
| Info, 106.639–281.471 s | Both tiles froze. Full-screen white flashes and black patches. | Temporary local live tile at (20, 230), 630 × 430. HA still at (670, 230), 600 × 430. |
| Wi-Fi tap at 216.888 s | Artifacts persisted with the popup open. | Live worker present in eight samples before pause, absent at 228.271, 243.318 and 258.368 s, back at 273.412 s. HA timer continued. |
| Living room and restoration | Occasional flashes until tile removal. None reported afterward. | Original 59 widgets restored by 371.816 s. Later local JPEGs decoded at 640 × 800, two with different pixels. |

Info logged 17 HTTP 200 headers at 116.573–276.621 s, 9.985–10.016 s apart, excluding an earlier
off-page fetch. Only transport is confirmed. Frame identity, decode and scanout remain unverified.
No matching underrun or snapshot decode error appeared. No images were retained.

- Across 12 Info samples, minima were 140,803 bytes free internally, 81,920 for the largest
  internal block and 3,646,104 free in PSRAM. The largest PSRAM block was measured only
  after restoration (3,014,656 bytes). Sampling can miss allocation failures or fragmentation.
- With a 10% ambient limit, reported output dimmed from 10% to 7% and returned to 10% by
  228.271 s. No optical trace links flashes to backlight commands.
- After restoration, SCCB statistics failed at 429.610 s, GT911 reads at 687.582 s and a bus
  **start** at 1,031.557 s (busy, owner unknown). Luma returned at 437.972, 696.840 and
  1,041.046 s respectively. No stop failure, stop retry or buffer setup warning occurred.

## Reproduced paths and changes

| Path | Reproduced failure | Change |
| --- | --- | --- |
| Nonblocking policy read | Store contention looked like revocation. The simulator lost a valid RGB565 image and worker despite unchanged generation. | A busy tick keeps both without taking or starting a frame. Generation changes and revocation clear the image. Covering popups suspend the worker. |
| Local worker | With 500 ms polling and a 1,500 ms cache, a slow consumer left the mailbox full. The worker repeated a publication. | Check mailbox space before fetch. Compare the publication number with each viewer's cursor under the JPEG cache lock. Advance only on decode success. |
| Still refresh | A transient error hid the last image. | Overlay the error on the last image or an initial placeholder. Success replaces the picture and clears the notice. |

Fresh, unchanged JPEGs skip copy and decode. Both steps allow retry on failure. Ordinary
snapshot clients are unaffected. Unavailable entities and disabled sources clear pictures.
Stale callbacks cannot restore old bindings.

Capture reads CSI pixels before returning its buffer. The viewer copies the cache-owned JPEG
under the mutex, decodes outside it and frees the copy. One decoded frame can await the UI.
The UI drops the old LVGL cache entry, swaps or detaches the descriptor and releases old pixels.
Cancellation and last-reference cleanup release untaken frames. No queue, display-lock wait,
downscaling or frame-rate cap was added. Three consecutive worker failures end the stream.
Reopening or showing it again starts a new worker.

## Display timing and open hypotheses

Panel10 rotates on CPU with two 204,800-pixel partial draw buffers and two 2,048,000-byte
RGB565 display buffers. LVGL software drawing, disabled image caching and ESP-IDF 6.1.1
framebuffer pointers avoid PPA and a separate DMA2D copy. DPI writes back the framebuffer
cache and selects the DMA buffer. Reuse of the old front waits for two later frame completions
and repairs previous dirty bounds unless the first write fully covers them. A one-second
deadline and error quarantine guard reuse. Completions do not measure optical VSYNC.

JD9365 timing (80 MHz, 880 × 1,326 total clocks) implies 14.59 ms per scan and 140 MB/s
of active RGB565 payload. CSI, JPEG, rotation, writeback and scanout share memory traffic.
Without bandwidth counters, DMA gap timestamps or optical measurements, PSRAM contention,
display timing errors and backlight transients remain hypotheses. Display timings,
memory clocks, brightness policy and OV5647 stop recovery are unchanged.

## Offline regression

Windows tests used Zig cc with `tools/test_host.sh` sources and stubs, plus SDL/LVGL with
synthetic images. The original worker failed the duplicate check and the UI failed the busy
check. The still test now requires visible pixels and an error notice instead of a hidden image.
Offline tests omit CSI traffic, physical DSI output and optical brightness.

| Case | Passing evidence |
| --- | --- |
| No tile, local only, HA only, both | COM24 rectangles at 1280 × 800, a 640 × 800 RGB565 pattern and two fixture snapshots. Stripe hashes changed on refresh. Zero workers at rest. |
| Busy store and overlay | Busy ticks preserved picture and worker. A top-layer overlay stopped the worker with its frame intact. HA stills kept changing. Local updates resumed on close. |
| Navigation and revocation | Four rapid hide/show cycles, page and popup transitions, disable while busy, HA unavailable, reactivation and deletion. No workers after teardown. |
| Failure and recovery | After simulated decoder/allocation failures, both tiles refreshed. Host tests covered JPEG copy and decode failures, delayed consumption, retries, three-failure exhaustion, cancellation and release. |
| Display buffers, trace off and on | No early reuse after delayed callbacks, partial repair, stale wakeups, racing completion, timeout or failed submission. Trace covered bounded overflow and deferred logging. |
| All 13 host targets | Worker (157 checks), output (2,545), source (54), configuration (281), touch (86), rotation, timing and four stop-recovery cases. Three additional touch/I²C tests passed. |
| Fixed-clock `betta-widget-sim --regression controls` | 124 camera, 388 controls and 2,391 popup checks |
| All 11 selected CTests | Included screen settings on both clocks, three BMP captures, page and popup transitions, 1280 × 800 clock, reply font, voice view and Panel10 lock recovery. |

## Panel10 builds

Windows, ESP-IDF 6.1.1, `dev` at `81be2d48` with working changes. Effective sdkconfig, Panel10
lock and binary partition table matched the COM24 archive byte for byte. Slots at `0x20000` and
`0x6a0000` each hold 6,815,744 bytes. BIN descriptors matched archived ELF hashes. Use hashes
to identify builds. Application stamps differ despite a shared incremental IDF time of 15:04:22.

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
and aligned IRAM text (81,408 bytes) match baseline. Trace adds 536 bytes of static DRAM and
256 of aligned IRAM. A 32-bit sequence and temporary candidate need no extra task, framebuffer
or retained JPEG. The error label uses a background style. Peak bandwidth was unmeasured.

## Optional trace

Only `panel10` supports tracing. With ESP-IDF 6.1.1 active, reconfigure from the repository root.

```powershell
$env:BETTA_PANEL10_CAMERA_TRACE = '1'
./scripts/build.ps1 panel10 reconfigure build
# Archive that image before returning to the normal build.
Remove-Item -LiteralPath Env:BETTA_PANEL10_CAMERA_TRACE
./scripts/build.ps1 panel10 reconfigure build
```

`p10_trace` stores the low 32 bits of boot microseconds (wrap ≈71.6 minutes), an event and
two integers. It excludes pixels, URLs and credentials. Outside the display lock the UI drains
up to four internal ring entries per iteration (capacity 32). The ISR never prints. Drops are
counted. Gaps are inconclusive, especially if a fatal driver error prevents draining.
[Follow-up stage markers](panel10-camera-trace-validation.md#follow-up-builds) document fields added after `95ea54ad`.

| Event | Interpretation |
| --- | --- |
| `published`, `decoded`, `miss` | Local publication sequence and settings generation, decoded custom frame with local flag and sequence, or consecutive failures and fetch result. An OK fetch can still fail decoding. |
| `live_busy`, `pause`, `still_miss` | Generation and whether a picture was retained for the live policy miss, pause or snapshot failure. |
| `live_swap`, `still_swap`, `live_free`, `still_free` | Replacement dimensions and retirement of UI-owned pixels. The tags distinguish live from still. |
| `submit`, `reuse` | Frame-completion counter at submission and dirty bounding-box area, then submission and current counters on reuse. |
| `dma_gap`, `dpi_error`, `dpi_timeout` | Callback spacing below 7 ms or above 25 ms, driver submit error or reuse timeout. Check IDF underrun messages separately. A gap alone does not establish an underrun. |
| `backlight` | Requested percentage and result for a changed setting. |

## COM24 default build retest

**2026-12-13, 16:50 UTC+8 · Display check failed.** The owner saw full-screen white flashes
with either tile and with both. The joint freeze and black patches on `84a936af` did not
recur with both tiles. Tracing was off. No camera photos, screenshots or video were taken.

### Installation and preservation

Wi-Fi, USB, eFuse MAC, P4 v3.2 and 32 MiB flash matched. Authenticated exports covered
settings, users, layout, cameras, KNX and diagnostics. No retained dumps or configured KNX
initial reads were present. The 32 MiB backup combined 655,360 fresh serial bytes with
device-verified archived blocks. Full MD5 and extracted application (`84a936af`) matched.
LittleFS checks covered layout, settings, KNX and the installed font.

Only active `ota_0` at `0x20000` was written. Serial readback (6,815,744 bytes) matched the
default BIN and 51,536 original tail bytes. Device MD5 verified both outside regions separately
and the expected whole flash before reset.

| Region | SHA-256 |
| --- | --- |
| Before, whole flash | `e31d66b147b8cf0c21e611490173faa4c78dc3dfa07b6e0b8fa4fbb66d493ed2` |
| Before, ota_0 | `c412f1293bf48c5b66802a241bf776799aeb94911db0837e14a1f141df886902` |
| After, ota_0 readback | `d9ad3444cac382aed1c3c4f8dd17b8bdb78e8ba086ec7eca91e821c43224684a` |
| Expected whole flash after programming | `bcf622e2e0f27d92fffbcf527933eb135ae82fd31898c9d65c61753e5089bbbb` |

Serial boot at `0x20000` reported ELF prefix `5b95eecfe`, matching the embedded hash and
archive. The API showed `81be2d48-dirty`, `16:26:00`, valid `ota_0`, idle OTA and no safe mode.
Boot advanced from 330 to 331. The owner saw the color logo, Wi-Fi initialization and dashboard.

### Physical comparison

Host seconds from reset track page, layout and worker events without optical timing.
Refresh settings, automatic brightness and 1280 × 800 resolution were unchanged.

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

B and E lasted under 30 seconds. Popup closure was untimed. The worker resumed between
714.322 and 724.365 s. Windows exclude a prefetch, a second HA-only visit at 614.182 s and
a transition at 721.990 s. D began during an Info rebuild. Software brightness varied with
dimming. Neither flash rate nor a protective effect of the popup can be inferred.

### Serial and memory evidence

COM24 captured 1,230.749 s (652 lines through 1,224.771 s), one startup and 26 HA camera
HTTP 200 headers including transitions. Headers cannot confirm display updates. All 119 task
samples showed a ready sensor and valid light and motion data. LVGL CPU time advanced each
interval. The 56 luma values had median spacing 21.579 s and maximum gap 21.791 s.

I²C bus owners were unknown. At 458.685 s (46.783 s after B), a timeout preceded panel I/O RX
and GT911 read failures. Luma returned at 460.551 s. At 753.216 s in F, another timeout preceded
two panel I/O TX errors without GT911 failure. HA returned HTTP 200 at 761.989 s, luma at
762.595 s. Live worker CPU time advanced.

No stop failure or retry, buffer setup warning, allocation or JPEG failure, display timeout,
underrun or panic appeared. Stop recovery remains untested here. Separate issues included
21 HA energy preference warnings and three inactive-channel I²S disable calls during later voice use.

Across 15 D–F samples, minima in bytes were 140,595 free internally, 96,256 for the largest
internal block and 4,600,412 free in PSRAM (7,018,964 ten seconds later). Voice minima were
85,843 free internally and 46,080 for the largest block. Stack minima were 6,156 for `ha_camera`,
2,972 for `ambient_cam`, 13,192 for LVGL and 8,620 for HTTP. Sampling could miss peaks and
omitted the largest free PSRAM block.

### Restoration and decision

Four layout PUTs returned 200 with matching readbacks (60, 60, 61, 59 widgets, plus two
runtime House room tiles). All 10 pages, both graph bindings and the 302-object registry
matched. No stored history samples were available. Layout, camera settings, KNX configuration,
users, language, license and themes matched byte for byte. Only time and RSSI differed in
settings. Login protection, pairing, wake word, font, HA, automatic brightness and MQTT state
survived. No HA or KNX controls were sent (final KNX count zero). Boot stayed at 331 with
valid `ota_0`, no rollback and no retained dumps.

The owner confirmed one-touch popup operation, voice wake, Chinese Q&A, audio, exit, correct
flip-clock time and date, moving seconds and one-touch wake without control activation.
Serial logged network taps at 864.104 and 878.991 s, local wake at 889.682 s and listening at
890.448 s. Voice returned to ready.

**Decision.** Either tile alone reproduced flashing. Ambient capture continued without a viewer.
B preceded both timeouts. The cause remains open. The
[subsequent diagnostic run](panel10-camera-trace-validation.md) changed phase labels and tested
the Wi-Fi popup with only the local tile.

## COM24 comparison protocol

1. Obtain approval for image and temporary layout. Verify identity, running slot, image,
   recoverable backup and graph history. Keep widgets and bindings. Stop if history is at risk.
   Use a controlled network for startup KNX reads. Never record camera pictures.
2. Compare no tile, local only, HA only and both. Keep geometry, rotation, light, automatic
   brightness and HA interval fixed. Use changing scenes. Allow at least five seconds to
   settle, then observe at least 30 seconds and three expected HA updates where applicable.
3. With both, open and close the Wi-Fi popup. Local should hold its frame then resume. HA
   should keep refreshing. Switch away, back and away. Restore and compare layout, history and
   settings. Recheck the regular page. Stop on discomfort. Never induce bus faults or memory pressure.
4. Count flashes, patches and freezes separately per phase. Log workers, free and largest
   internal/PSRAM blocks, stack minima, capture progress and display errors. Trace needs separate
   approval. Compare swaps/frees to submissions/reuse, DMA gaps, underruns and backlight changes.
   Without optical sync report only the phase. Trace loss and static scenes limit attribution.
5. Each phase requires zero full-screen flashes, black patches, unexpected stalls, display errors,
   progressive buffer loss or stale images after revocation. Both feeds must advance when expected.
   Touch, automatic brightness, voice, screen saver and wake must work normally. Record intermittent
   failures. A clean phase cannot establish cause. Keep naturally untriggered faults open.
