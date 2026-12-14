<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Waveshare S3 LCD-4 first installation

## Device and image

On 2026-12-14 the owner identified the [touch model](../hardware/panels3-ws4.md) on COM29, with no external I²C, CAN or RS485 devices.
Native USB matched the ESP32-S3 v0.2 base MAC. The unit has 16 MiB flash and 8 MiB PSRAM.

The previous application was `arduino-lib-builder` (`76b7a3f`, origin unknown) with a different partition layout.
Two full reads matched each other and device MD5. Interrupted reads resumed from verified blocks with adjusted packet lengths.
Bootloader and app checksums, appended hashes and partition-table MD5 passed. Dumps, network details and raw logs remain private.

| BETTA v0.9.2 · ESP-IDF 6.1.1 | Bytes | SHA-256 |
| --- | ---: | --- |
| First-install image | 4,772,304 | `be41893df667dddad3974f8103f43441178f1eab2d5db1b97dcc5fcc235eb0b7` |
| Application | 4,641,232 | `b55c4a6c327f59e2d7281c2b458b8c83890e2d32c35645c113e163937e5d5e00` |

USB installation at `0x0` replaced the bootloader, partition table, OTA data and app without a full erase.
Pre-reset readback matched the package, padding through `0x48DFFF` and all 12,001,280 original bytes from `0x48E000`.
The app at `0x20000` matched the OTA file, leaving 2,174,512 bytes per slot. Full `ota_0` SHA-256 was
`95cab64a129508124314052a949213d5f32292448f78c27b0539c1864993a27a`.
The stamp was `d5543ab1-dirty`. Serial ELF prefix `531b6d97f` matched the archived ELF.

## First boot

- The bootloader selected `0x20000` and started `betta-ha-panel-s3-ws4`. The image state was `valid`.
- The old SPIFFS overlapped LittleFS. After a directory-pair error and mount failure `-84`, the first boot
  formatted storage and created default settings and layout. These writes occurred after readback.
- Serial identified TCA9554 on SDA/SCL 15/7, GT911 at `0x5D` and ST7701S at 480 × 480, 16 MHz with `0x36` and `0x3A` overrides.
  V2 and V3 share the wiring. Only the [printed marking](../hardware/panels3-ws4.md#revisions) distinguishes them here.
- The owner saw the color logo, Wi-Fi initialization and setup page without color shift, offset or flicker.
  A later restart showed horizontal displacement and one clipped or wrapped edge from the logo onward. No serial log covers that start.

## Wi-Fi setup and status checks

The AP and port 80 listener started. The first 1,200 s had one application start, no serial reconnects and no panic.
Post-write resync succeeded at 01:52:06.320 and 01:52:07.534. The ISR count of two at 01:52:12.483
includes requested resets and cannot prove two underruns.

| Evidence | Result in this capture |
| --- | --- |
| Wi-Fi management frames | 44 `wifi:m f auth` warnings between 432.471 and 624.948 s on the driver clock |
| Association | 5 station removals after unsuccessful authentication or association. No completed join or address assignment observed. |
| OTA metadata reads | 38 `esp_ota_ops` mapping errors (`0x101`), including 28 in the first 900 s. The first nine arrived at the host from 36.372 to 276.616 s, about 30 s apart. |

In ELF `531b6d97feedb1876d99013970a66c46c565bc6f0804e12a8374351028db18e7`,
`ieee80211_auth_construct` calls `ieee80211_getmgtframe` at `0x421AD396`. A null result logs `m f auth`.
The device failed to obtain an authentication frame buffer. This does not establish a password error.

IDF's `read_otadata()` reported `ESP_ERR_NO_MEM` before the first failed association.
The interval matches the watchdog's loopback `GET /api/version`, which can report `undefined` on lookup failure.
No rollback was observed. The log does not identify the caller or the exhausted resource.

## Horizontal wrap after restart

The original firmware used a single RGB565 framebuffer in PSRAM. With no bounce buffers
ESP-IDF 6.1.1 expects zero refill events, so its missed-refill check cannot detect a lost
pixel alignment. The application requested a restart only after a flash write and a quiet
second. A shift could persist indefinitely without another write. A DMA supply gap is
consistent with [Espressif's description of RGB drift](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-reference/peripherals/lcd/rgb_lcd.html).
The trigger on COM29 is unconfirmed.

The experimental `7d497fd9` selected `CONFIG_LCD_RGB_RESTART_IN_VSYNC` with the
same clock, porches, resolution and touch mapping. At each simulated VSYNC it reset
the FIFO, reset DMA and restarted the link, independently of writes and LVGL.
See the [host comparison](#ws4-recovery) and the physical failure below.

The local ESP-IDF 6.1.1 rebuild on 2026-12-14 at 21:08:11 produced a 4,640,432-byte
application, 800 bytes smaller, with 2,175,312 bytes free in each OTA slot.
Application SHA-256: `7d497fd99ab2c52902298404903ffffad6aaf5a719212ed706e7ebda4e238287`.
The image checksum, appended hash and ELF digest matched. Only the VSYNC option changed
in the generated configuration. The partition table and S3 dependency lock were unchanged.
Local tests passed for nine controller scenarios, both S3 profiles, six profile checks
and four simulator cases (splash, rotation and settings with both clocks).

## COM29 verification of the VSYNC build

Both application-only installations on 2026-12-14 matched the original USB ID,
base MAC, S3 revision and flash ID. The setup screen had no LAN connection.
OTA sequence 1 had valid CRC and state 2 (`valid`) for `ota_0`. The slot before
the VSYNC trial matched `b55c4a6c` including its erased tail.

Each preflight verified both pre-BETTA copies and a fresh 16 MiB backup against
device MD5s, including separate slot, NVS, OTA, crash and LittleFS comparisons.
The filesystem contained settings and an empty layout, with no chart history or KNX registry.
Writes covered only `0x20000`–`0x48DFFF`, including padding. The remaining slot
bytes were already erased. Readback for the VSYNC trial matched the expected
16 MiB and device MD5, including 9,961,472 unchanged bytes outside the slot.

| Scope | SHA-256 |
| --- | --- |
| Complete updated `ota_0` | `c620047e2bf7a80c53532c62f99ec60d56c55870ede887355a6989ae935d7dcd` |
| Matching application ELF | `291f961d13fdbbc03b6cb0b0a46c82a883ac8d68d69d755c1865029f26ff68a4` |

### Physical result: horizontal alignment failed

The owner saw a centered logo and both edges on the first start. Text and edges
briefly jumped sideways and returned, including while the setup page was stationary.
All three subsequent USB resets with power connected produced both sustained displacement
and short jumps. Displacement was visible as early as the color logo. Its direction varied.
That trial ended after the third restart.

### Serial evidence

Each of the four starts loaded `betta-ha-panel-s3-ws4` v0.9.2 from `0x20000`,
built at 21:08:11 with ESP-IDF 6.1.1. The ELF prefix was `291f961d1` and the running
image state was `valid` each time. No fallback, panic or USB disconnect was recorded.
Each start detected V2/V3 wiring (TCA9554), GT911 at `0x5D` and a 480 × 480 display
at 16 MHz. Each logged `RGB scanout resync at every VSYNC` once.

The host recorded 519.76 s. Durations use the host monotonic clock between resets or until capture end.
They measure serial coverage. The owner observed short startup intervals.

| Start | Capture (s) | First OTA mapping error (s) | Mapping errors | `m f auth` |
| --- | ---: | ---: | ---: | ---: |
| First start after programming | 192.78 | 36.13 | 6 | 0 |
| Warm restart 1 | 48.09 | 36.15 | 1 | 0 |
| Warm restart 2 | 48.06 | 36.13 | 1 | 0 |
| Warm restart 3 | 230.83 | 36.14 | 7 | 8 |

The VSYNC message identifies policy only. IDF's `lcd_rgb_panel_try_restart_transmission()` notes that late
restarts can repeat the first pixels. Timing, PSRAM starvation and the trigger of sustained displacement remain
unconfirmed. Displacement at the logo preceded both error sequences below.

### Setup and memory

- The setup AP and HTTP listener started four times. During restart 3 the driver
  reported eight `wifi:m f auth` warnings at 161.282–170.236 s, then `m f deauth`
  and one station removal at 186.237 s. There was no recorded address assignment.
  In this ELF, `ieee80211_auth_construct` calls `ieee80211_getmgtframe` at
  `0x421AD226`. The null return leads to the warning. This confirms the management
  frame failure seen with the first image. The client identity and credentials were
  not tested.
- All 15 `mmap otadata` errors were `0x101` (`ESP_ERR_NO_MEM`). The repeated
  interval of about 30 s matches the loopback watchdog probe, which also runs in
  setup mode. The image state lookup can report `undefined` on failure.
  In this ELF, `spi_flash_mmap` requests 12 and 4 bytes of internal memory before
  calling `esp_mmu_map`. The log does not isolate the failed allocation or the caller.
  The pre-reset OTA bytes were intact and the boot-time state queries succeeded.
- The retained minimum was **12 bytes** for the first start and warm restarts 1 and 2.
  The first previous-run message referred to `b55c4a6c`. Restart 3's minimum was unavailable.
  IDF sums low-water marks that can occur at different times. Serial lacked current internal free,
  largest block and free DMA memory. No link between memory pressure and the shift was established.

The offline editor test (`tests/webui/capabilities.test.mjs`) passed with all revision labels and an absent revision.
It expects **Type** to show `4" (Waveshare S3) V2/V3`. The physical device remained on setup.

## Offline review of the recording { #ws4-recovery }

The separate owner recording contains 686 frames at 30 fps. Its time origin is
independent of the four serial captures. Only geometry and luminance were measured.
The recording and setup credentials remain private.

- Large areas of white appeared between 5.13 and 8.80 s, with interruptions.
  At 5.30 s all 525 sampled rows met the brightness threshold (over 82% of the
  central 360 pixels above 201/255). By 8.83 s none did. The logo and startup
  text showed ghosting during the transition. Exposure and persistence can
  combine successive refreshes in one recorded frame.
- Setup frames 336, 535, 580, 654 and 655 had a second title about 22 video pixels
  left of its normal position. The bar edge moved 22.63–23.49 pixels left while
  median bezel motion was zero. A 340-pixel bar spans about 461 video pixels,
  giving roughly **16–17 LCD pixels**. This measures the short ghost images.
  The direction of the sustained displacement varied across the owner's starts.

### Restart and timing

The [board mapping](../hardware/device-notes.md#panels3-ws4) and local
`esp_lcd_st7701` 2.0.2 preset agree on the 480 × 480 interface. The standalone
Waveshare demo was unavailable offline. The preserved settings use 16 MHz,
rising-edge PCLK, both sync signals idle high and DE idle low. Pulse/back/front
are 10/10/20 horizontal and 10/10/10 vertical. At 520 × 510 this gives 16.575 ms
per frame, 32.5 µs per line and 975 µs of total vertical blanking. The usable
interval after VSYNC_END is shorter. These are timing calculations.

ESP-IDF 6.1.1 `esp_lcd_panel_rgb.c` starts the first transfer at byte zero.
For a restart it resets the FIFO and GDMA and uses a separate descriptor at
`(LCD_LL_FIFO_DEPTH + 1) × 2 = 34` bytes. This compensates for data already
in flight. In a numbered-pixel model, retaining 17 pixels gives zero shift.
Retaining zero or one gives 17 or 16 pixels of left shift. Late restarts can
also replay pixels. Neither the pipeline contents nor the physical interrupt
latency were measured. The match in magnitude does not prove causation.

| WS4 scanout | Recovery decision | Limitation |
| --- | --- | --- |
| Direct PSRAM, on request (`b55c4a6c`) | After a write | No refill count to detect starvation |
| Direct PSRAM, every VSYNC (`7d497fd9`) | Every frame | Exposes aligned frames to late restarts |
| Internal bounce buffers | Short DMA EOF count at VSYNC | A delayed CPU refill can still miss its deadline |

The candidate keeps one 460,800-byte PSRAM framebuffer. Two internal 4,800-byte
buffers alternate every five lines (about 162.5 µs during active lines).
Refilling requires about 27.8 MB/s of CPU reads. XIP, cache-safe interrupts,
GDMA priority 3 and LCD priority 2 remain enabled. The S3 has no independent
LCD underrun event here. A full count cannot guarantee optical alignment.
Guition keeps direct scanout and its post-write recovery.

### Startup and memory

With SPI pin reuse enabled, ST7701 setup sends Display On before RGB DMA starts.
The framebuffer is zero-initialized, but the first LVGL screen can repaint it.
Brightness configuration could enable the backlight before the splash finished drawing.
The serial intervals from display ready to splash shown were 3.725, 3.740,
3.723 and 3.738 s. This establishes an exposure window, with no synchronized
measurement of white pixels. The candidate starts with a black root and applies
the pending backlight level after the synchronous splash refresh on V2/V3 and
V4. A failed splash still releases the hold for setup. V1 must latch its
backlight before RGB takes pins 8/9 and relies on software blanking.

The 9,600-byte CPU rotation/dimming scratch moves to PSRAM, balancing the new
internal buffer payload. The 10-line draw buffer and LVGL/HTTP stacks (20/14 KiB)
stay internal. The 48 KiB reservation is unchanged. LVGL objects prefer PSRAM.
Wi-Fi retains 8 static RX and 16 each dynamic RX/TX buffers.
The WS4 overlay uses IDF's external BSS option for eligible network data.
Runtime heap headroom, DMA availability and successful association still need
measurement. The allocation failures and the shift have no established common cause.

### Offline checks and candidate images (2026-12-14)

The host exercised IDF's `lcd_rgb_panel_try_restart_transmission()` with generated
configuration headers, stubbed FIFO/GDMA operations and no flash writes.
Across 240 complete frames it requested **240** resets with `7d497fd9` and **zero**
with the candidate. Supplying 95, 94 or 93 of 96 EOF events triggered one recovery
in each case, then none on the next complete frame. Guition and `b55c4a6c` issued
zero restarts in 240 frames and one per explicit request. The test excluded bus contention.

With two brightness requests before the first frame, the old V2/V3 and V4 paths
issued one and two output writes respectively. The candidate issued none until
release, then one per board. Nine controller cases, two S3 profile tests, seven
configuration checks and four simulator tests passed. The RGB565 simulator
checked full-height black splash edges and a centered 340-pixel progress bar.

| ESP-IDF 6.1.1 build | BIN bytes | Free per slot | SHA-256 |
| --- | ---: | ---: | --- |
| Default | 4,640,912 | 2,174,832 | `61e715f0a248b7193a9ead2d28c5cbef8dbab339e802d1ff70ebbc5d71346d67` |
| Optional diagnostics | 4,641,520 | 2,174,224 | `030d6e1bfca1aa1e78642aca67cb8fc83903b2ec954c844480794c208936c202` |

Both images passed checksum, appended hash and ELF checks. Both retained the S3
lock and partition table. The default BIN grew by 480 bytes.
Internal BSS fell 16,432 bytes and data grew 96. The heap start moved down
**16,336 bytes** with unchanged IRAM boundaries. External BSS grew 16,420 bytes,
or 26,020 extra PSRAM bytes including scratch, before allocator overhead and XIP.
These linker and buffer deltas do not predict the runtime minimum.

## COM29 default bounce-buffer trial (2026-12-14)

The complete old slot matched the `7d497fd9` trial's full slot above. The fresh 16 MiB backup had SHA-256
`55c38c98abb79b95deffb2ba91f9ba3035d34e8bc6ceaedf78abc3df1cb339ec`.
Only the default `61e715f0` was written. Before reset, the 6,815,744-byte `ota_0`
matched the BIN plus erased padding. SHA-256 was
`85ee571681da73a8c4a974e566c58782b18b1e2c63d949f37898e2ca18394944`.
All 9,961,472 bytes outside it matched the backup. Full readback matched the expected
bytes and chip MD5. The 16 MiB readback SHA-256 was
`2953e0d6eec66117967b85202ce88cf8c0fea8a0696d013242248f68feffa828`.

The matching ELF has SHA-256
`33fd8d2cb3c0e7204de381dc329ef671605eb549ded337f60bb440647c94183f`.
Its application descriptor reports 22:29:11 and its separate `app_build_stamp` is 22:31:39.

### Physical observations

The owner checked the first start, three powered USB resets and two complete power cycles.
All six reached setup without a reported large white interval, sideways displacement,
wrap, ghosting or jitter. The first logo was centered with both edges intact.
The three powered resets had all failed on `7d497fd9`. The new observations were visual,
without frame-by-frame measurement against the old recording.

### Serial evidence and limits

Five captured starts loaded v0.9.2, ELF prefix `33fd8d2cb`, from `ota_0` at `0x20000`.
Each reported `valid`, V2/V3, GT911 at `0x5D`, `2x5-line bounce, EOF recovery` at 16 MHz,
the setup AP and HTTP listener. No rollback, panic or RGB initialization failure was logged.
The display message identifies the mode. The default build does not count DMA restarts or time VSYNC.

| Start | Serial coverage (s) | OTA mapping errors | AP disconnects with reason 15 |
| --- | ---: | ---: | ---: |
| First start | 97.846 | 1 | 0 |
| Powered reset 1 | 78.057 | 0 | 15 |
| Powered reset 2 | 78.059 | 0 | 2 |
| Powered reset 3 | 96.519 | 0 | 6 |
| Cold start 1 (from USB return) | 78.725 | 0 | 6 |
| Cold start 2 | No serial connection | Unknown | Unknown |

Host monotonic time with COM29 connected totaled **429.206 s**, longest stretch **350.481 s** across powered resets.
USB did not return after the second cut. The owner ended the test. The continuous 600 s target remains open.
The first start logged `mmap otadata` at +96.522 s (`0x101`, `ESP_ERR_NO_MEM`). The three USB restarts each
reported **12 bytes** minimum internal heap for the preceding run. The first start's previous value belongs to the old image.
Cold power loss invalidates that history. The 48 KiB DMA/internal reservation does not measure free DMA memory.

Compared with 8 `wifi:m f auth` and 15 mapping errors in 519.76 s on `7d497fd9`, this capture had 0 and 1.
The windows and client activity differed. One unidentified client generated 33 AP join messages and 29 reason-15
disconnects (four-way handshake timeout). No DHCP assignment was observed. Credential validity and the cause remain unknown.

The owner deferred provisioning and kept the empty layout and display settings. Editor access, web revision and OTA reads,
network stability, current free internal and DMA memory, largest block, touch corners, brightness, page changes and
flip screensaver wake remain untested. The optional diagnostic image was not installed.

Next, capture 600 uninterrupted seconds including a known setup client and five minutes of periodic status reads.
Check the editor label, OTA state and display during traffic. Keep the default clock on an empty dashboard
separate from an idle screensaver. If separately authorized, compare diagnostic 10 s samples of DMA restarts,
free and largest internal/DMA blocks and VSYNC spacing against 16,575 µs. ISR spacing alone cannot establish latency.
