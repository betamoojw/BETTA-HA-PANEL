<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 camera trace on COM24

**2026-12-13 · Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 · Display check failed.**
The owner saw both camera tiles and the top bar flash white together. Either tile
alone also reproduced flashing. With both tiles present, neither black patches
nor a simultaneous freeze recurred. No flashing was seen after restoration.
The [follow-up on the default build](panel10-camera-polling-validation.md)
compares the same camera layouts with task sampling off and on.

## Comparison with earlier images

| Image | Physical result |
| --- | --- |
| [`84a936af`](panel10-dual-camera-validation.md#com24-evidence) | Both pictures froze. Flashes and black patches persisted with the Wi-Fi popup open. |
| [`8553abc2`](panel10-dual-camera-validation.md#com24-default-build-retest) | Either single tile or both flashed. No flash observed during the brief dual-camera popup interval. |
| `95ea54ad` | Local-only flashing before, during and after the popup. Occasional HA-only flashing. Both tiles and header flashed together. No dual-camera popup comparison this time. |

The popup tests used different tile combinations. An open popup cannot be relied
on to prevent flashing. Neither run identified the optical time of a flash.

## Deployment

The Wi-Fi identity, COM24 USB identity, eFuse MAC, P4 v3.2, 32 MiB flash and
valid `ota_0` matched the previous unit. The authenticated backup and LittleFS
checks covered layout, settings, registry, graph bindings and installed font.
No retained dump or configured KNX initial read was present.

The backup used 2,883,584 newly read serial bytes plus verified blocks from the
prior archive. Device MD5 matched per block and for the complete image. The old
slot matched the previous readback and contained the exact `8553abc2` application.
Only `ota_0` at `0x20000` was written. The complete 6,815,744-byte readback matched
the 6,765,376-byte BIN plus the original 50,368 tail bytes. Before reset, device
MD5 checks covered each outside region and the expected whole flash.

| Local artifact | SHA-256 |
| --- | --- |
| 32 MiB pre-flash backup | `b82f7e2a26dcc7ba850bb90dfc217a076285d29685c8d006b0c85ec3567fcc7f` |
| Original slot | `d9ad3444cac382aed1c3c4f8dd17b8bdb78e8ba086ec7eca91e821c43224684a` |
| Diagnostic BIN | `95ea54ad175528e1594a99c047bfb79d4d8d41866f5a22b55b1bd465ab8025f2` |
| ELF | `8c89e0740802a8eae8efe795136d18849016fdcb11ddfd74f7a517eade82757b` |
| New slot readback | `2c5317e8cc72858ade24da17879515d39c6e1714567d7a0f6a5ad7ff16adfe05` |
| Expected whole image after writing | `19d69f2ebeddfb223bea1a336dd8f9d1a87ca29b035199eb1263bdd41213c43b` |

Serial capture began at 17:31:41 UTC+8. The bootloader selected `0x20000`.
The logged ELF prefix `8c89e0740` matched the descriptor and archive. The API
reported v0.9.2, `81be2d48-dirty`, build 16:19:39, valid `ota_0`, idle OTA and
C6 3.1.0. The owner confirmed the color logo, Wi-Fi notice and dashboard.

The 1,280.233 s capture met the 1,200 s target. The final line arrived at
1,279.739 s. Three startup warnings reported 67, 17 and 2 dropped trace events
by 25.020 s. Exclude startup from causal analysis. There were no further reported
drops or malformed trace lines. The timing below uses device microseconds for
intervals between trace events and host receipt times for [phase boundaries](#observations-and-counters).

## Observations and counters

Times are host seconds from reset. Windows follow page and trace markers.
They bound the software activity, not the time the owner spent watching.
The local and HA columns count LVGL source changes. A gap counts an abnormal
DMA completion interval. No camera pictures or optical recordings were taken.

| Case | Window (s) | Physical observation | Local | HA | Submits | Gaps |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| A · Original Info | 88.040–131.293 | No flash, black patch or stutter | 0 | 0 | 3 | 0 |
| B · Local only | 185.331–198.302 | White flashes, no black patch | 18 | 0 | 22 | 7 |
| C · Sustained Wi-Fi popup | 202.788–239.789 | Flashed even while open, no black patch | 0 | 0 | 20 | 5 |
| D · Local resumed | 241.023–274.074 | Flashed again, no black patch | 47 | 0 | 49 | 15 |
| E · HA snapshot only | 340.114–491.312 | Occasional flashes, no black patch or stall | 0 | 15 | 21 | 3 |
| F · Both | 546.284–593.180 | Both images and header flashed, no black patch or stall | 62 | 5 | 71 | 21 |
| G · Restored living room | 617.270–685.000 | No flash, black patch or stall | 0 | 0 | 7 | 1 |

The owner reported flashing by phase, without counts. Local-only image motion
was not independently confirmed. The first network tap at 198.302 s led to a
brief pause and three further swaps. C uses the second pause after the 201.853 s
tap and ends before the small close-button redraws. There is no explicit close
marker. D starts at the first renewed publication. The first swap followed at
241.408 s. B was short. The dual run ended without repeating the popup.

## Display and camera timing

The [event definitions](panel10-dual-camera-validation.md#optional-trace)
flag DMA completions spaced under 7 ms or over 25 ms. All 68 recorded gaps
were long (25.169–28.550 ms), including transitions and startup. None is an
optical measurement. No DPI error, reuse timeout, underrun or panic was logged.
After 26 s, all 268 complete submit/reuse pairs advanced at least two DMA
completions. One reuse crossed the analysis start and the last submit had no
later write in the capture. No flash writes were logged inside A–G.

- Across B, D and F, **42 of 43** long callback intervals ended 70.779–114.890 ms before
  the next local JPEG publication (median about 77.58 ms). The other interval ended
  306.493 ms before publication. In F all 21 intervals ended 70.779–114.890 ms
  before publication. The device clock supplies both timestamps. The range
  describes this sample and is not a hardware limit.
- In F, the 21 gaps lasted 25.169–28.302 ms. The mean completion period inferred
  from the first and last submit counters was 14.683 ms. The next submit after
  a tile swap took a median 61.23 ms. A submit does not establish optical scanout.
- In C the first five publications ended by 205.006 s as existing capture demand
  expired. There was no new local decode or swap in C. Two gaps were still logged
  at 224.643 and 234.679 s. Ambient capture remained enabled.
- In E, 15 HTTP 200 headers and 15 HA swaps occurred without a local publication.
  Swaps were 9.963–10.084 s apart. A header alone would not establish an update.
- In the full camera sequence, 160 local publications led to 130 distinct decoded
  sequences and 130 live swaps. The viewer can skip publications and pauses under
  an overlay. The UI released 130 live and 22 still frames, matching the swap counts
  including prefetches, transitions and final teardown. No camera miss or busy
  event was logged. The trace has no per-buffer pointer or pixel checksums.
- B had no backlight change inside its window. One command just before B requested
  74%. F had two changes, to 72% and 70%. The trace measures requested values
  and driver results. It cannot detect optical or supply transients.

The strongest timing association is upstream of local JPEG publication.
`ambient_sample()` stops streaming before calling `camera_output_publish()`.
The latter prepares RGB pixels, encodes and compacts the JPEG before publishing.
These boundaries need separate timing to distinguish capture, memory traffic,
encoding and interrupt latency. The local sequence alone cannot explain E.

## Sampling effects and limits

Sixty-five read-only task snapshots, roughly ten seconds apart, covered the
comparison through 687.142 s. The ambient sensor reported ready and valid light
and motion data throughout the samples. LVGL task time advanced between samples.

| Phase | Free PSRAM minimum (bytes) | Free internal minimum (bytes) | Largest internal block, minimum (bytes) |
| --- | ---: | ---: | ---: |
| A | 7,895,396 | 140,823 | 94,208 |
| B | 7,150,704 | 140,907 | 94,208 |
| C | 7,447,868 | 140,603 | 94,208 |
| D | 7,435,744 | 139,927 | 96,256 |
| E | 4,360,828 | 136,267 | 94,208 |
| F | 5,013,400 | 140,315 | 96,256 |
| G | 7,760,612 | 140,007 | 96,256 |

B has one sample and F has four. The largest contiguous PSRAM block and bus
bandwidth were not measured. The device's internal lifetime low reached 84,100
bytes. Minimum reported task stack margins were 2,972 bytes for `ambient_cam`,
6,148 for `ha_camera`, 14,424 for LVGL and 8,276 for HTTP.

The host received 11 gap records 42–73 ms after starting a task status request.
These include both late gaps in C, the outlier in D, two of the three gaps in E
and the one in G. The timing includes HTTP and deferred UART logging.
From 625–685 s on the restored page, there were six task polls and one gap.
From 695–1,195 s, with only serial capture, there were no gaps, including in
the first 60 s. During those 500 s there were eight submits and 25 backlight
changes. Ambient wake and display activity differed. This comparison cannot
establish that polling caused a gap. G had a gap without a reported flash.

## Other errors

| Timeout (s) | Context | Follow-up |
| ---: | --- | --- |
| 329.419 | Before E. Panel I/O TX and RX errors, one GT911 read failure | Luma at 331.085 s and network tap at 331.718 s |
| 455.554 | E. Panel I/O TX and RX errors, one GT911 read failure | HA swaps continued and luma returned at 460.607 s |
| 668.625 | After restoration. Panel I/O TX failure | Luma at 675.906 s |
| 682.620 | After restoration. Two GT911 read errors | Luma at 697.488 s |
| 1,052.786 | GT911 read failure | Luma at 1,064.415 s |
| 1,173.748 | SCCB sensor statistics read (`0x9a0929`, `get_ext_ctrl=108`) and GT911 read failed | Luma at 1,193.889 s |
| 1,191.309 | Panel I/O TX and RX errors, one GT911 read failure | Luma at 1,193.889 s and 1,215.470 s |

No readout identifies the I²C bus owner. B–D and F had no I²C timeout.
Five of seven timeouts followed removal of the camera tiles. Across the run
there were 58 luma reports with a maximum gap of 21.757 s. No failed stop,
stop retry, buffer setup warning, JPEG or allocation failure was logged.
The 21 HA energy preference warnings were separate from the 22 successful
camera response headers. No HA control commands were sent.

## Restoration

The four layout requests returned HTTP 200 with exact readbacks of 60, 60,
61 and finally 59 widgets. The original layout was restored by 617.270 s.
Two derived House room tiles account for the higher runtime widget count.
The last live and still releases were recorded at 616.794 and 616.800 s.
No further camera publication or tile swap occurred.

The final audit matched all 10 pages, two graph bindings, 302 KNX objects,
camera configuration, login protection, users, language, themes, license,
cloud pairing, wake settings and Chinese font. The backup contained no
local graph history samples to compare. Only wall time and Wi-Fi RSSI
changed in settings. HA was connected, MQTT disabled and KNX sent zero
telegrams. The owner confirmed the Wi-Fi popup opened and closed on the first
touch after the late errors. Serial recorded the network tap at 1,256.727 s.
Boot sequence advanced once from 331 to 332 with no rollback, safe mode
or retained dump. The diagnostic app remained in `ota_0` at the end of that run.

## Offline RGB565 replay

**2026-12-13 · Windows host.** The software replay found no corrupt frame.
The callback count did fall behind the configured refresh cadence. A physical
flash remains unassigned to any one capture, encode or display event.

### Completion timing

At 80 MHz, 880 × 1,326 clocks give a 14,586 µs period and 506 µs nominal
vertical blanking. The 66 long intervals after 26 s ended at phases
5,550–5,566 µs modulo that period. Relative to their median phase (5,552 µs),
the preceding callbacks were 620–4,003 µs late (median 2,274 µs).

The 538 submit/reuse samples span 85,831.972 nominal periods and 85,766
counter increments. For each adjacent pair, subtract the counter advance
from the change in `floor((device_us - 5552) / 14586)`. This matches the
logged gap count in all 537 pairs (473 zero, 62 one, two with two).
Excluding samples within 100 µs of the phase boundary leaves 517 pairs and
all 66 gaps. The result then holds for every phase from 5,550 to 5,566 µs.

In IDF 6.1.1, `mipi_dsi_dma_trans_done_cb` re-enables the DMA channel **before**
the application callback. Delayed interrupt service could delay rearming.
Blanking is a timing reference, not a measured deadline. No submit timestamp
fell inside a long interval. This does not exclude an overlapping cache writeback.
The three HA-only gaps ended 3,731, 216 and 312 ms after their preceding HA swap.

### Camera and memory work

For the 42 closely grouped gaps in B, D and F, the **preceding** callback was
97.785–140.817 ms before publication (median 103.432 ms). The matching ELF
calls `heap_caps_get_largest_free_block` at `0x480317a2` before RGB conversion
and JPEG encoding. IDF walks the heap under its lock. Both new ELFs use
`heap_caps_get_free_size` to rule out impossible allocations, then let the
aligned allocator test contiguity. A fragmented heap can reject the 1,089,536-byte
request and log a failure before the single 321,536-byte fallback. Both use the
same quality. The 1,024,000-byte temporary RGB image is unchanged.

Scanout alone needs about 140.41 MB/s of active pixel payload. CSI, JPEG,
cache writeback and CPU copies also use memory. Free bytes cannot establish
bandwidth or contention. In B, D and F, 123 submits had a 147,576-pixel dirty
box. Its area alone cannot establish identical coordinates or a single write.

The host drove both presentation implementations with changing 800 × 640 RGB565
patterns, vertical flip and 270° correction. It checked the full 800 × 1,280
buffer before and after simulated handoff. Each of 66 updates used either two
nominal periods or one modeled interval (three periods minus the recorded gap)
followed by that gap. The first interval was reconstructed, not recorded.

| Synthetic input and region | Old payload copied | New payload copied |
| --- | ---: | ---: |
| Direct RGB565, same 429 × 344 box | 38,664,912 B | 19,480,032 B |
| JPEG 90, 4:2:2 round trip, same box | 38,664,912 B | 19,480,032 B |
| JPEG, alternating disjoint boxes | 38,664,912 B | 38,664,912 B |

All 792 frame checks passed. Within each input, old/new and nominal/gap sequences
matched. A first write covering the entire prior box saves 65 redundant repairs
in 66 updates (49.6% less copied payload here). Partial coverage still repairs
the old box. These are CPU copy counts, not measured PSRAM transfers.
Median host RGB transform, software JPEG encode and decode times were 1.317,
2.080 and 2.201 ms over 66 patterns (Pillow 12.3.0, libjpeg-turbo 3.1.4.1).
These timings do not measure the P4 encoder, DMA or optical refresh.

### Follow-up builds

Windows, ESP-IDF 6.1.1, `81be2d48-dirty`, 18:19:40. Both builds used the
repository script with Ninja response files. Configuration, lock and partition
table matched each respective baseline. This build comparison was offline.

| Build | BIN bytes | Bytes free in each slot | SHA-256 |
| --- | ---: | ---: | --- |
| Default | 6,764,208 | 51,536 | `c17a0aab85d5d0925d9a4deaf96fdae72a9551eefc06b94b85bfa6bd6c725bd0` |
| Trace | 6,765,632 | 50,112 | `e21c1c110dbd4f864c9f19f886987beee8f9f729f5ae061583e57fe648e8420e` |

Default BIN size and static RAM match `8553abc2`. No trace functions or extra
frame buffers are present. Versus `95ea54ad`, trace adds 256 BIN bytes and 8
bytes of static DRAM. The diagnostic records `capture_begin` before STREAMON
and `capture_end` after successful STREAMOFF, then `alloc_begin`, `allocated`,
`rgb_done`, `jpeg_begin`, `jpeg_end` and `published` for successful output.
`repair` gives copied width and height. The second `dma_gap` value now gives
the previous interval. No event contains image data.

Ten host targets passed, including failure, fallback, stop recovery, reuse
and a one-column coverage shortfall. A separate probe checked encoder event order.
Panel10 SDL passed 388 control and 124 camera checks in both landscape poses
and 11 selected CTests passed. One initial 90° process exited with an access
violation before the camera summary. Two unchanged 90° reruns passed.

## Next isolation step

Use the original page, local only, HA only and both, including a sustained popup.
Keep resolution, quality, automatic brightness and HA cadence unchanged. Start
without task polling, then compare with the same ten-second sampling cadence.
Align an independent light sensor on a static header area with device timestamps.
Compare gaps against capture, allocation, conversion, encode and submission.
Stop at the first flash or discomfort. Restore the layout and verify its readback.

Pass requires no visible white flash, black patch or unexpected stall, normal
refresh on both sources and clean buffer handoff. Complete trace coverage and
an optical timestamp are necessary to associate a particular flash with a
driver or application event. Any further flash operation needs separate approval.
