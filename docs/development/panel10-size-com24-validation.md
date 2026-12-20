<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 size optimization on COM24

**2026-12-20 · Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 · ESP32-P4 v3.2 · ESP-IDF 6.1.1**

## Two different comparisons

| Panel10 image | BIN bytes | Free per 6,815,744-byte slot | Evidence |
| --- | ---: | ---: | --- |
| `c17a0aab` · `81be2d48-dirty` | 6,764,208 | 51,536 | Installed before this run, sampled again on COM24 |
| `704ec14a` · `158c6bfc` | 6,799,584 | 16,160 | Offline build before optimization |
| `cce6c717` · `158c6bfc-dirty` | 6,653,744 | 162,000 | Optimized image |

Relative to the offline build at `158c6bfc`, the image saves 145,840 bytes. Embedded web assets
shrank by 26,593 bytes and Otto GIFs by 48,838 bytes. Linked IRAM decreased
by 4,096 bytes and DRAM was unchanged. The installed predecessor was 110,464
bytes larger than the candidate and predates mDNS. Runtime measurements on
these two images include all changes between the builds.

## Installation and recovery evidence

The authenticated editor, Wi-Fi identity and COM24 chip matched the
[previous camera run](panel10-camera-polling-validation.md). The previous
`ota_0` matched its archived readback byte for byte. Of 33,554,432 bytes,
33,292,288 came from serial reads and 262,144 from verified erased blocks.
Per-block and full device MD5 and disk readback passed. The backup includes
NVS, LittleFS and the original application. The stored layout, KNX registry,
settings and installed Chinese font were checked against the HTTP exports.

Only the active application at `0x20000` was written. The complete 6,815,744-byte
readback matched the archived BIN, 2,256 erased bytes up to the next sector and
159,744 unchanged bytes through the end of the slot.

| Local artifact | SHA-256 |
| --- | --- |
| Original 32 MiB backup | `e610219546ca91dc51caf81c2a1086052893a72519e856a6460eb7c84ab8297a` |
| Original `ota_0` | `109dcdd835d423b411d9d8eaf1cc4d09dfd5c2374fdc4e82cbaca41945a5ba3d` |
| Installed BIN | `cce6c7170e57a9126e6e33ae72cae46c1966aa8fa47a1fc32974413c1ad5e26f` |
| Matching ELF | `22c3ef89cb6790272d76062db289418b44bfd3f377b1edd92f2425eb324aa090` |
| New `ota_0` | `adef222c3e67069b2f36a82eb2b5edda0608b76dca2731ea3b2718b26bb8cccd` |

Before reset, the other six partition digests and the entire flash MD5 matched
the expected post-write contents. Startup loaded `0x20000` and reported v0.9.2,
ELF prefix `22c3ef89c` and application descriptor time 07:03:26. The API reported
`158c6bfc-dirty`, 07:08:49. Both timestamps are embedded in this BIN. The API
uses the separate build stamp from `main/build_stamp.c`. Boot 337 followed 336,
`ota_0` was valid, the updater was idle and safe mode was off. The editor's
decompressed JS and CSS matched the build output byte for byte.

## Camera and memory comparison

Both runs used the existing two camera tiles on page 7. The owner saw live local
motion and changing HA snapshots without a full-screen flash, black patch or
freeze on either image. For the candidate, the first five camera HTTP responses
on the page returned 200 at 121.211–161.183 seconds from reset. This establishes
transfer, while the visual check establishes screen updates. No camera images
were archived.

The host polled `/api/version?tasks=1` and the log every five seconds. Each
column uses the first nine samples with the HA camera task present, before
opening the network popup (about 40 seconds each). The old window began at
321 seconds of uptime and the new one at 121 seconds. LVGL task runtime
advanced on every interval in both sets.

| Bytes | Installed predecessor | Optimized |
| --- | ---: | ---: |
| Internal heap total | 542,867 | 544,499 |
| Free internal heap, median | 141,687 | 142,971 |
| Free internal heap, sampled minimum | 141,147 | 142,435 |
| Largest free internal block, minimum | 96,256 | 96,256 |
| Boot-to-sample internal low water | 108,480 | 110,200 |
| PSRAM total | 26,905,984 | 27,012,352 |
| Free PSRAM, median | 6,781,352 | 6,989,528 |
| Free PSRAM, sampled minimum | 4,668,356 | 4,880,296 |
| Task stack low water, ambient camera / HA camera | 2,972 / 6,144 | 2,828 / 6,148 |
| Task stack low water, HTTP / LVGL | 9,160 / 13,192 | 9,172 / 14,256 |

The median differences (+1,284 internal and +208,176 PSRAM) include transient
allocations, uptime and sampling phase. They are observations from this pair
of runs. The offline comparison above measures the linked footprint.

## Local discovery

The generated hostname matched `betta-` and the last six lowercase hex digits
of the P4 factory MAC. All three direct mDNS A queries returned the station IP.
Both DNS-SD queries received replies. The HTTP service PTR and SRV pointed to
the panel on port 80. Windows resolved the same address and the actual
`.local` URL served the editor shell, version and unauthenticated session
status with sign-in protection enabled. The owner also opened the same
`.local` address on a phone connected to the same Wi-Fi network.

## Physical checks and audio

- The owner saw the color boot logo, Wi-Fi message and dashboard. On page 7
  the owner confirmed that the local preview paused with the Wi-Fi popup,
  resumed on close and showed no flash or black patch. Touch responded on the
  first try. The panel returned to the living room. The UART logged two
  network taps at 180.063 and 184.522 seconds. The viewer task was absent in
  the last 14 polls after those taps. The log has no close marker and polling
  ended before the owner left the page. Resumption was confirmed visually.
- The assistant was already paired with wake enabled. Only the expression
  style was changed, from classic (1) to Otto (0). The owner confirmed
  hands-free wake, an animated face, readable Chinese, continuous playback
  and normal exit during the counting check.
- The API recorded one new wake and one dialog, 156 received audio frames,
  11 samples with active speaker output and a farewell exit. Capture drops and
  connection errors stayed at zero. The neutral, happy and surprised GIFs
  served by the panel matched the compacted source assets byte for byte.
- Four task snapshots taken during the dialog showed minima of 88,427 bytes
  free internally, 40,960 bytes for the largest internal block and 6,884,096
  bytes free in PSRAM. The internal allocator low water fell to 55,032 bytes.
  Playback and capture reported 3,332 and 6,312 bytes of stack headroom during
  use. These figures describe one conversation.

## Serial log and final state

The 420.020-second UART capture contained one startup, 19 light readings and
18 camera HTTP 200 headers, including 17 between entering page 7 at 120.428 s
and returning to the living room at 289.795 s. No I²C timeout, GT911 read
failure, JPEG or stream-stop failure, buffer warning, allocation failure,
panic or watchdog reset was logged.

Three I²S calls tried to disable a channel that was not enabled (294.823,
321.843 and 321.900 s). Seven HA energy preference requests failed. Both
messages occurred in the previous camera run as well. Playback and camera
refresh passed the owner check. Energy preference retrieval remains unresolved.
The C6 memory monitor returned `ESP_ERR_NOT_SUPPORTED`. All memory figures
refer to the P4.

The two expression changes returned HTTP 202. Readback confirmed Otto and then
classic. Wake detection resumed. The assistant, pairing, volume, Chinese font,
cameras, account protection, themes and network settings matched the preflight.
The newly supplied mDNS default, live time, signal strength, voice counters and
the KNX runtime instance were compared separately. The registry (302 objects)
and layout (10 pages, 61 stored widgets) matched byte for byte. Two House room
tiles explain the runtime count of 63. Both graph bindings survived. The backup
contained no persisted graph histories for sample comparison. No retained
crash report was present before or after the run.

Four post-restoration samples at 369–384 seconds of uptime showed
131,783–132,299 bytes free internally, with a 40,960-byte largest block.
In a separate HTTP check at 505 seconds, after serial capture ended, that
block had grown to 73,728 bytes, below the earlier 96,256 bytes. The test
session was then signed out. A single session cannot establish a leak or
long-term stability. Repeated voice cycles, all other expressions, mDNS name
changes and another cold boot were outside this check.
