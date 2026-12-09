<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel86 Ethernet startup prompt validation

This check targets a wired [Waveshare ETH-2RO](../hardware/panel86.md#wired-network)
with ESP32-P4 v1.3 and no saved Wi-Fi station credentials. The physical acceptance
criterion covers the entire boot sequence: the network initialization line names
Ethernet in the selected language, and the dashboard or flip clock appears
without a Wi-Fi initialization line.

## Previous COM27 boot

The old `b8f52762-dirty` application (BIN `f0ebc098`) selected the Wi-Fi
initialization string before starting the IP101 Ethernet driver. Its UART trace
recorded link up at 10.530 s, an IPv4 lease at 11.542 s and a warning at 11.553 s
claiming a setup AP was starting because Wi-Fi credentials were missing. The
capture contained no successful setup-AP start. These times belong to the old
boot. They measure UART events and do not timestamp text on the glass.

## Repair image

The Windows ESP-IDF 6.1.1 build used the `panel86-v1` preset and the working
tree based on `b8f52762`. The descriptor and API build times embedded in the
image are 22:41:21 and 22:41:22 on 2026-12-07. The BIN is 6,605,744 bytes,
leaving 210,000 bytes in each 6,815,744-byte OTA slot.

| Artifact | SHA-256 |
| --- | --- |
| Application BIN | `7643e16f77dd36455f97d639d57a0bbce5b7a8b3a55bc0009f146d0a5792e2ff` |
| Matching ELF | `2e112caae174fc97271a1b9d7236b2e7f42484984271a61bc8780212725114aa` |

## COM27 preflight

The COM27 USB identity and wired MAC matched the local record for this P4 v1.3
unit. Before the update, the panel API reported firmware v0.9.2, source stamp
`b8f52762-dirty`, build time 21:50:19, boot counter 22 and a valid `ota_0`.
Ethernet was the active upstream, with link and IPv4 lease present. The Wi-Fi
SSID and password were empty, with station and setup AP inactive. The screen
language was English. All 17 HTTP backup files passed readback verification.
The panel had no retained crash reports, no layout pages and an enabled KNX
service with zero objects. The registry omitted `initial_sync`, leaving no
automatic reads scheduled at startup.

The pre-write backup matched the device's whole-Flash digest. It combined
131,072 bytes read over serial with prior blocks verified against the device.
The resulting 32 MiB backup SHA-256 was
`aa8c23f7a0538ea5cb4e994a4583f08630c46b59382a0b7b371b6a9bf5328e15`.
The separate pre-write `ota_0` SHA-256 was
`204b27eca45624f79351d2b453cbb84084b8f1d545b603ed0c0a82ecb44cc016`.
Offline verification covered all seven partitions and compared 60 saved
settings fields with the HTTP export. The theme and installed Chinese font
passed their checks. The data partition contained no local graph-history
files to compare sample by sample.

## Application write and readback

Only `ota_0`, starting at `0x20000`, was written. Before reset, all 6,815,744
bytes of the slot were read back and passed comparison with the expected slot
contents. The slot SHA-256 was
`f7df96cdd8d81316f72f6ffb28cec6b543f389cd6e2c1c3965bdc2beddc182c3`;
the contained application matched the repair BIN above. The device's whole-Flash
digest and the six other partition digests also matched their expected values.

## Physical observation

The observer watched the entire sequence on the LCD. The colour BETTA OS logo
appeared, the English prompt read **Initializing Ethernet**, and the panel
entered its flip clock. **Initializing Wi-Fi** did not appear during that
sequence. The observer then tapped the network icon, saw **Ethernet** and the
same IPv4 address reported by the wired API, and closed the card to return
to the clock.

## Repair boot serial evidence

Elapsed time is measured from the serial capture's reset marker. These events
describe the bootloader, drivers and UI code; the observer supplied the text
shown on the physical LCD.

| Seconds | UART event |
| ---: | --- |
| 1.337 | Bootloader loaded the app at `0x20000` (`ota_0`). |
| 2.880 | Application logged the matching ELF SHA-256 prefix `2e112caae`. |
| 8.878 | UI reported that the boot splash was shown. |
| 10.531 | IP101 link came up and DHCP was pending. |
| 11.543 | Ethernet received its IPv4 lease. |
| 16.033 | UI reported that the boot splash was hidden. |

The 130.108 s capture contained no Wi-Fi station start, setup-AP start or
failure, or stale warning claiming a setup AP was starting. The HTTP diagnostics
also showed the station and AP inactive and Ethernet connected. One MAC-type
query error appeared at 70.869 s. The previous application had logged the same
error, and the network card and wired API worked during this trial.

## Runtime and data checks

The post-boot API reported v0.9.2, source stamp `b8f52762-dirty`, build time
22:41:22, and a valid running `ota_0`. The boot counter advanced from 22
to 23. These values, the bootloader partition and the ELF identity agreed
on the repair image; no rollback was observed.

Before and after HTTP captures matched byte for byte for the layout, KNX
registry, board I/O, authentication session, users, voice assistant, Chinese
font, cameras and theme. The settings comparison found only the live
`time.local_time` had advanced. The only KNX status difference was the
per-boot `instance`. No retained crash reports were present after boot.

## Offline regression evidence

The Panel86 host suite passed all nine tests. Its boot regression exercises nine
combinations of network capabilities, wired lease, saved credentials and station
result. The old wired-only path produced `boot.initializing_wifi`. The revised
path selected `boot.initializing_ethernet` and made no station initialization
call. When Ethernet lacked an address and a saved station was available, it
displayed the Wi-Fi initialization line before the station attempt. The test
also covered an Ethernet lease arriving during that attempt.

The LVGL first-frame test passed for both interface labels with one display-lock
acquisition. The 720 × 720 SDL fixture rendered the Ethernet line without
clipping in all seven languages. Wi-Fi fallback on hardware and the v3.x board
are outside the scope of this wired v1.3 trial.

## COM27 flip clock and Ethernet popup on 68644c0f

On 2026-12-09 the same wired P4 v1.3 panel ran `panel86-v1` from clean
`dev_new` commit `68644c0f`. The Windows ESP-IDF v6.1.1 build produced a
6,556,080-byte application, leaving 259,664 bytes in each 6,815,744-byte OTA slot.

**Readback and boot.** The 32 MiB pre-write backup matched the device digest.
Only the application sectors in `ota_0` at `0x20000` were written. Before reset,
all 6,815,744 bytes read back matched the new BIN, erased sector padding and
retained slot tail. The whole-Flash digest matched the reconstruction, and the
device digests for all six other partitions matched the backup.

| Verified artifact | SHA-256 |
| --- | --- |
| Application BIN | `9e7de48dfa898dc41a40a08686fa4bedda60e1d26e6f085757e28ab62119c5b0` |
| Full `ota_0` readback | `783f47817e733927cef006283f0153f8aa84d682d66baa6ad2639f20cff01b47` |

The 130.156 s UART capture contained one application load at `0x20000` and the
matching ELF prefix `e1c61f139`. Both post-boot API checks reported v0.9.2,
source `68644c0f`, build time `19:31:56`, running `ota_0`, image state `valid`
and updater state `idle`. The boot counter advanced from 25 to 26 and stayed
at 26 through the final check. No rollback was observed.

**Ethernet and display log.** After three LCD identification rounds the driver
selected JD9365DA. IP101 link-up occurred at 12.908 s and DHCP assigned
`192.168.71.143` at 13.921 s. The only error-level entry was the `system_api`
message `0 mac type is incorrect (not found)` at 24.081 s. The preceding
`7643e16f` image logged the same message at 70.869 s. The editor remained
reachable over Ethernet after the error. Its cause is unconfirmed.

**Physical LCD and touch.** The operator saw the flip clock advance with the
Ethernet icon visible in the top bar. Tapping the icon opened **Ethernet** with
IP `192.168.71.143`, matching the lease. Tapping **×** closed the popup and
returned to the clock with the wired icon still visible. The physical check
started at the clock. Only UART recorded the splash handoff on this build.

**Data retention.** The pre-write, post-boot and final exports matched byte for
byte for the layout, KNX registry, camera configuration, theme, login and user
state, assistant pairing, and installed Chinese font status. Only the live
`time.local_time` changed in the settings export. Only the per-boot `instance`
changed in KNX status. Board I/O continued to report both relay outputs off
and RS485 at 115200 baud. The saved layout had zero pages and widgets, the
registry had zero objects, and the backup contained no local graph-history
files for a sample-by-sample comparison.
