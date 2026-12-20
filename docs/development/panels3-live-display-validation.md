<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# S3 Live Display validation

Guition ESP32-S3-4848S040, COM18, `192.168.71.77`, 2026-11-18.
The [November 17 image](panels3-auth-png-validation.md#live-display-follow-up)
reported `remote_display: false` after its one-time mirror setup timed out.
Its connection budget exceeded this unit's measured free PSRAM.

On the 19:21:36 image two post-startup browser connections received complete first
frames. Local touch revoked control while viewing continued. The owner confirmed
remote navigation separately. The [20:43:05 trial](#installation-of-the-204305-image)
tested clicks during startup.

## Application image

| Item | Archived build |
| --- | --- |
| Firmware source | `5340a748-dirty` |
| Build stamp | `Nov 18 2026 19:21:36`, ESP-IDF v6.1 |
| Application size | 4,582,960 bytes |
| Application SHA256 | `09e09f25dd2dee2f61c553cdf85180e24535ed9fa0195fee308609781221a579` |
| ELF SHA256 | `0487b8e67a86fceb12a39171e0bcc41719e7ca27ed93829bf29256dc6c7eb319` |

## Before the update

Before opening COM18, two authenticated HTTP snapshots saved version, layout, settings,
theme, OTA status, recent logs and reboot history. Boot 128 reported normal mode,
no retained crashes and `remote_display: false`. Both showed 1,392,184 bytes of free PSRAM.

The identical 3,186-byte layouts had five pages, 13 widgets, no Graph and SHA256
`aa13870324a9cb46ecabd7fba863e6675cff40afb4797508ee2c0eee304044d7`.
A read-only LittleFS backup mount found no `/graphs` directory or graph payload.
Only local time changed between settings reads. The baseline used English,
`America/New_York`, 12-hour time, night hours 22:00–06:00, login protection and
`dark_v2`. The flip saver used 60 seconds, 15% brightness and screen-off after 300 seconds.

## Flash and boot

COM18 identified ESP32-S3 revision 0.2 for both installs. Device digests verified
the installed applications and backups of the first 128 KiB (including NVS and OTA
metadata), 256 KiB coredump partition and full 2,752,512-byte LittleFS. This covered
any panel-only history, though neither copy contained a graph directory or payload.
Only active `ota_1` at `0x6A0000` was written. Both installs verified the new image,
unchanged protected regions and untouched 6,815,744-byte `ota_0`, retaining OTA metadata.

On the first install the ROM identified the chip. The prior 4,581,200-byte image matched
the archive and each backup's MD5 matched the device. Digest checks ran again before boot.
The bootloader loaded `0x6A0000` with archived ELF prefix `0487b8e67`. HTTP started
on port 80 and GT911 initialized at I²C `0x5D`. At uptime 33 s boot 129 reported
the expected source and 19:21:36 stamp, valid OTA, normal mode, Home Assistant
authentication `ok` and both mirror support and runtime readiness true.

The original serial handle captured 815.18 s from reset with one ROM boot header,
no panic or reboot, 55 LVGL lock timeouts, a deferred splash hide, 14 Home Assistant
energy-preference warnings and one RGB DMA ISR recovery. No Live Display initialization
deferral message appeared in this interval.

## First frame and memory

An authenticated client obtained a ticket (HTTP 200) and WebSocket upgrade (HTTP 101).
The panel advertised 480 × 480 RGB565LE and 16 KiB packets. The client acknowledged
the first 225-tile frame (sequence 1, base 0) after 467,550 binary bytes, comprising
460,800 pixel bytes and 225 headers of 30 bytes.

| Protocol checkpoint | Uptime (s) | Free internal (B) | Largest internal block (B) | Free PSRAM (B) |
| --- | ---: | ---: | ---: | ---: |
| Before connection | 164 | 36,991 | 16,384 | 1,392,384 |
| Viewer connected | 165 | 36,479 | 16,384 | 912,328 |
| After disconnect | 167 | 36,779 | 16,384 | 1,392,360 |

Free PSRAM fell by 480,056 bytes and recovered 480,032 on disconnect, within
24 bytes of baseline. Other tasks and diagnostic requests contribute to these samples.

## Browser mirror

Clicking **Live Display** immediately in the authenticated English editor opened a socket
that closed after 95 ms without a recorded hello. A [follow-up](#early-tab-selection)
reproduced the first-frame timeout on the same image.

After workspace navigation restored, both viewing-only sessions obtained HTTP 200 tickets
and HTTP 101 upgrades. A full 225-tile frame was acknowledged after 3.610 s. **Disconnect**
then **Connect** started a new epoch with a complete first frame after 3.044 s.

![Live Display browser capture of the Guition flip saver at 07:13:55 AM on Wednesday, November 18](../img/development/panels3-live-display-first-frame.png)

The native 480 × 480 live RGB565 canvas shows centered flip digits, English weekday/date
and AM. Reconnect showed 07:14:00 AM. Over 67.552 s the viewer acknowledged one keyframe
and 34 deltas (2–225 changed tiles each) with valid sequence and base chain. Gaps between
acknowledgements had a median of 0.625 s and maximum of 5.261 s. The interval included
scheduled screen-off. Two subsequent captures were identical.

| Browser checkpoint | Free internal (B) | Largest internal block (B) | Free PSRAM (B) |
| --- | ---: | ---: | ---: |
| Before connecting | 35,051 | 16,384 | 1,387,148 |
| First frame visible | 35,303 | 16,384 | 905,640 |
| After first disconnect | 35,547 | 16,384 | 1,383,188 |
| Reconnected | 36,239 | 16,384 | 905,216 |
| After final disconnect | 35,639 | 14,848 | 1,404,120 |

## Touch

- **Local priority.** With administrator control enabled, the owner tapped the panel
  and confirmed it woke. Successive heartbeat replies 0.348 s apart changed control
  from true to false. The checkbox cleared, the same socket stayed open for viewing
  and the next dashboard capture showed Energy. Exported touch counters remained
  zero. Evidence comes from the owner's observation and the live control lease.
- **Remote navigation.** An automated navigation tap failed its coordinate assertion
  with no recorded pointer messages. On retry the owner's separate viewer held the
  single session. The automated editor showed the occupied-viewer message (HTTP 409).
  The owner observed a physical page change after **Enable control** and a navigation
  tap in their own browser, then disconnected.

## Final configuration and scope

At uptime 772 s boot 129 still reported valid OTA, mirror support and readiness,
and no retained crash. Layout bytes and full theme JSON including `dark_v2` matched.
Only local time and Wi-Fi signal changed in the complete settings responses. Anonymous
layout access returned HTTP 401. Separate native PNGs showed the dated English clock
advance from 07:21:10 to 07:21:26 AM.

This dashboard trial excluded populated graph replay, forced low-memory rejection,
alternate rotations, new OTA rollback and long-running mirror use. Private raw captures,
settings, flash backups and scoped transaction and serial logs are in
`.local/validation/panels3-live-display-com18-2026-11-18/`.

## Early tab selection

On November 18 Chrome opened the authenticated 19:21:36 editor in a fresh tab
remembering Settings → Display. Holding one completed startup read until mirror
WebSocket creation exposed two ways to close the viewer before its first frame
acknowledgement. Both session requests returned HTTP 200.

| Released response | Navigation call | Socket creation to browser close call |
| --- | --- | ---: |
| `/api/settings` | `startEditor` selected Layout after hello and start of the 225-tile keyframe. | 1,945 ms |
| `/api/ha/diagnostics` | `restoreEditorLocation` selected remembered Settings before hello. | 3 ms |

Both stacks reached viewer teardown through `setActivePane` and
`RemoteDisplay.setVisible(false)`. Leaving the pane closes its socket and cancels
reconnects by design. The original 95 ms attempt had no stack identifying the caller.

The revised editor reads the per-tab location on first navigation. A click selects
the pane immediately and preserves the remembered Settings section. Otherwise startup
restores Settings or Layout once. A reload with Live Display stored opens Layout
until the user requests a new viewer.

### Packaged editor with the installed panel

Chrome substituted only the new application's JavaScript bundle. The installed
19:21:36 firmware served login, tickets and the real 480 × 480 RGB565 stream.
With the same reads held and released, each row included **Disconnect** then
**Connect** in the same tab. Timings start at WebSocket creation.

| Startup response held | First acknowledged frame | First acknowledged frame after reconnect |
| --- | ---: | ---: |
| Settings | 2.040 s | 1.577 s |
| Home Assistant diagnostics | 1.542 s | 1.757 s |

All four sockets received a 225-tile keyframe (sequence 1, base 0) and stayed in
Live Display until **Disconnect**. Each reconnect used a new epoch. A separate
preliminary reconnect closed with code 1006 during a keyframe for an unknown reason.
The pane stayed selected and automatically retried. The probe waiting on socket 2
timed out after socket 3 had acknowledged a complete frame.

Before and after these viewing-only trials, layout SHA256, active theme and settings
matched the backup apart from live time and Wi-Fi signal. Anonymous layout access
returned HTTP 401 before login and after logout. Tests wrote no device configuration,
saved history or firmware partitions.

### Local regressions and build

Four regressions failed on the previous editor. The 20:43:05 editor passed 634 web
tests and web asset checks. Six cases covered both early clicks, disconnect before
the first frame, switching to Layout with a pending ticket, a late ticket after
reconnect and interrupted keyframe. Successes acknowledged a full 480 × 480 frame.

ESP-IDF v6.1 built `panels3` `v0.9.2-rc2` from `5340a748-dirty` at
`Nov 18 2026 20:43:05`. The 4,583,120-byte image had application SHA256
`8cfdfd87d2d0b38a325fbbeea681e08f69e49a9214a0e0bf69081d6eaa8a069e`,
the tested `app.d1a60e082bd49c49.js` and the 19:21:36 configuration and partition table.
The [subsequent COM18 trial](#installation-of-the-204305-image) served this editor from flash.
Local traces are in `.local/validation/panels3-live-display-startup-2026-11-18/`.

## Installation of the 20:43:05 image

Two authenticated exports confirmed boot 129, 19:21:36 on `ota_1` and the 3,186-byte
layout. The archive included settings, theme, version with tasks, device log, reboot
history and OTA status. COM18 also confirmed the partition table. Readback verified
the 4,583,120-byte write at `0x6A0000` and unchanged protected digests.

The bootloader loaded `0x6A0000` with ELF prefix `1ce70715c`. The panel acquired its
address, synchronized time, started HTTP on port 80 and initialized the GT911. OTA
remained valid. The ESP-IDF descriptor printed its older November 17 compile time.
The matching ELF and editor API confirmed boot 130 on `Nov 18 2026 20:43:05`, `v0.9.2-rc2`.

### Direct editor and mirror

Chrome used the panel login form. Each uncached reload fetched
`/js/app.d1a60e082bd49c49.js` (HTTP 200) with the archived decompressed SHA256
`de64753df803d9f072e2ea2009da81eae5a3ff36e0ed8d625328edbce78d493c`.
The first driver stopped at sign-in reload before opening a viewer. The completed
run waited for reload, then clicked by mouse with no script substitutions or read delays.
Both early clicks preceded startup. The pane appeared once per reload and stayed until
navigation away or browser closure. All three viewing-only sessions upgraded (HTTP 200 ticket, HTTP 101).

- **Settings → Display remembered.** Clicked Live Display 5.7 ms after it appeared.
  The original socket acknowledged 225 tiles (467,550 bytes including headers) 1.660 s
  after HTTP 101.
- **Layout remembered.** Clicked after 6.8 ms, then chose **Disconnect** during the
  first keyframe. Seven of 225 tiles arrived. Frame download stayed disabled with
  no acknowledgement and no new ticket through startup and another 2.009 s.
- **Connect.** A new epoch delivered a full keyframe 1.474 s after HTTP 101.
  In 65.023 s the same socket acknowledged 130 frames (one keyframe and 129 deltas)
  with valid sequence and base chain. It received 221 heartbeat replies. The largest
  acknowledgement gap was 0.821 s. The flip clock advanced from 08:01:56 AM to 08:03:02 AM.

![Final 480 × 480 browser canvas from the reconnected Guition showing Wednesday, 2026-11-18, 08:03:02 AM](../img/development/panels3-live-display-204305-com18.png)

The 389 s serial capture recorded 61 LVGL lock failures. Dashboard startup accounted
for 53 (07:57:39.468–07:57:41.508, New York), with four more before the first viewer.
The last four (08:01:54.367–08:01:54.489) fell between the first socket closing and
third opening, around the partial-keyframe test. The first canvas file timestamp
(between ACK and close) and two timed settings reads aligned UART and browser clocks
within 0.8 s. The log lacks caller identity and cannot measure individual effects.

UART recorded HTTP socket errors and Home Assistant energy-preference warnings,
but no lock failures during the 130 acknowledged frames. The 169 idle replies included
polling and refresh waits. Busy capture requests a 200 ms retry on the same socket.
ACKs measure delivered frames only.

At uptime 343 s layout bytes and active theme matched. English, `America/New_York`,
12-hour time, 22:00 night start, 60-second flip saver and `dark_v2` were unchanged. Only local
time and Wi-Fi signal differed. After COM18 closed, uptime reached 431 s with valid OTA
and no retained crashes. Anonymous layout access returned HTTP 401 after logout.
This trial sent no remote input. Private backups, serial logs, protocol traces and
canvas captures are in `.local/validation/panels3-live-display-204305-com18-2026-11-18/`.

## Local review after the COM18 trial

Injected contention reproduced unnecessary heartbeat waits. Heartbeats now renew valid
control leases without the LVGL lock. Revocation or expiry discards queued input before
delivery. Opening the mirror checks geometry under the allocation lock. A repeated-row
test exposed an incomplete keyframe, so capture now checks every requested row.
All 12 Guition and 48 P4 host LVGL cases, 635 editor tests and six configuration tests passed.

The unflashed ESP-IDF v6.1 `panels3` build is stamped `Nov 18 2026 21:28:25` (4,583,184 bytes).
Its app SHA256 is `da54a707dc8ae92584729749456e5d343e2c3fdd24580bea5959bf93ee1c91ad`.
The embedded editor, partition table and SDK configuration match the 20:43:05 image.
See the [COM18 trial of clean commit 65d051b](panels3-live-display-65d051b-validation.md) for the next build.
