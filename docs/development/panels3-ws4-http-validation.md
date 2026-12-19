<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Waveshare S3 LCD-4 LAN transfers

On 2026-12-19 the [WS4 touch panel](../hardware/panels3-ws4.md) on COM29 opened two editors over
its saved Wi-Fi connection. The owner chose a LAN-only retest. The setup AP stayed off.
The [16 handshake timeouts on the earlier build](panels3-ws4-wifi-validation.md#phone-setup-and-network-checks)
concern a phone joining that AP. This run cannot establish whether they recur.

## Image and data checks

The USB identity, station MAC and ROM MAC agreed. The ESP32-S3 revision was 0.2 with 16 MiB flash.
The application identified the control wiring as V2/V3. The old `ota_0` matched the complete
`f5a95737` slot from the preceding installation. The running image was valid before the change.

Before entering download mode, the host saved the layout, configuration, KNX registry, task list,
OTA status and logs. No crash report was present. The full flash backup passed on-chip digest and
on-disk checks. An offline filesystem read confirmed the saved Wi-Fi and empty layout.
The KNX enable flag was checked separately in NVS. There were no chart history files.

Only the application at `0x20000` was written. Three USB blocks during backup and one during
readback needed smaller transfer sizes. The complete readback matched the expected 16 MiB image
before reset. The 6,815,744-byte slot matched the new BIN plus erased padding. All 9,961,472 bytes
outside it were unchanged, including the bootloader, partition table, OTA selection and user data.

| Artifact | SHA-256 |
| --- | --- |
| Full backup | `6aecc878d5a32f293b5b84a9374155c8e24c102eafceb092564995ed2ae3c631` |
| New application | `1274cba12303c893cda5813beb80bd3e35d6f15222352d9d197ef099209899c0` |
| New full slot | `4bc7f3658b53af29c9f4ece22a55546daa52b36b172bbd93799f86529ad5ce2d` |
| Full readback | `d3a33ebec450c778dc85b21d25b6b7ff2b5165b106cbb1045878f8084e6a2ce5` |

Serial time is relative to the host reset command. The bootloader selected `0x20000` at +0.896 s.
The ELF prefix `33d659afe` matched the archived ELF and the BIN descriptor. The API reported
`betta-ha-panel-s3-ws4` v0.9.2, `d32a085e-dirty`, build time 18:57:13. The driver logged ST7701S
at 480 × 480, 16 MHz, two five-line bounce buffers and GT911. The station obtained its address at
+10.725 s. HTTP started at +10.748 s. At +15.546 s OTA reported an already valid application.

## Concurrent editor loads

Two independent headless Chrome sessions on the LAN started cold loads within 8 ms of each other.
Only GETs to this panel were allowed. Timings use the host monotonic clock. The editor endpoint
was a successful layout read and a visible layout tab. No physical display timing was measured.

| Measurement | Window 1 | Window 2 |
| --- | ---: | ---: |
| Editor ready (ms) | 3,269 | 4,158 |
| Script request through completion (ms) | 1,726 | 2,602 |
| Completed HTTP 200 requests | 16 | 15 |
| Failed requests or page exceptions | 0 | 0 |

Each window received gzip HTML, CSS and JavaScript with the expected compressed lengths of
28,744, 49,309 and 548,442 bytes. All six decoded bodies matched their embedded SHA-256 digests.
While both script requests were outstanding, a separate LAN client received `/favicon.ico` (204)
in 294 ms and `/api/version` (200) in 188 ms. These requests are separate from the panel's self-check.

## Slow reader and loopback check

At +103 s one LAN client paced a single script download to the earlier 8.501 s transfer time.
The entire 548,442-byte gzip file matched the archived digest and decoded to 2,047,764 bytes.
The observed 8.569 s includes the intentional pacing. It does not measure maximum throughput.

At device uptimes 102 and 109 s during that download, `/api/version?tasks=1` returned in
103 and 59 ms. The network watchdog's cumulative run counter advanced from 13,692 to 20,397.
Both reads reported `http_self_probe=1` and `http_fail_s=0`. The sender's counter advanced again
by the post-download read. The watchdog checks the loopback favicon every cycle with a 4 s timeout.
Its status is the latest result. The API does not expose an exact probe count or individual latency.

## Serial record and a later connection reset

COM29 stayed open for **627.514 s** with 163 log lines, no read exception and one boot. The last line
arrived at +575.409 s. All 25 scheduled version reads returned 200. The median was 65.25 ms.
The first five reads showed `http_self_probe=-1`. At uptime 13 s the watchdog task was not listed yet.
The 13 s failure and link-down counters reflect zero-initialized timestamps before `net_wd_init()`.
At 31 s both were zero. All 20 samples from 65 to 603 s reported probe success and zero failure seconds.

| Host time from reset | Evidence |
| --- | --- |
| About +427 and +457 s | Two plain version reads took 1,791 and 1,714 ms. |
| About +486.6 to +498.0 s | The scheduled `GET /api/version` took 11,383.42 ms. HTTP 200, all 3,520 bytes parsed, `uptime_s=490`. |
| Around +491 s | A separate PC snapshot started with `GET /api/version?tasks=1`. Windows reported 10054 while waiting for headers. The saved task list is from a later successful read at uptime 563 s. |
| +491.795 / +492.334 / +492.337 / +492.344 s | Receive error 104, send error 104, URI handler failure, receive error 104, in order. |
| About +517 s | The next scheduled query returned 200 in 90.01 ms. |
| +611 s | Two fresh editors opened in 2,168 and 2,663 ms. All 31 browser requests returned 200. |

Error 104 means a TCP connection reset. Three error lines do not count distinct clients. The log
has no URI, socket ID or peer port. The snapshot directory creation time only approximates its start.
The failed send cannot explain a truncated scheduled response because that body arrived intact.
No `Editor send failed`, HTTP client timeout warning or watchdog restart was recorded. Neither
automated browser run nor the paced download overlapped the resets. In the second run both windows
verified all three assets. The parallel favicon and version reads took 94 and 90 ms.

### Where the 11.383 seconds went

The PC timed a fresh TCP connection through the last body byte. Its seven-second socket timeout
applied to each blocking operation. The capture has no separate connect, header or body timings.
The version handler records whole seconds near the end of JSON assembly, before CPU sampling,
serialization and sending. The plain GET skips the optional task list.

For each sample with uptime `u`, the device timer origin lies between `start - u - 1` and
`finish - u`. Intersecting all 25 windows puts the slow sample's uptime read roughly **4.4–6.1 s**
after the PC started and **5.2–6.9 s** before completion. These are estimates assuming stable
clocks, using the PC request and sample timestamps. They include transport and scheduling.
Over the wider uptime 305–563 s interval, HTTPD accumulated 1.816 s of CPU time and the asset
sender 0.013 s. Those counters cover other requests too. They cannot locate blocked time.

| Device uptime (s) | Free internal (B) | Internal minimum (B) | Largest internal block (B) | Free PSRAM (B) |
| ---: | ---: | ---: | ---: | ---: |
| 455 | 91,843 | 25,028 | 47,104 | 1,697,292 |
| 490 | 90,115 | 25,028 | 47,104 | 1,673,820 |
| 515 | 93,559 | 25,028 | 47,104 | 1,700,664 |

The internal low watermark was still 25,028 bytes at uptime 603 s. The lower final value below
was observed after the second browser pair. No sample counts open sockets or measures DMA headroom.
The readings show recovery, with no evidence of sustained heap loss or allocation failure here.

## Memory and configuration

| Measurement | Bytes |
| --- | ---: |
| Free internal heap at the final read | 93,343 |
| Largest free internal block at the final read | 47,104 |
| Internal low watermark after the first two loads / at the final read | 25,028 / 22,060 |
| Final free PSRAM | 1,203,348 |
| External `web_assets` stack allocation / minimum remaining | 5,120 / 3,668 |
| Minimum remaining HTTPD / Wi-Fi / network watchdog stack | 9,352 / 3,768 / 4,204 |

The sender first appeared at uptime 38 s. Its minimum remaining stack stayed at 3,668 bytes through
the second pair of loads. The earlier `f5a95737` minimum internal heap was 26,296 bytes under different
traffic. The watermark combines regional minima. Neither a per-transfer allocation cost nor available
DMA memory can be inferred from it. No `wifi:m f auth`, OTA mapping error or `ESP_ERR_NO_MEM` was logged.

The owner confirmed using the editor during the run. A settings save at +382.971 s changed the
time zone to Asia/Shanghai. The final date pattern was `Y/M/D`. Both selections were retained.
The test clients issued no configuration changes. The saved network remained on DHCP with automatic
AP policy and the AP inactive. No station disconnect, reconnect attempt or hard recovery was counted.
The layout and empty KNX registry were byte-identical, KNX remained enabled with zero sends, and
the authentication state and other exposed settings matched. No graph samples existed to compare.
At uptime 621 s the same build was running on valid `ota_0` with no rollback or retained crash.

## Offline follow-up

On Windows loopback a synthetic server deliberately waited 5.20 s before headers and another
6.18 s before completing a 3,520-byte body. With a seven-second socket timeout, the PC received
200 in 11.382 s while a different connection reset with 10054. Without that connection it took
11.383 s. This checks the client's timing semantics. The delays were injected. The cause of the
LAN delays and the origin of each reset remain open.

The production HTTP guard returned the simulated send error and released its request slot and
authentication context on five successive failures. ESP-IDF 6.1.1 closes failed synchronous
sessions. The version handler frees its JSON tree before sending and frees its payload on either
result. Large WS4 assets take a different path. The sender shuts down only the incomplete socket,
then completes the asynchronous request. In the host harness a failed script transfer left the
queued stylesheet and favicon probe working, with no pending copies after draining the queue.

### Editor polling

The archived editor allowed overlapping periodic requests. In two Chrome windows (1,440 and
390 pixels wide), replaying the timer callbacks over 11.383 simulated seconds while holding
responses produced four Device reads per window. Releasing them newest first let a 10% CPU
sample replace 40%. The five-second brightness timer issued three reads with a populated,
visible status line. The default empty line stayed hidden and issued none. The scheduled COM29
read came from a separate PC monitor. There is no trace of the owner's active browser tab.

Device and Display now share one pending periodic version read per editor through JSON decoding.
Timer ticks skip a busy read. A 15 s deadline bounds a stalled poll. Restart and crash removal
request fresh data, and logout invalidates the old response. Bootstrap, OTA, watchdog probing,
server timeouts and the RGB and memory settings are unchanged.

The same two-window replay using the rebuilt BIN held one request per window in each case.
Both windows displayed the next sample after completion. The test used extracted HTML, JavaScript
and CSS with synthetic responses and timer ticks. It did not measure LAN latency. Node tests also
covered body read failure, deadline expiry, logout and a late response after a forced refresh.
All 822 Web tests, the Web checks, seven S3 configuration tests and the targeted host tests passed.

### Offline build

The Windows build used `scripts/build.ps1 panels3-ws4 build` with ESP-IDF 6.1.1.
The effective configuration, S3 dependency lock and binary partition table matched the archive.
Both images carry `d32a085e-dirty`. Identify the candidate by its application digest and API stamp.

| Image | API time on 2026-12-19 | Application (B) | Free per OTA slot (B) | Gzip JavaScript (B) |
| --- | --- | ---: | ---: | ---: |
| COM29, `1274cba1` | 18:57:13 | 4,642,304 | 2,173,440 | 548,442 |
| Polling change, `d957bea0` | 19:43:11 | 4,642,416 | 2,173,328 | 548,559 |

Candidate SHA-256 is `d957bea0cffa47100ff870c10e92a71b144a61009619bbfe55e65a3fb95dd2ba`.
Only `.flash.rodata` grew among allocated ELF sections (+112 bytes). Static RAM sizes were unchanged.

## COM29 LAN retest of d957bea0

On 2026-12-19 the station, USB and ROM identities matched the same V2/V3 touch panel.
The running `1274cba1` occupied valid `ota_0`. Its slot still matched the previous readback.
The host saved the HTTP data and the full 16 MiB flash before writing. On-chip digests and
local readback checks covered both the application and data. The offline filesystem held
settings and an empty layout. The KNX enable flag matched NVS and the registry had no objects.

Only `ota_0` was programmed. One USB block on backup and two on readback needed smaller
transfer sizes. The entire 6,815,744-byte slot matched the candidate plus erased padding.
All 9,961,472 bytes outside it matched the backup before reset.

| Artifact | SHA-256 |
| --- | --- |
| Full backup | `cccadc06dca9b24bf65e9ede2bc0da9b1328e63a3689031eb78650b36e7ecbbb` |
| New full slot | `80c90ee98e08bb0368d0ac65f0c9e678277b5b4b10630eeb4c4a95ed832f7162` |
| Full readback | `b99224a28a85416f32dd8f9f03d4330a3547ad7d71d89997894eceaa269f774f` |

The bootloader selected `0x20000`. The logged ELF prefix `6a7c654d1` matched the archived ELF
and application descriptor. The driver reported ST7701S, 480 × 480 at 16 MHz with two five-line
bounce buffers. At +9.293 s Wi-Fi reported reason 201, `WIFI_REASON_NO_AP_FOUND` in ESP-IDF
6.1.1. The panel scheduled a retry after 500 ms, obtained its DHCP address at +13.567 s and
started HTTP at +13.593 s. The API reported the 19:43:11 build and valid `ota_0`.

### Device page polling

Two independent Chrome contexts used only LAN GETs. In both, the decoded HTML, CSS and JavaScript
matched the archived BIN. Window A stayed on Device. B loaded the editor between the two 210 s
intervals. Each visible page used its own normal three-second timer. Counts use request start time.
Durations run from browser interception to transfer completion on a host monotonic clock.
P95 uses nearest rank. Separate PC probes and initial loads are excluded.

| Interval | Version GETs (200) | Median (ms) | P95 (ms) | Max (ms) | Median free internal (B) | Internal low (B) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| +100–310 s, A | 69 | 54.28 | 166.56 | 4,341.15 | 92,783 | 29,756 |
| +340–550 s, A and B | 140 | 46.34 | 74.29 | 385.17 | 91,599 | 26,856 |

The two windows each completed 70 reads with P95 of 70.39 and 78.23 ms. Their timers were
about one second apart. At most one version read was outstanding even across the two windows.
Including other endpoints, both intervals peaked at two concurrent requests (116 and 233 GETs).
All 424 browser requests including load and transitions returned 200. Both contexts drained.
All 209 timed version reads reused connections and reported a 47,104-byte largest internal block.
The lower dual-window P95 describes these samples only. The trials ran sequentially.

At +162.675 s Chrome received the full headers in 148 ms but needed another 2.718 s for the body.
At +231.683 s the first header bytes arrived in 103 ms and headers completed at 4.277 s. That
request finished at +236.025 s. The next poll started at +237.679 s, a 5.995 s start gap.
One tick was skipped. A settings GET completed in 306 ms during the wait. Both slow reads reused
connections and returned 200. These timings locate the waits but cannot identify a TCP, radio
or server cause.

In a separate run two fresh editors held five pairs of periodic requests at the browser until
both were ready. The host released each pair within 0.37 ms. Client transfers overlapped for
39–68 ms per pair, still with at most one poll per window. All ten returned 200 in a median
56.47 ms and at most 69.78 ms from release, excluding the deliberate wait. All 71 browser GETs
in this run returned 200. This establishes client concurrency only.

### Independent checks and limits

The PC used fresh connections. All 11 plain reads (median 110.97 ms, max 181.07 ms) and 13
task-list reads (median 167.98 ms, max 2,131.86 ms) returned 200. The plain GET at +486.000 s
finished in 181.07 ms, well before the task-list GET at +490.500 s, which took 72.81 ms.
All nine browser polls starting between +486 and +499 s succeeded. The previous 11.383 s delay
and overlapping reset did not recur. The previous build lacked matching sustained browser
intervals. A connection-level trace is still needed if a reset recurs.

COM29 remained open for **655.465 s** without a read exception. It recorded one boot and 158
lines, the last at +199.640 s. No receive or send error 104, failed URI handler, authentication
frame error or `ESP_ERR_NO_MEM` appeared. The first two PC probes reported self-check pending.
All 22 from +66 s onward reported success and zero failure seconds. No further disconnect was
counted. AP access and recovery after a failed poll were outside this LAN test.

At +66 s before opening Chrome, internal free memory was 95,611 B and its minimum was 39,436 B.
The cumulative minimum reached 23,720 B by the extra browser pair. At +636 s after both closed,
94,167 B were free internally, the largest block was 47,104 B and free PSRAM was 1,704,368 B.
Stack minima in bytes were 3,664 for `web_assets`, 10,320 for `httpd`, 3,768 for Wi-Fi and
4,192 for the network watchdog. These samples do not measure open socket counts.

At uptime 644 s the same build still ran on valid `ota_0` with no rollback or retained crash.
The saved settings and session matched. Only live time and signal strength differed in settings.
DHCP and automatic AP policy were retained with the AP off. Layout and KNX registry bytes matched.
KNX remained enabled with zero objects and zero sends. There were no chart samples to compare.
