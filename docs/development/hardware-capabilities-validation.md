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

## Reproduction

Run `node --test tests/webui/*.test.mjs`, `python tools/check_web.py`, and `python -m unittest discover -s tests/tools -p test_editor_local.py`. Use `python tools/editor_local.py --variant panels3` or `--variant panel10` to repeat the camera workflow in a local browser. The native capability and camera store tests run in `tools/test_host.sh`.

To repeat the size comparison on Windows, activate ESP-IDF 6.1.1 and run `./scripts/build.ps1 <variant> reconfigure build` on both snapshots with the same dependency locks. Build each optional configuration in a fresh build directory so an existing sdkconfig does not mask its defaults. The [build guide](build.md#panel10-ethernet) supplies the LCD-X Ethernet overlay. For the other two comparisons, supply a single-line defaults file through `EXTRA_DEFAULTS` with `CONFIG_APP_FEATURE_AMBIENT_CAMERA=n` on Panel10 or `CONFIG_APP_REMOTE_DISPLAY=n` on Panel4. Compare application BIN length against each OTA slot in the generated partition table.

For hardware qualification, compare the reported manifest with the exact running image, repeat the brightness and external camera save/reload tests, and check runtime memory under normal editor polling. Real camera frames, audio, relay contacts, RS485, network failover and timing remain outside these offline observations.
