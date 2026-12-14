<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 Cpt_Kirk | Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
<!-- Modified 2026 by BetaMoojw -->
<img src="docs/img/brand/BETTA-OS.jpg" alt="BETTA OS logo" width="72" />

# BETTA HA Panel

A Home Assistant dashboard for ESP32-P4 and ESP32-S3 touchscreens. Arrange widgets, import rooms and
choose your appearance in the panel's browser editor. Everyday layout changes need no
YAML and no firmware rebuild.

[Documentation site](https://andre68723.github.io/BETTA-HA-PANEL/) · [Guides](docs/README.md) · [Getting started](docs/getting-started.md) ·
[Features](docs/features.md) · [Release notes](docs/release-notes.md)

![A living-room dashboard with lights, heating, weather, music and solar power, rendered by the current LVGL simulator](docs/img/examples/dashboard-wide.png)

The panel image uses public demo data rendered by the firmware's LVGL simulator.
See the [feature tour](docs/features.md) for controls and the [web editor](docs/editor.md) for configuration.

## Why this fork

I found BETTA, Cpt_Kirk's firmware for Home Assistant touch panels, interesting because
it needs no YAML and no code: you lay out the dashboard in a browser editor on the panel
itself. I started with the 4-inch Waveshare panel. Then I bought a larger display that
BETTA did not support yet, and added it. Along the way I added widgets I was missing for my own
use: solar forecast, evcc wallbox, Bambu printer, Matter-based vacuums and more weather
information. A few other things changed with them. The list of what is
different from upstream v0.8.2 is in the [release notes](docs/release-notes.md).

Both 480 px ESP32-S3 profiles use native Wi-Fi and compact layouts. Choose the exact board
when flashing. Guition and Waveshare use different display wiring and OTA images.

## What you can do

- **Build your dashboard:** drag, resize and configure widgets across multiple pages;
  start with a Home Assistant room or a room overview grouped by floor.
- **Control your home:** lights, heating, blinds, fans, media players, vacuums,
  scenes and locks, with controls matched to each entity's capabilities.
- **See what matters:** sensor values, Recorder history, weather, solar forecasts,
  energy flows, a 24-hour energy timeline and [air quality](docs/widgets/air_quality_tile.md) with humidity, CO₂ and PM2.5 status.
- **Make it yours:** Flat, Glow, Glass or Matte appearance, six color themes,
  English/German UI and custom themes or translations.
- **Manage the panel:** brightness and night mode, HTTP/MQTT notifications,
  backup/restore, OTA updates and device diagnostics from the editor.
- **View cameras:** optional LCD-X JPEG/MJPEG output, image controls, motion zones
  and saved IP/HA sources in [Cameras](docs/cameras.md). Image output starts off.

The [feature guide](docs/features.md), [widget library](docs/widgets/README.md) and
[integration guide](docs/home-assistant.md) cover the details.

## Hardware

| Variant | Device / screen | Main differences | Coverage |
| --- | --- | --- | --- |
| `panels3-ws4` | [Waveshare ESP32-S3-Touch-LCD-4](docs/hardware/panels3-ws4.md) · 4″, 480 × 480 | Compact Wi-Fi dashboard | [USB install and V2/V3 detection](docs/development/panels3-ws4-com29-validation.md) |
| `panels3` | Guition ESP32-S3-4848S040 · 4″, 480 × 480 | Compact Wi-Fi dashboard | Device: display, brightness save, Live Display and OTA upload |
| `panel4` | Waveshare LCD-4B · 4″, 720 × 720 | Higher-resolution square display, chime support | Device: P4 v1.3 display/touch |
| `panel86-v1` | Waveshare ETH-2RO P4 v1.x · 4″, 720 × 720 | Ethernet, 2 relays, raw RS485 and opt-in AI voice | Device: P4 v1.3 wired and voice trials |
| `panel86-v3` | Waveshare ETH-2RO P4 v3.x · 4″, 720 × 720 | Ethernet, 2 relays, raw RS485 and opt-in AI voice | Software only |
| `tab5` | M5Stack Tab5 · 5″, 1280 × 720 / 720 × 1280 | Auto rotation, opt-in camera sensing | Device: ST7121/P4 v1.3 trial |
| `panel10` | Waveshare LCD-X · 10.1″, 1280 × 800 | Opt-in voice, camera sensing and JPEG/MJPEG; Ethernet requires a separate build and external PHY | Device: LCD-X v3.2, bounded voice and sensing trials |
| `paneljc` | Guition JC8012P4A1 original · 10.1″, 1280 × 800 | Default room-light and presence sensing | Device: original display/touch and dashboard |
| `paneljc-v2` | Guition JC8012P4A1 V2 · 10.1″, 1280 × 800 | Default room-light and presence sensing | Software only |

All nine presets include Home Assistant, KNXnet/IP Routing, MQTT, external camera
tiles, Live Display and OTA. Choose the image for the exact board and chip revision.
The full comparison includes default settings, optional builds and device-test limits:
[English](docs/choose-display.md) · [简体中文](docs/choose-display-zh-cn.md).

## Get started

Follow [Install and set up](docs/getting-started.md) to choose the matching factory image,
install it over USB in desktop Chrome or Edge, connect Wi-Fi and link Home Assistant.
The guide ends with adding and operating your first light. No ESP-IDF installation or compiling is needed.
Read the [upgrade notes](docs/release-notes.md#upgrading-from-upstream-v082) before changing an existing panel.

Daily layout changes use the panel's browser editor. MQTT is optional; HTTP notification setup uses YAML.
Use the panel on a trusted LAN; the editor uses HTTP, with an optional admin password.

## Development

Firmware builds, the simulator, checks and documentation maintenance are in
[Development](docs/development.md). To contribute code, start with
[Build and flash](docs/development/build.md) and the [contribution guide](docs/contributing.md).

## Contributing

You are welcome to fork this project and adapt it to your own setup, just as this
fork grew from the upstream project. Found a bug, missing feature or unclear guide?
[Open an issue](https://github.com/andre68723/BETTA-HA-PANEL/issues) or
[send a pull request](https://github.com/andre68723/BETTA-HA-PANEL/pulls).
Code, documentation, translations and device feedback are all welcome.
Please follow the project's non-commercial [license](LICENSE) and retain its notices;
see [Contributing](docs/contributing.md) for a few practical tips.

## Fork and license

Maintained by [andre68723](https://github.com/andre68723/BETTA-HA-PANEL), based on
[cptkirki/BETTA-HA-PANEL](https://github.com/cptkirki/BETTA-HA-PANEL) at upstream
v0.8.2 (`420df764`). Changes are grouped by version in the
[release notes](docs/release-notes.md), as required by
the license's change-marking clause. Added or substantially modified fork files
carry corresponding notices.

Source is released under [LicenseRef-FNCL-1.1](LICENSE). Vendored components and
fonts retain their own licenses and attribution; see the license's Third-Party
Components section and the individual file headers. The brand archive preserves
Cpt_Kirk's original cyan logo alongside the current artwork. [Image attribution](docs/img/brand/README.md).
