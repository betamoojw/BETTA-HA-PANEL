<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 capture validation

On 2026-12-04 the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 on COM24
booted the [offline candidate](panel10-i2c-validation.md#december-4-follow-up).
**Partial pass.** Both screenshot formats used lossless intermediate packing
on the device. JPEG still failed intermittently. I²C errors recurred.
The panel remained responsive during the observed session.
The [offline retry revision](#offline-jpeg-retry) below was subsequently
tested in a [separate COM24 run](panel10-jpeg-retry-validation.md).

## Firmware and preservation

The administrator session, P4 revision 3.2, device identity, partition table
and valid running slot matched the preflight. The previous build was
`b76c0daa` at 11:27:18. The replacement was the archived
`betta-ha-panel-10.1` v0.9.2, `b76c0daa-dirty`, 14:15:45, ESP-IDF 6.1.1.
Each 6,815,744 B OTA slot leaves 60,352 B beyond this 6,755,392 B application.

| Artifact | SHA-256 |
| --- | --- |
| Application | `1cbcfc99dc94034a49b3927abad06d029566df49a77511968091cb6c269a4439` |
| Matching ELF | `02c4092a8ed6a69d15e3b79268792b7e4dcb2a7a0043af84bf3d3e4408b14022` |
| Full slot readback | `5f5e71733ba194f05aa95e9c73064473cf4238b58c903ff697f52ef1eddba157` |

The 32 MiB backup reused blocks whose MD5 matched on the chip and read
1,441,792 B afresh. The complete file matched the device MD5 and was
reread for SHA-256. The backup, HTTP exports, hashes and logs remain local.
Only sectors within `ota_0` at 0x20000 were written. The full slot readback
matched the BIN plus its original tail. Before reset the complete flash MD5
matched the backup with only the application bytes replaced.

The bootloader selected 0x20000. UART showed Wi-Fi connected at 14.802 s,
HTTP ready at 19.351 s, touch at 19.411 s, splash dismissal at 21.945 s
and OV5647 detection at 28.170 s. The running build and ELF matched.
After closing COM24, HTTP reported 982 s uptime, `ota_0` valid, OTA idle
and C6 3.1.0. The boot sequence advanced once (285 → 286).
No rollback, safe mode or retained crash reports.

Layout (10 pages, 61 widgets), both chart bindings, 302 KNX objects, theme,
camera settings, account and session metadata, language, license, selected
assistant fields and font status matched. Only local time and RSSI differed
in the settings response. The runtime KNX rejection counter also differed.
Unauthenticated layout requests returned 401. No settings saves, KNX control
commands or crash deletions were made by the test.

English, Asia/Shanghai, 24-hour time, flip clock, 180 s idle, night schedule
23:00–06:00, camera, assistant, voice wake, “你好小智” and pairing remained
in place. The 10,178,080 B Chinese font was ready. The LittleFS backup
contained both wake-model files and no local `.grph` samples for individual
comparison. Power history and Light Angle retained their bindings.

## On-site observations

The owner saw the color logo, Wi-Fi prompt and dashboard. Opening, closing
and reopening the Wi-Fi dialog during the PNG check worked without noticeable
lag or missed taps. Physical contact and the lock interval were not timed
together. The owner saw both camera pictures on the information page, a
centered flip clock and normal wake and page changes. “你好小智” and “现在几点了？”
worked with clear speech, complete Chinese text on both sides and normal exit.
After the later camera decode and touch errors, the owner revisited the
information page, confirmed both pictures and touch again, and returned to
House. UART recorded the House frames at 931–932 s.

## I²C and UI progress

Times are host monotonic seconds from the reset command to UART line receipt, including
transport delay. In 962.149 s there were 7 master timeout messages.
None coincided with 101, 116 or 273 s. The 351.203 s event was close to the
previous 353 s window. Counts below group driver messages within 100 ms of a timeout. A dash
means no matching error was logged.

| Timeout s | Touch read errors | Panel TX error | Camera stats error | Next light sample s |
| ---: | ---: | --- | --- | ---: |
| 230.851 | 2 | — | — | 243.841 |
| 260.230 | 1 | Yes | — | 265.053 |
| 351.203 | 2 | — | — | 372.719 |
| 598.571 | 0 | Yes | — | 607.521 |
| 651.619 | 1 | — | Yes | 672.242 |
| 654.509 | 1 | — | — | 672.242 |
| 661.793 | 2 | — | — | 672.242 |

The GT911-compatible GT9271 path reports a failed status read at 0x814e
(line 232, read call at 0x48224ff2 in this ELF). The camera error includes
SCCB and `V4L2_CID_CAMERA_STATS` (0x9a0929). A transmit failure alone
does not identify the register. No bus owner, interrupt bits or task trace
were captured. Nearby errors do not identify who held the bus.

The logs show subsequent light samples and UI activity. Among 103
HTTP samples the greatest reported LVGL and runtime ages were 0 and 1 s
respectively. No LVGL lock timeout or watchdog reset was logged. These
observations cannot exclude a missed scan or establish a per-transfer wait.

## Screenshot attempts

All 11 PNG requests and 5 of 13 JPEG requests returned complete,
decodable 1280 × 800 images. Early House and Wi-Fi overlays were complete in
both formats. Both flip-clock PNGs showed the full clock and date. No flip
clock JPEG succeeded. The stable PNG caught the assistant overlay.
No artificial pressure or wake-word change was used.

Free PSRAM before and after comes from HTTP samples. Free and largest at
capture come from the device before cleanup. Hold is cumulative display-lock
time, excluding subsequent encoding. Raw means `complete`, packed means
`complete.packed`. HTTP 500 after raw capture means encoding failed.
The HTTP stack low-water mark was 5,320 B.

| Elapsed s | View | Format | Result | Free before B | Free at capture B | Largest B | Hold ms | Free after B |
| ---: | --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| 38.128 | early | PNG | raw | 7,584,984 | 4,353,564 | 4,194,304 | 230.111 | 7,585,668 |
| 39.914 | early | JPEG | raw | 7,584,976 | 3,305,728 | 3,211,264 | 233.492 | 7,584,976 |
| 64.099 | touch | PNG | raw | 7,577,436 | 4,337,724 | 4,194,304 | 515.779 | 7,569,884 |
| 78.272 | popup | PNG | raw | 7,569,828 | 4,338,420 | 4,194,304 | 516.145 | 7,570,080 |
| 80.417 | popup | JPEG | raw | 7,569,128 | 3,289,092 | 3,211,264 | 523.387 | 7,569,820 |
| 115.318 | camera1 | PNG | raw | 6,849,268 | 3,921,024 | 3,407,872 | 390.714 | 5,712,568 |
| 118.004 | camera1 | JPEG | raw | 7,152,804 | 2,870,968 | 1,572,864 | 419.676 | 6,848,896 |
| 130.418 | camera2 | PNG | raw | 5,041,932 | 3,923,400 | 3,801,088 | 372.060 | 3,661,500 |
| 212.317 | camera stable | PNG | raw | 7,108,648 | 3,877,880 | 1,933,312 | 415.609 | 7,109,236 |
| 214.687 | camera stable | JPEG | top.allocate / 500 | 7,109,704 | 913,788 | 118,784 | 0.002 | 7,110,496 |
| 226.213 | camera retry | JPEG | raw | 4,996,784 | 2,830,148 | 2,031,616 | 378.460 | 7,109,332 |
| 322.079 | camera recovery | JPEG | packed | 3,929,432 | 1,288,156 | 851,968 | 489.468 | 5,049,696 |
| 384.587 | camera late | PNG | raw | 4,728,984 | 1,800,740 | 1,310,720 | 391.812 | 5,033,264 |
| 391.408 | saver | PNG | packed | 2,627,392 | 1,345,516 | 770,048 | 134.390 | 1,872,496 |
| 393.365 | saver | JPEG | top.allocate / 500 | 4,960,828 | 844,656 | 159,744 | 0.004 | 4,960,572 |
| 401.082 | saver retry | JPEG | top.allocate / 500 | 4,929,504 | 746,372 | 159,744 | 0.002 | 2,597,432 |
| 502.981 | stable | PNG | raw | 4,599,960 | 1,368,936 | 1,081,344 | 281.889 | 4,599,920 |
| 505.306 | stable | JPEG | raw / 500 | 4,600,588 | 320,756 | 96,256 | 306.651 | 4,598,284 |
| 528.888 | house | PNG | raw | 4,956,388 | 1,725,892 | 851,968 | 232.433 | 4,956,400 |
| 530.401 | house | JPEG | frame.allocate / 500 | 4,957,120 | 964,240 | 122,880 | 0.004 | 4,957,120 |
| 546.365 | house retry | JPEG | frame.allocate / 500 | 2,819,116 | 939,524 | 122,880 | 0.004 | 4,932,348 |
| 710.511 | house saver | PNG | raw | 4,912,436 | 1,680,556 | 851,968 | 105.986 | 4,912,328 |
| 712.298 | house saver | JPEG | frame.allocate / 500 | 4,912,696 | 919,516 | 122,880 | 0.004 | 4,911,712 |
| 949.316 | return | JPEG | frame.allocate / 500 | 4,946,604 | 953,788 | 122,880 | 0.002 | 4,946,616 |

The eight HTTP 500s comprised three overlay, four frame-band and one
encoder allocation failures. The JPEG overlay needs 163,840 contiguous bytes. The largest block fell
below that at each `top.allocate` failure. Camera-page retry succeeded.
The last RGB band also failed to allocate on House. Alignment and memory
capabilities can limit an allocation even if the reported block equals its
nominal size. At 505.306 s capture completed but the 167,936 B JPEG DMA
allocation failed. The packing decision uses total free memory and does
not retry these failures in packed mode. See
[screenshot budgets](screenshot-resources.md#panel10-memory-model).

Cleanup paths release the display lock and temporary allocations. For
example, at 530.401 s free PSRAM returned to its pre-request value. Other
samples varied with concurrent work. There was no per-allocation trace or
long-term leak test. Touch latency during a packed capture remains unmeasured.

## Camera encoding and decoding

Five local camera snapshot requests returned valid 640 × 800 JPEGs
(270° rotation), including the request at device uptime 744 s after the
camera statistics error. Encoding still logged 18 input allocation failures
(1,024,000 B) and one reduced output allocation failure (321,536 B).
The shared hardware decoder logged 52 failed 1,024,000 B allocations.
The size fits a local frame. The messages do not identify every source.

There were 41 HTTP 200 camera responses from the remote service.

The earlier SOS/SOF0 error did not recur. At 461.459 s a 600 × 410 SOF2
progressive JPEG from the Home Assistant camera took the software path.
The decoder reported `outofmem`, then the UI reported no picture. The
largest block after decode was 1,015,808 B with 3,549,584 B free.
Subsequent camera requests at 471.095 and 521.250 s returned HTTP 200.
HTTP success alone cannot establish decode success or the age of a displayed
frame. Local camera photographs were decoded in memory without saving them.

A bus trace, synchronized touch measurements, allocator tracing and a
successful full-screen JPEG retry during the flip clock remain outstanding.
Fault injection and pixel comparisons in the previous report are host-only.

## Offline JPEG retry

On 2026-12-04 the Windows host reproduced four representative COM24
allocation failures with the original screenshot code and the same injected
conditions with the revised code. The fixture uses LVGL LZ4, synthetic
pixels and an instrumented JPEG driver. It checks every input pixel,
joined geometry and cleanup. The samples are snapshots before capture
cleanup. The test injects the failed aligned allocation at band 24 and
models fragmentation persisting through DMA allocation. Neither the exact
heap layout nor the DMA pool's largest block at failure was recorded.

| Original stage | Free B | Largest B | Original HTTP | Revised HTTP |
| --- | ---: | ---: | ---: | ---: |
| RGB band 24 | 964,240 | 122,880 | 500 | 200 |
| Overlay | 913,788 | 118,784 | 500 | 200 |
| Overlay with opaque cover | 844,656 | 159,744 | 500 | 200 |
| Capture complete, DMA failed | 320,756 | 96,256 | 500 | 200 |

The normal admission check sees total free PSRAM. It cannot predict the
remaining aligned holes after 25 RGB allocations or concurrent heap activity.
JPEG now frees the failed attempt and can retry once using 50 packed bands.
The retry needs 81,920 B of overlay scratch and 86,016 B of DMA scratch
at separate stages. A full, bounded output buffer is still required.
Both attempts use 1280 × 800, 4:4:4 and quality 90. The retry can capture
a later instant. It does not combine frames or publish a partial JPEG.

After reserving 1,048,576 B for output, a local replay limited subsequent
allocations to 96,256 B. Both archived flip-clock PNGs, House and the Wi-Fi
popup round-tripped all 3,072,000 B of BGR pixels each. Their packed payloads
were 43,941, 35,337, 41,316 and 88,239 B respectively. The peak for the
retry alone was 2,192,968 B including output, excluding allocator overhead,
device tasks and reference images. The first attempt can use more.
These inputs were successful PNGs. The failed JPEG frames were unavailable.

### I²C review

All seven UART events also appear in the retained logs. The matching ELF
and ESP-IDF 6.1.1 distinguish the peripheral timeout/arbitration event from
a bus semaphore acquisition timeout. They do not identify the physical
cause or the task holding the bus. Nine touch read errors occurred across
six events. The TX-only event at 598.571 s does not establish a missed
touch. At 651.619 s both camera statistics and touch failed, followed by
a valid light sample at 672.242 s. All 103 status samples reported the
camera ready. There was no evidence to justify changing bus timings,
touch handling or the camera driver.

### Local checks and candidate image

- Windows Zig 0.14.1 passed 386 screenshot cases each with real LVGL LZ4,
  with UBSan and with the test codec. With LZ4 disabled, 318 passed and the
  four injected failures remained terminal. With JPEG disabled, 269 passed.
  Tests verified zero owned buffers, engines, held locks and sent bytes at
  retry entry. They also injected persistent, second-attempt and short
  DMA allocation failures and checked lock, geometry, render and send errors.
- Three independent JPEG tests passed with Pillow. Decoded 16- and 32-row
  bands matched whole-image JPEG references, including short final bands.
  Three screenshot CTests passed. At 1280 × 800, real LVGL matched the full
  flip overlay and four popup/warning combinations in both storage modes.
- Lock recovery passed after adding the local SDL runtime to PATH.
  The three I²C adapter tests, 86 touch checks and both ambient camera
  suites passed. Host timing uses a synthetic clock.

The Windows repository build script and ESP-IDF 6.1.1 produced
`panel10` v0.9.2, `b76c0daa-dirty`. The API build time is **15:08:05**.
The incremental build retained the 14:15:00 SDK descriptor time.
The embedded ELF digest identifies the build unambiguously.
The effective sdkconfig, dependency lock and partition table matched
the COM24 reference byte for byte.

| Build | Application B | Free in each 6,815,744 B slot |
| --- | ---: | ---: |
| COM24, 14:15:45 | 6,755,392 | 60,352 |
| Offline, 15:08:05 | 6,755,472 | 60,272 |

| Offline artifact | SHA-256 |
| --- | --- |
| BIN | `e50beb88d1483819c73fc4523941ce1010ad03428896a1520a8c59771d86751c` |
| ELF | `ef311cfc699164809743c1cd3ae7057ca9488d2613ce240c6c64d61aae9235b3` |
| MAP | `d81b02a34c53f9549385fb347a6867eed6c4cfc7e694017101d339bde850bc0a` |

No panel was contacted during the offline checks. Under normal camera and assistant
load, confirm `Screenshot JPEG retry compact`, `complete.packed` with
50 bands and a decodable HTTP 200 JPEG of the full flip clock. Record both
lock holds, touch response and recovery. Incompressible content or too little
contiguous output space can still cause a clean HTTP 500.
