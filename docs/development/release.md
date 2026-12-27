<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Releases, OTA and rollback

## Rollback

- `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`: a fresh OTA image starts as "pending verify". `util/ota_validate.c` marks it
  valid after 60 s of uptime with the HTTP server answering and Wi-Fi connected (or the setup AP up); a reset before that
  boots the previous image. `ota_image_state` in `/api/version` shows the state.
- The bootloader is not part of an OTA: flash it once over USB (`scripts/build.sh <variant> -p <port> flash`, see
  [Changing the partition table](build.md#changing-the-partition-table)). An old bootloader still takes OTA images but has
  no rollback (`ota_image_state: new`); `bootloader.rollback` in `/api/version` and Settings → Device show which one a
  panel has. Bootloader only:
  `python3 -m esptool --chip esp32p4 -p <port> write-flash 0x2000 build/<variant>/bootloader/bootloader.bin`.
- A new esp_hosted version needs another C6 image. That restart must not happen while the image is pending, or the
  bootloader rolls back and the old image flashes the C6 back. `wifi_mgr.c` defers the C6 update until the image is valid.
- The OTA digest is computed in software (`util/sha256_soft.c`): the SHA engine returned wrong digests for the 4.8 MB
  download on a paneljc (2026-10-02). Installs from the release found by the update check are compared with GitHub's
  `digest`; other URLs and uploads are not verified.

For the locally accepted Waveshare voice image, see the
[AI Assistant baseline and restore procedure](assistant-spectrum-baseline.md#restore-or-roll-back).
It preserves an exact app/ELF independently of the bootloader's previous slot.
The earlier [f30122b](assistant-acceptance.md) and [7ec2109](xiaozhi-acceptance.md)
archives remain separate historical baselines.

## Automatic install

Off by default (`net/auto_update_task.c`, decision in the host-tested `util/auto_update.c`). It installs only when all
hold: a newer release with a SHA-256 digest exists (pre-releases follow "Include pre-releases"); the bootloader can roll
back; the clock is set and it is between 03:00 and 04:00 local time, after the panel's own start minute; nobody used the
panel or editor for 10 minutes (`util/user_activity.c`); Wi-Fi is at least −75 dBm and RAM is free; that version was not
rolled back before. Automatic installs also wait for an active [network settings trial](../editor.md#network-settings) to finish.
The attempt must be committed to NVS before the download starts; storage errors suspend automatic installs and retry the pending state without discarding blocked versions. After the restart, `auto_update_state_resolve_boot()` records
`installed` (only once the image is valid), `rolled_back` (version blocked, notice on the panel) or `failed`.
`/api/ota/status` has the `auto_update` object, including `storage_ok` and `wait_storage`. Browser uploads and OTA JSON request bodies abort after 30 seconds without progress or 180 seconds total. Image validation requires the flash gate; a timeout aborts the OTA handle instead of bypassing the lock.

A pre-release tag (`v0.9.2-rc2`) is compared as a whole version; a plain `v0.9.1` compares the core and
falls back to the upload time, so give test releases an `-rcN` suffix. Images carry their version in `BETTAOS_RELEASE_VERSION`;
a test build uses `BETTA_VERSION=v0.9.2-rc2 scripts/build.sh <variant> reconfigure build`. `POST /api/ota/check` runs the
daily check now.

## OTA capability compatibility

The update checker still selects the standard release asset by project and filename suffix. That match
does not prove feature compatibility. Before the first flash write, URL and upload installs compare the
incoming image's 8-byte descriptor to the running build. It tracks Ethernet, camera sensing, built-in
camera output, Live Display and AI voice; saved settings and current network links do not affect the comparison.

| Incoming image | Automatic / unattended | Manual upload or URL |
| --- | --- | --- |
| Same board/chip, preserves tracked features (additions allowed) | Allowed; automatic updates still need the release digest and existing safety checks | Allowed |
| Same board/chip, removes any tracked feature or capabilities are unknown | Blocked | Requires explicit confirmation for this request |
| Invalid image, wrong project/chip/revision, invalid capability record or failed integrity check | Rejected | Rejected even after confirmation |

For legacy images, only audited digests from the maintainer's v0.9.2 release at `28893a1` can establish a
profile without a marker. These images predate Live Display and the voice assistant. An exact cached release
URL must supply a matching digest, and the complete download must match it before boot selection. Other legacy
images can still be installed deliberately. For an authorized HTTP upload or URL request, the override is
`X-Betta-Allow-Capability-Change: 1`; the browser clears its confirmation when it submits a request.

Separate project identifiers would isolate update channels but break existing image identity checks.
A release manifest could filter candidates before download but would not cover arbitrary URLs or uploads.
Disabling automatic updates alone would leave manual paths unprotected. The versioned record uses ESP-IDF's
`.rodata_custom_desc`, preserves existing names and takes eight image bytes plus the guard code. It is not a
cryptographic signature. Boot/rollback health still evaluates the running system, not feature retention.
Older running firmware does not gain the guard until a compatible protected build is installed; disable
automatic updates on a custom installation before moving it to that build.

Windows host regression (with a native C compiler and Node on `PATH`):

```powershell
$env:CC = 'gcc'
python .\tests\tools\test_panel86.py Panel86Tests.test_ota_identity_before_first_write -v
node --test .\tests\webui\users.test.mjs
```

## Publish a release

Merging a pull request into `main` publishes the release; nothing is pushed or released without the owner's request.
The build workflow packages seven ESP32-P4 defaults and two ESP32-S3 profiles, `panels3` and `panels3-ws4`.

For `paneljc` and `paneljc-v2`, CI checks the updater's compile flags and the complete BC6Z archive
in the application BIN. It builds the native decoder with the board's locked zlib and compares
the decoded bytes with the SHA-256-checked C6 image. To repeat after building, run
`python3 tests/tools/check_jc_c6.py <variant> release/network_adapter_esp32c6_3.1.0.bin`.

Both S3 jobs check the compiler, configuration and shared S3 lock, use the same 16 MiB partition table
and skip ESP-Hosted C6 and voice resources. Each S3 app must carry its own project name.
For each S3 build, local and CI packaging use `--build-root` to check the generated
`config/sdkconfig.json` against `config/sdkconfig.h`, the project description, the packaged application
against its original binary and the embedded ELF digest against the matching ELF. Both the ELF and
the packaged app must contain the SHA-256 digest of the compiler header. This catches cached
image pairs from a different configuration. Rebuild if the header is newer than the ELF.

For both S3 profiles, the Factory check walks the bootloader segments before the partition table
at `0x8000`, verifies their XOR checksum and the appended SHA-256 digest, and requires erased gap bytes.
With `--build-root`, the bootloader must also match `bootloader/bootloader.bin`. The merger can update
the two SPI header bytes to the configured mode, size and frequency and recompute the digest.
Checking an aggregate release without a build directory verifies image structure and checksums only.
It cannot establish which local configuration produced an image.
Both S3 profiles use 80 MHz octal PSRAM and disable per-frame RGB restarts. WS4 uses USB Serial/JTAG,
external BSS and RGB bounce buffers. Guition keeps its UART console and direct scanout.
IDF hashes Git component files after checkout. The locked `esp_knx_ip` hash uses CRLF.
The build step applies a temporary Git attribute to that component only, leaving the source checkout
and the dependency locks unchanged.

1. It reads `BETTAOS_RELEASE_VERSION` from the root `CMakeLists.txt`. Raise it in the pull request that is meant to release
   (`v0.9.2-rc2` for a test version, `v0.9.2` for a release) and describe it in `docs/release-notes.md`.
2. If a release with that name exists it does nothing, so merges without a version change publish nothing.
3. Before publication, the workflow verifies the merged set: 18 factory/OTA images, three wake models, one
   `chinese-font.zip` and `SHA256SUMS`. Names and hashes must match exactly. Each pair must have the
   expected chip, app project and version; the factory image must contain the correct flash layout and the
   same app as the OTA image.
4. It creates the tag on the merged commit and the GitHub release with those assets, the text of
   `scripts/release_body.sh` and GitHub's list of merged work. A version with a suffix (`-rc1`) is a pre-release.

For a read-only preview, select `workflow_dispatch` with `dry_run: true` when the workflow is available on the
default branch. On `dev`, include `[dry_run]` in the head commit message to request the same preview on push.
Other `dev` pushes skip the firmware matrix. Check `images-panels3` and `images-panels3-ws4` for their distinct
factory/OTA pairs and `release-images` for the checked bundle. The `dry_run` job rechecks the downloaded checksums
and prints `Dry run, would publish`. Only `main` without a dry run can enter the write-enabled release job.

For a manual release, set the version and run `scripts/build.sh <variant> reconfigure build` for each board, then
package and preview the complete release locally (Bash, ESP-IDF active):

```bash
version=v0.9.2  # use the version reported by all nine builds
scripts/package_release.sh "$version" panel4 panel86-v1 panel86-v3 panel10 paneljc paneljc-v2 tab5 panels3 panels3-ws4
python3 tools/check_release_assets.py "$version" "release/out/$version"
case "$version" in *-*) echo 'Pre-release (--prerelease)' ;; *) echo 'Stable release' ;; esac
scripts/release_body.sh "$version" "$(git rev-parse --short=7 HEAD)"
```

These commands do not contact GitHub. For an authorized manual publication, attach the checked assets with
`gh release create <version> --target <commit> --notes-file <notes> <assets>...`. Use the commit that produced the images.

The offline packaging regression (`python -m unittest discover -s tests/tools -p test_package_wake_resource.py`)
requires Bash but not ESP-IDF. It uses synthetic build outputs, so a pass is not a firmware build.
The [S3 host test](testing.md) checks OTA asset selection against example release metadata, not real downloads.

### Guition S3 on Windows

Build in an activated ESP-IDF 6.1.1 PowerShell terminal with the S3 tools installed. Use a clean
`build/panels3` configuration for release packaging; follow the [S3 build guide](build.md#guition-esp32-s3)
if you have an older build directory. No C6 or wake-model download is needed.
For [Waveshare S3](build.md#waveshare-esp32-s3), use `panels3-ws4` instead of `panels3` in both build commands
and the package command. Keep the shared lock filename `dependencies.lock.panels3`.

```powershell
idf.py --version
xtensa-esp32s3-elf-gcc --version
.\scripts\build.ps1 panels3 reconfigure
if ($LASTEXITCODE -ne 0) { throw 'panels3 configure failed' }
.\scripts\build.ps1 panels3 reconfigure build
if ($LASTEXITCODE -ne 0) { throw 'panels3 build failed' }
git diff --exit-code HEAD -- dependencies.lock.panels3
if ($LASTEXITCODE -ne 0) { throw 'panels3 dependency lock changed' }
& 'C:\Program Files\Git\bin\bash.exe'  # use the installed Git Bash path
```

Use Git Bash only for packaging. Launching it from that terminal keeps the IDF environment:

```bash
idf_scripts="$(cygpath -u "$IDF_PYTHON_ENV_PATH")/Scripts"
export PATH="$idf_scripts:$PATH" PYTHON="$idf_scripts/python.exe"
version=v0.9.2  # use the version reported by the completed build
bash scripts/package_release.sh "$version" panels3
(cd "release/out/$version" && sha256sum -c SHA256SUMS)
```

The single-variant command replaces the output directory for that version. It writes only
`betta86-ha-panel-<version>-panels3.factory.bin`, `betta86-ha-panel-<version>-panels3.ota.bin`
and `SHA256SUMS`. The Factory places the bootloader at `0x0`, the table at `0x8000` and the
matching app at `0x20000`. It ends at the end of this app. Each OTA slot is `0x680000` bytes;
`ota_1` starts at `0x6A0000` and LittleFS at `0xD60000`.

Upstream v0.8.2 S3 has 4 MiB app slots and LittleFS at `0xC20000`. Back up the panel
and migrate that table by USB before using OTA. The merged Factory overwrites credentials;
see [S3 installation](../hardware/panels3.md#installation) and [Changing the partition table](build.md#changing-the-partition-table).
A [Guition device trial](hardware-capabilities-validation.md#guition-com26-brightness-save-order-2026-12-09)
checked application-slot writes and brightness persistence, not GitHub-hosted OTA download or rollback.

### Shared voice resources

Including `panel10`, `panel86-v1` or `panel86-v3` adds one shared font ZIP. Packaging verifies the source
and firmware identity, then archives the original `noto_cjk_reply.ttf.gz` and `NOTO_CJK-OFL.txt`. The font stays outside
the firmware images. See [Chinese font installation](../xiaozhi-ai.md#chinese-interface).

Check a release: enable "Include pre-releases", `POST /api/ota/check`, read `update` in `GET /api/ota/status`. Install a
changed partition table over USB first.

Packaged versions stay in `release/out/` (git-ignored) until `scripts/clean.sh --release [N]` removes all but the newest N.

## Test the automatic update

Test builds carry a hook (`CONFIG_APP_AUTO_UPDATE_TEST_HOOK`, `config/sdkconfig.defaults.autoupdate_test`, never in a
release): `POST /api/ota/auto-update-test` with `{"force":true}`, `{"reset":true}` or `{"attempt":"<tag>"}`. The build
must report an older version than the release:

```bash
EXTRA_DEFAULTS=config/sdkconfig.defaults.autoupdate_test BETTA_VERSION=v0.9.2-rc2 scripts/build.sh <variant> reconfigure build
scripts/auto_update_device_test.sh <ip> install|rollback|state|reset
```

`install` must end with `result: installed`; with the old bootloader the state is `wait_no_rollback`. `rollback` stores
an attempt of `v0.9.2-rc2-bad`; flash a crashing image of that version, then `result` is `rolled_back` and
`blocked_version` names it. Delete `build/<variant>/sdkconfig` before rebuilding the normal image.
