<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Build and flash

For a released version, [install the image](../getting-started.md). Development builds can include newer changes.

## Set up

```bash
git clone https://github.com/andre68723/BETTA-HA-PANEL.git && cd BETTA-HA-PANEL
mkdir -p ~/esp && cd ~/esp
git clone --branch v6.1.1 --depth 1 --recursive https://github.com/espressif/esp-idf.git esp-idf-v6.1.1
cd esp-idf-v6.1.1 && ./install.sh esp32p4        # ESP-IDF 6.1.1, Python 3.11+, macOS/Linux
source ~/esp/esp-idf-v6.1.1/export.sh              # in every new terminal
```

**Windows / VS Code.** Use `ESP-IDF: Select Current ESP-IDF Version` and point `idf.currentSetup`
to the installed directory, e.g. `C:\esp\v6.1.1\esp-idf`. Keep paths in local VS Code settings,
outside shared presets and manifests. Open a new ESP-IDF terminal because existing ones retain
the old environment. In PowerShell use your generated EIM profile (default location below).
Verify 6.1.1 before building. It supplies the previously vendored PPA fix missing in 6.1.0.

```powershell
. 'C:\Espressif\tools\Microsoft.v6.1.1.PowerShell_profile.ps1'
idf.py --version                              # must report ESP-IDF v6.1.1
./scripts/build.ps1 panel10 reconfigure build # use the intended variant
```

**C6 adapter image.** Download the untracked ESP-Hosted 3.1.0 binary into `release/` before building.

```bash
curl -L --fail https://github.com/esphome/esp-hosted-firmware/releases/download/v3.1.0/network_adapter_esp32c6.bin -o release/network_adapter_esp32c6_3.1.0.bin
shasum -a 256 release/network_adapter_esp32c6_3.1.0.bin   # 4ac31b47eb3bf7e239e657173dcb317433a2cc7799a4ec518aeda9856d06d614
```

P4 builds embed it for SDIO updates. If missing, the build warns and skips the updater
([adapter policy](https://github.com/andre68723/BETTA-HA-PANEL/blob/main/release/README.md#esp-hosted-c6-firmware-source)).
On Tab5, Panel10, both JC revisions and both ETH-2RO profiles, `tools/pack_c6_image.py` validates
and losslessly compresses the image. If the C6 version differs or cannot be read at startup,
the updater unpacks the image in PSRAM and verifies its length and SHA256 before transfer.
Test with `python -m unittest discover -s tests/tools -p test_pack_c6_image.py`
and `tools/test_host.sh` (native decoding needs zlib development files or the fetched component).

**JC C6 upgrade checks.** For `paneljc` and `paneljc-v2`, run
`python tests/tools/check_jc_c6.py <variant> release/network_adapter_esp32c6_3.1.0.bin`
after building. The native tests replay the actual archive through the updater with in-process
ESP-Hosted substitutes, in both default and diagnostic modes. They cover failed transfers,
deferred updates, version queries and allocation cleanup. They cannot verify C6 flash rollback.

The release check requires diagnostics off in both the effective sdkconfig and the application BIN.
For a bench build, enable `APP_JC_C6_UPDATE_DIAGNOSTICS` in the ESP-Hosted menu of the variant's
`menuconfig`, rebuild and append `--diagnostics` to the check. A matching C6 skips unpacking.
In `c6_diag`, each `attempt` has its own peak of live decoded and zlib blocks in bytes. At
`release`, both `raw` and `zlib` should be zero. Each heap pair is free/largest. DMA and internal
RAM may overlap. The internal low-water mark covers the boot, and the stack minimum covers the task.
Check the running version after restart in `/api/version` under `components.esp32_c6_running`.

**Panel10 and both ETH-2RO profiles.** Back up existing sdkconfig, regenerate from maintained
defaults and compare local overrides before flashing. Measure final OTA headroom directly.
Individual savings do not add up to the finished image size. Partitions stay unchanged.

- Configuration produces lossless LZ4 [notification/light bitmaps](../hardware/storage.md#panel10-bitmap-compression).
  Defaults enable `CONFIG_LV_USE_LZ4`, `CONFIG_LV_USE_LZ4_INTERNAL` and `CONFIG_LV_BIN_DECODER_RAM_LOAD`.
- Python's built-in zlib packs five generated [LVGL catalogs](../hardware/storage.md#panel10-translation-compression).
  Parsing uses bounded PSRAM buffers freed after use. English and German stay in flash.
  Parsed translations and custom overrides follow the existing path. No extra package is needed.
- Configuration compresses the [CJK font](../hardware/storage.md#panel10-chinese-font-compression).
  Text setup restores one shared PSRAM copy even in English. Other profiles and SDL keep the array.
  WakeNet picks the smaller default/filtered zlib output. The same decoder restores identical bytes.

## Build and flash a variant

```bash
scripts/build.sh panel4 build
scripts/build.sh panel4 -p <port> flash monitor       # exit the monitor with Ctrl+]
scripts/package_release.sh <built-version> panel4     # factory and OTA files plus SHA256SUMS in release/out/<version>/
```

Choose `panel4`, `panel86-v1`, `panel86-v3`, `panel10`, `paneljc`, `paneljc-v2`, `tab5`, `panels3` or
`panels3-ws4`. Package all desired variants together. The script replaces `release/out/<version>/`
before checking the built version (e.g. `v0.9.2-rc2`). It does not publish.
`flash` writes bootloader, table and app separately. Merged factory images use the
[USB procedure](../getting-started.md#2-flash-the-panel).

## Panel10 Ethernet

Keep `CONFIG_APP_ETHERNET_IP101` off (default) unless an external IP101 connects to LCD-X expansion.
Verify power, clock direction and address straps first. Fixed P4 EMAC defaults use GPIO29/30 for
RXD0/1, 28 for CRS_DV, 34/35 for TXD0/1, 49 for TX_EN, 31 for MDC, 52 for MDIO, 50 for 50 MHz RMII
clock input and 51 for PHY reset, with PHY address 1. The editor cannot change pins.
The 32 MiB table and LCD/touch settings stay intact. Start in a fresh variant build directory.

```bash
EXTRA_DEFAULTS=config/sdkconfig.defaults.panel10.ethernet scripts/build.sh panel10 reconfigure build
```

In ESP-IDF PowerShell set `$env:EXTRA_DEFAULTS='config/sdkconfig.defaults.panel10.ethernet'`
then run `./scripts/build.ps1 panel10 reconfigure build`. Saved sdkconfig values override defaults.
Use the variant's `menuconfig` to toggle existing builds. Reconfigure and inspect sdkconfig before packaging.

Qualify link/DHCP, unplug/replug, address change, Wi-Fi fallback, HA reconnect, OTA reachability and
the network watchdog on wired hardware. Host tests and disabled-driver builds leave these open.

## Waveshare ETH-2RO

Use `scripts/build.sh panel86-v1 build` for P4 v1.x or `scripts/build.sh panel86-v3 build` for
P4 v3.x. On Windows use `./scripts/build.ps1` with the same arguments. These presets share
`dependencies.lock.panel86`, the 32 MiB P4 partition table and the LCD-4B defaults. They have
separate build directories, silicon limits, PSRAM clocks, OTA project names and update assets.
Both enable `CONFIG_COMPILER_OPTIMIZATION_SIZE` and include [AI Assistant](xiaozhi-ai.md).
Migrate older builds with maintained defaults. Check OTA fit per revision because the measurements
below predate voice support. See the [board guide](../hardware/panel86.md) for wiring, controls and acceptance.

On 2026-11-29 Windows builds used ESP-IDF 6.1.1 and `dev` based on `f5a91997`. All three tables
were byte-identical with 6,815,744-byte OTA slots. Apps and bootloaders matched the Waveshare
revision limits in the [v1.x profile](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/blob/642bb78010b6a5782d3ee88fefcb08206391db9e/examples/factory/sdkconfig.defaults.rev1_3)
and [v3.x profile](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/blob/642bb78010b6a5782d3ee88fefcb08206391db9e/examples/factory/sdkconfig.defaults.rev3_x).

| Preset | Application bytes | Free bytes per OTA slot | Application SHA-256 prefix |
| --- | ---: | ---: | --- |
| `panel86-v1` | 6,473,280 | 342,464 | `125bcf8d0ac7` |
| `panel86-v3` | 6,490,384 | 325,360 | `48985cc18378` |
| `panel4` (control) | 6,385,568 | 430,176 | `dcd83fe5a62a` |

Only the two ETH-2RO images included board I/O handlers, IP101 and the editor module.
All three retained display, touch and Wi-Fi drivers.

- Host tests drove production handlers with simulated leases, covering station IP during setup AP startup,
  Ethernet priority after DHCP, lease loss with link up, cable loss and stale Ethernet events.
  The dashboard started once despite a busy radio. Failed mode changes kept the AP for retry.
  Failed reload preserved boot settings.
- Split headers exercised the production OTA path at both revision bounds, outside them, across
  boards (including same-silicon `panel4`) and with missing or invalid descriptors. Rejections preceded
  any simulated flash. To include all three BINs set `PANEL86_IMAGE_DIR` to the build root and run
  `python tests/tools/test_panel86.py` with a host C compiler.
- I/O tests checked both GPIO latches low before output enable, failed initialization and retry,
  independent channels, UART idle/busy, partial writes, bounded TX completion, RX and administrator access.
  The local browser used simulated I/O.

[COM27](panel86-jd9365da-validation.md) verified JD9365DA display and touch on P4 v1.3. P4 v3 display
and touch, PSRAM under load, link failover, reset relay levels, RS485 with a peer and OTA update/rollback
remain open.

## 32 MiB P4 preservation checks

For authorized app-only USB updates on `config/partitions.csv` run `tools/flash_storage_check.py`
with ESP-IDF Python and esptool 5.3.1.
Collect settings, layout and diagnostics over HTTP before opening serial, which enters download mode.
Use a fresh ignored `.local/` directory. **Do not boot firmware between captures.**

```bash
python tools/flash_storage_check.py capture --port <port> --table build/panel10/partition_table/partition-table.bin --out .local/<run>/before.json
# Stop on any failure. Write only the already-verified active app slot, with:
# esptool --chip esp32p4 --port <port> --after no-reset write-flash ...
# Verify the app; keep --after no-reset for every intervening serial command.
python tools/flash_storage_check.py capture --port <port> --table build/panel10/partition_table/partition-table.bin --out .local/<run>/after.json
python tools/flash_storage_check.py compare .local/<run>/before.json .local/<run>/after.json
```

The read-only helper requires a running P4 flasher stub and W25Q256/GD25Q256 JEDEC ID. It checks the
installed table and compares metadata/NVS, coredump and all LittleFS bytes through 32 MiB. It rejects
unsupported chips, ROM fallback, legacy records, changed identity and existing outputs. It never boots
the app. Retire the local ROM-only `rom-digests.py` because ROM cannot address the full partition
([Espressif's addressing limits](https://docs.espressif.com/projects/esptool/en/latest/esp32p4/troubleshooting.html#flash-and-external-memory-support-limitations)).
After a successful comparison boot and verify the source stamp, OTA state and logical settings/layout.
Boot diagnostics and graph history can change persistent bytes. Run the host regression with
`python -m unittest discover -s tests/tools -p test_flash_storage_check.py`.

## Waveshare ESP32-S3-Touch-LCD-4 { #waveshare-esp32-s3 }

For the [touch model](../hardware/panels3-ws4.md) run `scripts/build.sh panels3-ws4 build` or
`.\scripts\build.ps1 panels3-ws4 build`. The overlay shares S3 defaults, `dependencies.lock.panels3`,
manifest and 16 MiB table. It selects USB Serial/JTAG and gives `build/panels3-ws4/betta-ha-panel-s3-ws4.bin`
a distinct OTA identity. When migrating from direct scanout, back up WS4 `sdkconfig` and regenerate
from defaults for [RGB and memory settings](panels3-ws4-com29-validation.md#ws4-recovery).

## Guition ESP32-S3 { #guition-esp32-s3 }

With ESP-IDF 6.1.1 and S3 tools build only `panels3`. Its independent defaults select `esp32s3`,
16 MB flash and Octal 80 MHz PSRAM. Never mix in P4 defaults. No C6 image or `EXTRA_DEFAULTS` is needed.

S3 disables `CONFIG_ESP_WIFI_IRAM_OPT` and `CONFIG_ESP_WIFI_RX_IRAM_OPT` to trade Wi-Fi throughput
for internal RAM at HTTP startup, retaining the 14 KiB stack ([COM18](panels3-startup-validation.md)).
Builds reject old sdkconfigs with these enabled. Reconfiguration alone retains saved values.
Preserve the ELF and sdkconfig, move `build/panels3` aside, rebuild from defaults and compare before
reapplying essential overrides.

Both S3 presets enable Wi-Fi CSI in fresh builds. CSI requires
`CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=y` on S3. Eligible network data, HA client state
and event queue storage use PSRAM to leave room for the HTTP task in internal RAM.
Keep `CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE=4096` in both S3 presets. The previous 2304-byte
setting left 16 bytes free on a Guition running CSI before an OTA and the event task overflowed.
Native S3 CSI builds reject smaller event stacks. Both standard S3 release profiles require CSI
when validating the generated configuration. A development build can still opt out.
For motion-wake tests, confirm `CONFIG_ESP_WIFI_CSI_ENABLED=y` in the selected build's
`sdkconfig`. Older configurations can leave the driver off. Motion wake defaults to off in the editor.

```bash
scripts/build.sh panels3 build
scripts/build.sh panels3 -p <port> flash monitor
scripts/package_release.sh <built-version> panels3
```

```powershell
# Windows requires ESP-IDF PowerShell. IDF 6 rejects Git Bash.
./scripts/build.ps1 panels3 build
./scripts/build.ps1 panels3 -p COM3 flash monitor
```

USB writes matching bootloader, table and app (`build/panels3/betta-ha-panel-s3.bin`, locked by
`dependencies.lock.panels3`). Write packaged factory images with `esptool --chip esp32s3` at `0x0`.
Review [device limits](../hardware/panels3.md#limits-and-validation) before migrating layouts.

## Install a downloaded image

The [browser route](../getting-started.md#2-flash-the-panel) needs no developer toolchain.
For command-line recovery, install [uv](https://docs.astral.sh/uv/getting-started/installation/) and replace
`<port>` with the serial port (macOS `/dev/cu.usbmodemXXXX`, Linux `/dev/ttyACM0`, Windows `COM3`).
Match file, board and silicon revision. Substitute the release `<version>` and compare SHA-256 with
`SHA256SUMS` before writing. Opening serial can reset the panel. The `panel4` example writes a
**factory image at `0x0`, overwriting credentials**. Never write an OTA-only app there. Verify before resetting.

```bash
shasum -a 256 "betta86-ha-panel-<version>-panel4.factory.bin"
uvx --from esptool esptool --chip esp32p4 --port <port> chip-id
uvx --from esptool esptool --chip esp32p4 --port <port> --baud 115200 write-flash 0x0 "betta86-ha-panel-<version>-panel4.factory.bin"
```

## Rules for builds and flashing

- Use `scripts/build.sh <variant> [idf.py arguments]` or `./scripts/build.ps1` on Windows for the full
  defines, target, manifest, overlays and `build/<variant>/`. Bare `idf.py` resets CMake to panel4
  (32 MB flash), causing a boot loop on 16 MB boards.
- `config/` holds partition tables. Use `config/sdkconfig.defaults*` to regenerate the ignored
  `build/<variant>/sdkconfig` in a clean build directory. Never edit it by hand.
- Before flashing inspect `build/<variant>/flash_args` for `--flash-size` and the expected app
  (`betta-ha-panel-jc.bin` for paneljc). Opening USB serial can reset the board.
- Before moving partitions follow [Changing the partition table](#changing-the-partition-table).

## Flash over Wi-Fi

```bash
scripts/ota_flash.sh <panel-ip> build/paneljc/betta-ha-panel-jc.bin
```

The script rejects images older than files in `main/`, `components/` or `config/`. Rebuild stale images
or pass `--allow-stale`. It sends the plain app (never factory or `*_flashed.bin`)
to `POST /api/ota/upload`, waits for reboot and prints the version (about 30 s on paneljc).
Settings → Firmware offers the same upload. Only ESP apps matching the running project name can
write the app slot. Blank boards, bootloaders and partition tables need USB.

## Changing the partition table

All fork tables keep `nvs` (0x9000, 24 KiB), `otadata` and `phy_init` in place. For the required USB flash,
`scripts/build.sh <variant> -p <port> flash` preserves Wi-Fi/HA/MQTT passwords and admin login.
`*.factory.bin` erases NVS. Moving or resizing `storage` (now 0xD60000) triggers a fresh LittleFS
format at first boot. Migrate first to preserve layout, settings, themes and graph history.

1. Verify flash size and MAC with `esptool flash-id`. Back up `GET /api/layout` and `GET /api/settings`.
   Save old partitions with `esptool read-flash 0x0 0x20000 low.bin` (boot, table, NVS, otadata) and
   `read-flash <old storage offset> <old size> old_fs.bin`.
2. `pip install littlefs-python`, then `tools/lfs_repack.py old_fs.bin <new storage size> new_fs.img`.
3. Write all parts and the app built for the new table together at `build/<variant>/flash_args` offsets.
   This example uses paneljc.

        esptool --chip esp32p4 -p <port> write-flash --flash-mode dio --flash-size 16MB --flash-freq 80m \
          0x2000 build/paneljc/bootloader/bootloader.bin 0x8000 build/paneljc/partition_table/partition-table.bin \
          0xf000 build/paneljc/ota_data_initial.bin 0x20000 build/paneljc/betta-ha-panel-jc.bin 0xD60000 new_fs.img

    Run `erase-region 0xD20000 0x40000` so old app bytes cannot masquerade as a `coredump`, then reset.

4. Compare `GET /api/layout` and `GET /api/settings` with the backup and check `ota_image_state` in `GET /api/version`.

On 2026-10-03/04 panel4 and paneljc returned at their previous IPs with HA connected and identical
layout and settings except for live signal strength.
