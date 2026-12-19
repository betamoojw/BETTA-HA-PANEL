<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Waveshare ESP32-S3-Touch-LCD-4

[Rear view and revision marking on the Rev2.0 board](https://www.waveshare.com/w/upload/0/08/ESP32-S3-Touch-LCD-4_rev_2.png)

## Hardware

Use `panels3-ws4` for the **touch** version with the ST7701 480 × 480 RGB display,
GT911 capacitive touch, 16 MiB flash, 8 MiB Octal PSRAM and native 2.4 GHz Wi-Fi.
The dashboard has a 480 × 360 canvas and up to five pages.
The non-touch ESP32-S3-LCD-4, Guition `panels3` and ESP32-P4 `panel4` require different hardware support.

## Revisions { #revisions }

Turn the board over with the green terminal block at the bottom. On the Rev2.0 example the
revision is printed **below the rectangular opening and above the wide display ribbon connector**.
An unmarked board may be the original revision. Check the model and serial probe log before relying on it.

One firmware detects the control wiring on startup and selects the matching brightness method.
Read the result next to **Type** in the web editor or in the USB startup log.

| Detected revision | Controller and SDA/SCL pins | Brightness |
| --- | --- | --- |
| `V1` | TCA9554 on 8/9 | Software dimming. Black pixels at zero leave the backlight powered. |
| `V2/V3` | TCA9554 on 15/7 | Hardware on/off and software dimming between levels. |
| `V4` | CH32V003 on 15/7 | Hardware PWM. |

V2 and V3 share the same detectable display hardware. Check the printed revision if you need the exact PCB version.
If both control addresses respond, disconnect external I²C accessories before retrying.
On V2/V3 and V4 the backlight stays off while the first boot image is drawn.
The [COM29 validation record](../development/panels3-ws4-com29-validation.md#ws4-recovery)
lists the remaining display and Wi-Fi checks.

## Ports and firmware

Use the USB-C data connector for the first installation and serial logs.
Back up flash and settings first. A merged factory image at offset `0x0` overwrites stored credentials.
Use only a `panels3-ws4.factory.bin` image for initial USB installation.
For later web updates, select the matching `panels3-ws4.ota.bin` image.
The project name is `betta-ha-panel-s3-ws4`. See [Build and flash](../development/build.md#waveshare-esp32-s3).

Wi-Fi setup, the web editor, Home Assistant, MQTT, KNXnet/IP and external camera widgets
use the compact S3 profile. The firmware offers no Ethernet, built-in camera, voice assistant
or notification sound on this board. The RS485, CAN, RTC, SD and extra I/O peripherals
have no application integration in this profile.

For first setup, stay connected to the panel's hotspot even if the phone reports no internet.
Open the HTTP address shown on the display. If the editor offers **Reload**, check the phone's
Wi-Fi connection and retry. See the [COM29 Wi-Fi checks](../development/panels3-ws4-wifi-validation.md).

## Validation

The 2026-12-14 local build used ESP-IDF 6.1.1. Host checks exercise the three control paths,
address conflicts, timeouts, reset failure, brightness and separate S3 update identities. The 480 × 480 simulator covers layout.
The [COM29 first installation](../development/panels3-ws4-com29-validation.md) detected V2/V3 wiring
and initialized the display and GT911. See the record for the limits of this check.

For a device check, leave external buses disconnected. Record the printed model, revision
and controller probe log, then check the following on the actual panel.

1. Check a cold start and a restart. The logo should stay centered and neither screen edge should wrap to the other side. Check for flicker during Wi-Fi traffic and test touch at all four corners.
2. Change brightness, let night mode blank the screen, wake it and check rotation and touch alignment.
3. Join Wi-Fi, open the editor and verify the board name and 480 px layout. Save and reload a page.
4. Check the matching OTA image on a test board. Verify version, active slot and a successful reboot.

## References

- [Wiring and revision details](device-notes.md#panels3-ws4)
- [Waveshare board guide](https://docs.waveshare.com/ESP32-S3-Touch-LCD-4) and [revision-specific schematics and example code](https://docs.waveshare.com/ESP32-S3-Touch-LCD-4/Resources-And-Documents)
- [Choose your display](../choose-display.md) · [Display settings](../display.md)
