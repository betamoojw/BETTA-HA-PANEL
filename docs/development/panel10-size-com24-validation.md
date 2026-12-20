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

## Voice exit review at `f6e6831` (offline)

### I²S reconfiguration

The archived BIN embeds the matching ELF digest above. In that ELF,
`_i2s_data_set_fmt` calls `_i2s_drv_enable`, which calls IDF's
`i2s_channel_disable` directly at `0x48222410`. The wake event occurred at
294.201 s. WakeNet loaded again at 321.808–321.832 s. Times below use the
host's UART capture clock. The driver error omits the channel ID, so the
channel assignments follow the adjacent format logs and the worker sequence.

| Disable error (s) | Next format operation | Codec open succeeded (s) |
| ---: | --- | ---: |
| 294.823 | Reopen RX for dialog capture after stopping wake capture | 294.878 |
| 321.843 | Reopen muted TX after closing both dialog streams | 321.889 |
| 321.900 | Reopen TDM RX for wake detection | 321.978 |

`esp_codec_dev` 1.6.2 requests a stop before each format change, even for a
channel already stopped by `esp_codec_dev_close`. IDF 6.1.1 rejects a second
stop in the ready state before touching DMA. The codec continues configuring
the stream. The three errors are consistent with redundant stops. They do
not establish failed playback or a retained DMA allocation.

Panel10 now shares the Panel86 codec guard. Only the codec component uses
it. An assistant-owned, disabled channel with configured DMA needs no second
stop. Active channels still stop through IDF. The guard returns errors for
unconfigured or unrelated handles, failed state queries and failed stops.
The codec's format-change path itself ignores the stop result.

### Internal memory

The host polled voice status first, then requested task and heap data.
These calls were separate. The transition sample cannot time an allocation
relative to a particular UART line. The first eight samples span the return
from page 7. The last one before wake was on the living room page.

| Phase on `cce6c717` | Samples | Free internal bytes | Largest block (bytes) |
| --- | ---: | ---: | ---: |
| Otto, wake running before dialog | 8 | 142,171–142,699 | 96,256 |
| Active dialog | 4 | 88,427–89,763 | 40,960 |
| Dialog and wake inactive at the status poll (+321.747 s on the host) | 1 | 153,795 | 40,960 |
| Otto, wake running again | 2 | 131,803 | 40,960 |
| Classic restored, uptime 369–384 s | 4 | 131,783–132,299 | 40,960 |
| Uptime 505 s | 1 | 131,199 | 73,728 |

The largest block grew by 32,768 bytes while total free memory fell
slightly. IDF sums free bytes across matching heaps and rounds the largest
allocatable block down to a TLSF size class. Placement matters. The
55,032-byte low water records historical minima and cannot recover on free.

The task lists at 86 s, 348 s and all four restoration polls had the same
33 names. The assistant worker remained, with no capture or playback task
left over. Its minimum stack headroom went from 30,524 to 10,472 bytes.
Disconnect waits for the two workers before releasing their queues. The
receive, Opus encoder and decoder, PCM, encoded and duplex frame buffers
all request PSRAM. Releasing them does not directly free a P4 internal block.
Wake detection recreates its model on rearm. The audio interfaces and
worker persist by design. Font instances grew from 33 to 38 between 86
and 348 s, with zero internal allocations counted by LVGL. The snapshots
do not identify which allocations split the free space. A single dialog
cannot distinguish first-use costs from a recurring loss. Stack sizes,
DMA geometry, caches and wake model lifetime are unchanged.

### Regression and follow-up

The host replay produced three invalid stops with the original driver path
and zero on each of two guarded wake–dialog–wake cycles. Muted capture
resumed. Restoring the old board condition failed the Panel10 build-rule
test. The session fixture counted all six buffer releases on disconnect
and none on repeated cleanup. Duplex tests covered delayed task exit,
retry, allocation failure and partial startup. These tests model ownership
and ordering, without reproducing the P4 allocator or the physical codec.

The offline Panel10 build (`f6e6831e-dirty`, ESP-IDF 6.1.1) used the same
effective sdkconfig, dependency lock, partition table and embedded C6 image
as `cce6c717`. The new ELF routes the codec stop through the guard, which
queries IDF and retains the real disable call. Only linked flash text grew
(128 bytes). Static DRAM stayed at 137,751 bytes and the heap start was
unchanged. The guard reserves 64 stack bytes (48 local and 16 for registers
in `__riscv_save_0`), excluding callees. It makes no heap allocation.

| Offline artifact | Result |
| --- | --- |
| BIN / free per slot | 6,653,872 / 161,872 bytes |
| BIN SHA-256 | `b00867fba1f2c4d8be2f742d63521eeb3c61a7ca95d949164793e3c623689031` |
| ELF SHA-256 | `0f5e5d892e3190e2853b48840c33e49fecb193f225eeefaa5df1d5df55b2543c` |

## COM24 voice retest on `b00867fb` · 2026-12-20

The 32 MiB backup passed device and disk verification. The original `ota_0`
matched the full `cce6c717` slot above. The registry, layout, settings and
Chinese font matched the preflight exports. At 3,135 s on boot 337, the
old image still had a 73,728-byte largest block and 130,787 bytes free.

| Artifact | SHA-256 |
| --- | --- |
| Preflight flash | `3a18777a197dd8facad18cd683f39e2089ff66c6808c00bf81d043792e0cbd05` |
| Updated slot | `d758d212cc0aec6565767d3d5e68035b98d106e0455da6343111615288ea5d80` |

Only `ota_0` at `0x20000` was written. Readback matched the BIN above,
2,128 erased bytes and 159,744 untouched bytes. The other six partitions
and the full flash matched the expected digests before reset. Boot 338
loaded that offset and logged ELF `0f5e5d892` at descriptor time 08:23:04.
The API reported v0.9.2, `f6e6831e-dirty`, build time 08:27:31, valid
`ota_0`, updater idle and safe mode off. The web assets matched the build.

### Physical and software observations

The owner confirmed three hands-free wakes, Chinese counting from one to
ten, continuous playback and exit. UART recorded wake events at 188.715,
441.941 and 665.872 s from reset. The dialog counters advanced once per
round, with 295, 147 and 75 received audio frames. The first exit was
`peer_close`. The WebSocket client warned while waiting for TCP close,
and the panel recorded a normal close without a status code. Only rounds
2 and 3 reported local `farewell`. No connection errors or capture drops
were counted. Wake-word detection was running at all three 5-second checks.

In 885.333 s of UART, all 11 codec opens succeeded. The three earlier I²S
disable errors did not recur. One full-duplex role switch and eight DMA
alignment warnings remained. There were 15 unrelated HA energy preference
failures. No I²C timeout, allocation failure or further boot was logged.

### P4 memory after exit

The test kept the original classic face, wake word, duplex mode and volume.
The last idle `/api/version?tasks=1` responses arrived 1.81–2.86 s before
the first polls reporting each wake. Exit time is the midpoint from the
last active request start to the first inactive response for that dialog.
The first 180 s request took 1.85 s with the screen dimmed (midpoint
180.92 ± 1.24 s). The other eight midpoints fell within 0.02 s of target
with ≤0.34 s uncertainty, including exit polling and HTTP time.

| Free internal / largest block (bytes) | Before wake | +5 s | +60 s | +180 s |
| --- | ---: | ---: | ---: | ---: |
| 1 | 142,735 / 96,256 | 132,063 / 45,056 | 132,611 / 45,056 | 132,611 / 45,056 |
| 2 | 132,615 / 45,056 | 131,859 / 52,224 | 132,363 / 52,224 | 132,103 / 52,224 |
| 3 | 128,863 / 52,224 | 131,843 / 52,224 | 131,843 / 52,224 | 132,103 / 52,224 |

The third baseline included a temporary `ping` task. All nine post-exit
samples had the same 33 task names and a 64,664-byte internal low water.
Neither `xz_capture` nor `xz_playback` remained. Minimum stack headroom
was 6,300 and 3,312 bytes respectively, and 6,712 for the assistant worker.
Font instances grew from 33 to 38 on first use and stayed there. Free bytes
declined slightly at 5 and 60 s across rounds. At 180 s, rounds 2 and 3
matched. The largest block grew after round 2 but remained 44,032 bytes
below cold idle. Three calls cannot identify allocation owners or establish
long-term stability.

All 20 comparison checks passed after boot and at completion. Layout and
KNX bytes, both graph bindings, settings, pairing, font and login protection
were preserved. No stored history samples or retained crashes were present
at preflight. The test session was signed out.
