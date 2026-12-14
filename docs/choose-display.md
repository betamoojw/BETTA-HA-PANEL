<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 Cpt_Kirk | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Choose your display

[简体中文](choose-display-zh-cn.md)

Match the exact model, display revision and chip revision before choosing a firmware image.
The tables describe the nine maintained v0.9.2 presets, not which images are currently published.
Open the board guide for revision and USB connector checks, then follow [Install and set up](getting-started.md).

## Firmware profiles { #choose-your-display-device }

**On/Off** means included in the preset and enabled/disabled by default in settings.
**Optional build** requires a different firmware build and additional hardware.
**—** means the preset does not provide the feature.

| Firmware / device | Display | AI voice | Built-in camera | Auto brightness | Ethernet | Relays / RS485 |
| --- | --- | --- | --- | --- | --- | --- |
| [`panels3-ws4` · Waveshare ESP32-S3-Touch-LCD-4](hardware/panels3-ws4.md) | 4″ · 480 × 480 | — | — | — | — | — |
| [`panels3` · Guition ESP32-S3-4848S040](hardware/panels3.md) | 4″ · 480 × 480 | — | — | — | — | — |
| [`panel4` · Waveshare LCD-4B](hardware/panel4.md) | 4″ · 720 × 720 | — | — | — | — | — |
| [`panel86-v1` · Waveshare ETH-2RO, P4 v1.x](hardware/panel86.md) | 4″ · 720 × 720 | Off | — | — | Onboard IP101 | 2 / 1 raw port |
| [`panel86-v3` · Waveshare ETH-2RO, P4 v3.x](hardware/panel86.md) | 4″ · 720 × 720 | Off | — | — | Onboard IP101 | 2 / 1 raw port |
| [`tab5` · M5Stack Tab5](hardware/tab5.md) | 5″ · 1280 × 720 / 720 × 1280 | — | Sensing only | Off | — | — |
| [`panel10` · Waveshare LCD-X, P4 v3.x](hardware/panel10.md) | 10.1″ · 1280 × 800 | Off | Sensing; JPEG/MJPEG off | Off | Optional build + external IP101 | — |
| [`paneljc` · Guition JC8012P4A1, original panel](hardware/paneljc.md) | 10.1″ · 1280 × 800 | — | Sensing only | On | — | — |
| [`paneljc-v2` · Guition JC8012P4A1, V2 panel](hardware/paneljc.md) | 10.1″ · 1280 × 800 | — | Sensing only | On | — | — |

Display dimensions include the top and navigation bars, which reserve 120 pixels of height.
Tab5 includes automatic rotation, on by default. Both JC images require pre-v3 P4 silicon;
the V2 screen label is not the chip revision. The standalone LCD-4B also requires pre-v3 silicon.
The ETH-2RO presets include wired Ethernet by default; a live link and DHCP lease are still required.

Camera sensing provides room-light and presence detection, not a video feed. Its automatic brightness
and wake-on-approach settings start on for both JC profiles, off for Tab5 and LCD-X.
LCD-X is the only default preset with separately enabled built-in [JPEG/MJPEG output](cameras.md).
All nine presets offer manual brightness, dimming and night mode.
Notification [chimes](notifications.md#sound) are separate from voice and are available on LCD-4B, ETH-2RO and Tab5.

## Shared features

These features are included in **each of the nine presets**. A feature may need configuration
or be temporarily unavailable even though the firmware includes it.

| Feature | Setup and limits |
| --- | --- |
| [Home Assistant](home-assistant.md) (HA) | Set up the HA connection to use entity widgets. HA is optional for other uses. |
| [KNXnet/IP](knx.md) | Off by default; enable Routing and configure objects. No HA relay or direct KNX TP connection. |
| [MQTT](notifications.md) | Optional broker connection for notifications and supported panel commands. |
| [External cameras](cameras.md#saved-cameras) | Add a HA camera or HTTP(S) JPEG source and bind it to a tile. Direct JPEG sources do not require HA. |
| [Live Display](editor.md#live-display) | Browser mirror; read-only initially. Remote touch needs permission and explicit opt-in. A busy or low-memory panel may not be ready. |
| [OTA firmware updates](getting-started.md) | Use the OTA image for the same preset and partition layout. Automatic updates are opt-in. A changed partition layout needs USB installation. |

## Hardware validation

**Device-tested** covers only the functions named below, on the stated unit and firmware.
**Software only** means build and/or host, simulator or browser checks, not a device trial.
An update slot reporting `valid` after a USB write is not proof of a completed OTA upload or rollback.

- `panels3-ws4` — [USB installation and V2/V3 detection](development/panels3-ws4-com29-validation.md) on one touch panel.
  See [backlight revisions](hardware/panels3-ws4.md#revisions).
- `panels3` — **Device-tested:** display, touch and LAN editor. On 2026-12-09,
  [adaptive settings and external source configuration and tile binding](development/hardware-capabilities-validation.md#guition-com26-board-check-2026-12-09)
  passed; live camera images were not tested. A [follow-up](development/hardware-capabilities-validation.md#guition-com26-brightness-save-order-2026-12-09)
  verified manual brightness after autosave, immediate Save and reload. [Live Display](development/panels3-live-display-validation.md)
  and a [matching OTA upload](hardware/panels3.md#page-visibility-and-clock-ota-trial) passed separate trials; rollback was not established.
- `panel4` — **Device-tested:** display, touch, Wi-Fi and dashboard on a [P4 v1.3 LCD-4B](hardware/panel4.md#validation-status-and-next-checks).
  Chime driver/API checked; audible output remains unverified.
- `panel86-v1` — **Device-tested:** [JD9365DA display and touch](development/panel86-jd9365da-validation.md), wired DHCP and
  the [2026-12-03 voice trial](development/panel86-voice-validation.md) on P4 v1.3: conversation, wake, audible interruption
  and a standby chime over Ethernet. [KNX feedback from a test peer](development/panel86-knx-layout-validation.md) worked
  after wired reconnection; no real actuator was tested. The [I/O trial](development/panel86-io-network-acceptance.md)
  verified relay commands and local RS485 TX acceptance, not contact continuity or an independent RS485 response.
- `panel86-v3` — **Software only:** separate v3.x build and host checks. Display, wired I/O and audio still need a v3.x device trial.
- `tab5` — **Device-tested:** one [ST7121/P4 v1.3 unit](hardware/tab5.md#validation-status-and-next-checks) on 2026-10-05:
  display/touch, room-light readings and a chime. Presence wake and wider calibration were not checked.
- `panel10` — **Device-tested:** one [LCD-X v3.2](hardware/panel10.md#validation-status-and-next-checks): display/touch,
  Wi-Fi/HA, Live Display viewing, basic camera brightness/presence automation and voice in bounded trials.
  Built-in JPEG/MJPEG output and the optional Ethernet build have software checks only.
- `paneljc` — **Device-tested:** display, touch, Wi-Fi and dashboard on the [original JC panel](hardware/paneljc.md#validation-status-and-next-checks).
- `paneljc-v2` — **Software only:** V2 build and local checks, no device trial. V1 evidence does not qualify the V2 display.

## Recommendations

- **Budget smart home:** If the local price is lower, choose the capacitive GT911 `panels3` for a compact
  Wi-Fi dashboard with HA, KNX Routing or MQTT. Allow for five pages and a 480 × 360 dashboard area.
  Choose a compatible LCD-4B if you want more room on a square layout. Neither preset provides AI voice
  or camera-based auto brightness.
- **Wired KNX control:** Choose ETH-2RO with the matching P4 revision; the v1.3 unit has the stronger wired
  evidence. Use a routing-capable KNX/IP router on a multicast-capable LAN. This is KNXnet/IP Routing,
  not Tunneling, KNX Secure or direct bus wiring. The two local relays are separate from KNX objects.
  The RS485 interface sends and receives raw bytes; BETTA does not provide a Modbus RTU stack for this port.
- **AI voice:** Choose ETH-2RO v1.x for a compact wired panel with device audio evidence on v1.3, or LCD-X
  for a large screen. Verify the speaker is fitted on ETH-2RO. The [Xiaozhi service](xiaozhi-ai.md)
  needs internet access, pairing and explicit enablement; wake-up has its own switch. Treat v3.x ETH-2RO audio as unverified on hardware.
- **Large dashboard:** Choose the original JC panel for a 10.1-inch dashboard with default room-light/presence
  sensing; choose LCD-X for voice or optional built-in camera pictures. LCD-X Ethernet needs the
  [optional build and external IP101 PHY](development/build.md#panel10-ethernet), not a USB Ethernet adapter.
  Confirm the exact display/silicon combination before buying a JC V2.

## For developers

[Hardware-aware settings](development/hardware-capabilities.md) explains how the read-only `/api/version`
capability manifest describes the running firmware. It is not proof of a wired lease, camera readiness or
physical test coverage. The manifest covers board-specific features; integration and OTA support are shared.

[CPU, memory and rendering](hardware/resources.md), [flash partitions and storage](hardware/storage.md), [cameras and chimes](hardware/peripherals.md) and [builds and recovery](development.md) are in the Development section.
