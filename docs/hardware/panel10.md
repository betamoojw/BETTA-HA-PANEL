<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 Cpt_Kirk | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Waveshare 10.1-inch panel

<figure class="board-hero">
  <a href="../img/hardware/panel10.png"><img src="../img/hardware/panel10.png" alt="Waveshare LCD-X controller assembly and 10.1-inch 1280 × 800 display, with USB TO UART, BOOT, RESET and camera sensing and chime information"></a>
  <figcaption>Illustration based on Waveshare's LCD-X hardware diagram and 10.1-inch dimensions.</figcaption>
</figure>

Use `panel10` for Waveshare **ESP32-P4-WIFI6-Touch-LCD-10.1** (LCD-X BSP).
The separate ESP32-P4-Nano plus DSI kit is unsupported.

## Specifications

| Item | Device / firmware profile |
| --- | --- |
| Display | 10.1-inch, 1280 × 800 |
| Dashboard area | 1280 × 680, after the top and bottom bars |
| Host / Wi-Fi | ESP32-P4 at 360 MHz / ESP32-C6 through ESP-Hosted |
| Flash / PSRAM | 32 MB flash / Hex PSRAM at 200 MHz |
| Display / touch controller | JD9365 / GT9271 |
| Navigation | Up to 12 pages |
| Camera / sound | OV5647 light/presence sensing, off by default. ES8311/ES7210 audio for optional AI Assistant |

## Firmware and revisions

Check the chip revision before flashing. This profile requires **ESP32-P4 Rev3.0 or later**.
Rev1.x needs a different build. Screen size alone cannot establish compatibility.
Use a `panel10` factory image from **v0.9.2-rc1 or newer** listing this LCD-X device and revision.
Earlier images use the inherited Nano BSP. Size optimization keeps camera and voice in existing OTA slots.

## Buttons and ports

For [browser installation](../getting-started.md#2-flash-the-panel), connect a USB data cable to
**USB TO UART (USB-C)**, the upper port on the I/O board. The lower **USB OTG** port has a different role.

## Optional wired network

Wi-Fi is the default. LCD-X lacks an onboard Ethernet PHY and RJ45 port. An external IP101 RMII module
requires a [separate build](../development/build.md#panel10-ethernet) and the specified clock, address,
power and wiring. The driver cannot use USB Ethernet adapters.

With usable IPv4, Ethernet takes priority and the boot screen shows **Ethernet connected**.
Wi-Fi stays connected for fallback on Ethernet link or IP loss. Home Assistant reconnects on interface
or address changes. Failover checks link/IP only, without testing Internet or HA reachability through
each gateway. Settings and the connection popup show the active interface. COM24 has no external PHY,
so wired link and fallback remain unverified there.

## Camera and sound

[Display and brightness](../display.md) covers PWM backlight, night mode and wake-touch policy.
Under **Settings → Display**, the front OV5647 supports **Adapt brightness to room light** and
**Wake on approach** for a dimmed display. Both default to off. **Also wake at night** needs visible light.
Sensitivity ranges from 1 to 10 (default 5). **Test now (30s)** samples presence for up to 30 seconds.
The panel enforces the timeout even if the browser disconnects. Automation processes light and motion
locally without recording or streaming images.

[Settings → Cameras](../cameras.md) separately offers manual JPEG/MJPEG output, adjustments, motion zones and
saved IP/HA sources. The [COM24 output checks](../development/local-camera.md#checks) are separate from
the automation trials below.

[AI Assistant](../xiaozhi-ai.md) provides optional cloud-paired conversation via ES8311 speaker and ES7210
microphone. It defaults to off and shares Common, KNX and User Only MCP tools with the
[ETH-2RO profiles](panel86.md#ai-assistant-and-chimes). Notification and doorbell chimes stay disabled.
The independent driver cannot share the assistant's persistent [audio ownership](peripherals.md#optional-chime-output).

## Validation status and next checks

### Voice on COM24

[AI Assistant](../xiaozhi-ai.md) has three acceptance records on this unit.

- The [AI Assistant spectrum baseline](../development/assistant-spectrum-baseline.md) freezes `dc55fb12`,
  accepted on 2026-11-07 for speech, interruption, echo suppression, reawakening, spectrum/quiet line,
  display and touch. It records CPU, memory, stack, remaining LVGL lock waits and HTTP latency peaks.
- The [f30122b record](../development/assistant-acceptance.md) covers farewell intent, 30-second silence,
  countdown renewal and clock recovery. The spectrum trial did not repeat them all.
- The 2026-11-06 [Xiaozhi acceptance baseline](../development/xiaozhi-acceptance.md) records image `7ec2109d`,
  bounded voice results and recovery steps. Acceptance excludes other units and long-duration operation.

### Camera automation

On 2026-10-27, the v3.2 panel at `192.168.71.120` passed a bounded camera trial
using source `2e48ed6f-dirty`, build stamp `21:53:56`, app SHA256
`b3d261563ea7d2b8018f67f4af50becf8871e7c2174dfd1fb70a1809a09a15e2`.
OTA reported `valid` with no new crash or unexpected restart.

- Covering the lens gave a 10% room-light factor and 8% backlight output. Uncovered in room light, these
  rose to 76–78% and 57–59%. The owner saw the brightness change. Percentages are software readbacks only.
- The owner confirmed touch-free approach wake. During forced night hours, motion restored brightness from
  10% to 75% with night wake on. With it off, motion exceeded the sensitivity-5 threshold while output
  stayed at 10%. The owner saw no brightening without touch. Xiaozhi was paused for these night tests.
- The test expired on the device after 30 seconds. Repeating start and saving sensitivity from 5 to 7
  did not extend it.
- Original settings, sensitivity 5 and Xiaozhi preferences were restored. Layout content retained the
  owner's two page-title edits made during the trial.

Wider lighting/distance calibration and long-term touch/audio coexistence remain untested. No night vision.

### LCD-X startup and storage on COM24

On 2026-10-21, the COM24 ESP32-P4 v3.2 unit (32 MB flash and 32 MB PSRAM)
booted the LCD-X adaptation based on `3a77ecd0`. USB writes passed hash checks,
the running ELF matched, and ESP-Hosted updated the C6 to 2.12.13. The panel
joined Wi-Fi at `192.168.71.120`, reported a valid app and authenticated to HA.
The owner confirmed correct setup-screen colors/orientation, a stable dashboard,
accurate touch and normal local page switching. API navigation and a 1280 × 800
screenshot passed. The complete original P4 flash was backed up locally.

The owner confirmed Live Display mirroring. Two earlier automated browser trials reported busy and display-lock
timeouts of unknown cause and repeatability. Optical backlight, remote touch and long-term stability remain unverified.

On 2026-10-21, esptool 5.3.1 reflashed clean `0a551a2` on COM24 (GD25Q256). One P4 stub session verified
application write/readback and matching pre/post-write MD5 for metadata/NVS, coredump and all 18.625 MiB
of LittleFS through the 32 MiB boundary before boot. Source stamp and valid OTA state matched after boot.
Layout and settings persisted apart from live time, clock-valid status and RSSI. Logs showed splash exit and
touch initialization. In a separate clean-build trial the owner confirmed stable output, touch alignment
and Live Display following local page changes.

ROM cannot address beyond 16 MiB, invalidating earlier ROM-only full-filesystem digests. Use the
[stub preservation procedure](../development/build.md#32-mib-p4-preservation-checks) before boot.
Normal boot diagnostics can subsequently write NVS.

On 2026-10-24, the localization and overlay-lifetime build based on `af827c0`
(with local changes, embedded ELF `329ee66bfab2f60a24f8f066def30d82eb3132e71a5ffe89d41de4d99982dfc1`)
passed an app-only COM24 P4 stub flash. Metadata/NVS, crash storage and full LittleFS matched before boot.
Original HA credentials worked. Three unchanged layout saves and simplified/traditional Chinese switches passed.
Seven samples over 61 seconds showed increasing uptime and no new crash. The owner confirmed no further reboots,
clear Chinese, stable display and normal touch. English was saved and read back. Layout and settings persisted
apart from live clock/RSSI. Xiaozhi stayed disabled, leaving cloud pairing and audio untested.

### COM24 application update, 2026-11-20

ESP-IDF v6.1 built `panel10` `v0.9.2-rc2` for LCD-X Rev3.2 from `dev` at `e3b91b80`.
Staged docs caused the `e3b91b80-dirty` stamp. API time was `Nov 20 2026 09:48:02` China Standard Time,
descriptor time `09:42:34`. The 6,782,736-byte app left 33,008 slot bytes free. SHA-256 was
`64f53e8d8127381bdf95b8aa6f1e5a1320a1c88367d7ff9d3a7f1052aa7d37e8`.

The P4 stub verified the original slot backup and wrote `ota_1` at `0x6A0000` once. Two verification attempts
hit Windows `Access is denied`. Reconnecting COM24 and saving each check separately completed
[app-only verification](../development/build.md#32-mib-p4-preservation-checks) before boot.
Full readback and build MD5 matched (`6a98aff3c5dcd2202c250e75609cae61`). Pre-write digests held for metadata
(bootloader, partition table, NVS and OTA data), coredump, all 18.625 MiB of LittleFS, inactive app and slot tail.

The 225-second UART capture recorded one LVGL lock timeout 50 ms after `Boot splash shown`.
It was followed at the same timestamp by the Wi-Fi recovery policy. ELF `3496adf70` and
the interval point to the 50 ms `ui_boot_splash_set_status()` request in `app_main` after
the first refresh. A timeout skips “Initializing Wi-Fi”. The lock owner remains unverified.
UART reported ESP-Hosted 3.1.0 on both chips, GT9271 initialization and an 855 ms interval
from layout loaded to splash hidden. HTTP reported boot 230 and valid `ota_1` at 231 seconds
of uptime, after COM24 closed. There were no new retained crash reports.

Administrator login through the web form passed. Anonymous layout requests returned HTTP 401 and editor assets matched the image.
Add Widget reported Home Assistant `ready`. View-only Live Display delivered a complete 1280 × 800 frame.
The owner confirmed physical display, touch, page switching and a short voice exchange. At 588 seconds
a screensaver PNG showed the centred 12-hour flip clock with seconds, weekday, date and AM. The version API
uses `weather` for all active non-page screensavers, including this overlay.

Nine pages, 36 widgets, themes, camera and KNX settings and permanent license matched backups. Only export
creation time, live clock and new HA setup and timezone response fields differed. Build, readback, UART,
browser and PNG evidence is in `.local/validation/panel10-dev-com24-2026-11-20/`.

### Startup splash lock diagnosis, 2026-11-20

The fix draws both initial lines under the splash creation lock. Simulated contention on the
old path reproduced the missing Wi-Fi line. All nine selected host checks passed.

The `Nov 20 2026 10:49:49` China Standard Time image (`5b25a9eb-dirty`, ESP-IDF v6.1)
updated only COM24 `ota_1` at `0x6A0000`. The full slot readback matched the application and
preserved the unwritten tail. Metadata/NVS, coredump, the inactive application and all 18.625 MiB
of LittleFS matched before boot. The LittleFS backup mounted read-only with layout and settings
present and zero `.grph` files. Boot 231 still reported valid `ota_1` at 226 seconds. The nine
pages, 36 widgets and saved settings matched, and administrator login and anonymous HTTP 401 passed.

The splash-to-Wi-Fi interval was 1 ms with zero lock timeouts, compared with one in the earlier
trial. The full 225-second count was 12 versus the earlier 1. One timeout followed splash dismissal
by 4.058 seconds, and 11 occurred 206–225 seconds after the host started the reset. The later callers
remain unverified. GT9271 initialized and the layout-loaded to splash-hidden interval was 851 ms.
The dashboard snapshot and two later clock-saver snapshots succeeded. The latter showed the seconds
advancing at 392–394 seconds of uptime. The owner saw “Initializing Wi-Fi” and confirmed normal
dashboard handoff and touch navigation. Touch wake and page switching also worked after the later
timeouts. Optical first-frame timing remains unmeasured. The evidence is archived in
`.local/validation/panel10-boot-splash-com24-2026-11-20/`.

### Post-handoff lock follow-up, 2026-11-20

The first timeout followed splash dismissal by 4.058 seconds and Home Assistant state import by
362 ms, before the 180-second clock deadline. Eleven later warnings came at roughly whole-second
intervals near flip-clock entry. The matching ELF contains a 20 ms request in the one-second
`ui_runtime` refresh. Earlier diagnostics sampled `lvgl_worker` on comparable waits. The 10:49:49
log lacks per-event task and caller addresses to establish individual waiters and holders.

The Wi-Fi line is drawn before Wi-Fi initialization, and splash dismissal deletes its timer.
The adapter's LVGL timer runs the top-bar and screen-protection refresh. Home Assistant status,
alert and weather reads skip a busy mutex and retry on a later tick. A Panel10 timeout records the
waiter, caller PC and available holder context after the wait expires. Use the matching ELF for the PCs.

COM24 boot 235 used the ESP-IDF v6.1 image stamped `Nov 20 2026 12:05:11` China Standard Time
(`5b25a9eb-dirty`, ELF `420a6eefc`). Only `ota_1` at `0x6A0000` was written and the application
readback matched byte for byte. Metadata/NVS, coredump, LittleFS, the inactive app and the unwritten tail
matched before boot. Boot 235 stayed valid at 304 seconds. The 300.083-second UART capture showed zero
LVGL lock timeouts. The count fell from 1 to 0 in the first eight seconds after handoff and from 11 to 0
around reset +206–225 seconds. The clock overlay was active at +210 and +223 seconds, and two snapshots
showed advancing seconds. The owner confirmed the Wi-Fi prompt, saver, wake and page switching. Nine
pages, 36 widgets, settings and login protection matched. LittleFS held zero `.grph` files. Optical
first-frame timing and on-device attribution remain unverified. See `.local/validation/panel10-post-splash-com24-2026-11-20/`.

The review keeps the existing HA alert while the status lock is busy. Wi-Fi loss or disabling HA clears it.
The local ESP-IDF v6.1 rebuild stamped `Nov 20 2026 15:37:58` China Standard Time (ELF `794a658a3`)
had 32,240 slot bytes free. The 17 selected simulator checks, HA and adapter host checks, and eight storage checks
passed. The local build record is in `.local/validation/panel10-precommit-2026-11-20/`.

### Clean `022efa0` COM24 retest, 2026-11-20

ESP-IDF v6.1 built `022efa0` in a clean worktree at `Nov 20 2026 16:06:35` China Standard Time (ELF `4d38d7ff0`).
The full `ota_1` readback at `0x6A0000` verified every application byte and the unchanged unwritten tail.
Metadata/NVS, coredump, all LittleFS and the inactive slot matched before boot.
Boot 237 ran `022efa09` with OTA `valid` at 328 and 391 s.
The 330.098-second UART capture logged zero LVGL lock timeouts, including handoff +0–8 s and reset +206–225 s.
The owner confirmed the Wi-Fi prompt, dashboard handoff, flip saver, touch wake and page switching.
Nine pages and 36 widgets matched. Administrator login and anonymous HTTP 401 passed. Only live local time differed in settings.
The LittleFS backup contained zero `.grph` files, leaving no local graph samples for individual comparison.
HA authenticated and exchanged heartbeats. Busy-lock alerts and timeout caller and holder attribution remain unverified on-device.
UART, readback and screenshots are in `.local/validation/panel10-022efa0-com24-2026-11-20/`.

## Technical notes

Retained COM24 reports show PPA SRM completion timeouts during 270-degree partial updates. Default CPU
rotation of partial RGB565 buffers avoids PPA and retains the display watchdog. COM24 passed the bounded
[CPU-rotation trial](../development/testing.md#panel10-cpu-rotation-regression) with owner-confirmed output and touch.
All-day validation is pending. Unset `CONFIG_APP_DISPLAY_PPA` in existing build directories' saved sdkconfig.
Changing defaults alone leaves saved values intact.

Pin assignments, schematic checks, BSP versions and open points are in the [device technical notes](device-notes.md#panel10).

## Manufacturer references

- [Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X#esp32-p4-wifi6-touch-lcd-101),
  including the LCD-X hardware diagram and 10.1-inch dimensions.
- Official source and examples for [Waveshare ESP32-P4-WIFI6-Touch-LCD-X](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-X),
  including camera and audio identification.
- [Waveshare LCD-X firmware flashing](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-X/Firmware-Flashing),
  including download-mode recovery.

## Related guides

[Install and set up](../getting-started.md) · [Display and brightness](../display.md) · [Home Assistant setup](../home-assistant.md)
