<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 Home Assistant switch validation

On 2026-12-06 the [Home Assistant switch](../home-assistant.md#turn-home-assistant-on-or-off)
passed one off/on cycle on a Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1
(COM24, P4 revision 3.2). Both browser windows and the physical panel
followed the switch without another boot. Home Assistant ended enabled and connected.

## Firmware and backup

The administrator session, USB identity, chip revision, eFuse identity,
32 MiB flash, partition table and active OTA entry matched the previous Panel10 record.
The old application reported `622b2ec7-dirty`, boot 305 and 7,449 seconds uptime
at the first snapshot. Subtracting uptime from the host capture time places startup
at about 07:37:31 in Shanghai. The old settings had no enable field.
HA was configured, connected and authenticated, with REST fallback off.
KNX was off. Its 302-object registry contained no initial sync or initial reads.

| Artifact | SHA-256 |
| --- | --- |
| Original application | `674986f2f132a1fd50112022441ae05dd461b73d28f8853b760882adc4d18ad2` |
| Original full slot | `b52b9fb098383d896ffb6525269be0c78e772ab46981bea1942791bd2375d477` |
| Installed application | `5df9f507230e3b43369a30d0bfac8e75209a7122b363c43c5cc7ffadb215eba9` |
| Full slot after write | `fa2a0810f5da57e47ffca91977a9eda5ee6a0e311f16f5a3e83fe14679bcbf94` |
| Matching ELF | `d8383c08ecc4f34257c631bd2dfd4ce8b61bb0491e6e67d942c51bf92cddc5e3` |

The backup reused blocks only after comparing each with a fresh device MD5.
The remaining 917,504 bytes came over serial. The complete 33,554,432-byte
image passed device MD5 and local SHA-256 readback. The previous application
and full slot matched the previous archive. The mounted backup matched the
editor layout, registry and public settings. All 17 local HTTP files passed
size and SHA-256 checks at each of three checkpoints.

Only `ota_0` at `0x20000` was written. All 6,815,744 slot bytes were read back
and matched the 6,765,552-byte application plus the original 50,192-byte tail.
Before reset, the device MD5 of the entire flash matched the backed-up image
with only the application bytes replaced. The full backup, original slot,
configuration, manifests and raw diagnostics remain private.

## Startup and migration

The host initiated the post-write reset at 09:52:52 Shanghai time.
The boot log matched the ELF prefix. Startup and final API checks reported
v0.9.2, `f4d6c428-dirty`, build 09:27:23 on 2026-12-06, `ota_0` valid,
OTA idle, safe mode off and C6 3.1.0. The served editor bundle
`app.2286f86c0967f449.js` matched the archived build. No rollback occurred.

The configured legacy panel started with HA enabled, epoch 1, and authenticated
without credential entry. The first network time sync timed out. The final
clock was valid in Asia/Shanghai. Timing below uses the host clock.

## Two browser windows

Two separate Chrome contexts loaded the editor from the panel using one
administrator session. Window A operated the checkbox. Window B stayed on the
Music page. The only settings writes were two toggle-only PUTs, both HTTP 200
with `rebooting=false`. No layout save or device control was requested.

| First observation from the outgoing PUT | Off | On |
| --- | ---: | ---: |
| Response headers | 284 ms | 129 ms |
| A confirmed checkbox and model | 319 ms | 144 ms |
| B confirmed checkbox and model | 748 ms | 3,127 ms |
| B first live gauge preview | Unavailable | 3,165 ms |

The observer sampled the browser model and visible tile on animation frames.
The intervals include network, polling phase, rendering and host scheduling.
They describe one trial. The LCD was observed without optical timing.

- **Off, epoch 2.** Both windows cleared their live states and retained the binding.
  The add dialog disabled HA and search, explained where to re-enable HA and
  selected the local source because KNX was off.
- **On, epoch 3.** B first showed the enabled switch with an empty cache and
  an unavailable gauge. The tile then displayed `2.0`, replacing the last
  pre-disable value of `1.51`. HA selection and search were available again.
  Separate read-only probes of the panel cache still found no gauge value in
  the request spanning 2,279–2,335 ms. The next poll at 2,637–2,697 ms
  returned the new value. The exact time of receipt from HA was unmeasured.

## Backend and physical display

During the 748 ms transition a browser issued one local state GET. From
confirmation in both windows to the on request (96.427 seconds), neither
window issued an HA, state or entity query. Local status and layout polling
continued. The separate diagnostic probes read the panel's local cache and
availability only.

At uptime 113 and 129 seconds, availability was `disabled`, the state list
was empty, no WebSocket task was present and the HA task runtime counter
stayed at 886,827. No HA authentication or subscription appeared in that
off interval. On re-enable, the HA task resumed, one WebSocket task returned,
and the log recorded one successful authentication and 28 subscription
acknowledgements. The browser trace, tasks and serial log support suspension.
No independent capture of panel network traffic was made.

The onsite observer confirmed the dashboard and connected HA popup before
switching off. The popup closed automatically, the icon disappeared, adjacent
icons remained neatly arranged and the Music gauge lost its reading. On
re-enable the icon, connected popup and value returned. No false HA alarm
or restart was observed. The observer returned to the original page.

Boot sequence 306 stayed constant at uptime 35, 107, 113, 129, 208 and
277 seconds. The 324.551-second serial capture contained a single boot ELF
marker and no panic or watchdog reset.

## Preservation and limits

- Layout and registry were byte-identical across all three snapshots.
  All 10 pages, 59 widgets, both KNX graph bindings and 302 objects remained.
  The storage backup had no local graph history files for sample-by-sample comparison.
- Anonymous layout reads returned HTTP 401. Accounts, camera configuration,
  theme, language, license, assistant preferences, cloud pairing and installed
  Chinese font matched. MQTT and KNX stayed off. KNX receive counters reset
  on the firmware boot. The final send count was zero.
- Final public settings differed only in the added HA enable/epoch fields,
  local time and Wi-Fi signal strength. HA authentication succeeded with
  the stored token. No crash reports were present or deleted.
- No extra restart tested persistence of an explicitly disabled setting.
  Missing credentials, rejected authentication, active MQTT/KNX, camera streams
  and voice interaction were outside this trial. No HA or KNX control commands
  were sent.

## Offline checks after the device trial

The device results above apply only to the image starting with `5df9f507`.
The review changed how queued alarm commands and background queries retain
their original HA session. It also invalidated Parqet retries and cached
results, rechecked authentication blocks before connecting, and kept delayed
Panel86 startup from overwriting a more recent choice.

Two toggles between display updates could leave the old connection popup
open. A 480 × 480 simulator reproduced this. The popup and its retry button
now check the session in which it opened. On Windows the fixed-clock CTest
wrapper had masked the failing assertion. With the corrected wrapper the
same failing binary returned CTest exit 8.

Offline regressions ran in a separate checkout containing the proposed change.

- The storage test discarded the in-memory settings and loaded them again
  with the original credentials. HA stayed off and setup stayed complete.
  A failed save preserved the previous choice. The HTTP guard rejected
  unauthorized writes. These checks used simulated storage and HTTP handlers.
- The alarm worker test changed sessions between dequeue and send. No old
  command was sent. Other tests rejected late results and verified recovery
  after canceling in-flight work.
- All 736 editor tests and 18 native integration tests passed. The editor
  rejected delayed and mixed-session results and displayed a fresh zero.
- All 19 targeted SDL tests passed at 480 × 480 and 1280 × 800, including
  rapid toggles and preservation of a nonempty graph fixture. Windows host
  checks used local POSIX and time-zone shims.

Both review builds used ESP-IDF 6.1.1, the same editor bundle, and the
unchanged board-specific locks and partition tables. Both still report
`f4d6c428-dirty`. Each BIN matched its ELF. **Neither was flashed.**

The times in the table come from the ESP application descriptors.
The embedded editor/API build stamps are 10:25:00 and 10:27:27 respectively.

| Build | BIN bytes | Free bytes per OTA slot | BIN SHA-256 |
| --- | ---: | ---: | --- |
| `panel10`, 10:24:55 | 6,765,936 | 49,808 | `921b7506c26dc6a5e047246ec6e64c2b2b079c21c74c71a557e7aa521c086ed0` |
| `panels3`, 10:27:26 | 4,655,104 | 2,160,640 | `ddc2fb6459bf051fff583d5686fdb465d08d83d6fd8c525cf4ff7b22716e7d9e` |
