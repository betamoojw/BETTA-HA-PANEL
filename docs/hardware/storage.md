<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 Cpt_Kirk | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Flash partitions and storage

This reference explains the current flash layout, where configuration and
credentials live, and the firmware's size budget. For first installation use
[the installation guide](../getting-started.md); for a partition-table migration
use [the development procedure](../development/build.md#changing-the-partition-table).

## Partition tables

![Current flash layout on a shared 32 MiB scale, with the 16 MiB profile ending halfway across and explanations of crash reports, firmware slots, NVS and runtime files](../img/hardware/flash-partitions.png)

Both profiles in the illustration use the same 0-32 MiB capacity scale: a 16 MiB board ends halfway across it. Small segment widths are approximate at raster resolution. The image shows the current layout from the source CSVs and explains storage purposes without hexadecimal addresses. Explanation boxes use the same category colors as their bar segments: blue firmware, teal files, amber crash reports and purple boot/metadata including NVS. Sizes below are binary (1 MiB = 1,048,576 bytes; 1 KiB = 1,024 bytes). The first 128 KiB includes the bootloader, partition table, NVS, OTA metadata, PHY data and alignment gaps; it is not one partition.

The current layout uses two 6.5 MiB app slots on both flash profiles, with identical partition start addresses. Only LittleFS capacity differs: 2.625 MiB on 16 MiB boards and 18.625 MiB on 32 MiB boards, starting at 13.375 MiB in both cases. Both keep the 24 KiB NVS and the OTA/PHY metadata at their present addresses, plus a 256 KiB panic-report reserve. A coredump is a saved snapshot of a firmware crash, used to identify the failing task and code location after restart; it is separate from restart history and the running text log.

| Current profile | App slots | Coredump | LittleFS |
| --- | --- | --- | --- |
| 16 MiB: `config/partitions.paneljc.csv`, `config/partitions.tab5.csv` | ota_0 / ota_1, 6.5 MiB each, at 0x20000 / 0x6A0000 | 256 KiB at 0xD20000 | 2.625 MiB at 0xD60000 |
| 32 MiB: `config/partitions.csv` | ota_0 / ota_1, 6.5 MiB each, at 0x20000 / 0x6A0000 | 256 KiB at 0xD20000 | 18.625 MiB at 0xD60000 |

The common metadata partitions are `nvs` (24 KiB at 0x9000), `otadata` (8 KiB at 0xF000) and `phy_init` (4 KiB at 0x11000). These are partition capacities, not current firmware or filesystem usage. The Tab5 layout is build-checked; its presence in the map does not establish on-device behaviour.

### Factory partition and `*.factory.bin`

The `factory` partition type is an app image, not a store for factory settings. The editor's factory reset erases NVS and LittleFS and restarts the current firmware; it does not select a factory app. A release file named `*.factory.bin` is the combined USB installation image (bootloader, partition table and app), including for boards without a partition named `factory`.

The original Waveshare 10-inch (`panel10`, 32 MiB) v0.8.2 release had a 9 MiB factory partition containing the full initial panel firmware, including editor/assets and the bundled C6 update image. Its app bytes match the corresponding upstream OTA image exactly (5,095,088 bytes at 0x20000 in the combined image); it was not a separate small rescue application. The fork's two-slot table replaces that partition with ota_0. An ordinary OTA never changes a device's installed partition table, so a device on another table needs one USB installation of table and app.

Two OTA slots already support rollback to the preceding firmware when the rollback-capable bootloader is installed; no separate factory app is needed for that. The 256 KiB coredump partition stores an ELF panic dump; its actual size depends on the captured tasks and stacks.

### Where settings, credentials and diagnostics live

| Content | Storage | Persistence and use |
| --- | --- | --- |
| Firmware, embedded web editor and bundled assets | Active `ota_*` app partition (`factory` only on legacy tables) | Updated as part of the app image. |
| Bundled C6 firmware update image | Inside each P4 app image | Transferred over ESP-Hosted/SDIO when needed; the C6 runs from its own separate flash. Not stored in LittleFS. |
| Dashboard layout | LittleFS: `/littlefs/layout.json` | File-backed runtime configuration. |
| Non-secret settings, including Wi-Fi SSID, HA URL and MQTT username | LittleFS: `/littlefs/settings.json` | Passwords and the HA token are omitted from this file. |
| Themes and selected theme, translations | LittleFS: `/littlefs/themes/` and `/littlefs/i18n/` | Runtime files; built-in defaults remain in the app. |
| Persisted graph-widget history | LittleFS: `/littlefs/graphs/*.grph` | Local graph history, not the device log. |
| Wi-Fi password, HA access token, MQTT password | `nvs`, namespace `runtime_sec` | Alternating `secrets_0` / `secrets_1` records; the settings file selects their generation. |
| Editor/admin password verification data | `nvs`, namespace `betta_auth` | Salt and password hash; the admin password itself is not stored. |
| Restart history (`GET /api/reboot-log`) | `nvs`, namespace `reboot_log`, key `ring` | Last eight entries, saved once per boot. A breadcrumb in RTC RAM records the preceding run and survives warm resets, but not power loss. |
| Previous Wi-Fi diagnostics | `nvs`, namespace `wifi_diag`, key `last` | Diagnostic snapshot retained across restarts. |
| Panic/crash snapshot (`GET /api/coredump`) | Dedicated `coredump` partition | Latest stored panic dump, separate from restart history; see [coredump.md](../coredump.md). |
| Running text log (`GET /api/log`) | 32 KiB ring buffer in PSRAM | Volatile; starts again after a restart. Not a LittleFS file or the coredump. |
| Boot selection and OTA state | `otadata` | Identifies the OTA app to boot; not credentials or restart history. |

The diagrams distinguish persistent flash data from the volatile running log and RTC breadcrumb; the table above gives the storage paths. NVS is in the small shared low-address region on **both** profiles, at 0x9000 with a capacity of 24 KiB, independent of whether a factory app exists.

LittleFS is used for runtime configuration and persisted graph history, rather than the embedded editor, built-in fonts/images or C6 updater. Layout JSON is limited to 32 KiB and non-secret settings JSON to 4 KiB; custom themes/translations and graph histories add variable usage. A full graph file is about 32 KiB (4,096 samples plus its header). Local graph files share a budget of one quarter of LittleFS, capped at 1 MiB; each replacement also leaves at least 512 KiB free. A save outside this budget is skipped while the graph continues sampling in RAM. The history worker removes files for graphs absent from the saved layout, including graphs switched to Recorder history, and replaces retained files atomically. The partition sizes above describe reserved capacity, not occupied bytes; no live filesystem usage was measured for these diagrams.

Settings publish a new generation only after its complete secret record is committed to NVS. A failed save retains the previous endpoint/credential pair. Transient read or allocation errors leave existing settings and layouts on flash intact. During the first upgrade from upstream v0.8.2, generation zero preserves the old secret bundle, bound to its connection targets. Unchanged legacy credentials remain usable after a rollback. Changing a connection target or its credential clears that legacy key before publishing the new file; if firmware is downgraded afterwards, re-enter the affected credentials because older versions cannot read the new records. Legacy edits after rollback take precedence over a matching migration snapshot.

`main/CMakeLists.txt` embeds `release/network_adapter_esp32c6_<version>.bin` in the P4 app.
The 3.1.0 artifact fetched on 2026-11-23 is 1,472,016 bytes, SHA256
`4ac31b47eb3bf7e239e657173dcb317433a2cc7799a4ec518aeda9856d06d614`.
Tab5, Panel10, both JC revisions and both ETH-2RO profiles use BC6Z (869,719 bytes for this image).
If the C6 version differs or cannot be read at startup, checking this image needs a contiguous
1,472,016-byte PSRAM buffer and temporary zlib state. The updater verifies length and SHA256
before transfer and frees the buffer even if it skips or defers the update. Panel4 embeds the raw image.
An earlier local 3.1.0 artifact was 1,385,536 bytes; that is a historical measurement,
not the current payload budget. Release assets can change under the same version name:
verify the file hash against the [build instructions](../development/build.md#set-up).
The C6's running firmware lives in its own flash. `wifi_mgr.c` checks versions and
updates it over ESP-Hosted when required, after a pending P4 OTA image passes validation.

On the 32 MiB boards **both app slots must lie inside the first 16 MiB**. The
flash is quad flash and the cache cannot map addresses above 16 MiB (the
experimental `CONFIG_BOOTLOADER_CACHE_32BIT_ADDR_QUAD_FLASH` is not used). An
`ota_1` at 0x1220000 would fail verification ("Address 0x01220000 is out of range for 24bit flash
mapping") and could not boot. Data partitions above 16 MiB are fine because
LittleFS reads them through the SPI flash API. Changing the table needs one
USB flash (bootloader, table, app). A change that moves LittleFS discards its content unless it travels with it: see
[Changing the partition table](../development/build.md#changing-the-partition-table).

## Flash budget (paneljc)

The 16 MiB flash holds two 6.5 MiB app slots (ota_0, ota_1), a
256 KiB coredump partition and a 2.625 MiB LittleFS partition (`config/partitions.paneljc.csv`). Use
`scripts/build.sh <variant> size` or the `.map` file to see where the space goes.
The app contains the firmware, editor and built-in assets:

| Item | Storage in the app |
| --- | --- |
| ESP-Hosted C6 firmware | For the 3.1.0 artifact above, 869,719 bytes with BC6Z or 1,472,016 bytes raw |
| Fonts | Five TrueType subsets, rendered at runtime by `lv_tiny_ttf`; no per-size bitmap fonts |
| Web editor | Gzip-compressed HTML, CSS and JavaScript |
| Built-in images | Light-color images and boot splash PNG |
| Libraries | LVGL, networking, TLS, HTTP/MQTT and the CA certificate bundle |
| Optional easter egg | Lottie animation, ThorVG and the required C++ runtime; excluded by default |

Measure each finished build rather than carrying an older image's free-space percentage forward.
For context, the local v0.9.0 build on 2026-10-03 (`e545b0d`, easter egg off) used 4,824,944 bytes
on `paneljc` and 4,582,784 bytes on `panel4`, leaving about 29 % and 33 % of a 6.5 MiB slot free.
These are historical measurements, not the current release's image sizes.

The easter egg is opt-in with `config/sdkconfig.defaults.easteregg`
(`EXTRA_DEFAULTS=config/sdkconfig.defaults.easteregg scripts/build.sh paneljc reconfigure build`).
Its current overlay has not been size-qualified; check the resulting image against its OTA slot before use.

The size overlay `config/sdkconfig.defaults.size` enables `CONFIG_COMPILER_OPTIMIZATION_SIZE=y`
(`-Os`) and silent assertions. On 2026-09-29 it reduced the then-current `paneljc` image by
0x62280 bytes (about 402 KiB) compared with `-Og`. This is not a current size guarantee.
It makes debugging harder, changes timing and has not had a full on-device regression, so it is not the default.
Moving the C6 payload into a separate partition would require a partition-layout change and USB installation;
it would reduce duplicated app storage, not the runtime RAM used by the P4.

## Panel10 code and animations

Panel10 uses `-Os` and ESP-IDF's `CONFIG_COMPILER_SAVE_RESTORE_LIBCALLS` to share
register save/restore sequences. Check the IRAM cost in the linked ELF and exercise
camera and voice timing on hardware when changing compiler profiles.

The build repacks the 21 assistant GIFs using the five-bit minimum code size of their
32-color palette. This saves 48,838 bytes without a second decompression step.
`tests/tools/test_otto_assets.py` checks the source hashes, frame pixels, durations and loop settings.

## Panel10 and Tab5 size comparison

Local ESP-IDF 6.1.1 builds on 2026-12-20 used the same partition tables and
C6 artifact as the `158c6bf` baseline. The shared editor assets fell from
651,748 to 625,155 bytes. All figures below are in bytes.

| Board | Baseline BIN | Optimized BIN | Free per OTA slot | Linked IRAM change | Linked DRAM change |
| --- | ---: | ---: | ---: | ---: | ---: |
| Panel10 | 6,799,584 | 6,653,744 | 162,000 | −4,096 | 0 |
| Tab5 | 6,813,824 | 6,188,896 | 626,848 | 0 | −56 |

The [Panel10 check on COM24](../development/panel10-size-com24-validation.md)
compares runtime memory with the previously installed image. Tab5 has build and
host coverage only. An actual C6 update on Tab5 still needs a hardware check
of the temporary PSRAM allocation and its release.

## Panel10 bitmap compression

Panel10 and both ETH-2RO profiles losslessly compress the 148 notification emoji bitmaps and
three light-control images with LZ4. All 151 images keep their dimensions,
RGB565/A8 pixels and transparency. `tools/pack_lvgl_images.py` uses only Python's
standard library and emits build-only C files; the maintained image sources and
their attribution stay unchanged. Other firmware profiles retain their raw images.

These payloads shrink from 460,224 to 170,006 bytes before decoder code and
flash alignment. The encoder searches up to 128 earlier matches per prefix within
LZ4's 64 KiB window; a recent short match cannot hide a longer repeated pixel run.
LVGL's built-in safe decoder expands an image when needed and
releases the temporary buffer when decoding closes. The largest raw image is
91,200 bytes; allocations follow the existing PSRAM-first LVGL policy. No model,
font, language, camera, voice, update or crash-diagnostic feature is removed.
No partition is moved or resized, and no resource is written to LittleFS.

Measured on the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 on 2026-11-01
(ESP-IDF 6.1, ELF `f8f546107`): the app is 6,532,048 bytes instead of
6,806,096 bytes, leaving 283,696 bytes (277.0 KiB) in the unchanged 6.5 MiB
slot instead of 9,648 bytes (9.4 KiB). Application-only USB flashing on COM24
passed image verification and full-region checksums for unchanged metadata/NVS,
coredump and LittleFS before boot. After boot, the running build passed OTA
validation; saved layout/settings, HA connection, camera and wake-engine
readiness were checked, along with a notification containing all 37 emoji.
The owner confirmed normal display, touch and voice wake.
This is a bounded panel10 check, not qualification of other boards.

Run `python -m unittest discover -s tests/tools -p test_pack_lvgl_images.py`
for encoder boundaries and full payload checks. The simulator CTest
`lossless-image-compression` independently uses the real LVGL decoder and
compares raw/packed rendering on light and dark backgrounds for every image.

## Panel10 translation compression

Panel10 and both ETH-2RO profiles store the Spanish, French, Polish and two Chinese LVGL catalogs as
zlib streams. English and German remain direct flash strings. The build-only
`tools/pack_i18n.py` uses the maintained JSON catalogs and Python's standard
library; the generated arrays retain every original JSON byte after decoding.
The five payloads shrink from 138,309 to 50,816 bytes, saving 87,493 bytes before
decoder code and alignment. This is an asset measurement, not a finished-image
size or hardware qualification.

Each load uses a temporary buffer in PSRAM, limited to 32 KiB of JSON plus its
terminator, and zlib's work allocations also use PSRAM. The buffer is freed before the parsed tree reaches
its caller; no shared cache or persistent scratch buffer is added. Strict JSON,
stream checksum, complete input consumption and exact expanded size are checked.
A failed language load leaves the current UI language intact. Custom translation
overrides and the seven-language list keep their existing behavior. Other
profiles retain their direct flash catalogs; partitions and stored settings do
not change.

Run `python -m unittest discover -s tests/tools -p test_pack_i18n.py` for exact
catalog-byte parity, generated output and size bounds. `tools/test_host.sh`
checks both catalog paths, all seven languages, custom overrides, corrupt or
truncated data and allocation failures with the actual zlib decoder. Device
acceptance must still exercise language switching and translation export.

## Panel10 Chinese font compression

Panel10 and both ETH-2RO profiles embed the Chinese TrueType subset for the panel catalogs as a zlib
stream. The subset contains 996 codepoints, including 慢 (U+6162) for the
assistant. Its 292,680 bytes compress to 192,434 bytes with Zopfli, saving
100,246 bytes before decoder code and alignment. Other boards and the simulator use the
original font array. Source attribution and the SIL OFL license are in
`main/ui/fonts/`.

The first text-font setup requests its CJK fallback, even with English selected,
and expands one 292,680-byte PSRAM buffer shared by every size for the boot
lifetime. With Panel10's read-only-data-in-PSRAM profile the compressed copy
also occupies PSRAM. The CJK face alone adds an estimated 192,434 bytes plus
alignment, with temporary zlib work memory during decoding.

The decoder requires a complete zlib stream, exact expanded length, no trailing
data and the TrueType header before publishing the cache. Failure frees decoder
workspaces and output; text retains its emoji fallback and a later font request
can retry. Successful requests reuse the cached bytes without another allocation.
The packer and host tests check byte parity, cache reuse, malformed streams and
allocation failures; they do not measure hardware responsiveness.

The WakeNet packer also chooses the smaller of its existing and filtered zlib
streams for each model, checking complete byte restoration. The three bundled
models save another 16,706 bytes without changing the runtime decoder or model
buffers. Neither change removes features or changes the partition layout.
Measure the finished application against its OTA slot after building; payload
savings alone do not establish the final free space or hardware behavior.

The local 2026-11-23 Panel10 build with ESP-IDF 6.1.1 and the C6 artifact above
produced a 6,796,976-byte app for the unchanged 6,815,744-byte OTA slot:
18,768 bytes (18.33 KiB, about 0.28%) remain. This is build-only qualification;
runtime memory, initial decode/display-lock time and device behavior remain
unmeasured for this merged image. Recheck capacity after any source or asset change.

The November 27 Windows build with the Zopfli font left 4,224 bytes in each
OTA slot. The [Panel10 CJK font validation](../development/panel10-cjk-font-validation.md)
records the paired builds, COM24 slot readback and physical display checks.

## Additional Panel10 fonts

Panel10 and both ETH-2RO profiles also store Poppins Medium, Poppins Bold, MDI and Noto Emoji as
preverified zlib streams. Together they use 91,003 flash bytes for 148,528
bytes of original font data. Each decoded face stays in PSRAM for all sizes.
With all four loaded, the estimated additional steady PSRAM for those font
payloads is 91,003 bytes compared with the CJK-only configuration.
The paired Windows builds gained 57,472 application bytes and left 61,696
bytes free in each OTA slot. Board timing and available heap still need a
device measurement. See [Panel10 font storage validation](../development/panel10-font-storage-validation.md).

## Crash diagnostics (coredump partition)

`panel4` and `panel10` have a `coredump` partition (`config/partitions.csv`) and `CONFIG_ESP_COREDUMP_ENABLE_TO_FLASH`:
a panic writes an ELF core dump there, reported at the next boot and in `GET /api/version` without a USB connection,
downloadable and erasable from the editor's Settings > Device page or `GET`/`POST /api/coredump*`. See
[coredump.md](../coredump.md) for the full backtrace procedure and what it does and does not capture.

`paneljc` has its own `coredump` partition (`config/partitions.paneljc.csv`, verified end to end); a panel that was only ever updated over OTA still has the old table and needs one USB flash first (an OTA update never writes a partition table, see [coredump.md](../coredump.md)).
