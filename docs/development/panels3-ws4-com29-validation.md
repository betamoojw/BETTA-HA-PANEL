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

AP and port 80 started. The first 1,200 s saw one app start, no serial reconnect or panic. Resync after writes
succeeded at 01:52:06.320 and 01:52:07.534. The ISR count of two at 01:52:12.483 includes requested resets, so it cannot prove underruns.

| Evidence | Result in this capture |
| --- | --- |
| Wi-Fi management frames | 44 `wifi:m f auth` warnings between 432.471 and 624.948 s on the driver clock |
| Association | 5 station removals after unsuccessful authentication or association. No completed join or address assignment observed. |
| OTA metadata reads | 38 `esp_ota_ops` mapping errors (`0x101`), including 28 in the first 900 s. The first nine arrived at the host from 36.372 to 276.616 s, about 30 s apart. |

ELF `531b6d97feedb1876d99013970a66c46c565bc6f0804e12a8374351028db18e7` confirms a frame allocation failure.
In `ieee80211_auth_construct`, a null `ieee80211_getmgtframe` result at `0x421AD396` logs `m f auth`.
Password validity remains unknown. IDF's `read_otadata()` reported `ESP_ERR_NO_MEM` before the first failed
association. Timing matches the loopback watchdog's `GET /api/version`, which can return `undefined` on lookup
failure. No rollback appeared. Neither the caller nor the exhausted resource was identified.

## Horizontal wrap after restart

Without bounce buffers, ESP-IDF 6.1.1 expects zero refills for the single RGB565 framebuffer in PSRAM.
Missed-refill checks cannot detect lost alignment. The app requested recovery only after a flash write
and a quiet second, so displacement could persist indefinitely.
A DMA supply gap fits [Espressif's description of RGB drift](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-reference/peripherals/lcd/rgb_lcd.html).
The trigger on COM29 remains unknown.

`7d497fd9` changed only `CONFIG_LCD_RGB_RESTART_IN_VSYNC` in the generated configuration. In the
[host comparison](#ws4-recovery) each simulated VSYNC reset FIFO and DMA and restarted the link independently
of writes and LVGL. Clock, porches, resolution, touch mapping, partition table and S3 lock stayed unchanged.

The local ESP-IDF 6.1.1 build on 2026-12-14 at 21:08:11 produced a 4,640,432-byte app, 800 bytes smaller,
leaving 2,175,312 bytes per slot. SHA-256 was `7d497fd99ab2c52902298404903ffffad6aaf5a719212ed706e7ebda4e238287`.
Checksum, appended hash, ELF digest, nine controller scenarios, both S3 profiles, six profile checks
and four simulator cases (splash, rotation and settings with both clocks) passed.

## COM29 verification of the VSYNC build

Both app-only updates on 2026-12-14 matched the USB ID, base MAC, S3 revision and flash ID. Setup had no
LAN connection. OTA sequence 1 had valid CRC and state 2 (`valid`) for `ota_0`. Before this trial the slot
matched `b55c4a6c` including its erased tail.

Each preflight checked both pre-BETTA copies and a fresh 16 MiB backup against device MD5s, including
separate slot, NVS, OTA, crash and LittleFS comparisons. Storage held settings and an empty layout, with
no chart history or KNX registry. Writes covered only `0x20000`–`0x48DFFF` including padding. The tail was already erased.
VSYNC readback matched all 16 MiB and device MD5, with 9,961,472 unchanged bytes outside the slot.

| Scope | SHA-256 |
| --- | --- |
| Complete updated `ota_0` | `c620047e2bf7a80c53532c62f99ec60d56c55870ede887355a6989ae935d7dcd` |
| Matching application ELF | `291f961d13fdbbc03b6cb0b0a46c82a883ac8d68d69d755c1865029f26ff68a4` |

### Physical result: horizontal alignment failed

The owner saw a centered logo and intact edges at first, then brief sideways jumps even on the idle setup page.
All three powered USB resets showed both sustained displacement and short jumps, starting as early as the
color logo. Direction varied. The trial ended after the third restart.

### Serial evidence

All four starts loaded `betta-ha-panel-s3-ws4` v0.9.2 from `0x20000` (ESP-IDF 6.1.1, 21:08:11, ELF prefix
`291f961d1`, state `valid`). Each detected V2/V3 wiring (TCA9554), GT911 at `0x5D` and 480 × 480 at 16 MHz,
logging `RGB scanout resync at every VSYNC` once. No fallback, panic or USB disconnect appeared.
The host monotonic clock measured 519.76 s between resets or until capture end. Visual checks were brief.

| Start | Capture (s) | First OTA mapping error (s) | Mapping errors | `m f auth` |
| --- | ---: | ---: | ---: | ---: |
| First start after programming | 192.78 | 36.13 | 6 | 0 |
| Warm restart 1 | 48.09 | 36.15 | 1 | 0 |
| Warm restart 2 | 48.06 | 36.13 | 1 | 0 |
| Warm restart 3 | 230.83 | 36.14 | 7 | 8 |

IDF's `lcd_rgb_panel_try_restart_transmission()` warns of repeated first pixels on late restarts. The log
confirms policy only. Timing, PSRAM starvation and cause remain unverified. Logo shift preceded both errors.

### Setup and memory

- **Wi-Fi.** AP and HTTP started four times. On restart 3, eight `wifi:m f auth` warnings at 161.282–170.236 s
  preceded `m f deauth` and one station removal at 186.237 s. No address assignment appeared. In this ELF,
  `ieee80211_auth_construct` calls `ieee80211_getmgtframe` at `0x421AD226`. A null result logs the same
  frame warning as before. Client identity and credentials were untested.
- **OTA.** All 15 `mmap otadata` errors were `0x101` (`ESP_ERR_NO_MEM`). The roughly 30 s interval matches
  the loopback watchdog probe even in setup mode. A failed lookup can return `undefined`. In this ELF,
  `spi_flash_mmap` requests 12 and 4 internal bytes before `esp_mmu_map`. The log identifies neither
  failed allocation nor caller. Pre-reset OTA bytes were intact and boot-time state queries succeeded.
- **Heap.** The retained internal minimum was **12 bytes** on the first start and warm restarts 1 and 2.
  The first previous-run message covered `b55c4a6c`. Restart 3's minimum was unavailable. IDF sums
  regional lows that may occur at different times. Serial lacked current internal free space, largest
  block and free DMA memory. No evidence linked memory pressure to the shift.

The offline editor test (`tests/webui/capabilities.test.mjs`) passed with all revision labels and an absent revision.
It expects **Type** to show `4" (Waveshare S3) V2/V3`. The physical device remained on setup.

## Offline review of the recording { #ws4-recovery }

The owner's separate recording spans 686 frames at 30 fps, independent of the four serial captures.
Analysis measured geometry and luminance only. The video and setup credentials remain private.

- **White screen.** Large white areas appeared intermittently at 5.13–8.80 s. At 5.30 s all 525 sampled
  rows met the threshold (over 82% of the central 360 pixels above 201/255). At 8.83 s none did.
  Logo and startup text showed ghosting. Exposure and persistence can combine successive refreshes.
- **Ghosting.** Setup frames 336, 535, 580, 654 and 655 showed a second title about 22 video pixels left.
  The bar edge shifted left 22.63–23.49 pixels with zero median bezel motion. A 340-pixel bar spans about
  461 video pixels, giving **16–17 LCD pixels** of transient shift. Sustained shifts varied in direction.

### Restart and timing

The [board mapping](../hardware/device-notes.md#panels3-ws4) and local `esp_lcd_st7701` 2.0.2 preset
agree on 480 × 480. The standalone Waveshare demo was unavailable offline. The retained 16 MHz PCLK
uses the rising edge, syncs idle high and DE idle low. Horizontal and vertical pulse/back/front
are 10/10/20 and 10/10/10 respectively. At 520 × 510, calculated timing is 16.575 ms per frame,
32.5 µs per line and 975 µs total vertical blanking. Less time remains after VSYNC_END.

ESP-IDF 6.1.1 `esp_lcd_panel_rgb.c` starts at byte zero. Restarts reset FIFO and GDMA and use a descriptor
at `(LCD_LL_FIFO_DEPTH + 1) × 2 = 34` bytes for pixels in flight. In a numbered-pixel model, keeping 17 pixels
gives zero shift and keeping zero or one gives 17 or 16 pixels of left shift. Late restarts can replay pixels.
Pipeline contents and interrupt latency were unmeasured. The magnitude match alone cannot establish cause.

| WS4 scanout | Recovery decision | Limitation |
| --- | --- | --- |
| Direct PSRAM, on request (`b55c4a6c`) | After a write | No refill count to detect starvation |
| Direct PSRAM, every VSYNC (`7d497fd9`) | Every frame | Exposes aligned frames to late restarts |
| Internal bounce buffers | Short DMA EOF count at VSYNC | A delayed CPU refill can still miss its deadline |

The candidate retains one 460,800-byte PSRAM framebuffer. Two internal 4,800-byte buffers alternate
every five lines (about 162.5 µs during active scan), requiring about 27.8 MB/s of CPU reads. XIP,
cache-safe interrupts, GDMA priority 3 and LCD priority 2 stay enabled. S3 lacks an independent LCD
underrun event here. A full count cannot prove alignment. Guition keeps direct scanout and post-write recovery.

### Startup and memory

With SPI pin reuse, ST7701 sends Display On before RGB DMA starts. LVGL can repaint the zeroed framebuffer
and brightness settings could enable the backlight before splash drawing finished. Serial intervals from
display ready to splash shown were 3.725, 3.740, 3.723 and 3.738 s. No synchronized optical measurement
links that exposure window to white pixels. The candidate starts with a black root. V2/V3 and V4 apply
pending brightness after synchronous splash refresh, releasing the hold even if the splash fails.
V1 latches its backlight before RGB takes pins 8/9 and relies on software blanking.

Moving 9,600 bytes of CPU rotation/dimming scratch to PSRAM offsets the internal buffers. The 10-line draw
buffer and LVGL/HTTP stacks (20/14 KiB) stay internal. The 48 KiB reservation remains. LVGL objects prefer PSRAM.
Wi-Fi keeps 8 static RX and 16 each dynamic RX/TX buffers. WS4 uses IDF external BSS for eligible network data.
Heap headroom, DMA availability and association need measurement. No evidence links allocation failures to displacement.

### Offline checks and candidate images (2026-12-14)

The host ran IDF's `lcd_rgb_panel_try_restart_transmission()` with generated headers and FIFO/GDMA stubs,
without flash writes or contention. In 240 full frames `7d497fd9` requested **240** resets and the candidate
**zero**. With 95, 94 or 93 of 96 EOF events, the candidate recovered once per case and never restarted
on the next full frame. Guition and `b55c4a6c` issued zero restarts in 240 frames and one per explicit request.

Two brightness requests before the first frame caused one write on V2/V3 and two on V4. The candidate waited
until release and wrote once per board. Nine controller cases, two S3 profile tests, seven configuration checks
and four simulator tests passed. RGB565 simulation verified full-height black splash edges and a centered 340-pixel progress bar.

| ESP-IDF 6.1.1 build | BIN bytes | Free per slot | SHA-256 |
| --- | ---: | ---: | --- |
| Default | 4,640,912 | 2,174,832 | `61e715f0a248b7193a9ead2d28c5cbef8dbab339e802d1ff70ebbc5d71346d67` |
| Optional diagnostics | 4,641,520 | 2,174,224 | `030d6e1bfca1aa1e78642aca67cb8fc83903b2ec954c844480794c208936c202` |

Both images passed checksum, appended hash and ELF checks and retained the S3 lock and partition table.
The default BIN grew 480 bytes. Internal BSS fell 16,432 bytes and data grew 96. Heap start moved down
**16,336 bytes** with unchanged IRAM boundaries. External BSS grew 16,420 bytes, or 26,020 extra PSRAM
bytes with scratch, before allocator overhead and XIP. These deltas cannot predict runtime minimum.

## COM29 default bounce-buffer trial (2026-12-14)

Only `ota_0` changed from the verified `7d497fd9` slot to default `61e715f0`. Before reset, all 9,961,472 other bytes matched.

| Verified artifact | SHA-256 |
| --- | --- |
| Fresh 16 MiB backup | `55c38c98abb79b95deffb2ba91f9ba3035d34e8bc6ceaedf78abc3df1cb339ec` |
| 6,815,744-byte slot, BIN plus erased padding | `85ee571681da73a8c4a974e566c58782b18b1e2c63d949f37898e2ca18394944` |
| 16 MiB readback, expected bytes and chip MD5 matched | `2953e0d6eec66117967b85202ce88cf8c0fea8a0696d013242248f68feffa828` |
| ELF, descriptor 22:29:11 and `app_build_stamp` 22:31:39 | `33fd8d2cb3c0e7204de381dc329ef671605eb549ded337f60bb440647c94183f` |

### Physical observations

The owner saw a centered logo and intact edges on first boot. **All six starts** (initial, three powered
USB resets and two cold starts) reached setup without reported large white intervals, displacement, wrap,
ghosting or jitter. All three powered resets on `7d497fd9` had shown sustained displacement and brief jumps.
Visual checks established neither VSYNC timing nor stability under network traffic.

### Serial evidence and limits

Five captured starts loaded v0.9.2, ELF prefix `33fd8d2cb`, from `ota_0` at `0x20000`.
Each reported `valid`, the shared V2/V3 wiring, GT911 at `0x5D`, `2x5-line bounce, EOF recovery` at 16 MHz,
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
Cold power loss invalidates that history. The minimum sums per-region lows that can occur at different times.
Current internal free space, the largest block and free DMA memory were not measured.

Compared with 8 `wifi:m f auth` and 15 mapping errors in 519.76 s on `7d497fd9`, this capture had 0 and 1.
The windows and client activity differed. One unidentified client generated 33 AP join messages and 29 reason-15
disconnects (four-way handshake timeout). No DHCP assignment was observed. Credential validity and the cause remain unknown.

### Remaining checks

- The [Wi-Fi setup follow-up](panels3-ws4-wifi-validation.md) covers phone setup and home network access
  on `f5a95737`, separate from the six starts on `61e715f0`.
- Keep the empty layout and display settings. Touch corners, brightness, page changes and flip screensaver
  wake remain open. The default clock is separate from the screensaver.
- The optional image was not installed. If authorized, sample DMA restarts and free and largest internal/DMA
  blocks every 10 s. Compare VSYNC spacing with 16,575 µs. ISR spacing alone cannot establish latency.
