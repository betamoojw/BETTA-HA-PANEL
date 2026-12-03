<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel86 KNX top bar validation

On 2026-12-03 the [Waveshare ETH-2RO](../hardware/panel86.md) on COM27
showed the K symbol whenever KNX was enabled, including during Ethernet loss.
The [top bar](../top-bar.md) indicates the saved preference. Check the editor
for [KNX routing status](../knx.md#configuration).

## Installation and readback

The wired MAC, USB serial and stored device identity matched the prior COM27
archive. The ROM identified an ESP32-P4 v1.3. The editor and flash metadata
agreed on the valid active slot, `ota_0`. The operator confirmed network
isolation from the KNX bus. No Wi-Fi station was configured.

| Item | Result |
| --- | --- |
| Installed application | `betta-ha-panel-86-v1` v0.9.2, chip revisions 1.0–1.99 |
| Running source and build time | `6150bdcf-dirty`, 2026-12-03 15:06:11 |
| BIN / capacity per slot / free per slot | 6,574,480 / 6,815,744 / 241,264 bytes |
| BIN SHA-256 | `3ae0291f5fc9dab47e57637a2116804a19c8a79c302530bb5f31707f3b63764a` |
| Whole `ota_0` SHA-256 after readback | `478cc22621d5244e8a997c31d4150005f95ac91a8699956ae2ca9383e68363af` |

The local 32 MiB backup reused blocks only after matching the device MD5.
Changed blocks came from COM27. Two whole-device MD5 checks and local SHA-256
readback verified the backup. The previous application slot, original factory
archive, web exports and diagnostic records were retained locally.

Only sectors `0x020000–0x665fff` were written. All slot bytes matched the
BIN, 3,696 erased padding bytes and 237,568 untouched trailing bytes.
Before reset, the whole-chip MD5 matched the backup with only those sectors
replaced. After boot and after restoration the app reported `ota_0` valid,
`ota_1` next, no update in progress and no safe mode or rollback.

## Physical observations

The operator saw K appear, disappear and reappear promptly in Dark. Home
Assistant moved into the vacant space. The clock and neighboring icons were
clear and unobstructed in Dark and Light. The operator unplugged Ethernet
in Light and saw K remain on the LCD while the cable was out.

## Editor and Live Display

The editor loaded from the device. Its only configuration writes were the
four KNX checkbox requests below. A separate theme-only API call selected
each palette. The mirror stayed in view-only mode. Times run from interception
of the outgoing `PUT /api/knx` to the first completed mirror frame matching
the new right-hand header pixels. They include network and browser delay.
Physical LCD latency was not timed.

| Theme | Change | Mirror delay |
| --- | --- | ---: |
| Dark | Enable | 724 ms |
| Dark | Disable | 1,739 ms |
| Dark | Enable again | 663 ms |
| Light | Disable after reconnect | 739 ms |

All four returned HTTP 200. One earlier automated disable click produced
no PUT and timed out waiting for a response after 12 seconds. The switch
was still on. The retry succeeded. The trace did not capture whether the
checkbox was disabled at the instant of that click.

The Home Assistant chip moved 64 px to the right on disable. In both themes
the clock and Ethernet and settings icons retained their positions. In the
720 × 720 mirror, K was light on dark and dark on light. The two Dark enabled
captures matched in the right-hand header, as did the two Dark disabled captures.

These COM27 Live Display crops show the rightmost 270 × 60 pixels of the
top bar. Each pair shows KNX enabled, then disabled.

**Dark**

![Dark, KNX enabled](../img/development/panel86-knx-dark-on.png)
![Dark, KNX disabled](../img/development/panel86-knx-dark-off.png)

**Light**

![Light, KNX enabled](../img/development/panel86-knx-light-on.png)
![Light, KNX disabled](../img/development/panel86-knx-light-off.png)

## Serial and link recovery

The 295.780 s log contains one app load, three matching JD9365DA reads,
GT911 initialization and one splash handoff. No LVGL lock timeout, panic
or watchdog reset was logged. The initial time-sync wait expired. The clock
became valid later. The previously observed MAC type 0 query error occurred
31 times with no observed loss of service attributable to it.

| Elapsed from serial reset | Event |
| ---: | --- |
| 211.874 s | Ethernet down |
| 212.078 s | KNX multicast leave warning, errno 125 |
| 217.868 s | IP101 link up |
| 218.887 s | DHCP restored the same IPv4 address |
| 218.890 s | Ethernet interface ready |
| 219.078 s | KNX joined the routing group again |

HTTP receive errors and a WebSocket close coincided with the outage. The KNX
transport calls `close_socket` even if `IP_DROP_MEMBERSHIP` fails. Resource
reclamation was not measured directly. The editor
then reported routing active, bus unconfirmed, with no last error. Live Display
automatically opened a second socket. The right-hand header in fresh frames
235 and 239 matched the pre-outage Light capture. Only the operator observed
the display while offline.

## Restoration and limits

KNX returned to disabled and the original Ocean theme and Flat appearance
were restored. The valid empty registry, empty layout, theme responses,
login state (open access), board I/O and recorded voice fields matched the
baseline byte for byte. The settings comparison differed only in local clock
time. English, Asia/Shanghai and 24-hour time were retained. XiaoZhi stayed
paired with the assistant and wake detection off. Both relays reported off
and RS485 remained at 115200 baud.

The sampled KNX sent, received and rejected counters were zero. No group
read/write, relay or serial peripheral command was issued. The backup had
no local chart history samples to compare. Real bus delivery, Wi-Fi fallback,
physical relay contacts, RS485 traffic and other boards were outside this trial.

## Offline review after the COM27 trial

In Chrome 158 with a delayed status GET, the original checkbox was disabled.
A mouse click produced neither a change event nor a PUT. Clicking after the
read finished worked. This reproduces the missed-click symptom.

The revised editor keeps the switch available during background reads once
the initial status is known. It ignores older reads and their errors, sends
one switch write at a time and combines intermediate clicks into the latest
choice. If the final write fails, the editor shows the error and restores the
last confirmed value. Registry and command controls remain blocked during
the write. The offline browser and web tests covered delayed reads, rapid
changes, rejection, retry and draft preservation.

All 707 Web tests passed with the native KNX service and LVGL simulator
enabled. The KNX host suite passed 15 tests. The 480, 720 and 1280 pixel
simulators passed nine clock, settings and license checks and 6,372 layout
renders. The 720 pixel gallery generated 294 images without errors.

The Windows ESP-IDF 6.1.1 rebuild used the same configuration, dependency
lock and partition table. The first incremental build reused the old
timestamp. Recompiling the timestamp object produced the distinct build below.
Its BIN contains the revised web bundle. **This build was not flashed.**
All physical observations and Live Display captures above belong to
`3ae0291f`.

| Local review build | Result |
| --- | --- |
| Source and build time | `6150bdcf-dirty`, 2026-12-03 15:46:12 |
| BIN / change from installed image / free per slot | 6,574,624 / +144 / 241,120 bytes |
| BIN SHA-256 | `19ac3aa753d0e5b07440cf13d54d3f50ae7424fe59198e808c707e2eee61c057` |
