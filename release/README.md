<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 Cpt_Kirk | Modified 2026 by andre68723 in the BETTA-HA-PANEL fork -->
# Firmware images

Use [Installation and first-run setup](../docs/getting-started.md) for both paths:
install a published GitHub release, or build the correct variant from source.
The guide covers display device/revision selection, factory versus OTA files, USB flashing
and Wi-Fi/Home Assistant setup.

Check the asset list of the [release](https://github.com/betamoojw/BETTA-HA-PANEL/releases)
for your exact variant. The Waveshare [ESP32-S3-Touch-LCD-4 touch](../docs/hardware/panels3-ws4.md)
uses `panels3-ws4`. The Guition ESP32-S3-4848S040 uses `panels3`. Their images are not interchangeable.
An older S3 partition table needs USB migration before OTA.

| File | Use |
| --- | --- |
| `betta86-ha-panel-<version>-<variant>.factory.bin` | Combined USB install at `0x0`: bootloader, partition table and app |
| `betta86-ha-panel-<version>-<variant>.ota.bin` | App update for the matching display device and installed partition layout |
| `SHA256SUMS`, when packaged | Verify the downloaded/generated image hashes |

For local packaging, run `scripts/package_release.sh <built-version> <variant>...`
with ESP-IDF active. Images land in `release/out/<built-version>/`; see
[release packaging](../docs/development/release.md#publish-a-release).

## ESP-Hosted C6 Firmware Source

The current C6 adapter firmware used for this release is:

- [ESPHome v3.1.0, published 2026-11-19](https://github.com/esphome/esp-hosted-firmware/releases/tag/v3.1.0)
  (`network_adapter_esp32c6.bin`, SHA-256 `4ac31b47eb3bf7e239e657173dcb317433a2cc7799a4ec518aeda9856d06d614`).
  This build embeds version 3.1.0 in its application descriptor. Earlier BETTA
  test builds used the November 5 image under the same tag.

Place it at `release/network_adapter_esp32c6_3.1.0.bin` before building (`.gitignore`d, so it
must be downloaded locally -- see "Project policy" below).

Previous versions used: v3.0.10, v2.12.13, v2.12.12, v2.12.11, v2.11.7 (https://github.com/esphome/esp-hosted-firmware/releases)

Important:

- The C6 `network_adapter` firmware is embedded in P4 apps when available at build time. `panels3` uses native Wi-Fi and does not need it.
- `scripts/package_release.sh <version> <variant>...` packages finished builds. On Windows, build in PowerShell and [package in Git Bash](../docs/development/release.md#guition-s3-on-windows).
- For flashing/distribution, the factory image is sufficient.
- For in-app OTA updates, use the packaged `release/out/<version>/betta86-ha-panel-<version>-<variant>.ota.bin`.
- Keeping `network_adapter_esp32c6*.bin` in the repo is optional and not required for release delivery.

Project policy (build/runtime):

- Use C6 firmware only from `release/`.
- Do not auto-build C6 firmware in this repository.
- Trigger C6 OTA only when running version mismatches host version (including `0.0.0`).
