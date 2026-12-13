<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Settings and LCD dialog validation

Measurements on 2026-12-13 against `81be2d4` on `dev`. Panel10 ran both the reviewed image and the [popup fix](#com24-popup-retest).
The [final offline review](#final-offline-review) used `09de563` with the pending UI changes.

## What changed

- [Network](../editor.md#network-settings) keeps the current address and state visible. Details hold the link and
  addressing fields. Scan failures, recovery instructions and the active network trial remain visible when needed.
- [Home Assistant](../home-assistant.md) and [MQTT](../notifications.md#connect-mqtt) each show one status.
  Connection fields can collapse without losing their values. A rejected address change opens the field that
  needs attention. Stored credentials use the existing **Change** action.
- [KNXnet/IP](../knx.md) shows operations for the saved object and its permissions. Changing objects clears the
  previous write value and cached result. The LCD combines the multicast address and UDP port.
- [AI Assistant](../xiaozhi-ai.md#conversation) uses the conversation state once. Manual talk, wake guidance,
  error recovery and the countdown remain available. A hidden hint no longer takes space in the LCD dialog.

## Reproduced and corrected

With the staged UI, the five initial editor cases failed before the fixes. Returning to Settings or switching
language could refill the form. A settings response could overwrite text typed while the page was opening.
An invalid URL could stay inside a closed section. An accepted MQTT password could remain in the input while the
status still indicated unsaved edits.

The revised editor distinguishes an automatic read from an explicit reload. It checks for intervening edits before
applying a settings response and again after translations load. Changing language updates labels in place. Only the
submitted service credentials are consumed on confirmation. A newer edit survives, and a rollback leaves the
service draft available for correction.

A separate Ethernet-only trial reproduced one more loss. After confirmation, a Wi-Fi draft hidden by disabling
the station reverted to the old SSID. The editor now keeps those values local across the refresh and tab switch.
It sends them only after Wi-Fi is enabled and saved. Explicitly reloading settings still discards edits after confirmation.

## Offline evidence

| Check | Coverage and outcome |
| --- | --- |
| Web tests | 811 passed, 0 skipped, including the native KNX fixture. The 46 network and HA cases include seven new draft, validation and save tests. |
| Local browser | Chrome at 390 × 844 and 1440 × 1000. Both themes passed 132 service views and 28 network detail views, including all seven languages. Tested control bounds, disclosure, scan error and retry. |
| Network editor | 16 English and Simplified Chinese runs across desktop and mobile for Guition, ETH-2RO and Panel10 with and without Ethernet. The browser used local synthetic data. |
| Reused host results | 12 Panel86, 17 network validation and 10 local editor cases passed. The API and network worker have no changes in this review. |
| Reused LCD results | 17 passing SDL cases on 480 × 480, 720 × 720 and two 1280 × 800 profiles. Covered popup transitions, settings with fixed and real time, voice lifecycle and the small-screen KNX controls. |

The browser checks included English, German, Spanish, French, Polish, Simplified Chinese and Traditional Chinese.
Two additional desktop and mobile checks verified that an invalid URL opens the right section and focuses the
correction. Changing a host without a new credential sent no PUT. Correcting the credential cleared just the
submitted value on success. The next save omitted that secret. The tests covered last-uplink protection, empty SSID,
automatic and always-on access point policies, the 180-second deadline, failed cancellation replies, restricted
accounts and read-only KNX objects.

The LCD tests exercise wrapping, theme changes, reconnect controls and closing dialogs. The 720 × 720 run uses
the Panel4 profile. It provides layout evidence for the same resolution as Panel86. The small-screen voice
fixture exercises shared layout code and does not imply voice hardware support on Guition. The simulations
cannot establish actual touch accuracy, physical contrast or network recovery time.

## Firmware comparison

Each pair used Windows, ESP-IDF 6.1.1 and `scripts/build.ps1 <variant> reconfigure build`.
The detached checkout first contained only the baseline. It then received the 49 reviewed source, test and
tool files. Builds ran serially. The effective sdkconfig, board dependency lock and binary partition table
matched byte for byte within each pair. The local component cache and the pinned Panel10 dependency metadata
provided the build inputs offline. The baseline image reports `81be2d48` and the reviewed image reports
`81be2d48-dirty`. Use the BIN hashes below to distinguish builds.

On Panel10 the first configuration pass placed the H.264 and LZ4 sections in a different order. All 2,781
settings matched. Rebuilding the clean baseline with the same section order reproduced the 6,769,776-byte
size. The table uses that second baseline and its hash.

Sizes are bytes. Both OTA slots hold 6,815,744 bytes. Free space is slot capacity minus the application BIN size.
The web total sums gzip payloads from the ELF symbols, checked against the embedded bytes in the BIN. BIN changes
also include LCD code, translations, linking and alignment. Old hashed filenames left in the build directory
are excluded. Across all three targets JavaScript shrank by 4,627 bytes, HTML by 305 bytes and CSS grew by 347
bytes. The embedded web total fell by 4,585 bytes.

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

The ETH-2RO v1.3 matched the COM27 USB identifier, chip revision, eFuse MAC and both network interfaces.
Before disconnecting, the owner confirmed that the panel and the test computer were isolated from real KNX
networks on both links. The previous `6c31e611` build was valid on `ota_0`. Both interfaces used DHCP.

### Backup and image identity

- Two read-only snapshots checked 18 HTTP exports each. Both snapshots agreed on layout, registry and
  settings. The full 32 MiB backup reused matching blocks from the prior archive after device-side digest
  checks, with 655,360 bytes in changed blocks read over serial. The device MD5 matched the reconstructed image.
  A disk reread verified its SHA-256. An independent parse checked 23 NVS entries, 56 common settings
  fields, the saved layout and registry, and the installed 10,178,080-byte font. There were no crash reports.
- Only `ota_0` at `0x20000` received the reviewed `0d00d005` BIN from the table above. All 6,815,744
  bytes read back correctly, including sector padding and the unchanged tail. Slot SHA-256 was
  `8355a9791a9697722ba6294f0c7157f21a1e67ba7b7c46eb54f8a62427a66e60`.
  The other six partition digests matched. The whole-device digest matched the expected image before reset.
- Serial showed the application at `0x20000`, ELF prefix `c38013324`, three LCD samples, JD9365DA, IP101 and
  a valid image. The first version check expected the descriptor time in the HTTP response. Both the archived
  BIN and the slot readback contain the ESP-IDF descriptor time `09:20:06` and the project's
  `app_build_stamp` time `10:04:55`. The latter matches the API. The running build reported
  `81be2d48-dirty`, `ota_0`, no safe mode and C6 3.1.0. The served editor matched the archived JavaScript.

### Network checks

The panel served the editor in English. Desktop and mobile browser views kept the last uplink locked under
both hotspot policies. Clearing the SSID locked Ethernet. Reset restored DHCP and retained Wi-Fi credentials.
The test browser held a real settings response until 400 ms after Reset. The reset indicator survived.
These draft checks sent no PUT. The hotspot policy was only changed in the browser.

Both live trials temporarily disabled Wi-Fi while keeping Ethernet on DHCP. Times below start at the host's
outgoing PUT interception. Poll times are upper bounds on when the state first became visible.

| Trial | HTTP and browser | Device state |
| --- | --- | --- |
| No confirmation | Initial HTTP 200 with a 180 s deadline. The local test runner exited before cancellation due to a missing polling helper. A new read-only window saw Save and Reset locked and reported the timeout at 181.307 s. | Last pending sample at 179.304 s. First `rolled_back` with `ESP_ERR_TIMEOUT` at 180.368 s. Both DHCP leases ready at 184.602 s. |
| Manual rollback | After correcting the host helper, one trial PUT and one cancel PUT. The cancel returned HTTP 200 at 57 ms and `rolling_back` was parsed at 61 ms. | First `rolled_back` with `ESP_OK` at 1.089 s after cancel. Both DHCP leases ready at 4.899 s. |

With the network popup open, the owner unplugged and reconnected Ethernet. The observer used Wi-Fi.
HTTP showed the old wired IP cleared, then Ethernet waiting for DHCP and finally returning as primary.
The owner saw no stale fields or overlap. LVGL captures showed Wi-Fi at `192.168.71.146` with channel and
signal, then Ethernet at `192.168.71.143` with IP101 and 100 Mbit/s full duplex. Serial placed link loss
at 406.665 s, link up at 428.660 s and wired readiness at 429.683 s after reset.

One receive error 113 coincided with unplugging. No send error 113 occurred on cancellation.
A multicast leave warning (`errno=125`) was followed by a successful join on fallback, then another on return.
The KNX routing epoch advanced from 1 to 2 to 3. The service was running after each switch.

### KNX and LCD

On Ocean the owner saw the full KNX dialog, including the routing status, panel address `15.15.199`,
`knx_ip`, `224.0.23.12:3671`, routing, the interface label and NAT off. The captured LVGL frame matched.
Turning KNX off closed the popup, hid K and moved the adjacent icon into the gap. Enabling it restored K.
The owner confirmed all three changes. Both PUTs returned HTTP 200 and the unsaved JSON draft survived.

With the registry empty, a draft alone could not exercise the controls for a saved object. The test temporarily
saved one read-only DPT-5.001 object without an initial read. Read was visible, write controls were hidden,
and no command endpoint was called. The original empty registry was restored immediately and checked by GET.
The service returned to `running` with zero sent, received and rejected telegrams. No actuator was used.

The owner confirmed the startup display and the initial wired dialog, then checked Ethernet, KNX and the
assistant on the built-in dark theme. The manual conversation showed legible Chinese text, played the reply
and closed with the × control. The host runner stalled waiting for the browser to finish the
dark-theme response. Serial and a separate GET confirmed `dark_v2` before the test window was closed.
For Light and Ocean, the runner bounded that wait and verified HTTP 200 and the active theme by GET.
No duplicate theme request was sent.

On Light a second conversation used the manual path. The captured LVGL frame showed both sides in Chinese,
the 2 s prompt and the Hold to talk button. The panel reported a 30 s timeout and ended the session with
`silence`. Both manual sessions had `dialog_voice_opened=false` and zero wake hits.

The owner also confirmed clear network, KNX and assistant dialogs, legible Chinese, playback and the countdown
on Light. The next question was asked hands-free from the clock. Serial logged local wake word 0 at 1,009.012 s.
The wake count rose from 0 to 1. The third session had `dialog_voice_opened=true`, included
`speaking_listening` and ended with `silence`. Polling captured the last five seconds in both quiet exits.
The hands-free LVGL capture at 3 s showed the speak-to-continue hint without a manual button.
The owner confirmed automatic return and normal voice operation. Screenshots are supporting evidence only.

### Restoration and limits

- The 1,137.104 s serial capture showed one boot, no panic, no error-level line and no type-0 MAC diagnostic.
  Three HTTP receive warnings 104 were also logged. The C6 memory monitor reported that it was unsupported.
  The C6 version was 3.1.0. After closing serial, the boot counter was still 58, up once from 57.
  The panel was valid on `ota_0`, with no rollback to another app.
- Both DHCP interfaces, stored Wi-Fi credentials, automatic hotspot policy, Ocean theme, English, account
  settings, cloud pairing, wake phrase and font were retained. Login protection was already off. Both relays
  stayed off and RS485 remained at 115200 baud. The 11 byte-identical exports cover layout, registry, session,
  users, camera configuration, camera list, voice settings, active theme, theme list, board I/O and font status.
  Settings differences were limited to local time, signal strength and the last network trial result
  (`ESP_ERR_TIMEOUT` before, `ESP_OK` after cancellation). No network trial remained active.
- There were no pages, widgets or local graph samples to compare individually. No real KNX device was tested.
  The assistant reported zero connection errors, so its error recovery path was not exercised.
  HA and MQTT stayed disabled. The HA-only Reconnect action was outside this device run.
  Private backups, screenshots and logs remain local.

## COM24 hardware check on 2026-12-13

Panel10 USB, P4 v3.2 eFuse and Wi-Fi identities matched. Verified 17 HTTP exports, all 32 MiB by block and device MD5,
the original `50611a0d` slot against its archive, and LittleFS against the layout, registry and shared settings.
Only `ota_0` at `0x20000` was written. Readback matched the 6,763,216-byte `353c44e3` BIN and 52,528 unchanged bytes.
Slot SHA-256 was `ee9b1f84d3860e0c515c2e4304552c216488039f293acafdc88a7df8eddc0aca`.
Both outside regions and the whole flash matched before reset. All three boots selected the same slot, ELF
prefix `90d1b95cb` and valid image. HTTP reported `81be2d48-dirty`, `09:59:08` (descriptor `09:56:27`), C6 3.1.0 and no safe mode.

**Two independent administrator windows** loaded JavaScript matching the BIN. Real settings replies held for 491 and 511 ms preserved newer edits.
Invalid HA URLs and changed hosts without replacement tokens reopened the section and focused the correction
with zero PUTs. The stored token stayed masked and absent from JSON. Distinct HA and MQTT drafts and visible
status survived folding, Layout round trips and four language saves (UI and top bar only) across Simplified Chinese, German and English.
Browser-only confirmation cleared the submitted token and kept a later MQTT edit. A simulated stored MQTT password
covered host rejection, Cancel and clearing on confirmation. No test secrets reached the panel.

**On the LCD**, the owner confirmed the logo, Wi-Fi prompt, dashboard and Wi-Fi, HA, MQTT and voice cards in Dark and Light.
Manual and hands-free Chinese replies played normally. Wake hits rose from 0 to 1. Polls confirmed the final five countdown steps and silent exit.
Two approved restarts enabled a 108-character `.invalid` MQTT host and restored MQTT off. The owner saw complete text and no flicker.
The Dark LVGL frame at 11:29:46 lacked Broker. A tap preceded the full two-line address at 11:30:06, so recovery in the same card is unproven.
Two Light frames 12.855 s apart matched. No read result was logged. No HA row loss was observed. Live MQTT and HA Reconnect were untested.

In 695.703 s, HA WebSocket errors coincided with both restarts and HA reconnected each time. Serial also logged expected MQTT DNS failures
and eight I²S disable errors. I²C timeouts at 430.820, 435.534 and 643.097 s coincided with four touch read errors.
The last two also had camera control read errors. Touch worked after restoration. No evidence links these errors to the missing row.

After serial closed, boot count was 326 (from 323), with valid `ota_0`, no rollback or crashes. English, Dark,
login protection, pairing, wake and the font matched. Only signal strength and time differed in settings.
Layout (10 pages, 59 widgets), 302 KNX objects, users, cameras and themes matched byte for byte. Both chart bindings
remained, with no local history samples to compare. KNX reported zero sends. Raw logs, backups and captures remain local.

### Popup timeout fix (offline)

- **Reproduction.** The old builder treated a failed read as empty settings. Success, timeout and recovery gave 3/2/3 MQTT and 5/4/5 HA rows. The new Panel10 SDL case failed on the first timeout before the fix.
- **Host.** Each card keeps only the formatted address and HA setup flag (161 bytes). The storage regression verified one zero-wait lock attempt per refresh, retention on contention or allocation failure and recovery.
- **SDL.** Panel10, Panel4, PanelJC and Guition passed in Dark and Light. Status changed during two missed reads without losing the address. Replacement, clearing, first-read failure, recovery and all four lifecycle tests passed.
- **Panel10 build.** Windows ESP-IDF 6.1.1, same sdkconfig, dependency lock and partition table as `353c44e3`. The BIN grew 176 bytes to 6,763,392 bytes, leaving 52,352 per OTA slot. SHA-256 `23d6e35512e226f5dd05fcedb5124c095683e496594291cce5288c5039474e39`.

### COM24 popup retest

On 2026-12-13 the USB, P4 v3.2 and Wi-Fi identities matched. Verified 17 HTTP backups, the previous `353c44e3` slot
and the 32 MiB flash backup by device MD5 and disk SHA-256. Only `ota_0` at `0x20000` received `23d6e355`.
Readback matched the BIN and unchanged tail. The 6,815,744-byte slot SHA-256 was
`b3e8e3abb1ff6c2900bf6d9ff25f183683b93fb8758471fe19bdcbd42b1f22bc`.
Both outside ranges and the full flash matched before reset. Boots 327–329 selected the same valid slot and
ELF prefix `f3c561c25`. HTTP reported `81be2d48-dirty`, `11:52:59` (descriptor `11:56:25`), C6 3.1.0 and no rollback.

**Physical display.** The owner opened each card once. In both themes Broker stayed visible through
`1883 → 1884 → 1883`. HA Host and Connected stayed legible without jumping or clipping. No touch issue was observed.

**LVGL and HTTP.** Each row spans the first PNG request through the sixth response on the host clock.
Serial recorded one opening tap per row on boot 328. All 24 images decoded at 1280 × 800.

| Theme | Dialog | Sample span | Card comparison |
| --- | --- | ---: | --- |
| Dark | MQTT | 25.147 s | Two frames per port step. Only the last digit changed. |
| Dark | HA | 24.463 s | All six card crops identical. |
| Light | MQTT | 24.890 s | Two frames per step. The restored card matched the original. |
| Light | HA | 25.547 s | All six card crops identical. |

The 108-character `.invalid` broker stayed offline. Four port-only PUTs returned 200 and GET verified each change.
Both MQTT cards updated in place. HA stayed connected during sampling. Its URL and token were left alone.
Samples cannot cover every refresh. The firmware does not log each settings read result. Only the offline tests
forced a missed read and verified recovery. Live MQTT, HA address changes and Reconnect were outside this run.

**Serial and restoration.** In 629.303 s, the first I²C timeout at 123.883 s coincided with an OV5647 stop failure
before the first card opened. Camera buffer setup warned 1,165 times until the planned restore restart.
Ambient light samples resumed afterward. A second timeout at 466.982 s accompanied two GT911 read errors.
The owner then opened and closed Wi-Fi with one tap each. HA logged 11 energy preference warnings and WebSocket
errors around the two MQTT restarts. None establishes a popup read timeout. No panic or retained crash was found.

MQTT returned to off with an empty host and port 1883. English, Dark, HA connection, login protection, pairing,
wake and font matched. DHCP renewed from `.147` to `.143` on the same MAC. Layout, 302 KNX objects, users, camera
settings and themes matched byte for byte. Both chart bindings remained among 59 widgets on 10 pages.
There were no local history samples to compare. KNX reported zero sends.

### OV5647 follow-up on 2026-12-13

The [offline stop recovery test](local-camera.md#ov5647-stream-stop-recovery) reproduced all 1,165 rejected
buffer setups in the old worker. The patched worker produced none in four fault cases. The
[COM24 camera retest](local-camera.md#com24-camera-retest) used ESP-IDF 6.1.1 and the same sdkconfig, lock
and partition table as `23d6e355`. It reports `81be2d48-dirty`, `15:04:23` (descriptor `15:04:22`).
Size is 6,763,792 bytes (+400), leaving 51,952 bytes in each OTA slot.
SHA-256 is `84a936af42bd1ee484a944107ac97c04263ccb7202b334d0f7c3b6cedc04281d`.
The physical dual-camera check failed on that image. The [later camera comparison](panel10-camera-polling-validation.md)
did not reproduce the flash. Neither run forced a popup settings read failure.

## Final offline review

Translating a scan list could select the wrong access point under a shared SSID. The editor now matches the
BSSID and clears the old pin for results without one. HA Host excludes credentials through the last `@`
in the authority. The host test covers a password containing `@`, an IPv6 address and a query.

All 812 Web tests passed with the native KNX service. Chrome passed 132 service views, 28 network views,
16 network protection cases and two credential checks. Windows passed the storage test and 16 selected CTests.
Panel10, Panel4, Guition and Tab5 passed the HA and MQTT timeout cases. The two corrections above have
offline coverage only. The firmware sizes and hashes identify earlier builds.

## Device acceptance checklist

Verify board, slot, image hash and backups of the application, layout, chart history, registry and settings.
Archive crash reports and isolate KNX before any boot or change that could trigger automatic reads.

1. **COM27 · [Panel86 v1.3](../hardware/panel86.md).** Repeat the dual DHCP, uplink protection, rollback and
   live failover checks. Verify KNX permissions, drafts and both voice modes in both themes.
2. **COM24 · [Panel10](../hardware/panel10.md).** Repeat the two-window tests and check Host, long Broker,
   reconnect and read failures across refreshes. Check network and voice dialogs in both themes.
3. **COM28 · [Guition](../hardware/panels3.md).** Check Wi-Fi protection, hidden unsupported controls and reset.
   Switch languages with a second same-name access point selected. Check both themes with large text.

Record physical observations separately from HTTP, serial and simulated evidence. Restore the original interfaces,
services, language and theme, then compare layout, chart bindings and available samples, accounts and credentials.
