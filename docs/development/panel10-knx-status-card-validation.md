<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 KNX switch and status card validation

The 2026-12-07 COM24 check used a Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1
(P4 revision 3.2). The operator confirmed that the panel, the test PC and any
network fallback paths were isolated from real KNX routers, bridges and buses.
The [KNX switch](../knx.md#configuration) was initially on, with Routing active.
The saved 302-object registry contained no initial-sync policy.

## Device and backup

The network address shown on the LCD had changed since the last run. The
operator's address, the Wi-Fi MAC, the authenticated device identity and the
COM24 USB and chip identifiers matched the previous Panel10 record.
Unauthenticated layout access returned HTTP 401. The original application
reported `d848bc7a`, build time `12:34:11`, boot 311, and valid `ota_0`.
The authenticated backup contained ten pages, 59 widgets and no retained crash
reports. Two pages contained 21 KNX widgets with 44 role entries in total.
Two of these widgets were graphs.

The full 33,554,432-byte backup matched the device's Flash MD5 and the local
SHA-256 after a disk reread. The active slot was archived separately. The
saved registry matched the HTTP export byte for byte. The stored layout
matched the exported JSON after accounting for the orientation and canvas
dimensions added by the API. Shared persistent settings fields also matched.
The filesystem contained no graph history sample files for a point-by-point
comparison. The original Flash, settings and private logs are kept locally.

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Original full Flash | 33,554,432 | `9af527082b7d6eaca5ff848ab9f1c1f045672c5201516a5cfe84e2def29e102a` |
| Original `ota_0` | 6,815,744 | `3fa6ed5a322cd5805199166010b616c7630aab7bcabc174f24b01e2dddfa7927` |
| Updated application BIN | 6,770,272 | `cf21fc579c1b4015a368f2a111dc4a0a051dc13e55467b86fec16513554316f6` |
| Updated `ota_0` readback | 6,815,744 | `315a9a8bc5a1988c9e575f450f54127b1d021d05ec364b567687281920bdf826` |

The writer targeted offset `0x20000`. Complete serial readback matched the
new application and the original slot tail. Before resetting, the device's
32 MiB MD5 matched the backup with only those application bytes replaced.
The subsequent boot reported `d848bc7a-dirty`, build time `20:41:28`,
valid `ota_0` and boot 312. The serial ELF prefix matched the archived ELF
(`98997975b8bf62627c0c3a78b1927bb86c19668b5e2e5bd936a50a3e5dfe0943`).
The JavaScript served by the panel matched the build's editor bundle.

## Browser and network observations

Two separate Chromium contexts loaded the editor directly from the panel.
Window A opened Settings and window B inspected an existing KNX widget and
opened Add Widget. B was taken offline for 4.4 seconds. An explicit fetch
failed while it was offline. After B reconnected, it received a new successful
panel status response. Both contexts reported Routing active, 302 objects and
the same enable session. The 21 widget bindings retained their digest.
The panel itself stayed associated with Wi-Fi during this browser check.

| Action in A | Observation in B | Time |
| --- | --- | ---: |
| Disable KNX | Switch observed off; the open KNX picker closed | 2.949 s |
| Enable KNX again | Switch observed on; the KNX source became available | 1.376 s |

Times run from the browser automation starting the checkbox action to B
observing the new switch state. Each direction was measured once. LCD timing
was not measured. While disabled, B showed the source notice, retained the
selected widget's four role bindings and disabled the change-binding button.
In a separate 4.2-second observation, object directory and watch request
counts stayed flat while the lightweight status poll continued. After enabling,
the inspector was editable again. Both windows subsequently reported
`running`, enable session 3. Session numbers were 1, 2 and 3 across the cycle.
The serial log recorded multicast joins at boot and again after enabling.

## Physical observations

The operator tapped the K icon on the LCD and reported that the open card
showed active Routing, media type `knx_ip`, multicast `224.0.23.12`, UDP
port `3671`, transport `routing`, interface label `KNX-IP-Interface`, NAT
off and panel KNX individual address `15.15.199`. These values also matched
the saved registry. When A disabled KNX, the operator saw the card close,
the K icon disappear and the adjacent icons fill the space.
After re-enabling, the operator saw K return, reopened the card, confirmed
active Routing and the same individual address, and closed it with the ×.

## What the rejection counter measures

The two switch PUTs were the only KNX mutations. The browser guard blocked
the bus command endpoint throughout. No KNX control command was issued by
the test. At startup and at the final check, `sent`, `received` and
`last_received_ms` were zero. The cumulative `rejected` count rose from
0 to 2 and the final `last_error` was empty. The intervening browser samples
did not record this counter. The serial log has no per-rejection record and
there is no packet capture to place either increment at a switch or LCD tap.

The service can increment this counter when a matched telegram fails DPT
decoding, a queued command is no longer valid, encoding fails, or a transport
send fails. HTTP command validation alone does not increment it. The native
fake transport reproduces the same final counters in three separate cases:
two malformed feedback frames, two reads invalidated before dispatch, or two
failed sends followed by a switch cycle that clears the transport error.
The idle switch and status-card control stays at zero. These are offline
results. The triggering events on COM24 remain unknown.

## Final state and limits

The panel ended with KNX enabled and running. Both editors retained all
21 KNX widget bindings, and the final layout and registry HTTP responses
matched the backups byte for byte. The user list, camera configuration,
themes, language and license responses also matched. The only difference
in the settings response was the advancing local time. Voice and font
status, login protection and graph bindings were preserved. No new crash
report appeared. The final uptime was 418 seconds on boot 312. The serial
capture lasted 440.585 seconds with one application start.

The operator could not interrupt the panel's Wi-Fi during this check.
Actual link loss, the LCD's waiting-for-network state during that outage,
and automatic rejoining after DHCP recovery still need an isolated hardware
test. Browser reconnection and KNX service rejoining were exercised separately.
The test did not establish actuator reachability.

## Offline review builds

A two-editor regression found a stale Settings checkbox when an administrator
returned from Layout after another window had changed the switch. The Layout
poll had already received the new state. It now also updates the admin
checkbox and restores the editor controls when the poll completes. The
regression clicks the checkbox immediately on return and checks the result
in both windows. A separate test opens Settings for the first time while the
registry request is pending: the checkbox already shows the confirmed state,
and Save becomes available when loading finishes. Layout polling still uses
only the status endpoint.

The following ESP-IDF 6.1.1 builds include that correction. The archived
BINs contain the reviewed editor bundle and match their ELF descriptors.
Both OTA slots on each board have the same capacity. Hardware observations
above apply to the earlier `cf21fc57` build; these review builds have only
been checked locally.

| Board | Application bytes | Free bytes per OTA slot | Application SHA-256 |
| --- | ---: | ---: | --- |
| Panel10 | 6,770,336 | 45,408 | `5733054cbb2192fbb7a2f2a7b71dec5a950baea53cf81e42d86028af335a03bd` |
| Guition panels3 | 4,660,112 | 2,155,632 | `b219a5f628b4bb81ca667653b6b918aac1ff4112ef5876d74b8f110c1ec4e4f2` |
