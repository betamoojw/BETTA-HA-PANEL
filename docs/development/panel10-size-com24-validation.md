<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 size optimization on COM24

**2026-12-20 · Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 · ESP32-P4 v3.2 · ESP-IDF 6.1.1**

## Two different comparisons

| Panel10 image | BIN bytes | Free per 6,815,744-byte slot | Evidence |
| --- | ---: | ---: | --- |
| `c17a0aab` · `81be2d48-dirty` | 6,764,208 | 51,536 | Installed before this run, sampled again on COM24 |
| `704ec14a` · `158c6bfc` | 6,799,584 | 16,160 | Offline build before optimization |
| `cce6c717` · `158c6bfc-dirty` | 6,653,744 | 162,000 | Optimized image |

- **Offline.** Against `158c6bfc`, the optimized BIN saves 145,840 bytes. Web assets shrank
  by 26,593 bytes, Otto GIFs by 48,838 and linked IRAM by 4,096. DRAM was unchanged.
- **COM24.** The installed predecessor was 110,464 bytes larger and predates mDNS.
  Runtime differences include every change between the installed images.

## Installation and recovery evidence

Editor authentication, Wi-Fi identity and the COM24 chip matched the
[previous camera run](panel10-camera-polling-validation.md). Original `ota_0` matched its archived bytes.
The NVS, LittleFS and application backup (33,554,432 bytes, including 33,292,288 serial and
262,144 verified erased bytes) passed per-block and full device MD5 and disk readback.
Checks compared layout, KNX registry, settings and installed Chinese font against HTTP exports.

Only the active application at `0x20000` changed. Slot readback (6,815,744 bytes) matched
the archived BIN, 2,256 erased bytes to the next sector and 159,744 unchanged tail bytes.

| Local artifact | SHA-256 |
| --- | --- |
| Original 32 MiB backup | `e610219546ca91dc51caf81c2a1086052893a72519e856a6460eb7c84ab8297a` |
| Original `ota_0` | `109dcdd835d423b411d9d8eaf1cc4d09dfd5c2374fdc4e82cbaca41945a5ba3d` |
| Installed BIN | `cce6c7170e57a9126e6e33ae72cae46c1966aa8fa47a1fc32974413c1ad5e26f` |
| Matching ELF | `22c3ef89cb6790272d76062db289418b44bfd3f377b1edd92f2425eb324aa090` |
| New `ota_0` | `adef222c3e67069b2f36a82eb2b5edda0608b76dca2731ea3b2718b26bb8cccd` |

Before reset, the other six partition digests and full flash MD5 matched expected contents.
Boot 337 followed 336 at `0x20000` with v0.9.2 and ELF prefix `22c3ef89c`. The BIN embeds both
the descriptor time (07:03:26) and the API build stamp from `main/build_stamp.c`
(`158c6bfc-dirty`, 07:08:49). The API showed valid `ota_0`, idle updater and safe mode off.
Decompressed editor JS and CSS matched the build byte for byte.

## Camera and memory comparison

On both builds the owner saw page 7's two existing tiles update (local motion and HA snapshots)
without full-screen flashes, black patches or freezes. The optimized build's first five camera
responses (HTTP 200, 121.211–161.183 s from reset) confirm transfer only. No images were archived.

The host polled `/api/version?tasks=1` and logs every five seconds. The first nine samples with
the HA camera task before the network popup span about 40 seconds, starting at 321 seconds on the
predecessor and 121 seconds on the optimized build. LVGL runtime advanced each interval.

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

Median differences (+1,284 internal, +208,176 PSRAM) reflect uptime, transient allocations
and sampling phase in these runs. Use the offline comparison for linked size.

## Local discovery

The hostname used `betta-` plus the last six lowercase hex digits of the P4 factory MAC.
All three direct mDNS A queries returned the station IP. Both DNS-SD queries got replies.
HTTP PTR and SRV pointed to the panel on port 80. Windows resolved the same IP. With sign-in
protection enabled, the `.local` URL served the editor shell, version and unauthenticated
session status. The owner opened the same `.local` address on a phone on the same Wi-Fi network.

## Physical checks and audio

The owner saw the color boot logo, Wi-Fi message and dashboard. Touch worked on the first try.
On page 7 the local preview paused with the Wi-Fi popup and resumed on close without flashes
or black patches. UART logged network taps at 180.063 and 184.522 s but no close marker. The
last 14 polls after the taps showed no viewer. Polling ended before the owner left the page,
so only the visual check confirmed resumption.

The assistant was paired with wake enabled. Only the expression changed from classic (1) to
Otto (0). During counting the owner confirmed hands-free wake, an animated face, readable
Chinese, continuous playback and normal exit. Neutral, happy and surprised GIFs served by
the panel matched the compacted assets byte for byte.

The API recorded one wake and dialog, 156 received audio frames, 11 active speaker samples, farewell
exit and zero capture drops or connection errors. Four snapshots showed minima of 88,427 bytes
free internally, 40,960 for the largest internal block and 6,884,096 free in PSRAM. Internal low
water reached 55,032 bytes. Playback and capture stack margins were 3,332 and 6,312 bytes.

## Serial log and final state

UART captured 420.020 s, one startup, 19 light readings and 18 camera HTTP 200 headers,
17 between entering page 7 at 120.428 s and returning to the living room at 289.795 s.
No I²C timeout, GT911 read failure, JPEG or stream-stop failure, buffer warning, allocation
failure, panic or watchdog reset appeared.

Three inactive-channel I²S disable errors and seven HA energy preference failures recurred
from the previous camera run. Energy retrieval remains unresolved. Memory figures cover the
P4 only. The C6 monitor returned `ESP_ERR_NOT_SUPPORTED`.

- Both expression changes returned HTTP 202. Readback confirmed Otto then classic. Wake resumed.
  Assistant, pairing, volume, Chinese font, cameras, login protection, themes and network settings
  matched preflight. Separate comparisons covered the new mDNS default, live time, signal strength,
  voice counters and KNX runtime instance.
- Registry (302 objects) and layout (10 pages, 61 stored widgets) matched byte for byte.
  Two House room tiles brought the runtime count to 63. Both graph bindings survived. The
  backup held no history samples. No retained crashes were present before or after the run.

The session ended with sign-out after the 505 s HTTP memory check, beyond UART capture.
This single session cannot establish a leak or long-term stability. Repeated voice cycles,
other expressions, mDNS name changes and another cold boot were outside this check.

## Voice exit review at `f6e6831` (offline)

### I²S reconfiguration

The BIN embeds the archived ELF digest above. In that ELF, `_i2s_data_set_fmt` calls
`_i2s_drv_enable`, which calls IDF's `i2s_channel_disable` directly at `0x48222410`.
Host UART timestamps place wake at 294.201 s and WakeNet reload at 321.808–321.832 s.
Errors omit channel IDs. Assignments follow adjacent format logs and worker order.

| Disable error (s) | Next format operation | Codec open succeeded (s) |
| ---: | --- | ---: |
| 294.823 | Reopen RX for dialog capture after stopping wake capture | 294.878 |
| 321.843 | Reopen muted TX after closing both dialog streams | 321.889 |
| 321.900 | Reopen TDM RX for wake detection | 321.978 |

`esp_codec_dev` 1.6.2 stops channels before format changes even after `esp_codec_dev_close`.
IDF 6.1.1 rejects a second stop in the ready state before touching DMA. The codec continues
configuration. The errors fit redundant stops and prove neither playback failure nor retained DMA.

Panel10 shares Panel86's codec-only guard. It skips a second stop only for disabled assistant
channels with configured DMA. Active channels still stop through IDF. Unconfigured or unrelated
handles, failed state queries and failed stops return errors. The codec ignores the stop result
during format changes.

### Internal memory

Voice status polling preceded a separate task/heap request, so UART lines cannot pinpoint an
allocation. The first eight samples span the return from page 7 to the living room before wake.

| Phase on `cce6c717` | Samples | Free internal bytes | Largest block (bytes) |
| --- | ---: | ---: | ---: |
| Otto, wake running before dialog | 8 | 142,171–142,699 | 96,256 |
| Active dialog | 4 | 88,427–89,763 | 40,960 |
| Dialog and wake inactive at the status poll (+321.747 s on the host) | 1 | 153,795 | 40,960 |
| Otto, wake running again | 2 | 131,803 | 40,960 |
| Classic restored, uptime 369–384 s | 4 | 131,783–132,299 | 40,960 |
| Uptime 505 s | 1 | 131,199 | 73,728 |

After restoration the largest block grew by 32,768 bytes but stayed below 96,256. Free memory
fell slightly. IDF sums matching heaps and rounds the largest block down to a TLSF size class.
Freeing memory cannot raise the historical 55,032-byte low water.

- At 86 s, 348 s and all four restoration polls the task lists had the same 33 names, including the
  assistant worker (minimum stack headroom fell from 30,524 to 10,472 bytes). No capture
  or playback task remained. Fonts grew from 33 to 38 instances between 86 and 348 s.
  LVGL counted zero internal allocations.
- Disconnect waits for both workers before freeing queues. Receive, Opus encoder and decoder,
  PCM, encoded and duplex frame buffers request PSRAM. Releasing them does not directly free
  P4 internal blocks. Rearming recreates the wake model. Audio interfaces and worker persist.
- The samples cannot identify which allocations split free space or distinguish first-use
  costs from recurring loss. Stack sizes, DMA geometry, caches and wake model lifetime are unchanged.

### Regression and follow-up

Host replay found three invalid stops on the original path and zero in each of two guarded
wake–dialog–wake cycles. Muted capture resumed. Reverting the board condition failed the
Panel10 build-rule test. Disconnect released all six fixture buffers. Repeated cleanup released none.
Duplex tests covered delayed exit, retry, allocation failure and partial startup. These checks
model ownership and ordering only, excluding the P4 allocator and physical codec.

The offline Panel10 build (`f6e6831e-dirty`, ESP-IDF 6.1.1) matched `cce6c717` in effective
sdkconfig, lock, partition table and embedded C6 image. The ELF routes codec stops through
the guard, retaining IDF state queries and actual disable. Only linked flash text grew
(128 bytes). Static DRAM (137,751 bytes) and heap start stayed fixed. The guard uses no heap
and 64 stack bytes excluding callees (48 local, 16 for registers in `__riscv_save_0`).

| Offline artifact | Result |
| --- | --- |
| BIN / free per slot | 6,653,872 / 161,872 bytes |
| BIN SHA-256 | `b00867fba1f2c4d8be2f742d63521eeb3c61a7ca95d949164793e3c623689031` |
| ELF SHA-256 | `0f5e5d892e3190e2853b48840c33e49fecb193f225eeefaa5df1d5df55b2543c` |

## COM24 voice retest on `b00867fb` · 2026-12-20

Device and disk checks verified the 32 MiB backup. Original `ota_0` matched the full
`cce6c717` slot. Registry, layout, settings and Chinese font matched preflight exports.
At 3,135 s on boot 337, that image had 130,787 bytes free and a 73,728-byte largest block.

| Artifact | SHA-256 |
| --- | --- |
| Preflight flash | `3a18777a197dd8facad18cd683f39e2089ff66c6808c00bf81d043792e0cbd05` |
| Updated slot | `d758d212cc0aec6565767d3d5e68035b98d106e0455da6343111615288ea5d80` |

Only `ota_0` at `0x20000` changed. Readback matched the BIN, 2,128 erased bytes and 159,744
untouched bytes. The other six partitions and full flash matched expected digests before reset.
Boot 338 loaded that offset with ELF `0f5e5d892` and descriptor time 08:23:04. The API reported
v0.9.2, `f6e6831e-dirty`, 08:27:31, valid `ota_0`, idle updater and safe mode off. Web assets
matched the build.

### Physical and software observations

The owner confirmed three hands-free wakes, Chinese counting from one to ten, continuous
playback and exit. Dialog counters advanced once per round. Wake detection ran at all three
5-second checks. No connection errors or capture drops were counted.

| Round | UART wake from reset (s) | Received audio frames | Exit |
| --- | ---: | ---: | --- |
| 1 | 188.715 | 295 | `peer_close`. WebSocket client warned while awaiting TCP close. Panel logged normal close without status code. |
| 2 | 441.941 | 147 | Local `farewell` |
| 3 | 665.872 | 75 | Local `farewell` |

In 885.333 s of UART, all 11 codec opens succeeded without the earlier three I²S disable
errors. One full-duplex role switch, eight DMA alignment warnings and 15 unrelated HA energy
preference failures remained. No I²C timeout, allocation failure or further boot appeared.

### P4 memory after exit

Classic face, wake word, duplex mode and volume stayed fixed. Last idle `/api/version?tasks=1`
responses preceded first wake polls by 1.81–2.86 s. Exit estimates use the midpoint from last
active request start to first inactive response per dialog. The first 180 s request took 1.85 s
with the screen dimmed (midpoint 180.92 ± 1.24 s). The other eight midpoints were within
0.02 s of target with ≤0.34 s uncertainty including exit polling and HTTP time.

| Free internal / largest block (bytes) | Before wake | +5 s | +60 s | +180 s |
| --- | ---: | ---: | ---: | ---: |
| 1 | 142,735 / 96,256 | 132,063 / 45,056 | 132,611 / 45,056 | 132,611 / 45,056 |
| 2 | 132,615 / 45,056 | 131,859 / 52,224 | 132,363 / 52,224 | 132,103 / 52,224 |
| 3 | 128,863 / 52,224 | 131,843 / 52,224 | 131,843 / 52,224 | 132,103 / 52,224 |

The third baseline included a temporary `ping` task. All nine post-exit samples showed the same
33 task names and a 64,664-byte internal low water. Neither `xz_capture` nor `xz_playback`
remained. Minimum stack margins were 6,300 and 3,312 bytes respectively and 6,712 for the
assistant worker. Font instances rose from 33 to 38 on first use and stayed there.

Free bytes fell slightly across rounds at 5 and 60 s. At 180 s, rounds 2 and 3 matched.
The largest block grew after round 2 but stayed 44,032 bytes below cold idle. Three calls
cannot identify allocation owners or establish long-term stability.

All 20 checks passed after boot and at completion. Layout and KNX bytes, both graph bindings,
settings, pairing, font and login protection survived. Preflight found no stored history
samples or retained crashes. The test session was signed out.
