<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel10 KNX preview validation

The 2026-12-06 COM24 test repeated the [KNX Web preview](knx-web-preview.md)
measurement after the editor began scheduling one overdue poll when a slow
batch finishes. Both trials used the same Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1
(P4 revision 3.2), layout and 302-object registry.

## Image and boot

Both Panel10 builds report v0.9.2 and `622b2ec7-dirty`. The image, boot log
and served JavaScript distinguish them.

| SHA-256 check | Value |
| --- | --- |
| Previous application | `71390e5e24a7538a756cc0dc378d18d47af0f97d9bd547b843ab0dd1a88ff1d9` |
| New application | `674986f2f132a1fd50112022441ae05dd461b73d28f8853b760882adc4d18ad2` |
| Matching ELF | `380e86077a780227f0a0a65e5185eb9011b038b9859578b531e7601c6c19560e` |
| Entire `ota_0` readback | `b52b9fb098383d896ffb6525269be0c78e772ab46981bea1942791bd2375d477` |

Authenticated HTTP, USB identity, chip revision, MAC, partition table and
OTA selection agreed. The 32 MiB pre-write backup reused blocks only on a
fresh device MD5 match. Changed blocks came from COM24. Full-device MD5
and SHA-256 on disk verified the backup and the old slot. The stored
layout, registry and extended font matched the expected data.

Only sectors `0x20000` through `0x691fff` were written. All 6,815,744 slot
bytes matched the **6,757,744-byte** application and the unchanged tail.
Each OTA slot has **58,000 bytes** of headroom. Before reset, full-device
MD5 matched the backup with only the application bytes replaced.

Serial boot selected `0x20000` and printed ELF prefix `380e86077`. The
application descriptor timestamp was 07:13:47. The API build time changed
from 06:20:27 to 07:13:51. The downloaded `app.c6fc413c84999a67.js` matched
the archived script after decompression.

## Measurement

The operator confirmed isolation of the panel, PC and fallback paths.
Only the multicast endpoint and KNX enable flag were changed. No layout
was saved. Initial reads stayed off. Two independent, visible headless
Chrome 158 contexts shared an administrator session and loaded the editor
directly from the panel. The selected page had 14 widgets watching 17 IDs.

After warm-up, the PC sent 100 single DPT-5.001 GroupValueResponses over
private multicast with TTL 1 to a read-only dimming feedback address.
Both trials used the same value cycle (0, 60, 20, 100, 40, 80 percent)
and randomized delay sequence. After each submission the test waited
up to 8 s for both windows. No main sample was retransmitted.

The host's monotonic clock measured UDP submission to receipt of each
browser notification after a visible gauge update and two animation frames.
The paired time is the slower window for each report. P95 uses the nearest
rank. These times include browser scheduling and notification overhead.

## Results

**Both windows updated within 500 ms for 96 of 100 reports.** Paired P95
fell by 240.8 ms (34.6%) and met the candidate target in this run.
The maximum increased. The two successive Wi-Fi trials had different
request timings and timer phases, so the change in P95 cannot be attributed
entirely to the new schedule.

| Paired metric | Previous | New |
| --- | ---: | ---: |
| Median | 357.83 ms | 306.28 ms |
| P95 | 695.98 ms | 455.18 ms |
| Maximum | 2,542.91 ms | 2,929.71 ms |
| Both under 500 ms | 89 / 100 | 96 / 100 |
| Missing in either window | 0 | 0 |
| Incremental GETs (A + B) | 405 + 408 | 409 + 409 |
| Sampling duration | 149.16 s | 149.06 s |
| Combined GETs/s | 5.45 | 5.49 |

Each window fetched 16 directory pages on entry. All 818 incremental GETs
in the new sampling interval returned HTTP 200. Neither window reloaded
the directory during sampling. Both showed 100 consecutive revisions with
matching gauge and light values. A's P95 was 454.67 ms and B's was
449.68 ms. Reports 1, 14, 74 and 94 exceeded the 500 ms target in at
least one window. They account for 7 of 200 individual window readings
over target, compared with 13 readings across 11 reports previously.
Neither run reached the 8 s sample timeout. Report 74 in A took 325.5 ms
to start the update GET, 2,583.5 ms for the GET and 20.7 ms to notify the host.

## Polling after a slow response

The host recorded the gap from a completed GET taking more than 350 ms
to the next GET in the same window. Both requests had offset zero,
HTTP 200 and the same watch mask. This includes unchanged responses.

| Host observation | Previous | New |
| --- | ---: | ---: |
| Slow GETs with a successor | 26 | 11 |
| Median gap | 248.40 ms | 9.16 ms |
| P95 gap | 336.76 ms | 26.27 ms |
| Gap below 50 ms | 2 / 26 | 11 / 11 |

In the new run a browser observer timestamped each poll and settlement
of its original promise without changing the timer. All 818 batches
matched the GETs by window, order and cursor. Ten exceeded 350 ms in
the browser. One borderline GET in B measured 354.29 ms between host
notifications and 346.70 ms in the browser.

After those ten long batches the next poll started within 2.3 ms
(median 0.1 ms). No batches overlapped in either window. All successive
starts were at least 350 ms apart, including after the longest batch
(2,598.6 ms). The editor made one overdue check without a burst of
catch-up requests. A long HTTP response can still delay a displayed value.

Serial logged three HTTP `accept (113)` errors, also seen in the
previous capture. No main-sample GET or feedback was lost. The logs
do not identify the affected sockets or establish the cause of the delays.

## Recovery and data retention

- Disabling KNX cleared the live 100% reading in both windows. Within
  3.12 s of re-enabling, both had reloaded the directory and displayed
  `--` without feedback. The routing epoch advanced from 2 to 3 and the
  registry generation from 3 through 4 to 5. A fresh 0% appeared in
  341 ms in A and 303 ms in B.
- Taking A offline in Chrome cleared its reading. B displayed 60% in
  334 ms. A picked up 60% within 4.69 s of coming back online without
  a page reload or another telegram. Both then displayed a fresh 20%.
- The device counted 105 received (two warm-ups, 100 samples, three
  recovery checks), zero sent and zero rejected. KNX was disabled before
  restoring the original endpoint. The registry and layout matched
  their pre-write bytes, including all 10 pages, 59 widgets and two
  graph bindings. There were no local graph samples to compare.
- Login protection, users, camera, theme, language, cloud pairing,
  assistant preferences and font status matched. The settings response
  differed only in local time and Wi-Fi signal strength.
- The 272.829 s serial capture contained one application boot. At
  292 s uptime, the boot sequence was still 305 (304 before flashing),
  `ota_0` was valid, OTA idle and C6 still at 3.1.0. No rollback or
  retained crash report was observed.

The panel stayed on Wi-Fi. Physical link loss, a real actuator, optical
display latency and bursts of overlapping feedback remain untested.
Flash backups, serial logs and per-window traces stay local.
