<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Hardware-aware editor validation

The offline comparison uses the Windows checkout of `dev_new` at `e2d8a959` and the local capability changes. Its browser sessions used loopback and synthetic device responses. The COM26 check below uses the editor served by a Guition panel. See the [capability contract and default board profiles](hardware-capabilities.md) for the build selectors and the distinction between support and current availability.

## Guition COM26 board check, 2026-12-09

The Windows `panels3` build used clean commit `936d7e32fe2aeba96ce0576a1a76b590712628d1` and ESP-IDF 6.1.1. The application was 4,609,616 bytes, leaving 2,206,128 bytes in each 6,815,744-byte OTA slot. Its SHA-256 was `fe056a595d38b4713b34dd1f06d2573314f3b7a547d1064dbd967754e08828ad`. The linked ELF SHA-256 was `11e4180b8f568e9740596b908a29aeb45cdb8ee46ac8f2f3d0bb8bc36e31a13f`.

The authenticated editor and serial ROM identified the same ESP32-S3-4848S040, ESP32-S3 revision 0.2. Before programming, the device reported `622b2ec7` running from valid `ota_1`. The 16 MiB flash backup matched the chip digest, the original application matched the previous archived BIN, and the stored layout matched the HTTP export. The backup held five pages, 13 widgets, zero graph widgets, zero local graph history files and zero retained crash reports. There were no local history samples for a record-by-record comparison.

Only the application sectors starting at `0x6a0000` were written. The complete `ota_1` readback matched the new BIN followed by the original slot tail. Its SHA-256 was `9d3b9692cb7d0f68aee69989688f12a75c9a0c5b2a7ef09161edf59de6eb8816`. Before reset, both ranges outside the slot and the individual data partitions matched their pre-write digests. Serial showed an application load from `0x6a0000` and ELF prefix `11e4180b8`. The running API reported `936d7e32`, project build stamp `2026-12-09 05:29:22`, valid `ota_1` and idle OTA. The separate ESP-IDF application descriptor contained `2026-12-07 21:36:05` in both the BIN and the boot log. The boot counter advanced from 174 to 175 and stayed there through the editor tests. The JavaScript served by the device matched the archived firmware bundle byte for byte.

| Check on the running panel | Evidence |
| --- | --- |
| Manual brightness | Chrome moved the slider from 100% to 70%. The operator saw the screen dim and brighten again. The device preview reported 100% and 70%, and 70% persisted through explicit Save and editor reload. The final live and explicit saves both sent 100%, and the device returned 100%. No optical brightness measurement was taken. |
| Settings request contents | All five settings PUTs (three live, two explicit saves) returned HTTP 200. All omitted `auto_brightness`, `auto_rotation`, `presence_wake`, `night_presence_wake`, `presence_sensitivity`, `sound_enabled`, `sound_volume` and `sound_night_mute`. They retained the supported manual rotation field. |
| Built-in camera | The editor hid and disabled the add button. Dispatching a click and calling the creation function directly added zero widgets and sent zero writes. A direct `PUT /api/layout` changing the test tile's `camera_source` to `local` returned HTTP 400 with `Built-in camera widgets are unsupported on this device`. The layout, camera configuration and KNX registry were byte-identical before and after rejection. |
| External camera | Chrome saved one disabled HTTP source with `PUT /api/camera/config` (only the `sources` field), then saved its tile with `PUT /api/layout`. Both returned HTTP 200. After a full editor reload on the same boot, the editor and device readbacks showed the same source ID bound to the `camera_tile`. The panel returned 14 widgets, up from 13. The source used a reserved `.invalid` address. Live video and image quality were not tested. |

An immediate attempt to restore brightness just after reopening Settings sent 100% to the temporary preview, but the following live settings PUT still carried 70%. The test detected the missing 100% save. After letting the settings form finish loading, the live write and explicit Save both carried 100%. The brightness change visible on the glass alone did not establish persistence.

After removing the temporary tile and source, the panel again reported 13 widgets and zero camera sources. The HTTP layout, camera configuration, KNX registry, user list, themes and language catalog were byte-identical to their pre-flash exports. Login protection returned HTTP 401 for anonymous layout access. Between the first and last snapshots on the new firmware, only the live clock and signal strength changed in the settings response. The new API also exposes the HA enable flag and connection epoch that were absent from the previous firmware.

## Guition brightness save order, offline follow-up

On COM26 running `936d7e32`, Chrome sent the 100% preview at 40,615 ms and the 70% settings write at 40,850 ms relative to the start of the recorded session. Both returned HTTP 200. The recording captured the writes. The order of the settings read and the form repaint was reproduced separately on loopback.

Chrome 158 loaded the actual compressed editor files embedded in each Windows BIN. The local S3 API started at 70%. On reopening Settings, the test held the GET response, moved the slider through 78%, 92% and 100%, then delivered the old 70% response between the 80 ms preview and 300 ms autosave timers. The browser clock controlled those deadlines.

| Embedded editor | Preview POST | Automatic settings PUT | API readback | Slider after full browser reload |
| --- | ---: | ---: | ---: | ---: |
| COM26 baseline bundle `090d3e3fc063b207`, run locally | 100% | 70% | 70% | 70% |
| Fixed bundle `72c2d97494ed9ecd`, run locally | 100% | 100% | 100% | 100% |

The original timer sampled the form after the GET had repainted it. The fix captures the supported hardware settings at the edit, protects overlapping reads and orders automatic writes with explicit Save. In a second sequence, Chrome held a 75% write in flight and pressed Save immediately after dragging back to 100%. Exactly two settings writes reached the local API, first 75% and then 100%. The API and the reloaded slider both returned 100%. All recorded settings writes omitted the eight unsupported S3 fields listed above.

Seven event regressions cover late reads before preview, between timers and after acknowledgement, rapid input, delayed language rendering, immediate Save, failed-write recovery and a device change. A fresh read can still display a change from another client. All 770 Web tests and all 22 local editor API tests passed. The COM26 retest below used the same fixed editor.

The Windows ESP-IDF 6.1.1 `panels3` candidate reports source `936d7e32-dirty` and project build time `2026-12-09 06:12:19`. Its 4,609,984-byte BIN is 368 bytes larger than the COM26 baseline and leaves 2,205,760 bytes in each OTA slot. SHA-256 is `37078d7d2b60d6aee9c129fcb57283eafb2a5d0efa1d3db53e91d6a395ead440`. The application descriptor matched the archived ELF digest. The partition table, effective `sdkconfig` and S3 dependency lock matched the baseline byte for byte.

## Guition COM26 brightness save order, 2026-12-09

Before programming, the serial ROM and authenticated editor identified the same Guition ESP32-S3 revision 0.2. The 16 MiB flash backup matched the chip digest. Its `ota_1` matched the previous archived slot (`9d3b9692…`), and its stored layout matched the web export. Only application sectors in `ota_1` were programmed. All 6,815,744 bytes read back matched the `37078d7d` BIN and the original slot tail. The full slot SHA-256 was `5c02b811d4cb85f92cd0b30d14e1affa8a4c84b5d5693afdfde267c5b093eb53`. Both ranges outside the slot and each other partition matched before reset.

Serial recorded the boot from `0x6a0000` with ELF prefix `b2a897838`. The running API reported `936d7e32-dirty`, build `06:12:19`, valid `ota_1` and idle OTA. The boot count advanced from 175 to 176 and stayed at 176 through both tests. The HTML and JavaScript served by the panel matched the archived build byte for byte.

Chrome opened the editor directly from the panel. In each trial, it started the active brightness preview at 100%, saved 70% and verified 70% through a separate settings read. It then left Settings, reopened it and immediately dragged to 100%. All times below were measured in the browser with ordinary network delivery.

| Save path | Reopen to final slider input | Device preview | Settings PUT after reopen | API and slider after full reload |
| --- | ---: | ---: | --- | ---: |
| Automatic | 112 ms | 100% | One PUT with 100%, about 309 ms after input | 100% |
| Immediate Save | 113 ms | 100% | Save clicked 50 ms after input, one PUT with 100% | 100% |

The operator watched both trials on the physical LCD. In each trial the screen visibly dimmed at the 70% step and brightened again at the 100% step. The percentages came from the preview and settings readbacks. Luminance was not measured.

Both settings reads issued on reopening returned the saved 70%. The browser finished recording their response bodies 8 ms and 23 ms after the respective final slider inputs. These timestamps describe HTTP observation. The earlier loopback test controlled exactly when an old response could repaint the form. Across the two board trials, all four settings PUTs returned HTTP 200, retained manual rotation and omitted the eight unsupported fields enumerated in the first board check, including `auto_brightness`. The manual Save produced no duplicate autosave. Both previews ended and the original active brightness of 100% was restored through the editor.

Final exports matched the pre-flash layout (five pages, 13 widgets), KNX registry (enabled, zero objects), camera configuration, users, themes and language catalog byte for byte. The settings responses differed only in live time and Wi-Fi signal strength. Dim and night brightness remained 50% and 1%. Anonymous layout access returned HTTP 401. The flash backup contained no graph widgets or local history files for sample-by-sample comparison, and no retained crash reports were present.

## Browser and API evidence

On the original editor, moving the brightness slider and pressing Save both submitted `auto_brightness`, `auto_rotation` and presence fields on a simulated Panel4. A camera configuration reporting both support flags false disabled the preview but still bound the local camera tile button to `addWidget`. Clicking it created a widget with source `local`.

The changed editor passed the following offline checks:

- Chrome opened Display and Cameras on eight profiles, including a 420-pixel-wide S3 viewport. The built-in tile action appeared only on Panel10. Tab5 and both JC profiles exposed sensing controls without the local camera tile. The external source editor remained available on every profile. The voice assistant navigation was available on Panel10 and both Panel86 profiles. There were no uncaught page errors.
- A separate Chrome run exercised seven languages in both editor themes on S3 and Panel86-v1 (28 combinations). It checked the selected language, translated manual brightness label, voice navigation and absence of automatic brightness. The two themes produced distinct computed foreground colors.
- A simulated HTTP 503 on version discovery retained the common Cameras entry and exposed Retry. When discovery succeeded, Chrome showed the supported Panel86 sound test, disabled-but-configurable assistant, two simulated relay states and RS485 baud. On S3 none of those entries or related requests appeared. Opening these pages sent zero write requests.
- On S3 and Panel10, Chrome changed manual brightness, saved settings, created an HTTP camera source, saved the source, added its widget, saved the layout and reloaded the page. Each session made two settings writes, one camera config write and one layout write. S3 omitted optional sensing fields from both settings writes and omitted `local` entirely from the camera write. Panel10 retained the supported fields. The reloaded widget contained `camera_source: "garden"` on both. Dispatching a click to the hidden S3 built-in button created no widget.
- Each browser loaded the shared camera configuration once. During a separate five-second interval starting when the source editor was ready, the original editor polled local camera status three times on **each** of the eight profiles. With the change, Panel4, both Panel86 profiles and S3 made zero such requests. The four sensing-capable profiles still made three each.
- Node tests cover all eight variant settings payloads, permission and capability changes, old and delayed version responses, runtime availability, cross-board backup filtering, dialog and socket lifetimes, source-only saves, copying dormant widgets, and save/reload through the layout model.
- Native C tests exercise the manifest, allocation failures, unsupported mixed writes and retained historical local camera bindings. The camera store test verifies that an unchanged dormant configuration can be round-tripped with a portable source. A rejected update leaves both storage and configuration generation intact.
- Live Display tests revoke access after the tab has already closed, check that listeners and the language observer are released, and reopen a fresh session. A view-only manifest suppresses pointer and control requests, including after an unexpected grant. Revoking control closes the privileged socket and resumes viewing.
- The pre-push Node run on `bb65dc05` reported 761 passes and two native-service cases skipped. The Python tooling suite ran 109 cases with the locked check dependencies (98 passed, 11 skipped). The locked KNX host suite passed all 22 CTests, including the fixture and editor registry import. The local HTTP editor suite passed all 22 tests, including camera write, rejection and persisted reload on the eight default profiles.
- Chrome also ran the HTML, CSS and JavaScript gzip responses produced by ESP-IDF. For the final `app.129b494b238acb26.js`, the responses matched the archived asset hashes. All 21 combinations of seven languages and three profiles (S3, JC and Panel10) passed. All 16,709 translation entries matched source. Camera labels and 20 help disclosures followed live language changes. A separate Node test verified unsaved draft values, selection and focus across the switch. On all three profiles an external source and its widget survived save and reload. No JavaScript errors occurred.
- The Windows-native fallbacks passed 130 host invocations, 39 standalone SDL regression modes and 233 registered SDL CTests (77 Panel4, 76 JC, 76 Tab5 and four Guition). All nine widget layout runs passed: 2,052 renders per text size on Panel4 and 2,004 on each of JC and Tab5, totalling 18,180. The general-purpose Unix check wrapper alone could not build all SDL suites in this Windows environment. Empty CTest directories were excluded from the total. The native runs used local compiler/SDL and time-zone adapters.

## Resource measurements

The Panel4 host fixture produced serialized member sizes of 511, 506 and 505 bytes across its three capability combinations. The JC fixture produced 509, 504 and 503 bytes. A populated version response also needs one comma. For the first combination in each fixture, cJSON made three temporary allocations totalling 574 bytes on Panel4's 64-bit host test and 572 bytes on JC's. Failure injection covered cleanup at each allocation. The formatter uses a bounded 576-byte stack buffer and adds one raw member without a persistent cache, worker or polling endpoint. In the pre-push run, formatting, attaching and deleting the member averaged 2.80 and 2.70 microseconds per call respectively (10,000 calls per fixture). Device stack, peak heap, PSRAM consumption and startup latency require a running panel.

On S3, the linked `.ext_ram.dummy` reservation fell by one 65,536-byte MMU page as flash rodata shrank. The linker uses this NOLOAD section for address-space alignment. No additional persistent PSRAM buffer was introduced, and the section delta cannot be used as a measurement of available PSRAM.

The first candidate exceeded the optional Panel10 Ethernet slot. The firmware packer now shares matching keys across generated language catalogs. Tests compared all 2,387 final key/value pairs in each of the seven languages, including late additions, against the original scripts. On Node 24 for Windows, executing the precompiled language scripts in a fresh context took a median of 4.46 ms before packing and 5.06 ms afterwards (five warmups, 30 alternating runs per form, full garbage collection before each timed call). The 10th–90th percentiles were 3.86–5.48 ms and 4.52–12.72 ms. The host was also building firmware. These host measurements exclude network, script compilation and panel boot.

## Firmware build measurements

These are application BIN and linked ELF measurements with ESP-IDF 6.1.1 and the Windows repository build wrapper. Both source snapshots were built outside Git, so the embedded Git stamp reads `unknown`. The recorded baseline commit, candidate source digest and individual binary hashes identify the comparison. Each default pair used the same effective sdkconfig, dependency locks and partition geometry. Gzip sizes sum the assets actually referenced by each linked ELF, including the separate Panel86 module where applicable. Internal static data sums the internal DRAM data, BSS and no-init sections. The section sizes do not measure live free heap or boot time.

| Preset | BIN before → after, B | BIN delta, B | Free per OTA slot before → after, B | Linked Web gzip before → after, B | Static internal data before → after, B |
| --- | ---: | ---: | ---: | ---: | ---: |
| `panel4` | 6,422,992 → 6,372,368 | -50,624 | 392,752 → 443,376 | 682,703 → 629,270 | 118,704 → 118,704 |
| `panel86-v1` | 6,606,640 → 6,555,744 | -50,896 | 209,104 → 260,000 | 685,044 → 631,704 | 135,696 → 135,696 |
| `panel86-v3` | 6,583,440 → 6,532,560 | -50,880 | 232,304 → 283,184 | 685,044 → 631,704 | 135,720 → 135,720 |
| `panel10` | 6,771,520 → 6,720,544 | -50,976 | 44,224 → 95,200 | 682,703 → 629,270 | 134,128 → 134,128 |
| `paneljc` | 6,680,992 → 6,630,528 | -50,464 | 134,752 → 185,216 | 682,703 → 629,270 | 122,940 → 122,940 |
| `paneljc-v2` | 6,673,968 → 6,623,376 | -50,592 | 141,776 → 192,368 | 682,703 → 629,270 | 121,740 → 121,740 |
| `tab5` | 6,777,328 → 6,726,736 | -50,592 | 38,416 → 89,008 | 682,703 → 629,270 | 123,488 → 123,488 |
| `panels3` | 4,661,280 → 4,609,600 | -51,680 | 2,154,464 → 2,206,144 | 682,703 → 629,270 | 120,896 → 120,896 |

Additional configurations verify that the same preset can advertise different capabilities. The OTA figure is for each individual application slot.

| Configuration | Effective setting | Changed BIN, B | Each OTA slot free, B |
| --- | --- | ---: | ---: |
| `panel10-ethernet` | `APP_ETHERNET_IP101=y` | 6,767,120 | 48,624 |
| `panel10-sensing-off` | `APP_FEATURE_AMBIENT_CAMERA=n` | 6,531,408 | 284,336 |
| `panel4-remote-off` | `APP_REMOTE_DISPLAY=n` | 6,350,880 | 464,864 |

The first implementation added 4,675 bytes of linked gzip on standard images and 4,768 on Panel86. Its optional Panel10 Ethernet image exceeded the slot by 9,472 bytes. The same Ethernet overlay on the baseline produced 6,817,968 bytes against a 6,815,744-byte slot. The final bundle reuses the keys of matching generated locale dictionaries. Compared to baseline, the common gzip payload now saves 53,433 bytes. All languages are included. No partition was resized.

The offline archive includes a hash for each BIN and ELF, both raw sdkconfig hashes and the generated partition tables. ESP-IDF reordered declarations in some sdkconfig files. The full effective symbol maps, including disabled symbols, matched for each pair.

Candidate production source manifest SHA-256: `b7d1418a737a8638ee1c35c68bc5399c567d94e55bb895535a4f4bb90c0495f1`.

## Network interface protection, 2026-12-12

These checks used the local changes on `dev` at `d36424c2` with ESP-IDF 6.1.1. Both archived builds report `d36424c2-dirty`. Each embedded ELF
digest matched the archived ELF. Each OTA slot holds 6,815,744 bytes.

| Target | Build time | BIN bytes | Free per slot, bytes | BIN SHA-256 |
| --- | --- | ---: | ---: | --- |
| `panel86-v1` | 21:19:05 | 6,605,664 | 210,080 | `6ab23f4f7e161d3c6d8267f41463888cee345d12496073d734ecaed6c4d257d9` |
| `panels3` | 21:14:33 | 4,656,544 | 2,159,200 | `af235dac9feeb153f29762acfddaeb260630a494cb7ceafb17993102ac63d332` |

### Panel86 on COM27

The Waveshare ETH-2RO, P4 revision 1.3, ran the 18:41:38 build from valid `ota_0`. Ethernet and Wi-Fi both had DHCP leases. The panel granted
administrator access in open mode. No account was added. The preflight archived the HTTP exports and matched the USB bridge, eFuse identity
and Ethernet address. The 32 MiB backup used fresh serial reads and blocks checked against the chip before reuse. Whole-flash MD5, disk
readback, 23 live NVS entries, 56 common settings fields, layout, registry and installed font passed verification. The previous application
matched the archived `ad3eef8b` BIN.

Only `ota_0` was written. Its complete readback matched the candidate, 1,184 bytes of erased sector padding and the unchanged 208,896-byte
tail. The slot SHA-256 was `d67f3874a4527c9956d7eb6731bfa7e641bc6ebf510d96186684575914f7c567`. All six other partitions and the expected
whole-flash digest matched before reset. Serial reported offset `0x20000` and ELF prefix `ba388145d`. The API reported 21:19:05, valid
`ota_0`, OTA idle, safe mode off and boot sequence 52 → 53. Both interfaces obtained DHCP leases again.

Chrome loaded the device editor at 1440 × 980 and 390 × 844. English used the device language. For Simplified Chinese only the browser's copy
of the language setting changed. The served script matched the embedded bundle. Subsequent checks reused the verified script with live HTTP
APIs. Both access point policies locked the last enabled uplink in either order. Clearing the draft SSID locked Ethernet. Reset cleared draft
static addresses, selected DHCP and automatic access point mode, and retained the station SSID. All four checks passed the control bounds
checks and sent no writes.

An initial browser probe of an invalid request produced no usable response record. A separate GET showed idle dual DHCP. Two independent API
checks submitted both uplinks disabled, once per access point policy. Both returned HTTP 400 with `no_management_path`. Each readback matched
the original profiles, with no pending trial or active access point.

On boot 53 one settings PUT disabled the Wi-Fi station and temporarily enabled the always-on access point. Ethernet remained on DHCP. A
read-only editor showed the active access point and locked Save and Reset buttons. No confirm or cancel was sent. Measured from the PUT,
polling first saw `rolled_back` with `ESP_ERR_TIMEOUT` at 180.798 s, an inactive access point at 183.072 s and both interfaces DHCP-ready at
185.325 s. Full readback at 191.303 s matched the original network profiles. The Wi-Fi lease changed. The subsequent boot 54 recorded power-on
and the operator confirmed manual intervention. This was separate from the automatic rollback.

The serial log on boot 53 recorded the station disconnect at 608.039 s and reconnect at 792.063 s. It ended after 1,800.022 s. Six HTTP send
warnings included error 104. The log does not identify which HTTP request each warning affected. The remaining switch tests used HTTP and
Chrome on boot 54. A read-only preflight timed out earlier and sent no settings PUT. After verifying the new boot record, firmware, interface
addresses and unchanged profiles, the tests continued.

| Requested state | Save, confirmation and fresh read |
| --- | --- |
| Ethernet only | One settings PUT disabled the station. Confirmation over Ethernet returned HTTP 200. The editor locked Ethernet and allowed enabling Wi-Fi. |
| Both on DHCP | The station rejoined with its saved credentials. Confirmation via Wi-Fi returned HTTP 200. Both switches were editable after reload. |
| Wi-Fi only | Saving and confirming over Wi-Fi returned HTTP 200. Several status GETs timed out. No PUT was retried. Readback at 52.162 s showed Ethernet disabled. The editor locked Wi-Fi. |
| Reset to dual DHCP | Once settings had loaded, the browser reset the profiles and submitted only the Ethernet enablement change to the network fields. Both links were DHCP-ready by the 3.680 s poll after the reply. The browser harness timed out before confirmation. With 37 s still available, a separate check verified the device and both links, then sent one confirm via Ethernet. HTTP 200 returned `confirmed`. A new editor showed both enabled and unlocked. |

The final API check reported boot 54, valid `ota_0`, idle OTA, no retained crash and an inactive automatic access point. The original DHCP
profiles, SSID and stored-password indicator matched. The only settings differences were the lease, RSSI, local time and trial status or
reconnect information. The layout (zero configured pages), empty KNX registry, account and access state, theme, cameras, voice options,
pairing, font and board I/O matched the original exports. Both relays remained off and RS485 stayed at 115200. No local chart history existed
for a sample comparison.

### Guition on COM28

Windows assigned the Guition ESP32-S3-4848S040 to COM28 instead of the previously used COM26. The operator confirmed the port change. The
browser address, USB bridge, chip revision 0.2 and eFuse MAC identified the same panel. The previous `936d7e32-dirty` build at 06:12:19 ran
from valid `ota_1` on boot 179. An anonymous layout request returned HTTP 401. Administrator login and verification of 14 exported files
succeeded. The old settings did not expose separate IPv4 or access point profiles. The KNX registry was empty and had no initial sync
selection.

The 16 MiB backup combined 786,432 fresh serial bytes with previously archived blocks verified against device digests. The full-chip digest,
disk readback, partition table, OTA selection and original `37078d7d` application matched. The data check verified 90 NVS entries, 53
overlapping settings fields, the saved layout and empty registry. There were five pages, 13 widgets, no graph widgets, no local graph history
and no retained crash reports.

Only the current `ota_1` application was replaced. The 6,815,744-byte readback matched the new BIN and 2,159,200 original tail bytes,
including the last written sector's 608 trailing bytes. The slot SHA-256 was
`dabf632e77e230d6a12d2e7f4318d75ff2172c5cd72b5508ff0138caf519ae31`. All six other partition digests and the expected full-chip digest matched
before reset. The 171.213 s serial capture showed `0x6a0000`, ELF prefix `4c10c4195`, a station DHCP lease and a valid running image. The API
reported 21:14:33, valid `ota_1`, idle OTA and safe mode off. Boot 180 remained current.

Chrome used the verified device script and live APIs at 1440 × 980 and 390 × 844. Language overrides stayed in the browser.
All four English and Simplified Chinese sessions passed with zero writes and controls within their groups.

- Wi-Fi stayed checked and locked with a single-interface explanation under both AP policies. Ethernet was unsupported and hidden.
- SSID, addressing, mask, gateway, DNS and AP options remained editable. The test restored the SSID before Reset, which retained it and selected DHCP.

Two authenticated API attempts to disable Wi-Fi (one per AP policy) returned HTTP 400, `no_management_path` at `wifi.ipv4.enabled`.
Both readbacks showed the original profile, idle trial and inactive automatic AP.

The layout, KNX registry, user list, login policy, camera settings, license, languages and themes matched the original exports. Only time and
signal strength changed among pre-existing settings fields. The new API added network status and profile fields. The station stayed connected
on DHCP. The board does not support the voice assistant, so no cloud pairing test applied. The tests did not apply a static address to either
board or start the Guition hotspot.

### Offline Guition editor check

In a separate loopback check the HTML, script and CSS matched the compressed entries in the `af235dac` BIN. Chrome used synthetic Guition
responses. English and Simplified Chinese at 1440 × 980 and 390 × 844 kept Wi-Fi locked for both access point policies and hid Ethernet.
Editing the draft SSID and static IP fields, then resetting to DHCP, issued no writes.

### Reset timing, offline reproduction

The first Wi-Fi-only browser check on COM27 did not see both switches checked immediately after Reset. It sent no write. A repeat after
settings loaded retained the draft through the 2.2 s check. The first trace alone does not establish the response order.

Chrome reopened Network with a synthetic Wi-Fi-only Panel86 profile. Reset selected both uplinks and showed `network.reset_pending`.
Releasing the tab's settings GET 400 ms later undid both changes. Releasing it before the click kept them. Neither case wrote settings.
The old `loadSettings()` render replaced the form and dirty baseline. Its status poll counter did not track edits.

### Network draft revision, offline checks (2026-12-13)

The editor tracks edits, Reset and saves separately from polls. It checks for newer edits after version, settings and language loads
and before refreshing confirmed profiles. The form can already be clean when an older response arrives after Save.
Both loopback cases kept the selected uplinks and pending hint with zero writes. Node covered rapid credential edits, the last uplink
lock, immediate Save, confirmation and reload. Reset requested a generated AP password without replacing station credentials.
A late confirmation refresh preserved the hint even at saved defaults.

The offline browser matrix passed 16 cases across Guition, Panel86 and two Panel10 configurations in English and Simplified Chinese at desktop
and mobile widths. The simulated network service passed all 10 checks. These tests used synthetic profiles and did not change either panel.

In a Panel86 loopback run, Chrome reopened a Wi-Fi-only profile and saved 45 ms after Reset. The previous GET arrived 400 ms into the trial.
One profile PUT omitted station credentials. One confirmation PUT followed. Reload retained both uplinks, the SSID and automatic hotspot mode.
The host trial, 17 network validation tests and 799 Web tests passed, including two KNX cases run separately.

Windows ESP-IDF 6.1.1 built the following working tree images from `d36424c2-dirty`. Each OTA slot holds 6,815,744 bytes. All three contain
`app.2c1ac68b0ee4b812.js`. The 06:47:57 Panel86 build remained offline.

| Target | Build time | BIN bytes | Free per slot | BIN SHA-256 |
| --- | --- | ---: | ---: | --- |
| Panel86 v1 | 06:47:57 | 6,605,936 | 209,808 | `eb3d251d9d311c1864995eab037d07a8a917de03cb217059ce54e352f327329e` |
| Guition S3 | 06:49:44 | 4,656,832 | 2,158,912 | `06f1cafbb1a14cfc265f301baeba34151afa283e542b48f1a223e7018cd63dd6` |
| Panel86 v1, COM27 | 07:14:13 | 6,605,936 | 209,808 | `6c31e611a5727896e3f7deffbf7a52ca5c2604949c9f59a008e2e59857b8ca9e` |

### Guition COM28, 2026-12-13

On the Guition, the verified 16 MiB backup preceded a single write to `ota_1` at `0x6a0000`. Two serial read interruptions required smaller
blocks and a lower baud rate. All 104 blocks matched (slot SHA-256 `8b85d32345f52285d065011b65b5546ffec162648eb118c048535fad412514e0`). All
six other partitions and the full expected Flash digest matched before boot. The 120.010 s log showed one boot from that slot, ELF
`c09ef0b49`, 13 widgets and valid OTA. The API stamp was 06:49:44. The incremental IDF descriptor still showed Dec 12, 21:09:56. The owner
confirmed normal startup, display and touch navigation.

Chrome reused the verified device script and held the real settings GET until 400 ms after Reset. The saved-defaults hint survived. Reset
preserved a draft SSID. Reload restored the saved SSID. Wi-Fi stayed locked on and Ethernet hidden. No settings writes occurred. Five pages,
login protection and the empty KNX registry matched. Only clock and signal readings changed in settings. No graph history samples existed. The
immediate Save and confirmation used the offline simulator only.

### Panel86 v1.3 COM27, 2026-12-13

The 32 MiB backup retained the previous `6ab23f4f` application. Only `ota_0` at `0x20000` changed. All 104 blocks of 65,536 bytes
matched, including sector padding and the original tail. Slot SHA-256 was `752a00797fccf2271fb71569fa81acb2cdd69c7a4d39b16b78e2dfc0361fc0b0`.
All six other partition digests and the expected whole-chip digest matched before reset.

The 120.164 s serial capture showed a single boot from that offset, ELF prefix `a6573c392`, JD9365DA selection, IP101 link up and both DHCP
leases. There was no panic or MAC type 0 error. The IDF compile time was 07:14:12. The API reported 07:14:13, valid `ota_0`, idle OTA and safe
mode off. Boot 55 advanced to 56 and stayed there. There was no rollback.

Ethernet was preferred at 100 Mbit/s full duplex (address ending in .143). Wi-Fi was DHCP-ready on .146. The owner confirmed normal startup,
the flip clock, the Ethernet address and touch operation on the physical panel.

Chrome released the real settings GET 400 ms after Reset. Both DHCP switches, SSID, automatic AP policy and `network.reset_default`
survived. Either switch locked when the other was unchecked under both AP policies. The panel editor attempted zero non-GET requests.
Both December 13 checks were draft-only. The live handoffs and device-side timeout were measured on the December 12 Panel86 build.

The layout and empty KNX registry matched byte for byte. There were no pages or local graph samples. Only signal readings and local time
changed in settings. Open access, pairing, voice options, installed font and board I/O matched the original exports.

### Host handoff regression, offline

The host fixture reads the candidate and retained profiles for each handoff, including the SSID check. A simulated always-on AP alone could
not confirm removal of the station while Ethernet lacked a lease. Ethernet became eligible after receiving an address. Without confirmation,
the original dual DHCP configuration returned at the simulated 180 s deadline.

## Reproduction

Run `node --test tests/webui/*.test.mjs`, `python tools/check_web.py`, and `python -m unittest discover -s tests/tools -p test_editor_local.py`. Use `python tools/editor_local.py --variant panels3` or `--variant panel10` to repeat the camera workflow in a local browser. The native capability and camera store tests run in `tools/test_host.sh`.

To repeat the size comparison on Windows, activate ESP-IDF 6.1.1 and run `./scripts/build.ps1 <variant> reconfigure build` on both snapshots with the same dependency locks. Build each optional configuration in a fresh build directory so an existing sdkconfig does not mask its defaults. The [build guide](build.md#panel10-ethernet) supplies the LCD-X Ethernet overlay. For the other two comparisons, supply a single-line defaults file through `EXTRA_DEFAULTS` with `CONFIG_APP_FEATURE_AMBIENT_CAMERA=n` on Panel10 or `CONFIG_APP_REMOTE_DISPLAY=n` on Panel4. Compare application BIN length against each OTA slot in the generated partition table.

For hardware qualification, compare the reported manifest with the exact running image, repeat the brightness and external camera save/reload tests, and check runtime memory under normal editor polling. Real camera frames, audio, relay contacts, RS485, network failover and timing remain outside these offline observations.
