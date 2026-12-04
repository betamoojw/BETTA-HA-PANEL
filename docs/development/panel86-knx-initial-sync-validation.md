<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel86 KNX initial sync validation

On 2026-12-03, the [Waveshare ETH-2RO](../hardware/panel86.md) on COM27
(P4 v1.3) ran `ceab8e7b` on Ethernet. The owner confirmed that the panel and the
Windows observer's Wi-Fi were isolated from operational KNX networks.
The [initial sync guide](knx-initial-sync.md) documents the separate
virtual-clock results of 600 ms between reads and 36 s per pass.

## Image and startup

USB identity, chip revision 103, device ID, Ethernet address, partition table
and active slot matched the bench records. The Windows ESP-IDF 6.1.1 image
identifies as `betta-ha-panel-86-v1` v0.9.2, revisions 100–199.

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Application | 6,577,232 | `ee05b1209b217f9fbc0256c90957d0267e6f558f043c70455001e790d8fc023b` |
| Entire `ota_0` readback | 6,815,744 | `65e190bcdeb1d86292cbd40070a371ab6f93335ee38f4ebd19900e7537b0485e` |

The 32 MiB backup combined freshly read blocks and device-verified archived
blocks. The whole-device MD5 and local SHA-256 checks passed. The factory
backup was preserved. Only `ota_0` at `0x20000` was flashed. Readback matched
the BIN, 944 erased padding bytes and 237,568 unchanged tail bytes. Each OTA
slot has 238,512 bytes of headroom. A whole-device check before reset confirmed
that the other sectors were unchanged.

The editor reported `ceab8e7b`, build time 20:06:18 and valid `ota_0`
after flashing, cold start and restoration. No rollback occurred. In the
first 143.808 s the three LCD probes selected JD9365DA, the splash closed,
and Ethernet acquired an address. There were 11 previously seen MAC type 0
errors, zero LVGL lock timeouts and no watchdog reset. Both images contain
the same C6 3.1.0 binary. The owner chose to keep Wi-Fi unconfigured.
The installed C6 version was unavailable. Neither boot logged a C6 update.

## Silent responder

With KNX disabled, the device editor imported a copy of the shipped registry
with only the multicast group and UDP port changed. Reloads matched all 302
objects and permissions, 61 selected addresses, 500 ms minimum, 3 s timeout
and zero retries. The owner removed power for at least 10 s. USB disappeared
for 19.48 s and the reset reason was `power_on`.

| Trigger | Panel sends | Reads captured | Shortest receive gap | First to last received | Send gaps verified ≥500 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cold start | 61 | 61 | 587.314 ms | 36.077 s | 40/60 |
| Cable replug 2 | 61 | 61 | 28.975 ms | 35.999 s | 56/60 |
| KNX off/on, cable connected | 61 | 61 | 247.458 ms | 36.000 s | 47/60 |

Each complete capture matched the selected addresses in order, once each,
with no writes, retries or rejected sends and over 12 s of silence afterwards.
The observer captured 59/61 in preflight, 0/61 on replug 1 and 60/61 on
replug 3. Those runs cannot verify every destination. All three cable drops
logged multicast leave error 125, then DHCP recovery and a new Routing
membership at the same IP. The panel stayed powered.

The Wi-Fi observer sampled the Windows monotonic clock after `recvfrom`.
Some packets arrived together during HTTP delays. To bound each send,
the observer polled `GET /api/knx`. The worker holds the status lock
across the send and counter increment.

- Lower bound — the start of the last request that saw the old count.
- Upper bound — the earlier of datagram receipt and the end of the first
  request that saw the increment.

Subtracting the previous upper bound from the next lower bound verified
all 60 adjacent address pairs at least once across cold start and replug 2.
**No single run independently verified all 60 gaps.** None proved a send gap
below 500 ms. The worker checks the interval after the previous send returns.
For a full timing check, timestamp traffic at the panel's Ethernet port.

## Feedback and display timing

The initial hand-built layout omitted `entity_id`. It saved successfully,
but the LCD loaded zero sensors. Setting `"entity_id": ""` alongside each
KNX binding in the temporary layout allowed all three sensors to load.

The responder sent two GroupValueResponses. The panel sent 60 distinct reads
and no writes. Taking receipt of the first read (`1/0/2`) as time zero,
the Early response at +0.32 ms suppressed the scheduled read to `2/0/4`.
The observer saw the Silent and Late reads at +1.199 s and +1.805 s.
The responder sent the Late value at +40.563 s, 38.758 s after its read
and 5.088 s after the last read.

| Group | Display | Response to preview | Response to physical observation, upper bound |
| --- | --- | ---: | ---: |
| Early `2/0/4` | 0% | 4.335–4.374 s | 26.330 s |
| Late `2/0/2` | 61.96% rounded to 62% | 3.836–3.874 s | 5.508 s |
| Silent `1/0/6` | Preview `--`, LCD `unavailable` | No response | No reading |

Table times start at each response send call. The panel's receive counter
advanced within 60 ms and 57 ms respectively. The corresponding
`last_update_ms` values were 1,775,404 and 1,815,968 ms since boot.
Browser animation frames bracketed the preview change with a 4.81 ms
clock calibration window. The editor polls every 5 s.
The owner tapped after seeing each new value. The upper bounds include reaction
and serial delivery. The network popup obscured the first Early screenshot.
A later screenshot showed 0%. An LVGL screenshot already showed 62% within
508 ms. **Optical latency was unmeasured** without synchronized video.

On replug 3 the owner confirmed that all three readings disappeared or
remained absent. The LVGL snapshot and a freshly opened editor agreed.
Both previous values and timestamps remained cached with
`live_feedback=false`. No object acquired a `last_command`.

## Restoration

The editor backups matched except for export time. The empty layout and
enabled KNX with zero objects were restored. The default flip clock returned.
Account and assistant settings were unchanged, including pairing. Both relays
remained off and RS485 at 115200. Restoring the default registry created an
explicit file. The backup contained no graph samples to compare.

After closing COM27, uptime continued to increase and the post-cold-boot
counters stayed at 365 sends, two received responses and zero rejections.
There were no new retained crash reports.
