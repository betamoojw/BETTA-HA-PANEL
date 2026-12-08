<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Hardware-aware editor validation

The comparison uses the Windows checkout of `dev_new` at `e2d8a959` and the local capability changes. All browser sessions used loopback and synthetic device responses. See the [capability contract and default board profiles](hardware-capabilities.md) for the build selectors and the distinction between support and current availability.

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
