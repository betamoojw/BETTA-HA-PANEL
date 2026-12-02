<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel86 JD9365DA display validation

On 2026-12-02, a Waveshare ESP32-P4-86-Panel-ETH-2RO with P4 v1.3 on COM27
showed the BETTA OS boot logo and dashboard after the firmware selected JD9365DA.
The factory firmware had worked on this unit. The BETTA baseline at `44a8a116`
selected ST7703 and lit the backlight. Touch changed the editor screenshot while
the physical LCD stayed blank.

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
