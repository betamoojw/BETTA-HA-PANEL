<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 JPEG retry validation

The 2026-12-04 COM24 test used the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1
with P4 revision 3.2, camera, assistant and voice wake enabled.
**Screenshot delivery passed. The 50-band retry remains unverified on the device.**
No artificial memory pressure, settings changes or forced failures were used.

## Installation and preservation

The web identity, USB adapter, P4 eFuse identity, partition table and OTA
selection matched before writing. The previous running application matched
the full digest of the [14:15:45 reference](panel10-capture-validation.md).
The candidate came from the Windows ESP-IDF 6.1.1 archive. Both builds
report `b76c0daa-dirty` and v0.9.2. The new API time is **15:08:05**.
The shared SDK descriptor time alone cannot distinguish the two images.

| Artifact | SHA-256 |
| --- | --- |
| Application | `e50beb88d1483819c73fc4523941ce1010ad03428896a1520a8c59771d86751c` |
| ELF | `ef311cfc699164809743c1cd3ae7057ca9488d2613ce240c6c64d61aae9235b3` |
| Full slot readback | `d4d9b506d59114e215060861abe9031db1ca62c31b7ae2be4165ffe1290720ec` |

The 32 MiB backup reused blocks verified on the chip and read 917,504 B
afresh. The whole backup matched the chip MD5 and its disk copy passed
SHA-256 verification. Layout and KNX exports matched the mounted backup.
Only `ota_0` was written at 0x20000 through 0x691fff inclusive. Reading
all 6,815,744 B back confirmed the 6,755,472 B application followed by
60,272 B of unchanged slot tail. Before reset, the chip's whole-flash MD5
matched the original with only the application bytes substituted.

The bootloader loaded 0x20000. The logged ELF prefix matched the full ELF
digest embedded in the verified BIN. Wi-Fi connected at 14.793 s, HTTP
started at 18.842 s, GT9271 at 18.902 s, splash dismissal at 21.439 s
and OV5647 detection at 28.174 s. After closing COM24 the API
reported 1,722 s uptime, valid `ota_0`, OTA idle and C6 3.1.0.
Boot sequence advanced once (286 → 287). No rollback, safe mode or
retained crash reports.

Layout and KNX configuration matched byte for byte before and after.
There are 10 pages, 61 widgets and 302 communication objects. Light Angle
and Power history retain their original chart bindings. The mounted LittleFS
backup contained no local `.grph` samples for individual comparison.

Unauthenticated reads of the layout returned 401. Account metadata, theme,
camera settings, language, license, pairing, voice options and font status
matched. English, Asia/Shanghai, 24-hour time, 180 s idle, the flip clock
and the night schedule remained in place. The installed 10,178,080 B
Chinese font matched the manifest and remained ready. Both wake models
were present in the backup. The assistant and “你好小智” stayed enabled.
No KNX writes, settings saves or crash deletions were requested. Only local
time differed in the settings response. The separate KNX rejection counter
varied. Its sent count was zero at both checks.

## Screenshot results

| Trial | Format | First attempt OK | Recovered within request | HTTP 500 | Total |
| --- | --- | ---: | ---: | ---: | ---: |
| Reference | JPEG | 5 | 0 | 8 | 13 |
| Reference | PNG | 11 | 0 | 0 | 11 |
| Current | JPEG | 16 | 0 | 0 | 16 |
| Current | PNG | 13 | 0 | 0 | 13 |

The previous trial used the light theme. This run retained its starting
dark theme. Timing, screen contents and memory pressure also differed.
These counts describe the two sessions. They do not isolate the effect
of the firmware change.

At 698.676 s the camera-page JPEG completed with `complete.packed`
and **25 bands on the first attempt**. The other screenshot captures
used raw bands. No screenshot allocation failure, `Screenshot JPEG retry compact` or 50-band response occurred. There is no second
lock interval to report. At 1283.301 s the sampled largest block was
122,880 B. It was measured before releasing the overlay workspace.
The later DMA allocation succeeded.

The host checked content type, decoded every successful 1280 × 800
response and matched its length to the serial send record. JPEG checks
included 4:4:4, end of image and cyclic restart markers. A 25-band
image has restart interval 640 and 24 markers. A 50-band image has
interval 320 and 49 markers. Separate PNG and JPEG requests can show
different seconds or different overlays.

Five natural flip-clock pairs covered Living, the camera page before
and after the voice test and House. Each showed a centered clock, weekday
and date. The top 56 and bottom 72 rows were uniform in every image.
No underlying header, controls or navigation were visible.

The early pair showed Living. The initial House pair straddled a manual
Wi-Fi tap. Another pair captured the information page during rapid page
changes. The remote tile region matched earlier camera captures. Only
the hashes, validation results and region statistics were kept for that
pair. Separate late captures verified the unobstructed House page.

### Request measurements

UART times are host monotonic seconds from the reset call to line receipt.
The host sent requests sequentially and timed each from GET to receipt
of the body. The log matcher allows 20 ms before and 400 ms after the
request for clock and serial delivery skew. No request IDs were used.
Memory samples are PSRAM bytes, not a measure of DMA capacity.
Before and after are HTTP samples. Free and largest are measured at
capture before cleanup. Wait and hold are cumulative display-lock times
across geometry and drawing for that attempt, excluding JPEG encoding.
Raw and packed name the capture path and completed band count.
View labels follow the observed screen, including changes during a pair.

| Capture s | Phase | Format | HTTP | Capture path | Request ms | Before B | Free B | Largest B | Wait ms | Hold ms | After B |
| ---: | --- | --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 37.786 | Living | PNG | 200 | raw 25 | 706 | 7,606,200 | 4,374,060 | 4,194,304 | 0.011 | 296.026 | 7,605,508 |
| 39.710 | Living | JPEG | 200 | raw 25 | 473 | 7,606,244 | 3,325,484 | 3,145,728 | 0.299 | 292.636 | 7,606,200 |
| 210.883 | Flip · Living | JPEG | 200 | raw 25 | 315 | 7,483,564 | 3,203,000 | 3,014,656 | 2.332 | 102.374 | 7,483,352 |
| 212.366 | Flip · Living | PNG | 200 | raw 25 | 428 | 7,483,460 | 4,251,588 | 4,063,232 | 0.011 | 104.585 | 7,482,856 |
| 532.950 | House | PNG | 200 | raw 25 | 567 | 7,494,848 | 4,262,968 | 4,063,232 | 0.009 | 238.866 | 7,494,176 |
| 535.687 | Wi-Fi tap | JPEG | 200 | raw 25 | 680 | 7,481,568 | 3,197,776 | 3,014,656 | 0.310 | 552.746 | 7,477,100 |
| 539.021 | Wi-Fi tap | JPEG | 200 | raw 25 | 685 | 7,477,128 | 3,197,788 | 3,014,656 | 0.019 | 552.675 | 7,477,112 |
| 548.385 | Wi-Fi | PNG | 200 | raw 25 | 1047 | 7,477,768 | 4,246,324 | 4,063,232 | 0.163 | 555.098 | 7,477,780 |
| 550.662 | Wi-Fi | JPEG | 200 | raw 25 | 780 | 7,476,608 | 3,197,296 | 3,014,656 | 0.022 | 560.633 | 7,477,252 |
| 601.398 | Cameras | PNG | 200 | raw 25 | 1387 | 4,742,816 | 755,328 | 622,592 | 0.016 | 381.456 | 4,634,544 |
| 604.034 | Cameras | JPEG | 200 | raw 25 | 643 | 7,075,096 | 2,797,388 | 1,409,024 | 0.029 | 424.682 | 5,661,304 |
| 638.528 | Cameras | JPEG | 200 | raw 25 | 633 | 7,070,972 | 2,790,412 | 2,490,368 | 0.021 | 383.235 | 5,646,460 |
| 695.949 | Cameras | PNG | 200 | raw 25 | 1387 | 7,071,068 | 1,726,276 | 1,441,792 | 0.011 | 422.571 | 6,766,704 |
| 698.676 | Cameras | JPEG | 200 | packed 25 | 904 | 4,955,692 | 3,316,624 | 1,015,808 | 0.033 | 496.254 | 7,069,872 |
| 749.524 | Cameras | JPEG | 200 | raw 25 | 604 | 4,957,088 | 2,790,948 | 2,424,832 | 0.021 | 374.288 | 3,536,552 |
| 751.311 | Cameras | PNG | 200 | raw 25 | 1469 | 4,738,152 | 751,352 | 507,904 | 0.017 | 372.789 | 6,767,472 |
| 778.388 | Flip · cameras | JPEG | 200 | raw 25 | 222 | 7,069,220 | 2,788,980 | 2,621,440 | 0.299 | 102.048 | 7,068,752 |
| 779.796 | Flip · cameras | PNG | 200 | raw 25 | 663 | 7,069,440 | 3,837,524 | 3,670,016 | 0.013 | 95.854 | 7,068,736 |
| 817.392 | Flip · cameras | JPEG | 200 | raw 25 | 206 | 7,068,500 | 2,789,664 | 2,621,440 | 1.625 | 92.716 | 7,069,408 |
| 818.783 | Flip · cameras | PNG | 200 | raw 25 | 728 | 7,068,736 | 3,837,524 | 3,670,016 | 0.011 | 104.906 | 7,069,424 |
| 1231.435 | Cameras · page changes | JPEG | 200 | raw 25 | 2018 | 4,970,936 | 2,788,544 | 2,490,368 | 390.792 | 380.881 | 4,741,164 |
| 1233.941 | Cameras · page changes | PNG | 200 | raw 25 | 1360 | 7,058,428 | 3,827,032 | 1,310,720 | 0.014 | 391.261 | 4,945,528 |
| 1283.301 | Cameras · after voice | JPEG | 200 | raw 25 | 625 | 5,597,584 | 2,431,924 | 122,880 | 2.968 | 380.175 | 7,014,164 |
| 1440.718 | Flip · after voice | JPEG | 200 | raw 25 | 215 | 7,012,236 | 2,733,264 | 335,872 | 0.297 | 97.820 | 7,012,928 |
| 1442.198 | Flip · after voice | PNG | 200 | raw 25 | 492 | 7,012,004 | 3,781,732 | 1,179,648 | 13.081 | 101.134 | 7,012,240 |
| 1495.788 | House | JPEG | 200 | raw 25 | 340 | 7,029,008 | 2,749,788 | 335,872 | 0.010 | 221.207 | 7,029,008 |
| 1497.318 | House | PNG | 200 | raw 25 | 557 | 7,029,008 | 3,797,656 | 1,179,648 | 0.010 | 225.428 | 7,029,948 |
| 1678.144 | Flip · House | JPEG | 200 | raw 25 | 276 | 7,013,116 | 2,733,988 | 335,872 | 12.585 | 101.948 | 7,013,100 |
| 1679.657 | Flip · House | PNG | 200 | raw 25 | 443 | 7,013,092 | 3,782,664 | 1,179,648 | 0.009 | 94.373 | 7,013,580 |

## Physical observations

The owner saw the color logo, Wi-Fi prompt and transition to the dashboard.
Opening, closing and reopening the Wi-Fi popup during the test worked
without noticeable lag or missed taps. Touch-down was not synchronized
to a lock hold. The remote wake/navigation helper saw an active panel
and sent no input. The owner confirmed a complete centered flip clock,
wake and page changes, and both local and Home Assistant camera images.

UART recorded the built-in wake word at 1237.660 s. HTTP observed the
assistant speaking, listening and returning to ready with wake enabled.
The owner confirmed “你好小智”, “现在几点了？”, complete Chinese on both
sides, playback and exit, then rechecked both camera images and returned
to House.

## Shared bus and camera

In 1,701.056 s UART logged two I²C master timeout events. The table
counts accompanying driver errors within 100 ms. A dash means none
logged. A third touch read failed at 125.862 s without a master timeout
message. Light sampling continued at 137.320 s.

| Timeout s | Touch read errors | Panel TX error | Camera stats error | Next light sample s |
| ---: | ---: | --- | --- | ---: |
| 207.959 | 1 | — | Yes | 223.691 |
| 801.764 | 1 | Yes | — | 805.01 |

The matching ELF places the GT9271 status read of 0x814e at 0x48225002
via the GT911-compatible driver. Camera statistics use SCCB control
0x9a0929. Neither the interrupt cause nor the task holding the bus
was captured. A nearby read failure does not identify the bus owner.

The 210.883 s and 817.392 s screenshots and subsequent physical
interactions showed continued UI progress. All 149 HTTP samples showed
the camera ready and LVGL/runtime ages of zero whole seconds.
The HTTP task had at least 5,336 B of stack headroom. No LVGL lock timeout
or watchdog reset was logged.

All five local JPEG snapshots decoded at 640 × 800 with 270° rotation.
Frame sequence advanced from 13 to 376. The JPEG encoder logged seven
1,024,000 B input and two output allocation failures (1,089,536 B and
321,536 B). The shared decoder logged four 1,024,000 B allocation
failures without identifying the image source.

The Home Assistant camera returned HTTP 200 on 90 requests. From
1241.470 to 1481.635 s, 13 progressive 600 × 410 images failed software
decoding with `outofmem` and a corresponding no-picture warning.
The owner saw both pictures after the voice test. The log contains no
successful camera fetch after the final warning. Neither a displayed image
nor HTTP 200 proves that the newest frame was decoded. These errors concern camera
updates. They did not produce failed screenshot responses.

## Offline review after the device run

In an isolated Windows checkout, all 14 targeted host suites passed.
Four injected allocation failures covered the final RGB band, overlay
scratch with and without an opaque cover, and the DMA output buffer.
Eleven CTests passed, including `screenshot-jpeg-retry` with real LVGL
and a simulated P4 encoder. Two consecutive DMA failures returned HTTP
500 with no image. The lock and buffers were released and LVGL flushed
again. The next request failed its first DMA allocation, retried once
and sent a single 50-band JPEG. All encoder input pixels matched the
flip overlay. Pillow decoded the full 1280 × 800 response and compared
every pixel to a whole-frame JPEG encoded at the same quality.

The six changed firmware sources matched the archived build inputs.
The review added tests and corrected documentation without rebuilding
or connecting to COM24.

## Limits

The [offline fault-injection tests](panel10-capture-validation.md#offline-jpeg-retry)
remain the only evidence of recovery within a JPEG request. Still to
measure on hardware are both lock intervals during an actual retry,
touch latency, dropped scans and the cause of the I²C errors. There
was no allocator trace, bus trace, forced pressure or long-term leak test.
Raw flash, credentials, serial logs and private screenshots are excluded
from this report. Only the hashes and image checks were retained for the camera views.
