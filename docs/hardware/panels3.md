<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Guition ESP32-S3-4848S040

## Hardware

Use `panels3` only for the **capacitive GT911** Guition ESP32-S3-4848S040. Touch uses the board's
default orientation without axis mirroring. This profile excludes resistive and no-touch assemblies.
The ESP32-P4 Guition JC8012P4A1 uses `paneljc`.

| Item | Specification or limit |
| --- | --- |
| Display | 4-inch 480 × 480 ST7701S, 480 × 360 dashboard after status and navigation bars |
| Memory | 16 MB flash, 8 MB Octal PSRAM |
| Network | Native 2.4 GHz Wi-Fi for dashboard and setup access point. No C6 or C6 firmware updates. |
| Backlight | GPIO38 PWM for shared brightness, dimming and night policy |
| Capacity | Five pages and up to 512 cached Home Assistant (HA) entities and states |
| PSRAM | The cache limit leaves room for RGB framebuffers, TLS, fonts and images |
| Peripherals | Audio output, relays, SD card and camera sensing disabled. Software JPEG decoding is slower than on P4. |

## Firmware

Use a `panels3` image if the release lists it, or build this checkout's `panels3` profile.
P4 images cannot run on this board. OTA checks the S3 project name `betta-ha-panel-s3`.
During an update, the 480 × 480 screen shows the status, progress bar, percentage and byte count below the BETTA OS logo.

## Installation

Export settings/layout and back up flash before migration. A factory image overwrites stored credentials.
First installation requires USB because partitions differ from older upstream S3 images.
Connect a data cable to the board's USB port and follow [Build and flash](../development/build.md#guition-esp32-s3).

## Compact widgets

Rearrange older layouts, especially from 720 px or larger panels. S3 text growth uses a separate table
and 16 px floor. Small price and stock cards limit growth to preserve readings and plots. Give large cards
their own page. Wallbox and Bambu printer fit from 320 × 320, or 456 × 336 with a 12 px margin.
Energy fits all six nodes on 480 × 360 and opens popups for details. Date/time fields scroll when both
groups appear, keeping Save and Cancel visible.

Flat-style LVGL simulator previews use public synthetic data.

![Compact Energy page in the simulator](../img/gallery-panels3/energy.png)

[Wallbox preview](../img/gallery-panels3/wallbox.png) ·
[Bambu printer preview](../img/gallery-panels3/bambu.png)

## Limits and validation

[Manual brightness saving](../development/hardware-capabilities-validation.md#guition-com26-brightness-save-order-2026-12-09)
passed autosave, immediate Save and reload. [OTA upload](#page-visibility-and-clock-ota-trial) passed separately.
Rollback, broader dimming and HA service actions remain open. Short device trials below establish neither
sustained load nor all-widget coverage.

### Build and simulator, 2026-10-18

The `dev` tree based on `dd4f752` built for `esp32s3` with ESP-IDF 6.1 within the 0x680000-byte OTA slot.
Windows CRT lacks POSIX functions for the full host suite. Targeted C tests ran natively.
The following checks passed.

- S3 geometry/OTA identity/navigation, 17,607 font-scale checks, 250 editor tests, web checks and strict docs.
- Compact `tests/simulator/panels3.json` overlap/bounds in four styles at three text steps (12 renders).
- 6,138 gallery/edge/state renders at three text steps and 234 focused popup renders covering English,
  German, four styles and date/time scrolling. Font manager budget/failure testing passed 292 checks.

### Startup and dashboard on COM18

The ESP32-S3 revision 0.2 unit had 16 MB flash and 8 MB PSRAM. After full flash backup, seven LittleFS files
migrated from older S3 partitions with matching hashes. NVS persisted. The preserved old layout fails current
validation. PSRAM passed startup tests. GT911 at 0x5D registered with LVGL. The setup access point started
and HTTP listened on port 80.

Double full refresh stalled the display task. Single-framebuffer partial refresh removed display-lock
failures during the 90-second boot capture but can tear during updates. The owner confirmed clear text and
correct colours. App flash digest and boot ELF hash matched the build. A final 90-second capture showed no
display-lock failures, panic, invalid core-dump errors or repeated Wi-Fi-driver initialization.

After provisioning, station Wi-Fi, LAN reads of editor HTML/JS/CSS, version/task/log/layout APIs and a
480 × 480 LVGL snapshot succeeded. Default dashboard results on `dd4f752c-dirty`, 2026-10-18 20:59:46,
included valid OTA and no retained crash. At 269 seconds internal heap had 63,879 bytes free
(8,336-byte minimum) and PSRAM 2,754,368 bytes free. Startup and early rendering logged 33 short display-lock
timeouts, unchanged at 111 and 269 seconds. Both UI heartbeats stayed current, HTTP responded and watchdogs
reported no restart. Token rejection prevented authenticated HA tests. The owner confirmed accurate touch on
upper icons, popup close and both lower page tabs, with normal switching.

The compact-widget build (`dd4f752c-dirty`, 2026-10-18 22:26:34) ran after a fresh 16 MiB backup and
COM18 app-only write. NVS/boot metadata and full LittleFS digests held before boot. Wi-Fi and HA authentication
reconnected. Temporary isolated Printer, Wallbox, Weather, Solar and Energy pages rendered completely.
The owner confirmed display, touch and page switching. No matching HA devices were available to test live
printer/charger actions or populated forecasts. The original two-page layout was restored byte-for-byte.
Only live Wi-Fi signal differed in exported settings.

The owner reported occasional idle shifts/flashes across the screen. Combining 8 MHz RGB scanout and conditional
bounce-buffer recovery proved insufficient. The final image initialized RGB/GDMA on LVGL core CPU1, enabled
the cache-safe RGB ISR and kept its 2,576-byte adapter callback context in internal RAM. The owner confirmed
stable idle and page switching without jitter in this trial.

- App SHA256 `466fbfda59c9b38c3a25c25239155754306448d921dccd96844c5e9c6e34196f`.
  Boot ELF prefix `cdbfda58c` matched the archive. At 185 seconds, free internal heap was 53,219 bytes
  (7,852-byte minimum), PSRAM 2,732,596 bytes. Both UI heartbeats were current with no watchdog restart.
- Two startup reports came from intermediate image `7aa162ca0`, whose cache-safe driver rejected a PSRAM
  callback context. The final image had no new report. After verification of local backups, the old reports
  were erased at the owner's request. The warning cleared. Settings and original layout matched after both
  test and cleanup. Diagnostics remain local.

### Browser mirror validation

Live Display supports this board. The [November 18 diagnosis](../development/panels3-auth-png-validation.md#live-display-follow-up)
covers startup and memory fixes. On 2026-10-19, `54f70265`-based mirroring passed 268 editor checks and
48 real-LVGL capture/input cases (four geometries, three render modes, four rotations). Only S3 was built
and flashed. COM18 passed complete/delta decoding, remote page switching, read-only default, heartbeat expiry,
stale-session rejection and reconnect. The browser showed the actual Energy page and downloaded a 480 × 480 PNG.

Initial bounce-buffer builds jittered even after disconnect. A 6 MHz trial and the byte-identical previously
stable image also jittered in the same setup. With 8 MHz direct EDMA scanout the owner confirmed stable idle,
switching, colours and position with mirroring open and closed. Free internal memory measured 70,227 bytes
during protocol checks. This short trial used computer USB power and applies only to this board.

App SHA256 `9c256375283267c93c7ea6709e44202dc917c6ff88414575624a89334b637f09`.
Boot ELF prefix `ada66942d` matched the saved build. OTA was valid, HA reconnected and no new crash or watchdog restart
appeared. App-only flashing preserved NVS/boot metadata and LittleFS digests. Settings and original layout
were rechecked. Backups and private captures remain outside Git.

### Chinese validation

On 2026-10-19, the `d490f0f9` working tree passed editor selection, panel rendering and Live Display in
both Chinese languages on COM18 alone. Simplified Chinese persisted across reload. Remote navigation worked.
With mirroring active the owner confirmed clear traditional Chinese, stable output and accurate local touch.
That build's compact font had 699 codepoints (204,804 bytes). S3 XIP uses PSRAM for embedded fonts, ruling out
a larger general-purpose subset. Free PSRAM after boot was about 2.50 MB. Direct DMA stayed at 8 MHz.

App SHA256 `fb44ffec01b014783d03566ce8379ace39c830254f247b4087d0f6e7dbbcbba9`.
Boot ELF prefix `5fe432646` matched, OTA was valid and no new crash appeared. App-only flashing preserved
NVS and LittleFS digests before boot. English was restored and local backups retained.

### European language validation

On 2026-10-19, a `d490f0f9` working-tree build passed German, Spanish, French and Polish Energy-page and
accent checks on this S3. The owner confirmed legibility, stability and local touch/navigation.
App SHA256 `49d0999b64a9cd54393a594cbaddaf6bfa59eb7aff9eaa2ce5df6d9377503e6a`.
Boot ELF prefix `dbb50c086` matched and OTA was valid. App-only flashing preserved metadata/NVS and filesystem
digests. After restoring simplified Chinese, layout and settings matched pre-flash snapshots except live Wi-Fi
signal strength. Local backups remain outside Git.

### Time zone validation

On 2026-10-19, the `dba487f9` working tree passed Shanghai, Kolkata, Kathmandu and UTC offset/persistence
checks on COM18. Device-backed browser search, selection, reload and invalid-location rejection passed.
Original `CST-8`, language, brightness and layout were restored. Boot ELF prefix `99ebaa5b1` matched and OTA
was valid. App-only flashing preserved metadata/NVS and filesystem digests. With the display driver unchanged,
the owner confirmed Beijing time, touch/page switching and no visible anomaly during this trial.

### Save stability validation

On 2026-10-20 the owner reproduced persistent right displacement after editor saves. COM18 passed a short
trial of the current 6 MHz direct EDMA profile, 9,600-byte internal draw buffer and one LVGL-task
resynchronization after a quiet interval following writes. The owner confirmed stable idle, saves, page
switching and touch alignment. ELF prefix `05b98b7f1` matched. 12 editor saves coalesced to three
requested resets with none further at 94–168 seconds. OTA was valid and HA authenticated. App-only flashing
preserved NVS/filesystem digests. Settings matched except live clock and signal. Owner layout edits persisted.
Private evidence remains in local backups.

Display-lock timeout also discarded a boot-overlay hide request. LVGL now retains it until removal.
Real-LVGL tests reproduced the old failure and passed fixed automatic/manual-progress and immediate-hide cases.
The owner confirmed dashboard entry and aligned touch.

### Page visibility and flip clocks

On 2026-11-07, local `panels3` checks reproduced no defect in shared page visibility, empty-dashboard flip
clock or flip screensaver. These local LVGL simulations cannot establish physical display, refresh performance
or touch behaviour.

- 515 editor tests and 522 backup/layout assertions passed. The backup fixture used in-memory S3 rectangles
  with content and subscription checks. Graph-history byte retention and queued saves through hide/reload/restore, history
  merge, 218 injected storage faults and 12 clock-style/disable/re-enable round trips also passed.
- Ten selected S3 simulator CTest cases covered native settings, protection timing, fixed centring, themes,
  touch dismissal and timer/animation cleanup. The final rerun passed 59,516 flip-clock and 604 navigation
  assertions. Clock tests covered digit clipping and all seven languages/weekdays at three text steps on
  480 × 360 and 480 × 480, in 12/24-hour formats. Fixed-clock tests used local Windows IANA data.
- In four appearances and two themes, 32 synthetic renders matched byte-for-byte for hidden/empty and
  visible/restored pages. Two additional 480 × 480 flip-saver renders were inspected.

Windows `scripts/build.ps1 panels3 reconfigure build` passed with ESP-IDF 6.1, existing S3 defaults and
16 MB partitions. The 4,384,096-byte app leaves 36% of its 0x680000-byte OTA slot free. Identify it by
SHA256 `0ea80623b6a779c1333e8bd640eaa7a71b96622a1f07b64f6f1d2d088da342a7` and source stamp
`84668816-dirty`, `Nov 7 2026 09:33:26`. The incremental descriptor retains the October 30 compile date.
The matching ELF (prefix `ced0eed96`) is archived locally.

HTTP-only preflight found `3a77ecd0` from 2026-10-20, valid OTA, no retained crash, four pages, two widgets
and no graphs. Layouts matched, only live time/RSSI differed in settings and uptime increased. The old API
lacked `hardware.clock` and format fields, so prior 12-hour preference was unknown. Persistence was tested locally.

### Page visibility and clock OTA trial

On 2026-11-07 an owner-authorized OTA installed the above 4,384,096-byte image. Two ordinary uploads aborted
at 429,888 and 956,651 bytes, preserving the valid image, layout and settings. The old handler limited total
time to 180 seconds. Request two returned HTTP 400 after 180.3 seconds. After better access-point placement,
a paced upload allowed preparation before main transfer and finished in 110 seconds with HTTP 200.
The trial used the normal inactive-slot erase and app-only upload, without serial or a full-flash erase.
The workaround did not establish the original cause.

Running `84668816-dirty` and `Nov 7 2026 09:33:26` matched the upload. Logs confirmed validation after
62 seconds. HA authenticated without retained crash or safe mode. The hash identifies the uploaded file only.
No raw flash or NVS/filesystem digests were read back.

- One populated page was hidden and restored, then all four hidden. After restoration page content matched
  backup and both widgets' content area matched the pre-hide screenshot pixel-for-pixel.
- The default clock showed seconds, Chinese weekday/date and AM/PM in Matte with both dark and light themes.
  The requested 12-hour setting saved and read back without changing other existing preferences.
- The saver activated at a temporary 15-second timeout and 30% brightness. Read-only Live Display showed
  a centred full-screen clock with weekday, date and AM/PM in both themes. Ordinary BMP captures missed
  this overlay. The later [BMP capture fix and OTA trial](../development/panels3-bmp-validation.md)
  captured both themes on this device. Live Display records LVGL flushes only. The owner separately
  confirmed both clocks centred and flipping normally, readable weekday/date and AM/PM, full-screen
  saver and physical touch wake.

Original page data, dark theme, Matte and disabled saver were restored. Layout comparison excluded new root
canvas metadata. Settings matched the post-update baseline except requested 12-hour format and live time/RSSI,
distinguishing new API defaults and capabilities from saved preferences. At 738 seconds OTA was valid, HA
authenticated and no retained crash or safe mode appeared. With no graph widgets on the device, graph-history
retention has host evidence only.

Submission review tightened localized weekday/date and AM/PM checks and restored the prior text-size step
after regression. Focused C/SDL reruns passed. 43 archive checks reconciled image/ELF hashes, OTA results,
layouts, settings, captures and owner acceptance. HTTP reads matched accepted pages, theme and settings except
live time/RSSI, retaining 12-hour format. Review made no device writes or firmware changes.

## Manufacturer references

- [Guition specifications](https://www.guition.com/ku/icms/upload/fb081940d6fc11f09850077a33e1404f/FTPData/UEditor/file/2026121/1768961092477/ESP32-4848S040%20Specifications-EN.pdf)
- [Guition board support](https://components.espressif.com/components/guition-jc/guition_boards)
- [ESPHome board configuration](https://devices.esphome.io/devices/guition-esp32-s3-4848s040/)

See [Device notes](device-notes.md#panels3) for wiring and driver details.
The [COM18 startup validation](../development/panels3-startup-validation.md) records the 2026-11-08 application-only update.
