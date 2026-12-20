<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Panel10 KNX feedback validation

On 2026-11-26, COM24 ran Panel10 v0.9.2 on a Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 LCD-X Rev 3.2.
ESP-IDF 6.1.1 built the `e24c81a0` workspace with pending KNX changes. The application descriptor
recorded 23:22:53 and the panel stamp **Nov 25 2026 23:36:56**. The 6,812,512-byte application left
3,232 bytes in the 6,815,744-byte slot.

| Artifact | SHA-256 |
| --- | --- |
| Application | `dfd7244610e350a5d47a4f6f3386913ea7f9b65b99280aec8f7be7ce7d63f4ca` |
| Matching ELF | `bcfd4cdbce398494896d00cd32d351dcf1f77f490b9bef4f098b2b9992fdcc54` |

## Backup

Before download mode, the authenticated editor API reported build 21:17:30 in valid `ota_0`.
The backup covered layout, configuration, all 76 KNX objects, diagnostics and an empty crash inventory.
Anonymous layout access returned HTTP 401.

The ESP32-P4 flasher stub checked the partition table and read metadata (NVS and OTA selection),
the coredump partition and all 19,529,728 bytes of LittleFS. A block checksum failed on the first
high-speed serial attempt before any write. At 921,600 baud the retry verified saved bytes against
on-panel digests. The mounted backup held eight files. Excluding three view-only geometry fields, the layout
matched all nine pages and 45 widgets in the editor export. There were no graph widgets or `.grph`
history files to compare by sample. The KNX registry matched the authenticated export byte for byte.

After archiving all of `ota_0`, the flasher wrote only `0x020000–0x69ffff`. Reading back 6,815,744 bytes
verified the pinned application and original 3,232-byte tail. The whole-slot SHA-256 was
`6498474dbbb15da2e501a5637531ed502c99b04037c78e71e878293b8cd918f2`.
Before reboot, metadata, LittleFS, the coredump partition and inactive `ota_1` matched their pre-write digests.

The 100.099-second COM24 log began at host reset. The bootloader loaded `0x20000` at 1.317 s.
The app logged ELF prefix `bcfd4cdbc`, started HTTP at 22.832 s, loaded all 76 KNX objects at
24.529 s and closed the startup overlay at 25.176 s. Authenticated status showed `e24c81a0-dirty`,
`23:36:56`, valid `ota_0`, next `ota_1`, idle OTA. Safe mode was off. Boot count rose once from
260 to 261 and stayed there through the test.

## Isolated actuator

The host simulated actuator `15.15.198` for panel `15.15.210` using the panel's normal KNXnet/IP Routing
service on `239.255.71.176:43671`. Both multicast group and UDP port differed from the household route.

| Test object | Group address | DPT | Panel access |
| --- | --- | --- | --- |
| Level command and its separate writable alias | `30/7/201` | 5.001 scaling | Write |
| Independent level report | `30/7/202` | 5.001 scaling | Read |
| Angle command | `30/7/203` | 5.003 angle | Write |
| Operating preset command | `30/7/205` | 20.102 HVAC mode | Write |

## Device and editor observations

Chrome loaded the editor from the panel after the test appended a four-widget page. Each sample
included editor labels, a web capture, a 1280 × 800 panel LVGL PNG and the object cache.
A separate host receiver logged routing frame source, direction, APCI and payload. HTTP 202
counted only as queue admission.

| Action | Panel and editor result | Routing evidence |
| --- | --- | --- |
| Open the command-only slider before the first write | Both level widgets showed `--`. | Neither writable object had a last command. |
| Use Live Display pointer input on the native slider to select 80%, then 0% | Both widgets showed 80%, then 0% on both displays. Reloading the editor on the same boot retained the empty binding and showed the cached zero. | The simulated actuator received GroupValueWrite payloads 204 and 0. |
| Add feedback to the same slider, then send 80% | The bound slider showed `--` pending feedback. The command-only alias showed 80%. | The panel's own write did not create feedback on the independent address. |
| Simulated actuator reports raw 158 | The bound slider showed 62% on both displays. Writing 20% through the alias later changed only the command-only display to 20%. | The separate source sent GroupValueResponse on `30/7/202`, decoding to 61.96%. |
| Select 270° and Economy | Two consecutive pairs of captures showed 62%, 80%, 270° and Economy with no new telegrams between captures. | Angle and preset command payloads were 191 and 3. |
| Disable and re-enable isolated routing | Sliders cleared. A write while disabled returned HTTP 400. The rejoined route stayed unknown until fresh data arrived. | After a new 80% write and raw-158 response, the displays again showed 62% and 80%. Fresh zero commands displayed 0° and Auto. |

On the **23:36:56 device build**, disabling routing showed `unavailable` on the native preset and
`--` in the editor (capture 09). Both showed `--` on rejoin before any telegram (capture 10),
then Auto after command 0 (capture 11).

- Browser, panel PNG and registry samples were sequential. In capture 06 the shared command
  changed from 80% in the editor to 32% at registry read while independent feedback decoded
  to 62%. Captures 14 and 15 confirmed 80% and 62% together on both displays with a stable registry.
- The first angle pair crossed another panel write (web 270°, panel 83°). The 270° result excluded
  this pair and used two repeat captures of both displays on a quiet bus.
- Slider calibration selected 79% and 81%. The receiver confirmed final native input at exactly 80% and 0%.

## Restoration and scope

Both passes restored the simulated level command, level report, angle and preset to raw 64, 64, 128 and 1.
The original route ran again with all 76 objects. Final authenticated layout and KNX exports matched
pre-flash files byte for byte. Accounts, themes, language inventory and camera settings also matched.
The administrator could reopen all nine pages. Anonymous layout access still returned HTTP 401.
English, Asia/Shanghai, 12-hour time, Glow, the 180-second flip clock and 23:00 night start persisted.

The time server stayed unchanged. The 8-second SNTP startup wait expired. The clock was still
unsynchronized at uptime 414 s and valid at 541 s without reconfiguration or another boot.

LVGL snapshots and remote pointer events covered slider input with differing simulated feedback.
Wi-Fi stayed connected through the isolated route stop and rejoin. Physical actuators, router
power loss and physical touch were untested.

All 12 host CTest cases passed with SDL on the test process's path. Closing the input pipe fixed teardown
timeouts in two browser drivers after device checks and restoration. Read-only checks verified all 15
capture pairs and the restored layout.

## Local regression after the COM24 trial

The generic entity formatter showed `--` for both offline and unknown presets, failing English and
Chinese offline assertions. Using the KNX unavailable translation in Select fixed both.

| Local test | Result |
| --- | --- |
| Editor preset, DPT 20.102 | Offline showed **Unavailable** / **不可用** and hid the picker arrow. Rejoining showed `--` and enabled explicit selection. Fresh 0 showed **Auto** / **自动**. With independent feedback, a command alone left the preset unknown until live feedback arrived. |
| KNX worker, editor and Panel10 SDL | The worker and editor agreed with 16 native slider labels across eight snapshots, including 80%, 0%, independent 62% feedback, shared commands, failed sends and registry replacement. The angle slider exercised 270° and 0°. |
| Home Assistant Select | The editor kept literal option names for both `select` and `input_select`. In SDL, each sent `select_option` to its own domain and retained the previous option until HA reported the new one. |

All 687 web tests passed with the worker and simulator enabled and none skipped. All 12 host
CTest cases and C layout save/reload passed. Panel10 LVGL/SDL passed 260 KNX and 387 general control checks.

Windows and ESP-IDF 6.1.1 built the **Nov 26 2026 20:15:12** application. Its checksum, embedded ELF
digest and compressed editor matched the artifacts. Chrome replayed eight archived registry snapshots
with the packaged editor (`js/app.4fed3f2ec0ce940b.js`). All 80 English and Chinese labels matched,
including the 32% shared command at the capture 06 registry read.

| Bytes | Nov 25, 23:36:56 (COM24) | Nov 26, 20:15:12 (local) | Change |
| --- | ---: | ---: | ---: |
| Application | 6,812,512 | 6,812,544 | +32 |
| Free in either 6,815,744-byte OTA slot | 3,232 | 3,200 | −32 |
| Compressed editor JavaScript | 568,268 | 568,291 | +23 |

| Local artifact | SHA-256 |
| --- | --- |
| Application | `d6e61f06b9bb9fbef7a4d84b5965977d5f62e22c3a7c64b9d01606469951517c` |
| Matching ELF | `282ad650301398ed01125bbff45235ce0e36d61a22f9540cd6231f0428d41b45` |

## COM24 retest of the 20:15:12 build

On 2026-11-26 the same Waveshare LCD-X ran 23:36:56 from valid `ota_0` before download mode.
The authenticated backup covered nine pages, 76 KNX objects, settings, users, diagnostics and crash
inventory. Anonymous layout access returned HTTP 401.

The web export had 47 widgets. The later 19,529,728-byte LittleFS backup had 46, missing only
`page_5_graph_1` (**Light Angle**) on Page 9. The owner chose the 47-widget web export.
Both snapshots were retained. The mounted backup had eight files, including the original KNX
registry. There were no `.grph` files or pending graph writes for sample comparison.

The flasher checked the old `ota_0` backup against the panel and wrote only `0x020000–0x69ffff`.
A separate serial read of all 6,815,744 bytes verified the 6,812,544-byte 20:15:12 image and
original 3,200-byte tail. Whole-slot SHA-256 was `dcc921719067ce9c05572dd1f3ff615a5c4f7ad090c2ad68fb688394cca856f5`.
Inactive `ota_1`, metadata/NVS, crash storage and LittleFS matched pre-write digests before boot.

The 100.177-second COM24 log recorded `0x20000` loaded at 1.317 s after reset, ELF prefix
`282ad6503` at 2.790 s, HTTP listening at 16.332 s, 76 KNX objects loaded at 18.073 s and
the startup overlay closing at 18.710 s. The authenticated API reported v0.9.2, `e24c81a0-dirty`,
Nov 26 2026 20:15:12, valid `ota_0`, next `ota_1` and idle OTA. Boot count rose from 261 to 262.
The served editor JavaScript matched the pinned image.

The panel booted with the 46-widget disk layout. After restoring the owner's 47-widget export,
the layout matched the HTTP backup byte for byte. The test appended one page without changing existing widgets.
The host actuator and panel used `239.255.71.177:43672` with the original isolated group addresses
plus `30/7/206` for independent preset feedback (readable DPT 20.102).

### Operating preset on the panel and in the editor

Chrome loaded the editor from the panel. Both presets shared a command. Before disconnecting,
the command-only tile showed Economy and the feedback tile showed Comfort. Cycling the isolated
routing service produced the same sequence in English and Simplified Chinese.

| Action | Command-only preset | Preset with independent feedback |
| --- | --- | --- |
| Disable routing | English panel `unavailable`, editor **Unavailable**. Both showed **不可用** in Chinese. | Same offline label. Both editor picker arrows disappeared. |
| Re-enable routing before a new telegram | `--` | `--`. Both editor picker arrows returned. |
| Send a new command with value 0 | **Auto** / **自动** | `--` |
| Receive a new GroupValueResponse with value 0 on `30/7/206` | **Auto** / **自动** | **Auto** / **自动** |

The owner saw **不可用**, then `--`, then **自动** on the LCD. Panel PNGs, editor captures and the
object cache also showed the intermediate step when only the command-only tile displayed Auto.

### Sliders and restoration

| Test | Result on the panel and in the editor |
| --- | --- |
| DPT 5.001 with empty feedback and a second widget on the same command address | Both showed 80%, then 0%. The actuator received payloads 204 and 0. The empty role and displayed zero survived an editor reload. |
| Add independent feedback, then send 80% | The bound slider showed `--` until the actuator returned raw 158 on `30/7/202`, then showed 62%. The shared command-only slider showed 80%. A later 20% command through the alias left the bound slider at 62%. |
| DPT 5.003 angle | Both showed 270°, then 0°. The actuator received payloads 191 and 0. |

The retest used the panel command API. The isolated receiver logged 20 telegrams including panel writes
and host actuator replies. All 16 pairs of editor and 1280 × 800 panel PNGs had stable object state
and no intervening telegrams. Across 11 English observations, all 44 native label regions matched the earlier
panel reference pixels. A physical KNX actuator and physical router outage remain untested.

The simulated actuator returned to its starting values. The original route ran with all 76 objects.
The nine-page, 47-widget layout matched the selected web backup byte for byte, including **Light Angle**
and its `light_angle` feedback binding. The registry, users, themes and camera configuration matched
their backups. Only current time and Wi-Fi signal differed in settings. English, Asia/Shanghai,
12-hour time, Glow, the 180-second flip clock and 23:00–06:00 night schedule were restored.
At uptime 285 s the boot count remained 262 with valid `ota_0`. Anonymous layout access returned
HTTP 401 after sign-out.

## Pre-commit review on the host

A second hash and content check of the 20:15:12 archive verified the slot, 16 paired captures,
20 telegrams and restored 47-widget layout. Local tests reproduced mixed routing sessions across
registry pages, conflicting shared-address values and a stale picker reply replacing a fresh Auto.
After the fixes, reads spanning a reconnect restarted once, aliases used the latest observation
per direction and the newest completed reply prevailed. Reserved HVAC reports cleared bound
readings. A fresh zero restored Auto. Command-only switches and sliders started at `--`.
A first card tap queued a toggle on a command-only switch. Failed or pending sends kept the previous value.

All 691 web tests, 12 CTest cases and C layout persistence passed. Panel10 SDL passed 273 KNX and
388 general control checks. Chrome replayed all 16 archived COM24 observations with the rebuilt editor,
matching 80 labels and every preset arrow. The ESP-IDF 6.1.1 **21:12:10** image used 6,813,280 bytes,
leaving 2,464 bytes per OTA slot (736 fewer than the device-tested build).
Application SHA-256 was `b9c5b32b729cd607e00057b8c90eacc84ad70576a8cecd14be95bc92551c93c9`.
At review, the 21:12:10 image and new reconnect, alias and invalid-report cases had local coverage only.
The preceding COM24 trial used **20:15:12**.

## COM24 verification of commit `c9d61c3`

The clean `dev` checkout produced the Waveshare LCD-X image with ESP-IDF 6.1.1 on November 26, 2026.
The application descriptor and the running panel both reported **21:33:28**. The 6,813,264-byte image left 2,480 bytes free.

| Verified artifact | SHA-256 |
| --- | --- |
| Application | `ba28ac0ffe03fc4afbe99081c986a50b63c5c47684e57cc378042a029c21fcdb` |
| Matching ELF | `f51898dcffa5c6782cc21a0c37e490dd41654a4c24d88877e254248440423024` |
| Entire `ota_0` read back over COM24 | `db6711252cc73640acda3ea94285069715e5bfdc0f33be6fe4e30ae92eb87cb9` |

The administrator export and frozen LittleFS backup agreed on nine pages and 47 widgets, including **Light Angle**.
LittleFS held eight files in 19,529,728 bytes. No `.grph` or `.grph.tmp` history was available for sample comparison.
The old slot matched the 20:15:12 backup. Only `ota_0` at `0x020000–0x69ffff` was programmed. A separate read verified all 6,815,744 bytes
including the original tail. Before reboot, `ota_1`, metadata/NVS, crash storage and LittleFS matched their pre-write digests.

The 100.044-second COM24 log starts at reset. The bootloader loaded `0x20000` at 1.317 s, HTTP started at
19.958 s, KNX loaded 76 objects at 21.712 s and the splash closed at 22.357 s. The API reported `c9d61c30`,
valid `ota_0` and idle OTA. Boot count rose once from 262 to 263 and remained there through uptime 562 s.

Five temporary widgets used a host-simulated actuator on `239.255.71.178:43673`. Chrome loaded the editor from the panel.
Wi-Fi stayed connected while the isolated KNX route stopped and rejoined.

| KNX exercise | Result on the panel and in the editor |
| --- | --- |
| Shared DPT 5.001 command, feedback empty | Both sliders showed 80% then 0%. The panel sent raw values 204 then 0 on `30/7/201`. Reloading the editor kept the feedback empty and the value at 0%. |
| Independent slider feedback | An 80% command left the bound slider at `--` and the command-only slider at 80%. The actuator returned raw 158 (61.96%) on `30/7/202`. The bound slider showed 62% and stayed there when the shared command changed to 20%. |
| Chinese DPT 20.102 preset | Both tiles showed **不可用** offline and `--` after rejoining. Command 0 changed the command-only tile to **自动**. The other stayed at `--` until feedback 0 arrived, then also showed **自动**. The owner confirmed the three states on the physical LCD. |

Chrome held a completed epoch 4 picker reply for **811 ms** with command 3 (Economy) and feedback 1 (Comfort).
Fresh command and feedback values of 0 arrived in routing epoch 5. Both previews showed **Auto** immediately before and after releasing
the old reply. The picker retained active routing and command 0. The next panel capture showed **Auto** on both tiles.

![Chinese panel crops after wake, with the command-only preset on the left and the independently reported preset on the right](../img/development/panel10-knx-c9d61c3-presets.png)

The 180-second flip clock covered four first-pass Chinese panel captures. A remote tap on blank test-page space woke the panel.
Five repeats covered the baseline and four steps above. In 13 original and four replacement pairs, all 85 native label regions
matched 20:15:12 references. Editor values agreed at all 17 checkpoints. The receiver logged 24 telegrams initially and six on repeat.

The actuator returned to its initial values. The 47-widget layout, including the `light_angle` binding, the 76-object registry,
accounts, themes and camera configuration matched their backups byte for byte. Only live time and Wi-Fi signal differed in the settings export.
Both sessions signed out. Anonymous layout access returned HTTP 401. Three host tests covered late replies, paginated reconnects and shared addresses.
