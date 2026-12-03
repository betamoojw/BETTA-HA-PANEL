<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel86 JD9365DA display validation

On 2026-12-02, a Waveshare ESP32-P4-86-Panel-ETH-2RO with P4 v1.3 on COM27
showed the BETTA OS boot logo and dashboard after the firmware selected JD9365DA.
The factory firmware had worked on this unit. The BETTA baseline at `44a8a116`
selected ST7703 and lit the backlight. Touch changed the editor screenshot while
the physical LCD stayed blank.

The initial fix (`8f660347` BIN) and the [clean build of `ec7abea6`](#clean-build-of-ec7abea6)
were tested on the same unit. The intermediate review build provides the size comparison.

## Installed application

| Item | Verified value |
| --- | --- |
| Application | `betta-ha-panel-86-v1`, v0.9.2, `44a8a116-dirty`, ESP-IDF 6.1.1 |
| Build times on 2026-12-02 | Application descriptor 21:06:19, web build stamp 21:22:21 |
| Application bytes and SHA-256 | 6,479,424 · `8f660347641560445b1847a5df698df9a9e124e0f4c3125048096b642700fae4` |
| Capacity and free space per OTA slot | 6,815,744 bytes capacity, 336,320 bytes free |
| Complete `ota_0` readback SHA-256 | `4948eac51b27509c1d0512c73a46715cf0b6367f4e381f2d58574ae616d182b7` |

The pre-write 32 MiB backup matched two full-chip device digests. Only the
application sectors of `ota_0` were written. Serial readback of the entire slot
matched the application, 448 bytes of erased sector padding and the original
335,872-byte tail. Before reset, the full-chip digest matched the backup with
only those sectors replaced. After reset the bootloader loaded `0x20000` once.
Both post-boot status checks reported the new application on valid `ota_0`,
with safe mode off and Ethernet connected. No rollback occurred during the check.

## Screen, serial and screenshot evidence

| Evidence | Observation |
| --- | --- |
| Physical screen and touch | The owner saw the colored BETTA OS boot logo followed by the default flip clock. Tapping the gear opened Settings on the LCD, and the owner closed it by touch. The saved layout had zero pages. |
| Serial identification | Each of three fresh DSI hosts and LCD resets returned DCS `04 = 93 65 04` and page-one `8D = 93`, `8E = 65`. All nine register reads returned `ESP_OK`. The firmware then logged `LCD identification: JD9365DA` and completed display and GT911 initialization. |
| Serial observation window | Across 110.204 seconds from reset, the UART logged zero GPIO27 conflict warnings, zero reset-pin release failures and zero unconfirmed identifications. The UI logged splash shown at 4.235 s and hidden at 10.882 s. Physical first-frame timing was unmeasured. |
| Editor screenshot | The final 720 × 720 LVGL PNG showed the flip clock, Ethernet indicator and gear after the on-panel Settings check. |

The UART also recorded three `0 mac type is incorrect (not found)` messages.
The baseline UART already contained the same message. The wired API remained
reachable and the physical screen responded during this trial.

The final layout and KNX JSON matched their pre-write bytes. Login state
matched, and the only changed settings field was the running local time.
Both relay commands remained off and RS485 remained at 115200 baud.

The physical result covers this JD9365DA unit and the application digest
above. ST7703 selection, inconsistent IDs, timeouts and resource-release faults
have host regression coverage. The `panel4` and `panel86-v3` builds keep their
existing controller selection. See the [ETH-2RO board guide](../hardware/panel86.md).

## Review build and host regressions

The Windows ESP-IDF 6.1.1 review build produced a 6,480,640-byte `panel86-v1`
application, SHA-256 `a03c7fab64d08600b5a065b0ed6cd76397350decccb18aa4fdc64fc38df0246e`.
Each OTA slot has 335,104 bytes free. The additional failure handling increased
the application by 1,216 bytes. This build was compiled locally; the physical
observations above apply to `8f660347`.

All eight Panel86 host regressions passed. Injected failures covered a full
ST7703 command or payload FIFO, a missing read response, GPIO27 release failure,
and interrupted DMA2D, panel or bus cleanup followed by a fresh initialization.
The 100 ms deadline applies to each DCS transaction. ST7703 on a second physical
unit, injected faults on hardware and operation on a v3.x unit remain untested here.

## Clean build of `ec7abea6`

On 2026-12-02, the Windows build used ESP-IDF 6.1.1 and a clean detached
worktree at `ec7abea64a61d6f9ccb1d30250685f87da4961c3`. COM27 ran
`betta-ha-panel-86-v1` v0.9.2 from that build.

| Application | Review build | Clean build |
| --- | ---: | ---: |
| BIN bytes | 6,480,640 | 6,481,232 |
| Bytes free in each 6,815,744-byte OTA slot | 335,104 | 334,512 |
| Firmware source stamp | `44a8a116-dirty` | `ec7abea6` |
| Application descriptor / editor build time | 21:06:19 / 22:06:47 | 22:33:19 / 22:36:40 |

The clean BIN SHA-256 is `e536368d03cfb916ac84e038412f5440e7d34dada9df17de85f74f32dab82405`.
The effective `sdkconfig`, Panel86 dependency lock, C6 image and binary partition
table matched the review inputs byte for byte. Windows checkout line endings
changed the compressed editor JavaScript by +599 bytes and board JavaScript by
+13 bytes. Both unpacked scripts matched after line-ending normalization. The
linked read-only data grew by 600 bytes and the final BIN by 592 bytes.

### COM27 backup and readback

Before writing, the wired MAC, COM27 USB identity and ROM silicon revision
matched the same P4 v1.3 unit. The running slot was valid `ota_0`. The 32 MiB
factory backup passed its existing SHA-256 check. The pre-write backup reused
blocks that matched device MD5 checks and read the remaining 917,504 bytes
over serial. The assembled 32 MiB matched two full-chip MD5 checks on the
device. The old `ota_0` matched the entire slot readback for the initial fix.

Only `ota_0` application sectors from `0x20000` up to, but excluding,
`0x64F000` were replaced. The complete 6,815,744-byte serial readback had SHA-256
`d6cc7bddd98847918b764c7db3d0af49e456cbeb3b03b1feb69b826af62dc5ad`.
Byte comparison confirmed the 6,481,232-byte BIN, 2,736 bytes of `0xFF`
padding and the original 331,776-byte tail. Before reset, the device's full-chip
MD5 matched the backup with only those application sectors replaced.

### Startup, physical display and touch

The owner saw the colored BETTA OS boot logo followed by the default flip
clock on the LCD. Tapping the gear opened Settings on the LCD, and the owner
closed it by touch. The final 720 × 720 LVGL screenshot showed the clock at
22:55:11 on Wednesday, 2026/12/02, with the ETH indicator and Settings gear.
The time to the first visible frame was unmeasured.

The UART capture lasted 135.208 s. Times below are host receipt times relative
to the reset request. The bootloader loaded `0x20000` once. The logged ELF
SHA-256 prefix `f77feab30` matched the archived ELF and the BIN descriptor.

| LCD probe | DCS `04` | Page 1 `8D` | Page 1 `8E` | Probe completed |
| --- | --- | --- | --- | --- |
| 1 | `93 65 04` | `93` | `65` | 3.368 s |
| 2 | `93 65 04` | `93` | `65` | 3.518 s |
| 3 | `93 65 04` | `93` | `65` | 3.668 s |

All nine register reads and all three probe transactions returned `ESP_OK`.
The firmware selected JD9365DA at 3.668 s. The display initialized at 4.045 s,
and GT911 touch initialized at 7.618 s. The UI logged the splash as shown
at 4.230 s and hidden at 7.874 s. There were no unconfirmed IDs,
GPIO27 conflict warnings or reset-pin release failures.

The UART logged IP101 link up at 5.883 s and Ethernet ready at 6.901 s.
It also recorded two `0 mac type is incorrect (not found)` errors at 8.474 s
and 50.100 s. The previous firmware logged the same error.

### Running firmware and retained configuration

At 46 s and 198 s of device uptime, the wired API reported `ec7abea6`,
build time 22:36:40, valid `ota_0`, next slot `ota_1`, OTA idle, safe mode
off and an active Ethernet link with an IP address. The second check followed
the UART capture. No rollback or retained crash report was observed.

Both checks matched the initial layout, KNX configuration, login state and
board I/O responses byte for byte. The layout had zero pages. No chart history
samples were compared. Both relay commands read back as off and RS485 as
115200 baud. This run did not test login enforcement, relay contacts or an
RS485 peer.

The initial web backup showed `Europe/Berlin`. The owner confirmed changing
the zone to `Asia/Shanghai` and asked to keep it. The active `/settings.json`
in the pre-write flash backup already contained `Asia/Shanghai`. Both
post-boot reads confirmed it. The only differences from the initial web
settings were the selected and active zone, zone rules, date pattern and local
time. All other reported settings matched.

This run covered normal startup on the JD9365DA unit. The timeout and
resource-release failure cases above have host coverage only.
