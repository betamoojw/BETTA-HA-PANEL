<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel86 Ethernet startup prompt validation

On a wired [Waveshare ETH-2RO](../hardware/panel86.md#wired-network) (ESP32-P4 v1.3) without
saved Wi-Fi credentials, the LCD must name Ethernet in the selected language during startup.
No Wi-Fi initialization line should appear before the dashboard or flip clock.

## Previous COM27 boot

The old `b8f52762-dirty` BIN `f0ebc098` selected the Wi-Fi prompt before starting IP101.
UART recorded link-up at 10.530 s, an IPv4 lease at 11.542 s and a warning at 11.553 s
that missing Wi-Fi credentials would start a setup AP. No successful AP start appeared.
These times describe the old boot's UART events. LCD text timing was unmeasured.

## Repair image

Windows ESP-IDF 6.1.1 built `panel86-v1` from a working tree based on `b8f52762` on 2026-12-07.
Build times were 22:41:21 (descriptor) and 22:41:22 (API). The 6,605,744-byte BIN left
210,000 bytes in each 6,815,744-byte OTA slot.

| Artifact | SHA-256 |
| --- | --- |
| Application BIN | `7643e16f77dd36455f97d639d57a0bbce5b7a8b3a55bc0009f146d0a5792e2ff` |
| Matching ELF | `2e112caae174fc97271a1b9d7236b2e7f42484984271a61bc8780212725114aa` |

## COM27 preflight

COM27 USB identity and wired MAC matched the P4 v1.3 record. The API reported v0.9.2,
`b8f52762-dirty`, build time 21:50:19, boot count 22 and valid `ota_0`.

- English LCD, active Ethernet link and IPv4 lease, empty Wi-Fi SSID and password, station and setup AP inactive.
- No retained crashes or layout pages. KNX enabled with zero objects and no `initial_sync` or startup reads.
- All 17 HTTP backups passed readback. Offline checks covered seven partitions and compared 60 saved
  settings fields with the HTTP export. Theme and installed Chinese font checks passed.
- The data partition had no local graph-history files for sample comparisons.

The backup combined 131,072 bytes read over serial with earlier blocks verified against the device.
It matched the device's whole-Flash digest.

| Pre-write backup | SHA-256 |
| --- | --- |
| Flash (32 MiB) | `aa8c23f7a0538ea5cb4e994a4583f08630c46b59382a0b7b371b6a9bf5328e15` |
| `ota_0` | `204b27eca45624f79351d2b453cbb84084b8f1d545b603ed0c0a82ecb44cc016` |

## Application write and readback

Only `ota_0` at `0x20000` was written. Before reset, all 6,815,744 bytes read back matched the expected
slot, including the repair BIN. Slot SHA-256 was `f7df96cdd8d81316f72f6ffb28cec6b543f389cd6e2c1c3965bdc2beddc182c3`.
The whole-Flash digest and all six other partition digests matched expectations.

## Physical observation

The observer saw the colour BETTA OS logo, **Initializing Ethernet** in English and the flip clock.
**Initializing Wi-Fi** never appeared. Tapping the network icon showed **Ethernet** and the same
IPv4 address as the wired API. Closing the card returned to the clock.

## Repair boot serial evidence

UART times start at the reset marker. The observer confirmed the LCD text separately.

| Seconds | UART event |
| ---: | --- |
| 1.337 | Bootloader loaded the app at `0x20000` (`ota_0`). |
| 2.880 | Application logged the matching ELF SHA-256 prefix `2e112caae`. |
| 8.878 | UI reported that the boot splash was shown. |
| 10.531 | IP101 link came up and DHCP was pending. |
| 11.543 | Ethernet received its IPv4 lease. |
| 16.033 | UI reported that the boot splash was hidden. |

Across 130.108 s, UART showed no Wi-Fi station start, setup-AP start or failure, or stale AP warning.
HTTP diagnostics confirmed Ethernet connected with station and AP inactive. The only MAC-type query
error occurred at 70.869 s. The previous app had also logged this error. The network card and wired
API still worked.

## Runtime and data checks

The API reported v0.9.2, `b8f52762-dirty`, build time 22:41:22, valid running `ota_0` and boot count
23 (previously 22). Bootloader partition and ELF agreed. Checks found no rollback or retained crash report.

HTTP captures matched byte for byte for layout, KNX registry, board I/O, authentication session,
users, assistant, Chinese font, cameras and theme. Settings differed only in `time.local_time`
and KNX status only in the per-boot `instance`.

## Offline regression evidence

All nine Panel86 host tests passed. Boot coverage crossed nine combinations of network capabilities,
wired lease, saved credentials and station result. Wired-only selection changed from `boot.initializing_wifi`
to `boot.initializing_ethernet` with no station call. Without a wired address, the Wi-Fi prompt
preceded the saved station attempt. Tests included a wired lease arriving during that attempt.

Both interface labels passed the LVGL first-frame test with one display-lock acquisition. The
720 × 720 SDL fixture showed the Ethernet line without clipping in all seven languages.
Hardware Wi-Fi fallback and the v3.x board remain outside this wired v1.3 trial.

## COM27 flip clock and Ethernet popup on 68644c0f

On 2026-12-09 the same wired P4 v1.3 panel ran `panel86-v1` from clean
`dev_new` commit `68644c0f`. The Windows ESP-IDF v6.1.1 build produced a
6,556,080-byte application, leaving 259,664 bytes in each 6,815,744-byte OTA slot.

**Readback and boot.** The 32 MiB backup matched the device digest. Only app sectors in `ota_0`
at `0x20000` were written. Before reset, all 6,815,744 bytes read back matched the BIN, erased sector
padding and retained slot tail. The whole-Flash digest matched the reconstruction. All six other
partition digests matched the backup.

| Verified artifact | SHA-256 |
| --- | --- |
| Application BIN | `9e7de48dfa898dc41a40a08686fa4bedda60e1d26e6f085757e28ab62119c5b0` |
| Full `ota_0` readback | `783f47817e733927cef006283f0153f8aa84d682d66baa6ad2639f20cff01b47` |

UART recorded one load at `0x20000` and the matching ELF prefix `e1c61f139` in 130.156 s.
Both post-boot API checks showed v0.9.2, `68644c0f`, build time `19:31:56`, running `ota_0`,
image `valid` and updater `idle`. Boot count rose from 25 to 26 and stayed at 26 through the final check.
No rollback was observed.

**Ethernet and display log.** Three LCD identification rounds selected JD9365DA. IP101 linked
at 12.908 s and DHCP assigned `192.168.71.143` at 13.921 s. The only error was `system_api`
reporting `0 mac type is incorrect (not found)` at 24.081 s, also logged on `7643e16f` at 70.869 s.
The wired editor remained reachable. See the [offline investigation](#offline-attribution-of-the-type-0-mac-error).

**Physical LCD and touch.** The operator saw the flip clock advance, tapped the top-bar Ethernet icon
and read **Ethernet** and `192.168.71.143`, matching the lease. Tapping **×** returned to the clock
with the wired icon still visible. Observation began at the clock. Only UART recorded the splash handoff.

**Data retention.** Pre-write, post-boot and final exports matched byte for byte for layout, KNX registry,
camera configuration, theme, login and user state, assistant pairing and installed Chinese font status.
Only `time.local_time` in settings and the per-boot `instance` in KNX status changed. Board I/O still
reported both relays off and RS485 at 115200 baud. There were no saved pages, widgets, KNX objects
or local graph-history files for sample comparisons.

## Offline attribution of the type 0 MAC error

**Archived hardware evidence.** Both collectors saved the OTA response, issued `GET /api/settings`,
then fetched the layout. Both settings responses showed an empty room, `device.id = panel-0000`,
an Ethernet lease and no configured Wi-Fi or MQTT. Host file times relative to the serial reset
marker bound the settings request and local save.

| Application BIN | OTA response saved | UART error | Settings response saved |
| --- | ---: | ---: | ---: |
| `9e7de48d` (source `68644c0f`) | 24.058 s | 24.081 s | 24.212 s |
| `7643e16f` | 70.829 s | 70.869 s | 71.121 s |

The `68644c0f` RAM log repeated the error during final settings collection after the 130.156 s
UART window. Neither serial capture identifies the task or return address.

**Source and ELF evidence.** ESP-IDF 6.1.1 `esp_hw_support/mac_addr.c:get_idx` logs the requested
MAC type for missing table entries. Type 0 is `ESP_MAC_WIFI_STA`. The P4 table has Ethernet and
base MACs. Its station entry requires native Wi-Fi, but the C6 owns the radio here.
`esp_read_mac` therefore returns `ESP_ERR_NOT_SUPPORTED`.

Both archived ELF hashes match the app descriptors. The settings handler calls
`device_identity_effective_id` at `0x4802bf04` on `68644c0f` and `0x4802be82` on the older BIN.
With an empty room, both try the station driver, then call `esp_read_mac` with type 0 at `0x480288a8`.
This explains the device ID. Attributing individual UART errors relies on request timing.

MQTT startup shared the fallback but was disabled in both runs. The assistant uses `ESP_MAC_BASE`
and the Ethernet popup reads the active interface MAC. Ethernet DHCP and the editor kept working.

**Host reproduction and fix.** With simulated SDK calls and the station stopped, each original
settings lookup made one unsupported type-0 read and returned `panel-0000`. A separate MQTT test
reproduced this ID and an empty discovery MAC. Both callers now share a lookup that preserves room
IDs and established station identity across route changes. Wired-only IP101 uses the Ethernet MAC
without contacting the C6. Native Wi-Fi keeps its eFuse fallback. Invalid or unavailable addresses
still yield the placeholder and no MQTT discovery MAC.

All 10 Panel86 host tests and both network CTests (`net_mgr`, `xiaozhi_mcp_network`) passed with
simulated inputs. Identity coverage included wired DHCP with the radio stopped, Wi-Fi fallback,
cable recovery, setup AP, failed or busy radio reads, invalid addresses and native Wi-Fi.

**Local Windows build.** The `panel86-v1` image carries source stamp `75451cc3-dirty`.
It used ESP-IDF 6.1.1 and the same effective sdkconfig, dependency lock and partition
table as the archived `68644c0f` build. The BIN is 6,556,336 bytes, up 256 from
6,556,080. Each 6,815,744-byte OTA slot has 259,408 bytes free, down from 259,664.
The full BIN SHA-256 is `fe7e24e32d03ebb7a871865bde913451f7a2f473501a69dfc65dd698bebc1284`.
The embedded ELF digest matched the locally archived ELF.

The [single-request COM27 check](#com27-wired-mac-identity-on-fe7e24e3) exercised this build on wired hardware.

## COM27 wired MAC identity on fe7e24e3

On 2026-12-09 the P4 v1.3 ETH-2RO at `192.168.71.143` had no Wi-Fi credentials or room name. `68644c0f` returned `panel-0000`.
The 32 MiB backup matched the device digest. The layout, KNX registry and 53 saved settings fields matched their HTTP exports.
All 20 written NVS entries passed CRC checks.

Only `ota_0` was written. The 6,815,744-byte readback matched, with SHA-256 `844666be5f1efd2fc79904b54f00dc36702db91dfb2eb7389e6df8a89604b246`.
The application matched the `fe7e24e3` BIN. The other six partition digests and the whole-Flash reconstruction matched before reset.
UART loaded `0x20000` and reported the matching ELF prefix `700cc3229`. The API reported v0.9.2, `75451cc3-dirty`, `ota_0` and `valid`.
The source stamp and ELF distinguished the builds, which both reported `19:31:56`.

**Request order.** The host monotonic clock started at the serial reset marker. IP101 linked at 10.516 s,
DHCP supplied the address at 11.528 s and HTTP started at 15.547 s. The collector sent each GET once,
waited 10 s after each response and reused the captured bodies for the final comparisons.

| GET | Request to response | HTTP | Result |
| --- | --- | ---: | --- |
| `/api/ota/status` | 21.618–21.717 s | 200 | Running `ota_0`, updater `idle` |
| `/api/settings` | 31.719–31.760 s | 200 | Empty room, `device.id = panel-64A9` |

The Ethernet driver log and host ARP entry agreed on the MAC ending in `64:A9`. UART recorded zero type-0 errors across 130.253 s,
including both request windows. The RAM log also contained zero. Wi-Fi STA and setup AP remained inactive. The editor bundle matched the build.
After capture, the editor still returned HTTP 200, the image was valid and the boot count held at 27 (26 before flashing).

**Data retention.** Layout, KNX registry, theme, camera, authentication, assistant, font and board I/O exports matched byte for byte.
Only `device.id` and `time.local_time` changed in settings. KNX acquired a new runtime `instance`. The layout and registry were empty.
The backup contained no graph-history samples. Wi-Fi fallback and MQTT discovery retain the host coverage above.

## COM27 dual-interface MAC identity on c8061eb4

On 2026-12-09 the same P4 v1.3 had an empty room name and a saved, connected Wi-Fi station.
Ethernet was the active route. The owner kept both interfaces online for this test.
The preceding `fe7e24e3` firmware already returned `panel-BF6C` with both interfaces online.
In its [earlier wired-only run](#com27-wired-mac-identity-on-fe7e24e3), the same firmware returned `panel-64A9` with Wi-Fi inactive.

**Build and readback.** A clean checkout of `c8061eb4bac41d4c647d84bf228ef32f4ab0f2cc` used ESP-IDF 6.1.1.
The effective sdkconfig, dependency lock and partition table matched the preceding build.
The first local build omitted the separately distributed C6 image and stayed on the host.
The flashed build included the verified C6 3.1.0 image. Its BIN was 6,556,512 bytes, leaving 259,232 bytes per OTA slot,
with SHA-256 `67baa018fe416c8bbe1265ebf3e9ba0e3a24ebd40a32c77abe94ec2778bcd6ab`.
The 32 MiB backup matched the device digest. The saved layout, KNX registry and 53 stored settings fields matched the HTTP exports.
All 23 written NVS entries passed CRC checks.

Only `ota_0` was written. The complete 6,815,744-byte slot matched the expected bytes,
with SHA-256 `824935fffbbf8d3eceb84ad3eb337a456f243cec82975c602844a5ce9e3a4358`.
The six other partition digests and whole-Flash reconstruction matched before reset.
UART recorded one app load from `0x20000` and the matching ELF prefix `3b77f75bc`.
`/api/version` reported v0.9.2, source `c8061eb4`, build time `22:01:37` and image state `valid`.
The final check at 161.958 s found the same source and valid state, boot count 31 (30 before flashing), and editor HTTP 200.
No rollback was observed.

**Request order and identity.** Times below use the host monotonic clock from reset.
Ethernet acquired `192.168.71.143` at 11.530 s. The station acquired `192.168.71.135` at 17.361 s.
After reset, the test client sent one GET to each endpoint through Ethernet. It waited 10 s after the OTA response before requesting settings.
The final comparison reused the two captured response bodies. Their SHA-256 digests matched the request log.

| GET | Request to response | HTTP | Observed result |
| --- | --- | ---: | --- |
| `/api/ota/status` | 23.445–23.605 s | 200 | Running `ota_0`, updater `idle` |
| `/api/settings` | 33.606–33.673 s | 200 | Empty room, `device.id = panel-BF6C` |

Windows ARP lookups of the two DHCP addresses confirmed the station MAC suffix `BF:6C` and Ethernet suffix `64:A9` before and after flashing.
The ID retained the station suffix while the editor used Ethernet. UART recorded zero type-0 MAC errors over 140.040 s,
and the panel RAM log also contained zero. The ESP-Hosted host and coprocessor both reported 3.1.0.

**Data retention.** Layout, KNX registry, theme, cameras, users, login state, board I/O, assistant and font exports matched byte for byte.
Only local time and Wi-Fi signal strength differed in the settings responses. KNX was running with zero objects before and after reboot.
Its runtime instance changed and its routing epoch restarted at 1 (previously 3). The backup contained no local graph-history samples.
Cable failover and MQTT discovery were outside this run.
