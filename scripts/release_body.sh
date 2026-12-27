#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
#
# Prints the body of a GitHub release: what the images are, which hardware was tried and how to install. The changes of
# the version are in docs/release-notes.md (linked); the workflow appends GitHub's generated list of merged work.
#
#   scripts/release_body.sh <version> <commit>      e.g.  scripts/release_body.sh v0.9.2 1a2b3c4
set -euo pipefail

if [ $# -ne 2 ]; then
    echo "usage: $0 <version> <commit>" >&2
    exit 2
fi
version=$1
commit=$2
site=https://andre68723.github.io/BETTA-HA-PANEL
docs=https://github.com/${GITHUB_REPOSITORY:-betamoojw/BETTA-HA-PANEL}/blob/${GITHUB_SHA:-$commit}/docs

cat <<BODY
# BETTA HA Panel $version

The changes are listed in the [release notes]($docs/release-notes.md); installation is described in
[Installation and first-run setup]($site/getting-started.html).

## Images

| Variant | Hardware | Prior device coverage |
| --- | --- | --- |
| \`panel4\` | Waveshare ESP32-P4-WIFI6-Touch-LCD-4B | maintainer device |
| \`panel86-v1\` / \`panel86-v3\` | Waveshare ESP32-P4-86-Panel-ETH-2RO, P4 v1.x / v3.x respectively | [P4 v1.3 boot, Ethernet and touch]($docs/development/panel86-ethernet-boot-validation.md). P4 v3.x compile-checked only. |
| \`paneljc\` | Guition JC8012P4A1 "V1" | maintainer device |
| \`tab5\` | M5Stack Tab5 | maintainer device |
| \`panel10\` | Waveshare 10.1-inch | [Boot, Wi-Fi, display and touch]($docs/hardware/panel10.md) |
| \`paneljc-v2\` | Guition JC8012P4A1 V2 | **compile-checked only, testers wanted** |
| \`panels3-ws4\` | Waveshare ESP32-S3-Touch-LCD-4 (touch, 16 MiB flash, GT911) | Startup display, [Wi-Fi setup and editor access]($docs/development/panels3-ws4-wifi-validation.md) checked on one V2/V3 unit. |
| \`panels3\` | Guition ESP32-S3-4848S040 (16 MiB flash, GT911) | ESP32-S3 rev 0.2: brightness persistence and external camera binding checked |

Use \`*.factory.bin\` for a first USB installation and \`*.ota.bin\` for an update from the panel. Verify downloads with
\`SHA256SUMS\`.

For [Waveshare ESP32-S3-Touch-LCD-4]($docs/hardware/panels3-ws4.md),
use \`betta86-ha-panel-$version-panels3-ws4.factory.bin\` at USB offset \`0x0\` or
\`betta86-ha-panel-$version-panels3-ws4.ota.bin\` on an existing WS4 installation.
For Guition S3, use \`betta86-ha-panel-$version-panels3.factory.bin\` at USB offset \`0x0\` or
\`betta86-ha-panel-$version-panels3.ota.bin\` on an existing installation with the matching S3 partition table.
Back up settings and layout and use USB to migrate from the [older S3 partition layout]($site/hardware/panels3.html#installation);
OTA cannot change the table. The merged factory image overwrites stored Wi-Fi credentials. Do not use a P4 image.
The cited S3 device checks did not qualify GitHub OTA download or rollback for these release images.

For a custom Chinese wake phrase on ETH-2RO or LCD-X, install your variant's \`*.wake-model.bin\`
under **Settings → AI Assistant**. The built-in wake phrases work without this upload.

If Chinese characters appear as boxes in AI Assistant questions or replies, download \`chinese-font.zip\`
for your panel's firmware version. Extract only the ZIP. In **Settings → AI Assistant**, select
\`noto_cjk_reply.ttf.gz\` and click
**Install on this panel**. Panel10 and both Panel86 versions use the same optional font.

All images were built by the release workflow from commit \`$commit\` with ESP-IDF 6.1.1.
BODY
