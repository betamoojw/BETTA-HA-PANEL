<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel86 System settings validation

This record covers the native **System settings** dialog on a Waveshare
ESP32-P4-86-Panel-ETH-2RO with ESP32-P4 v1.3, a 720 × 720 JD9365DA LCD
and GT911 touch on COM27, tested on 2026-12-03.

## Installed image

| Item | Verified value |
| --- | --- |
| Application | `betta-ha-panel-86-v1`, v0.9.2, `b0729146-dirty`, ESP-IDF v6.1.1 |
| Running build stamp | 2026-12-03 09:41:57 |
| Application size and SHA-256 | 6,489,200 bytes · `44594ae839bf1189c9461432d5b3e1f024719ab9fc2252f98d719e848b5a0187` |
| Per-slot capacity and free space | 6,815,744 bytes and 326,544 bytes |
| Full `ota_0` serial readback SHA-256 | `6a42f1aec0f551eac20455cb4095f71e1b6a93207f6ccd366bd9c5cbd9400a25` |

Before writing, the layout and settings exports were read back from disk and
checked against their hashes. Two full-chip device checks verified the 32 MiB
backup. The previous application slot and the original factory backup were also
verified. Only the application sectors in the running `ota_0` slot at `0x20000`
were written. The full slot read back over COM27 matched the BIN, 2,960 bytes of
erased sector padding and 323,584 bytes of untouched tail. The full-chip digest
then matched the backup with only the written sectors replaced.

After boot, the device reported the expected build, `ota_0` running and valid,
`ota_1` next, safe mode off and Ethernet connected. The first post-boot settings
comparison matched the pre-write backup apart from the live clock reading.

## Boot and serial observations

The 150.033-second COM27 capture contained one application load at `0x20000`.
All three LCD probes returned `ESP_OK` with `04 = 93 65 04`, `8D = 93` and
`8E = 65`. The firmware selected JD9365DA, initialized GT911 touch and brought
up the IP101 link. The host received the splash show and hide log entries
at 4.243 s and 11.393 s after issuing the reset command. The capture contained zero LVGL
lock timeouts, GPIO27 conflicts, panics or watchdog resets.

During the diagnostic reads, the serial log contained 39 occurrences of
`0 mac type is incorrect (not found)`. The same message appeared in the
pre-flash log. The wired interface remained reachable during the checks.

## Physical display and touch

The owner confirmed that the dark dropdown and highlighted row were legible.
After the first theme switch the device reported Light with Glow. A separate
native Save and a fresh settings read confirmed Light with Glass before
testing the slider and switch.

On Light/Glass the owner scrolled the form, changed brightness from 100% to
70% and switched the clock to 12-hour format. Six consecutive reads between
2,663 and 2,678 seconds of uptime showed both changes. The owner confirmed
using **Save** and restoring both values. At 2,681 seconds the device again
reported 100% and 24-hour format. The owner also confirmed touch, scrolling
and **Cancel** worked, and later found **Save** legible on Dark/Glass.

## Native dialog checks over Live Display

The editor sent gestures to the same panel. Each check paired a 720 × 720
LVGL screenshot with the settings and active palette reported by the device.
Two preliminary remote attempts lost control or had a disabled control toggle.
The affected steps were repeated in a fresh session.

| Check | Result |
| --- | --- |
| Dropdowns | Dark/Glow and both Glass palettes showed a distinct selected row. The open list followed the palette. The current choice also appeared among the standard options. |
| Save | One Save changed Light/Glass to Dark/Glow. A second changed Dark/Glow to Light/Glass. Both pairs matched the reopened dialog and the device responses. Changing just the palette to Dark preserved Glass. |
| Light/Glass Cancel | The draft showed 61% brightness and the 24-hour switch off. Device reads still showed 100% and 24-hour on. Cancel and reopen restored both controls. |
| Dark/Glass Cancel | The draft showed 74% brightness and the switch off. The same readback and reopening checks passed. |
| Scrolling | Save and Cancel stayed in place. On each palette the slider and switch screenshots after reopening were byte-identical to their respective pre-edit screenshots. |

For each spot check, the background pixel came from halfway down the row
or button. The text sample was the highest-contrast colour present in at
least 15 pixels in the label region. On Dark/Glass, white Save text against
`#8497A3` measured 3.03:1, below the 4.5:1 reference used for this check.
The owner found it easy to read on the LCD.

| Palette / appearance | Selected row | Other row | Save |
| --- | ---: | ---: | ---: |
| Dark / Glow | 9.84:1 | 15.04:1 | 8.13:1 |
| Dark / Glass | 9.84:1 | 15.04:1 | 3.03:1 |
| Light / Glass | 7.61:1 | 15.82:1 | 6.72:1 |

The later screenshots, taken after 30 minutes of uptime, show the
[No license warning](../license-management.md#lcd-warning-after-30-minutes)
over part of the dialog title. The controls and both action buttons remained accessible.

## Restoration and scope

The native dialog saved the original Dark/Glow combination. At 3,014 seconds
of uptime the same build was running from valid `ota_0`, with OTA idle,
safe mode off and zero retained crashes. The layout, KNX registry, active
palette, palette list, access state and board I/O responses matched the
pre-flash files byte for byte. The only difference in the settings JSON was
the live local time. Checks included the original language and time zone,
24-hour clock, 100% active and 50% dimmed brightness, night settings, both relays off and RS485
at 115200 baud. The layout contained zero pages, so there was no local chart
series to compare sample by sample.

The device checks covered one boot and reopening the dialog after Save and
Cancel. Persistence across a second cold boot and optical contrast remain
unmeasured. The raw backups, logs and screenshots are held locally.

## Windows simulator checks

On each of the 480 × 480, 720 × 720 and 1280 × 800 profiles, four CTest cases
passed for settings with real and fixed clocks, the license warning and popup
transitions. The fixed-clock cases used the installed time zone database for
`Europe/Berlin`. At maximum text size the 480 × 480 profile passed 4,566
checks and the 1280 × 800 profile rotated 90° passed 4,725.

The SDL tests exercised 24 built-in appearance/palette combinations, an
imported palette and seven dialog languages. Preview cancellation, retry
after a failed save and cleanup of an open list during dashboard rebuild
were tested in the simulator. See the [System settings guide](../top-bar.md#system-settings).
