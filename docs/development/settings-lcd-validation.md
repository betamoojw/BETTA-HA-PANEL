<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Settings and LCD dialog validation

Measurements on 2026-12-13 against `81be2d4` on `dev`. Panel10 ran both the reviewed image and the [popup fix](#com24-popup-retest).
The [final offline review](#final-offline-review) used `09de563` with the pending UI changes.

## What changed

- [Network](../editor.md#network-settings) keeps the current address and state visible. Link and addressing fields sit in Details.
  Scan failures, recovery steps and active trials stay visible when needed.
- [Home Assistant](../home-assistant.md) and [MQTT](../notifications.md#connect-mqtt) each show one status. Collapsing fields
  preserves values. Address errors open the relevant field. **Change** replaces stored credentials.
- [KNXnet/IP](../knx.md) limits operations to the saved object's permissions. Switching objects clears the write value and cached
  result. The LCD pairs multicast address and UDP port.
- [AI Assistant](../xiaozhi-ai.md#conversation) shows state once, keeping manual talk, wake guidance, recovery and countdown. Hidden
  hints take no LCD space.

## Reproduced and corrected

- Five cases failed on the staged UI. Reopening Settings, changing language and late reads could overwrite edits. Invalid URLs could
  stay hidden. After a successful save, the MQTT password could remain in the input alongside an unsaved status.
- Automatic reads now check for edits before applying replies and again after translations load. Language changes relabel in place.
  Confirmation clears only submitted service credentials, keeping newer changes. Rollback preserves drafts.
- Confirming an Ethernet-only trial also restored the previous SSID in a hidden field. Disabled Wi-Fi drafts now survive refresh and
  tab changes locally. The editor submits them only after Wi-Fi is re-enabled and saved. Explicit reload still discards edits after
  confirmation.

## Offline evidence

| Check | Coverage and outcome |
| --- | --- |
| Web tests | 811 passed, 0 skipped, including the native KNX fixture. The 46 network and HA cases include seven new draft, validation and save tests. |
| Local browser | Chrome at 390 × 844 and 1440 × 1000. Both themes passed 132 service views and 28 network detail views, including all seven languages. Tested control bounds, disclosure, scan error and retry. |
| Network editor | 16 English and Simplified Chinese runs across desktop and mobile for Guition, ETH-2RO and Panel10 with and without Ethernet. The browser used local synthetic data. |
| Reused host results | 12 Panel86, 17 network validation and 10 local editor cases passed. The API and network worker have no changes in this review. |
| Reused LCD results | 17 passing SDL cases on 480 × 480, 720 × 720 and two 1280 × 800 profiles. Covered popup transitions, settings with fixed and real time, voice lifecycle and the small-screen KNX controls. |

Browser runs covered English, German, Spanish, French, Polish, Simplified and Traditional Chinese. Two extra desktop/mobile checks
verified focus on invalid URLs in reopened sections. A host change without a new credential sent no PUT. Success cleared only the
submitted secret and the next save omitted it. Coverage included last-uplink and empty-SSID guards, automatic and always-on hotspot
policies, the 180-second deadline, failed cancellation replies, restricted accounts and read-only KNX objects.

SDL checked wrapping, themes, reconnect and close. Panel4 covers Panel86 geometry at 720 × 720. Shared voice layout doesn't prove
Guition voice support. Touch accuracy, physical contrast and network recovery time require hardware.

## Firmware comparison

Windows ESP-IDF 6.1.1 ran `scripts/build.ps1 <variant> reconfigure build` serially in a detached checkout, clean (`81be2d48`) then
with 49 reviewed source, tool and test files (`81be2d48-dirty`). Offline builds used the component cache and pinned Panel10 metadata.
Per pair, effective sdkconfig, board lock and binary partition table matched byte for byte.

Panel10 initially reordered H.264 and LZ4 sections despite all 2,781 settings matching. Rebuilding the clean baseline in the same
order reproduced 6,769,776 bytes. The table uses this second baseline and hash.

All sizes are bytes. Free space in either slot equals 6,815,744 minus BIN size. Web totals count gzip payloads from ELF symbols
verified against embedded bytes, excluding stale hashed files. Each target saved 4,585 bytes overall. JavaScript shrank by 4,627 bytes
and HTML by 305 while CSS grew by 347. BIN changes also reflect LCD code, translations, linking and alignment.

| Variant | Baseline BIN | Reviewed BIN | BIN change | Baseline free per slot | Reviewed free per slot | Web before | Web after | Web change |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `panel86-v1` | 6,605,872 | 6,599,296 | -6,576 | 209,872 | 216,448 | 657,344 | 652,759 | -4,585 |
| `panel10` | 6,769,776 | 6,763,216 | -6,560 | 45,968 | 52,528 | 654,895 | 650,310 | -4,585 |
| `panels3` | 4,656,752 | 4,649,568 | -7,184 | 2,158,992 | 2,166,176 | 654,895 | 650,310 | -4,585 |

| Variant | Image | SHA-256 of application BIN |
| --- | --- | --- |
| `panel86-v1` | Baseline | `7e279e5d3bb51ec2d0cf8eaadfb56700c9541c4d6e19b2d6f7c7ff4dc4c1b225` |
| `panel86-v1` | Reviewed | `0d00d0055d93069fcc013b1c6d2001931b42a5791900fba05bfa42702329b118` |
| `panel10` | Baseline | `0bb4ce112a39495f6af592e41afb21dda9018ed581f86c95417aef0e4e3d0860` |
| `panel10` | Reviewed | `353c44e3fdb33d9fedcaeaba4338d8c7794fdfa53e3fe0b7b09f3cd1ce479f9e` |
| `panels3` | Baseline | `4989c39fe62547522dd4cae3af0b8b657ce730e4679d86226204c97a6cbcffa5` |
| `panels3` | Reviewed | `af4dcabd893531ec2157c59c74ee25b54a61ad08a0e2edab088cd977d5e9a6e6` |

## COM27 hardware check on 2026-12-13

COM27 USB, chip revision, eFuse MAC and both interfaces matched the ETH-2RO v1.3. The panel ran valid `6c31e611` on `ota_0` with dual
DHCP. Before disconnection the owner confirmed both panel and host links were isolated from real KNX networks.

### Backup and image identity

- **Backup.** Two read-only sets of 18 HTTP exports agreed on layout, registry and settings. Device digests verified reused blocks.
  Serial supplied 655,360 changed bytes. Device MD5 and disk reread SHA-256 verified all 32 MiB. Independent parsing checked 23 NVS
  entries, 56 shared fields, layout, registry and installed 10,178,080-byte font. No crash reports.
- **Readback.** Only `ota_0` at `0x20000` received `0d00d005`. All 6,815,744 bytes matched, including padding and unchanged tail. Slot
  SHA-256 was `8355a9791a9697722ba6294f0c7157f21a1e67ba7b7c46eb54f8a62427a66e60`. The other six partition digests and expected full
  flash digest matched before reset.
- **Boot.** Serial showed a valid image at `0x20000`, ELF prefix `c38013324`, three LCD samples, JD9365DA and IP101. The first HTTP
  check expected ESP-IDF descriptor time `09:20:06`. BIN and slot also held `app_build_stamp` `10:04:55`, matching HTTP. Running
  `81be2d48-dirty`, `ota_0`, C6 3.1.0, no safe mode. Served JavaScript matched the archive.

### Network checks

In the panel's English editor, desktop and mobile locked the last uplink under both draft hotspot policies and locked Ethernet for
empty SSID. Reset kept Wi-Fi credentials and restored DHCP. The Reset indicator survived a real settings response held until 400 ms
after Reset. These draft checks sent no PUT.

Both live trials temporarily disabled Wi-Fi with Ethernet on DHCP. Times start when the host intercepts the outgoing PUT. Polls give
upper bounds for state visibility.

| Trial | HTTP and browser | Device state |
| --- | --- | --- |
| No confirmation | Initial HTTP 200 with a 180 s deadline. The local test runner exited before cancellation due to a missing polling helper. A new read-only window saw Save and Reset locked and reported the timeout at 181.307 s. | Last pending sample at 179.304 s. First `rolled_back` with `ESP_ERR_TIMEOUT` at 180.368 s. Both DHCP leases ready at 184.602 s. |
| Manual rollback | After correcting the host helper, one trial PUT and one cancel PUT. The cancel returned HTTP 200 at 57 ms and `rolling_back` was parsed at 61 ms. | First `rolled_back` with `ESP_OK` at 1.089 s after cancel. Both DHCP leases ready at 4.899 s. |

The owner unplugged and reconnected Ethernet with the popup open and saw no stale fields or overlap. Over Wi-Fi, HTTP showed the wired
IP clear, DHCP pending and Ethernet primary again. LVGL showed Wi-Fi `192.168.71.146` with channel and signal, then Ethernet
`192.168.71.143` with IP101 and 100 Mbit/s full duplex. Serial placed link loss, link up and wired readiness at 406.665 s, 428.660 s
and 429.683 s after reset.

Unplugging coincided with one receive error 113. Cancellation had no send error 113. After a multicast leave warning (`errno=125`),
KNX rejoined on fallback and return. Routing ran after each switch as epoch advanced from 1 to 2 to 3.

### KNX and LCD

- On Ocean the owner and LVGL capture confirmed the KNX dialog showed routing status, panel address `15.15.199`, `knx_ip`,
  `224.0.23.12:3671`, routing, interface label and NAT off. The owner confirmed that disabling KNX closed the popup, hid K and moved
  the adjacent icon into the gap. Re-enabling restored K. Both PUTs returned HTTP 200 and kept the unsaved JSON draft.
- A draft in an empty registry cannot exercise saved-object controls. Temporarily saving one read-only DPT-5.001 object without an
  initial read exposed Read and hid Write. No command endpoint or actuator was used. GET verified immediate restoration of the empty
  registry. Routing returned to `running` with zero sent, received or rejected telegrams.
- The owner confirmed startup, the initial wired dialog and Dark Ethernet, KNX and assistant dialogs. The runner stalled on the Dark
  browser response. Serial and GET confirmed `dark_v2` before closing the window. Light and Ocean checks bounded that wait and
  verified HTTP 200 and theme via GET. No duplicate requests.
- **Manual.** Dark showed legible Chinese and played the reply. The owner closed with ×. Both manual sessions had
  `dialog_voice_opened=false` and zero wake hits. On Light the owner confirmed clear network, KNX and voice dialogs, Chinese, playback
  and countdown. LVGL showed both sides in Chinese, the 2 s prompt and Hold to talk. The panel reported a 30 s timeout and ended the
  second session with `silence`.
- **Hands-free from clock.** Serial logged local wake word 0 at 1,009.012 s. Hits rose from 0 to 1. Session three had
  `dialog_voice_opened=true`, reached `speaking_listening` and ended with `silence`. The owner confirmed normal voice and automatic
  return. Polls captured the last five seconds of both quiet exits. LVGL at 3 s showed the speak-to-continue hint without a manual
  button. Captures are supporting evidence only.

### Restoration and limits

- Serial over 1,137.104 s showed one boot, no panic, error-level line or type-0 MAC diagnostic. Three HTTP receive warnings 104
  occurred. The C6 memory monitor reported that C6 3.1.0 did not support it. After serial closed, boot count stayed at 58 (from 57),
  valid `ota_0`, no rollback.
- Both DHCP links, Wi-Fi credentials, automatic hotspot, Ocean, English, accounts, pairing, wake phrase and font matched. Login
  protection and both relays stayed off, RS485 at 115200 baud. The 11 byte-identical exports covered layout, registry, session, users,
  camera configuration and list, voice settings, active theme and list, board I/O and font status. Only time, signal and last trial
  result (`ESP_ERR_TIMEOUT` before, `ESP_OK` after cancellation) differed in settings. No active trial remained.
- No pages, widgets or local graph samples to compare. No real KNX device was tested. Zero assistant connection errors left recovery
  untested. HA and MQTT stayed disabled, excluding HA Reconnect. Private backups, captures and logs remain local.

## COM24 hardware check on 2026-12-13

Panel10 USB, P4 v3.2 eFuse and Wi-Fi matched. Verified 17 HTTP exports, 32 MiB by block and device MD5, prior `50611a0d` slot against
archive and LittleFS layout, registry and shared settings. Only `ota_0` at `0x20000` was written. Readback matched the 6,763,216-byte
`353c44e3` BIN and 52,528 unchanged bytes. Slot SHA-256 `ee9b1f84d3860e0c515c2e4304552c216488039f293acafdc88a7df8eddc0aca`. Both
outside ranges and full flash matched before reset. Three boots selected the same valid slot and ELF prefix `90d1b95cb`. HTTP reported
`81be2d48-dirty`, `09:59:08` (descriptor `09:56:27`), C6 3.1.0 and no safe mode.

- **Two independent admin windows** loaded JavaScript matching the BIN. Replies held 491 and 511 ms preserved edits. Invalid HA URLs
  and host changes without new tokens reopened and focused the field with zero PUTs. The stored token stayed masked and absent from
  JSON. Distinct HA and MQTT drafts and visible status survived folding, Layout round trips and four language saves (UI and top bar
  only, Simplified Chinese, German, English). Browser-only confirmation cleared the submitted token and kept a later MQTT edit. A
  simulated stored MQTT password covered host rejection, Cancel and clearing on confirmation. No test secrets reached the panel.
- **LCD.** The owner confirmed logo, Wi-Fi prompt, dashboard and Wi-Fi, HA, MQTT and voice cards in Dark and Light. Manual and
  hands-free Chinese playback worked. Wake hits rose from 0 to 1. Polls captured the final five countdown steps and silent exit. Two
  approved restarts enabled a 108-character `.invalid` MQTT host then restored MQTT off. The owner saw complete text without flicker.
  The Dark LVGL frame lacked Broker at 11:29:46. A tap preceded the full two-line address at 11:30:06, leaving same-card recovery
  unproven. Two Light frames 12.855 s apart matched. No read result was logged or HA row loss seen. Live MQTT and HA Reconnect were
  untested.
- **Serial.** In 695.703 s, HA WebSocket errors accompanied both restarts. HA reconnected each time. Serial logged expected MQTT DNS
  failures and eight I²S disable errors. I²C timeouts at 430.820, 435.534 and 643.097 s coincided with four touch read errors. Camera
  control reads also failed at the last two timeouts. Touch worked after restoration. No link to row loss was established.
- **Restoration.** After serial closed, boot count was 326 (from 323), valid `ota_0`, no rollback or crashes. English, Dark, login
  protection, pairing, wake and font matched. Only signal and time differed in settings. Layout (10 pages, 59 widgets), 302 KNX
  objects, users, cameras and themes matched byte for byte. Both chart bindings remained, without local samples to compare. KNX
  reported zero sends. Raw logs, backups and captures remain local.

### Popup timeout fix (offline)

- **Reproduction.** The old builder treated a failed read as empty settings. Success, timeout and recovery gave 3/2/3 MQTT and 5/4/5
  HA rows. The new Panel10 SDL case failed on the first timeout before the fix.
- **Host.** Each card keeps only the formatted address and HA setup flag (161 bytes). The storage regression verified one zero-wait
  lock attempt per refresh, retention on contention or allocation failure and recovery.
- **SDL.** Panel10, Panel4, PanelJC and Guition passed in Dark and Light. Status changed during two missed reads without losing the
  address. Replacement, clearing, first-read failure, recovery and all four lifecycle tests passed.
- **Panel10 build.** Windows ESP-IDF 6.1.1, same sdkconfig, dependency lock and partition table as `353c44e3`. The BIN grew 176 bytes
  to 6,763,392 bytes, leaving 52,352 per OTA slot. SHA-256 `23d6e35512e226f5dd05fcedb5124c095683e496594291cce5288c5039474e39`.

### COM24 popup retest

On 2026-12-13 USB, P4 v3.2 and Wi-Fi matched. Verified 17 HTTP backups, the original `353c44e3` slot and 32 MiB by device MD5 and disk
SHA-256. Only `ota_0` at `0x20000` received `23d6e355`. Readback matched BIN and unchanged tail. The 6,815,744-byte slot SHA-256 was
`b3e8e3abb1ff6c2900bf6d9ff25f183683b93fb8758471fe19bdcbd42b1f22bc`. Both outside ranges and full flash matched before reset. Boots
327–329 used the same valid slot and ELF prefix `f3c561c25`. HTTP reported `81be2d48-dirty`, `11:52:59` (descriptor `11:56:25`), C6
3.1.0 and no rollback.

- **Physical display.** The owner opened each card once. In both themes Broker stayed visible through `1883 → 1884 → 1883`. HA Host
  and Connected remained legible and stable without clipping or touch problems.
- **LVGL and HTTP.** Spans use host time from first PNG request to sixth response. Serial logged one opening tap per row on boot 328.
  All 24 images decoded at 1280 × 800.

| Theme | Dialog | Sample span | Card comparison |
| --- | --- | ---: | --- |
| Dark | MQTT | 25.147 s | Two frames per port step. Only the last digit changed. |
| Dark | HA | 24.463 s | All six card crops identical. |
| Light | MQTT | 24.890 s | Two frames per step. The restored card matched the original. |
| Light | HA | 25.547 s | All six card crops identical. |

- The 108-character `.invalid` broker stayed offline. Four port-only PUTs returned 200 and GET verified each. Both MQTT cards updated
  in place. HA stayed connected with unchanged URL and token. Samples cannot cover every refresh and individual reads are unlogged.
  Only offline tests forced missed reads and verified recovery. Live MQTT, HA URL changes and Reconnect were untested.
- **Serial.** In 629.303 s, I²C timeout at 123.883 s accompanied an OV5647 stop failure before the first card opened. Buffer setup
  warned 1,165 times until the planned restore restart. Ambient light sampling resumed afterward. Timeout at 466.982 s coincided with
  two GT911 read errors. The owner then opened and closed Wi-Fi in one tap each. HA logged 11 energy preference warnings and WebSocket
  errors around both MQTT restarts. None proves a popup read timeout. No panic or retained crash.
- **Restoration.** MQTT off, empty host, port 1883. English, Dark, HA connection, login protection, pairing, wake and font matched.
  DHCP renewed from `.147` to `.143` on the same MAC. Layout, 302 KNX objects, users, camera settings and themes matched byte for
  byte. Both chart bindings remained among 59 widgets on 10 pages. No local history samples to compare. KNX reported zero sends.

### OV5647 follow-up on 2026-12-13

The [offline stop recovery test](local-camera.md#ov5647-stream-stop-recovery) reproduced 1,165 rejected buffer setups in the old
worker and none in four patched fault cases. The [COM24 camera retest](local-camera.md#com24-camera-retest) used ESP-IDF 6.1.1 and the
same sdkconfig, lock and partition table as `23d6e355`. Build `81be2d48-dirty` at `15:04:23` (descriptor `15:04:22`) measured
6,763,792 bytes (+400), leaving 51,952 bytes per slot. SHA-256 was `84a936af42bd1ee484a944107ac97c04263ccb7202b334d0f7c3b6cedc04281d`.
Dual cameras failed on hardware. The [later camera comparison](panel10-camera-polling-validation.md) did not reproduce flashing.
Neither run forced popup settings reads to fail.

## Final offline review

Scan list translation could switch access points under a shared SSID. The editor now matches BSSID, clearing pins if absent. HA Host
strips credentials through the last `@` in the authority. Host tests cover a password with `@`, IPv6 and a query.

All 812 Web tests passed with native KNX. Chrome passed 132 service views, 28 network views, 16 protection cases and two credential
checks. Windows passed the storage test and 16 selected CTests. Panel10, Panel4, Guition and Tab5 passed HA and MQTT timeout cases.
Both final fixes have offline coverage only. Firmware sizes and hashes identify earlier builds.

## Device acceptance checklist

Verify board, slot, image hash and backups of the application, layout, chart history, registry and settings. Archive crash reports and
isolate KNX before any boot or change that could trigger automatic reads.

1. **COM27 · [Panel86 v1.3](../hardware/panel86.md).** Repeat the dual DHCP, uplink protection, rollback and live failover checks.
   Verify KNX permissions, drafts and both voice modes in both themes.
2. **COM24 · [Panel10](../hardware/panel10.md).** Repeat the two-window tests and check Host, long Broker, reconnect and read failures
   across refreshes. Check network and voice dialogs in both themes.
3. **COM28 · [Guition](../hardware/panels3.md).** Check Wi-Fi protection, hidden unsupported controls and reset. Switch languages with
   a second same-name access point selected. Check both themes with large text.

Record physical observations separately from HTTP, serial and simulated evidence. Restore the original interfaces, services, language
and theme, then compare layout, chart bindings and available samples, accounts and credentials.
