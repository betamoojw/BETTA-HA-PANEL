<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel86 I/O and network acceptance

Use one report per physical panel and firmware image. The [offline checks and JSON worksheet](panel86-acceptance-replay.md)
can be run using local files alone. The steps below are for a separately authorized, isolated bench session.

## Evidence already available

| Scope | Recorded result | Still requires a bench |
| --- | --- | --- |
| P4 v1.3, COM27, 2026-12-02, `44a8a116` | IP101 obtained a DHCP address. With the outputs unloaded, the API switched each channel separately and reported the other off. The empty RS485 port accepted `00 55 AA FF` at 9600 baud. Both commands ended off and the baud rate was restored to 115200. | Contact continuity, peer reception and a reply reaching the panel. No Wi-Fi station credentials were present. |
| Same v1.3, clean `ec7abea6` | Archived full-slot readback, valid `ota_0`, working wired editor, both output commands off and RS485 at 115200. The owner saw the boot logo, flip clock and Settings touch interaction. | Authenticated role matrix, dual-interface failover and KNX rebind. The archived session was in open-access mode. |
| Same v1.3, 2026-12-03, `ec7abea6-dirty` | The Ethernet icon and details worked on the physical LCD. A manual cable cycle restored the same IPv4 address 1.020 s after link up. See the [wired test below](#com27-wired-network-card). | Wi-Fi station fallback, physical KNX rebind, contact continuity and an independent RS485 reply. |
| Host and simulator | Driver and HTTP fixtures exercise GPIO/UART operations and rejection paths. Network fixtures cover lease preference/loss. KNX runs against a fake transport. The network-card simulator follows route changes. | Simulated pins, frames and routes supply software evidence only. |
| P4 v3.x | Separate firmware profile and host/build coverage. | A v3.x unit needs its own identity record and every field measurement below. |

See the [COM27 image and readback record](panel86-jd9365da-validation.md) and [board and port guide](../hardware/panel86.md).

### COM27 wired network card

On 2026-12-03 the `panel86-v1` working-tree build with ESP-IDF 6.1.1 reported `ec7abea6-dirty` and an editor build time of `07:41:05`. The 6,487,536-byte BIN had SHA-256 `48f2ebf9c7e39d33e8116d2549618e9a7f994962c04256fa20881af6453d906e`, leaving 328,208 bytes in each OTA slot. The complete 6,815,744-byte `ota_0` readback had SHA-256 `abc45b2a7f88970b8de28d35a73ff44455dd9881d4bcc96665756a7637342db4`. Before reset, the device digest matched the expected contents of the full 32 MiB Flash. The running API reported valid `ota_0` at 17 s and 158 s uptime.

- **Physical LCD and touch.** The owner saw the colored boot logo and the default flip clock, tapped the network icon beside Settings and saw the **Ethernet** card. Closing it returned to the clock with the Ethernet icon visible.
- **Device screenshots.** The first capture showed dashes while the panel sampled the address and PHY fields. The later capture showed the IPv4 address, netmask, gateway, MAC, IP101 (RMII) and 100 Mbit/s full duplex. The addresses matched the UART and the MAC matched the host's neighbor entry. The panel reported speed and duplex. Independent switch-port measurement remains open.
- **Serial and HTTP.** In 150.194 s of UART, the owner’s cable removal registered at 59.988 s, link up at 71.987 s and the same IPv4 address at 73.007 s. The editor and screenshot endpoint responded again after DHCP. One previously observed MAC-type diagnostic appeared. There was one application boot and no recorded panic, watchdog reset or GPIO27 conflict.
- **Data and I/O.** The layout, KNX registry, login state and board I/O status matched the pre-flash API bytes. Persisted settings matched. The zero-page layout contained no charts for a history comparison. Both relay commands read off and RS485 read 115200 baud. No Wi-Fi station was configured on this unit.

### COM27 startup time with dual DHCP

On 2026-12-19 the owner saw the correct date and time when the flip clock first appeared on the P4 v1.3. Ethernet stayed preferred. Both interfaces kept DHCP, the same gateway and the same DNS server pair. Both builds used ESP-IDF 6.1.1, `pool.ntp.org` and an eight-second startup wait.

| Event after reset | Previous BIN `d695685d` | Updated BIN `ad2c369c` |
| --- | ---: | ---: |
| IP101 link up | 10.537 s | 10.545 s |
| Ethernet address | 11.550 s | 11.555 s |
| Wi-Fi address | 17.986 s | 17.977 s |
| Startup clock check | Timeout at 21.708 s | Synchronized at 16.178 s |
| HTTP clock status | Invalid at 37.659 s, valid by 106.495 s | Valid on the first successful read at 16.821 s |

**Timing and limits.** The host timed UART lines and HTTP responses from each reset with a monotonic clock. In the new run, three early version requests timed out before the web service responded. All 12 clock reads through 125.697 s returned `clock_valid=true`. The 140.799 s serial capture contained one successful startup check and no clock timeout. These measurements bound when the panel reported a valid clock.

The Wi-Fi host saw 629 HTTP packets involving the panel and no DNS or SNTP packets. It had no gateway capture or mirrored port. **The DNS race remains unconfirmed on hardware.** This boot synchronized before the station obtained a lease. To verify an overlap, capture DNS and UDP 123 on both uplinks at the gateway or mirror port and correlate them with DHCP and the UART reset marker.

**Offline evidence.** Starting DHCP on a standby interface can clear the global resolver list. The host regression keeps a lookup pending while the panel restores the same servers on the same route. Switching routes, changing the resolver pair or losing the route still invalidates pending lookups. The simulated clock also checks a valid time arriving at 7.8 s and a timeout with SNTP still running.

**Image and data.** Both builds reported `574e320b-dirty`. The new v0.9.2 API stamp was `15:21:12` and the running ELF prefix was `ac6a70a10`. The BIN was 6,600,208 bytes, leaving 215,536 bytes per OTA slot. Its SHA-256 was `ad2c369cd9d7834b81cae5bd36eca54a247ad7089867b1d5392090db3fdf628b`. After verifying a 32 MiB backup, only `ota_0` was written. The complete 6,815,744-byte readback matched the expected slot with SHA-256 `4f4d54ef7f4413ae07ed6a2842d6e3a662b420cfc97b102231372af0aa6869b9`. All six other partitions and the reconstructed whole-device digest matched before reset. At uptimes 29 s and 126 s the same image was valid on `ota_0` with no rollback. Layout, KNX registry and stored configuration were preserved. There were no local chart samples to compare.

### COM27 startup and first settings read on `f5bcf8db`

**Device evidence, 2026-12-20.** P4 v1.3, dual DHCP, ESP-IDF 6.1.1, source `1b6133ad`, v0.9.2 built at 18:06:20. The 6,609,824-byte application SHA-256 was `f5bcf8db6ee1a8f0a33359141d3bf8e91b098debc7b29c39499e18e46ac4cbc9`.
The complete `ota_0` readback matched and both ranges outside the slot retained their digests. Boot 83 reported a valid image and no rollback. The owner confirmed startup, the flip clock, the wired address and touch close. This observation does not establish when the clock became valid.

| Time basis | Observation |
| --- | --- |
| UART, seconds from reset | Ethernet IP at 11.52 s. The 8 s clock wait expired at 21.65 s. HTTP reported listening after route registration at 21.66 s. |
| Independent client, host time | At 18:16:32–33 the version and OTA checks passed over Ethernet and four editor assets matched the build. |
| Original client, host time | After capture ended at 18:16:53, the first post-reset `GET /api/settings` failed with WinError 10054 while reading the HTTP status line. No concurrent UART sample. |
| API uptime, same boot | Fresh reads succeeded. The clock was still invalid at 79 s. By 111 s it was valid and both interfaces were up. No new crash report. The interrupted process lost the pre-reset comparison, so settings equality remains unverified. |

**Offline DNS replay.** IDF 6.1.1 clears global DNS when standby DHCP starts. Ethernet retains its servers, but an uncached SNTP lookup can precede the panel's route refresh. With simulated timers, the SDK queued no query in that gap, waited 15 s and scheduled a retry 15 s later.
The Panel86 hook restored the active interface's servers and admitted the first query immediately. It preserves the cache, route, 0–4,999 ms jitter, retries and 8 s budget. It cannot recover lost replies.

**Offline HTTP replay.** The local validation process retained its pre-reset HTTP/1.1 pool. The request's `Connection: close` header alone did not prevent reuse with a length-delimited response without a corresponding close header. A loopback server reset only sockets from a previous boot.
All ten unchanged-boot controls passed. All ten reused sockets failed with 10054 after a simulated restart. Closing the pool at the reset boundary gave ten first-read successes without retrying.
The HTTP server was unchanged. The repository's read-only network harness already opens a fresh connection per request.

**Offline candidate.** ESP-IDF 6.1.1 linked the Panel86 DNS hook in `panel86-v1` built from `1b6133ad-dirty` at 18:39:12. BIN size 6,610,208 bytes (+384), 205,536 bytes free per slot, SHA-256 `ad30afbbfd1493504b5ed3fd2afbce635e13a66a1a4dda8ad6d24d1bb3adb391`.
The partition table and unpacked editor assets matched the original. All 45 tests across `test_panel86`, `test_network_dvt` and `test_editor_local_network` passed before the bench run.

**Limits of the replay.** The DNS race on boot 83 remains unconfirmed without a packet capture. Delayed UDP replies or packet loss could also fit the clock samples. To isolate a recurrence, capture both leases, DNS and UDP 123 on both uplinks at a mirror port or gateway, plus client TCP SYN and RST metadata.

### COM27 repeated starts on `ad30afbb`

**2026-12-20, P4 v1.3.** USB, chip and `f5bcf8db` on valid `ota_0` identified the unit. The first start and three powered RTS/EN resets logged `POWERON`, started near zero and passed the 8 s clock check.
All four loaded `0x20000` with ELF prefix `052b01ceb`, IDF descriptor time 18:34:17 and API build 18:39:12, v0.9.2 (`1b6133ad-dirty`). Slot SHA-256 `a779ca118111bd5a8233bb85287d037990c0b2cc927412c04642e33e79868924`.

| Boot | Ethernet IP (s) | Wi-Fi IP (s) | Clock valid (s) | Approx. wait (s) | HTTP ready (s) | First settings GET |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| 84, first start | 11.53 | 17.94 | 18.65 | 5.00 | 18.67 | 200 in 135.24 ms |
| 85, reset 1 | 11.57 | 17.99 | 18.70 | 5.00 | 18.71 | 200 in 61.64 ms |
| 86, reset 2 | 11.53 | 17.96 | 15.16 | 1.50 | 15.17 | 200 in 121.59 ms |
| 87, reset 3 | 11.53 | 17.94 | 15.16 | 1.50 | 15.17 | 200 in 140.61 ms |

All four first reads returned `clock_valid=true`, including boots 86 and 87 before Wi-Fi obtained its lease. After serial release boot 87 was still running at 47 s uptime with no crash reports.

**Offline follow-up.** IDF 6.1.1 retained a cached no-hook choice over the new defaults. The Panel86 build now rejects it. Use a fresh variant build directory.
Archived `ad30afbb` and fresh v1 and v3 configurations passed. Panel4 kept its selection. All 46 tests in the three modules above passed, including the new build check. Runtime code was unchanged.

### COM27 repeated starts on `9804c3cc`

**2026-12-20, same unit.** The first start passed. Of three subsequent powered RTS/EN resets, two met the 8 s clock check and all three returned HTTP 200 on the first settings request.
USB, eFuse, the running `ad30afbb` image and valid `ota_0` selection matched. Boots 88–91 logged `POWERON`, loaded `0x20000` with ELF prefix `1dafd4580` and reported v0.9.2 (`7823af9e`, API build 19:45:33, IDF descriptor 19:37:37).
The 6,610,208-byte BIN had SHA-256 `9804c3cc953faa531b5883d124515f289d38d38037de86ec5aad046209718666`.
Slot SHA-256 `27330d35d4ee25b6c0385712e7f944f13644ca6f673f336fdea41cc27775cc5c`.

| Boot | Ethernet IP (s) | Wi-Fi IP (s) | Clock event (s) | Approx. wait (s) | HTTP ready (s) | First GET | Clock valid |
| --- | ---: | ---: | --- | ---: | ---: | --- | --- |
| 88, first start | 11.53 | 17.95 | Valid at 15.16 | 1.50 | 15.17 | 200 in 46.66 ms | Yes |
| 89, reset 1 | 15.94 | 21.83 | Valid at 20.54 | 3.00 | 20.55 | 200 in 97.80 ms | Yes |
| 90, reset 2 | 11.53 | 17.94 | Valid at 16.16 | 2.50 | 16.17 | 200 in 154.88 ms | Yes |
| 91, reset 3 | 11.54 | 17.95 | Timeout at 21.67 | 8.00 | 21.68 | 200 in 49.73 ms | No |

**Boot 91.** Both DHCP leases were ready and DNS servers matched at the first GET. After HTTP readiness, `clock_valid` was false at 20.04 s and true at 35.11 s without intervention. After serial release the same boot was running at 65 s uptime with no new crash reports.

**Method and limits for both runs.** The host timed UART markers from reset initiation with a monotonic clock. Approximate wait spans `Wi-Fi power save disabled` just before SNTP startup to synchronization or timeout, including startup work, 500 ms polling and serial delivery.
The ELF contains the DNS hook. Neither a packet capture nor a runtime hook trace was available to confirm a DNS race, hook activity or exact SNTP reply timing.

- Before each reset the client closed its pool. Each listening marker triggered one new TCP connection to Ethernet at `192.168.71.143`. All eight first `GET /api/settings` requests used distinct ports and returned complete JSON without retries or WinError 10054. Latency includes connect through body receipt.
- Only `ota_0` was written, without backup. Both outside digests were unchanged before reset. All 6,815,744 slot bytes matched, including the preserved tail. Each boot reported valid `ota_0`, idle OTA and no rollback.
- Follow-ups showed dual DHCP, Wi-Fi at `192.168.71.149`, matching DNS servers and no pending network trial. Layout, non-live settings, KNX registry and switch, board I/O, assistant preferences and pairing status, login protection and both enabled DHCP modes matched the pre-flash checks.

**Boot 91 offline replay (2026-12-20).** The clock became valid about 28.05–43.12 s after the pre-SNTP marker. Jitter alone (0–4,999 ms) cannot explain this.

- In IDF 6.1.1 an unanswered request or synchronous DNS error can take 15 s plus 15 s backoff before the next lookup. Asynchronous DNS failure starts the backoff at callback time. The trace cannot identify which path ran.
- Panel86 keeps the 8 s wait and one configured server. Jitter is now 0–999 ms. DNS holds up to two addresses per host across the board. If resolved by 2 s and unanswered at 5 s, try one distinct address immediately available for the same name. A route or DNS change cancels the check. Switching drops late replies to the old socket. Regular retries use the configured name.
- All 47 host and local network tests passed. A separate virtual clock replay used IDF SNTP functions, simulated DNS and UDP, eight scenarios and every initial jitter value (40,000 baseline and 8,000 candidate cases). With the first packet lost and a 200 ms second response, the latest sync moved from 35.199 to 6.199 s with two addresses. The wait observed it by 6.5 s. Single-address loss and immediate DNS failure still timed out at 8 s.
- IDF 6.1.1 built `panel86-v1` from `7823af9e-dirty` with the DNS hook and alternate address path linked. The BIN is 6,611,424 bytes (+1,216), leaving 204,320 bytes per slot. Static `.dram1.bss` grew by 120 bytes, including 112 for DNS. SHA-256 `1d6589624b54791d24459aea75e4f2b1b98a9abc9fa44df145011393c92014ec`.

### COM27 repeated starts on `1d658962`

**2026-12-20, same P4 v1.3.** USB, eFuse, the running `9804c3cc` and valid `ota_0` matched. Only `ota_0` at `0x20000` was written, without backup. All 6,815,744 bytes matched on readback, including padding and the untouched tail. Both outside digests were unchanged before reset. Slot SHA-256 `e58e60b3d357964aa3b3e63a98f1ec957c6d034480d568581f8e3dc591395654`.
All four starts reported `POWERON`, ELF prefix `609d3c663`, v0.9.2 (`7823af9e-dirty`, descriptor 20:34:00, API 20:39:18), valid `ota_0` and idle OTA without rollback. Times use the same host markers as above. Only the approximate wait is measured from the pre-SNTP marker.

| Boot | Ethernet IP (s) | Wi-Fi IP (s) | Clock valid (s) | Approx. wait (s) | HTTP ready (s) | First settings GET |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| 92, first start | 11.56 | 17.96 | 14.18 | 0.50 | 14.20 | 200 in 150.31 ms |
| 93, reset 1 | 11.56 | 17.96 | 14.68 | 1.00 | 14.70 | 200 in 48.43 ms |
| 94, reset 2 | 11.56 | 17.97 | 14.19 | 0.50 | 14.20 | 200 in 118.34 ms |
| 95, reset 3 | 11.59 | 18.00 | 14.22 | 0.50 | 14.23 | 200 in 70.97 ms |

- All three powered RTS/EN resets met the 8 s budget, up from two of three on `9804c3cc`. Each of the four fresh `GET /api/settings` connections returned complete JSON with `clock_valid=true` before the Wi-Fi lease, without retries or error 10054. UART and device logs each showed one sync per boot, zero timeouts and zero alternate attempts.
- After serial release, boot 95 at 37 s had both DHCP leases (`192.168.71.143` Ethernet, `192.168.71.149` Wi-Fi), matching DNS and no new crash reports. Layout, stored settings, KNX registry and switch, board I/O, voice and pairing status, login protection and network profiles matched the pre-flash checks.
- **Still open.** No hardware run on `1d658962` exercised alternate-address recovery or recovery after timeout. No packet capture confirmed a DNS race. If the fault recurs, correlate both leases, DNS answers and UDP 123 destinations and replies at a gateway or mirror port with UART and the first GET.

**Post-bench review, offline only.** A host interleaving reproduced a route refresh queuing an operating-mode change during the alternate stop/start gap. It could reach lwIP after restart and trip its stopped-client assertion. The switch now takes the route mutex without waiting. If busy, it leaves the primary running. All 52 host, local network and CI checks passed, as did the timing replay above. The revised IDF 6.1.1 `panel86-v1` build is 6,611,552 bytes (+128), leaving 204,192 bytes per slot. SHA-256 `69deb6e07d29cd7337892186d56b30c16fe4729bf126d0981e904921f1b9b52d`.

### COM27 repeated starts on `69deb6e0`

**2026-12-20, P4 v1.3.** Only **one of three** powered RTS/EN resets met the 8 s budget. The separate first start also passed. Both timeouts followed an alternate attempt. All four first `GET /api/settings` requests returned complete JSON on distinct fresh connections without retry or error 10054.
Times below use the same host UART markers as above. Event times start at reset. The wait starts at the pre-SNTP marker. The final column reports `clock_valid` in the first response.

| Boot | Ethernet IP (s) | Wi-Fi IP (s) | Alternate (s) | Clock event (s) | Wait (s) | HTTP ready (s) | First GET | Valid |
| --- | ---: | ---: | ---: | --- | ---: | ---: | --- | --- |
| 96, first start | 11.56 | 17.96 | — | Valid at 14.19 | 0.50 | 14.20 | 200 in 170.29 ms | Yes |
| 97, reset 1 | 11.55 | 17.97 | 18.68 | Timeout at 21.68 | 8.00 | 21.69 | 200 in 63.34 ms | No |
| 98, reset 2 | 11.55 | 17.96 | — | Valid at 14.18 | 0.50 | 14.20 | 200 in 46.44 ms | Yes |
| 99, reset 3 | 11.55 | 17.96 | 18.68 | Timeout at 21.68 | 8.00 | 21.69 | 200 in 48.58 ms | No |

- **Alternate and recovery.** On 97 and 99 the device log and UART each recorded one switch and one timeout. Firmware timestamps put the switch 5.002 s after the marker on both boots, 0.716 and 0.726 s after Wi-Fi acquired its lease. The clock was still invalid 20.04 s after HTTP readiness and valid without intervention by 35.04 and 35.05 s respectively. This brackets recovery at about 28–43 s from the marker. The switch log follows SNTP reinitialization on a distinct cached address. Without DNS and UDP 123 captures the answering server and cause of delay remain unknown.
- **Route refresh.** All network samples preferred Ethernet (`192.168.71.143`) with the same IP, netmask, gateway and DNS pair. Both interfaces reported matching DNS after Wi-Fi obtained `192.168.71.149`. Only boots 96 and 98 had samples before and after that lease. The network task's runtime counter advanced every round. No route errors or unexpected resets were logged. Samples cannot rule out transient route changes or prove the SNTP egress interface, a DNS race or lock contention.
- **Image and retention.** USB, eFuse, the previous `1d658962` slot and OTA selection matched before writing only `ota_0` at `0x20000`, without backup. All 6,815,744 bytes matched including padding and preserved tail, SHA-256 `e81c4ec847ffe9b88e6805daa7e5d554a53b8576797f340bfca8739658f4642f`. Both outside digests matched before reset.
- **Runtime.** All four starts reported `POWERON`, ELF prefix `ea5e2baee`, v0.9.2 (`7823af9e-dirty`, descriptor 20:34:00, API 21:06:46), valid `ota_0` and idle OTA. After serial release boot 99 was stable at 67 s with a valid clock, no rollback and no new crash reports. Dual DHCP, layout, stored settings, KNX registry and switch, board I/O, assistant preferences and pairing status, and login protection matched the pre-flash checks.

## Device and image identity

| Physical ETH-2RO | Expected application project | Silicon and image range in `/api/version` | Build profile |
| --- | --- | --- | --- |
| v1.3 | `betta-ha-panel-86-v1` | chip `103`, image `100..199` | `panel86-v1`, 32 MiB Hex PSRAM at 200 MHz |
| v3.x | `betta-ha-panel-86-v3` | actual chip in `300..399`, image `300..399` | `panel86-v3`, 32 MiB Hex PSRAM at 250 MHz |

For COM27 v1.3, start with the previous unit/slot record and check the currently running image again. The recorded bench had no station credentials; wired DHCP and the other independent cases can still be assessed.
For v3.x, start a new inventory entry with that unit's measured revision, MACs, adapter and image manifest. Repeat both contact measurements, the two-way peer exchange and both route transitions on that unit. A v1.3 capture cannot fill a v3.x row.

1. Match the model marking, USB adapter identity/port and the unit's recorded wired MAC to the bench inventory and DHCP lease.
   Record the Wi-Fi station MAC separately. COM27 and a previous IP are discovery hints. Repeat the identity check at each new address before using its session.
2. Save authenticated `GET /api/version?tasks=1` and `GET /api/ota/status`. Check `board`, `project`, `silicon`, `git_commit`, build date/time, `ota_image_state=valid`, `safe_mode=false` and the expected `running_partition`.
   Inspect the **local BIN** with `esptool --chip esp32p4 image-info <application.bin>`; check project, image revision bounds and the application descriptor against its build manifest. Verify the full file SHA-256. The editor build time and application descriptor time can differ.
   Use the worksheet to compare with an existing verified readback of this unit and slot. Keep the digest of the BIN, whole slot and ELF separately. The pending-update fields of the OTA endpoint do not identify the running image.
3. Reuse the existing timestamped COM capture (115200 baud) or an independently wired receive-only logger with no reset/control lines. Correlate host UTC and panel uptime at each event.
   When opening USB might reset the unit, use an already running capture or collect `GET /api/log` and `GET /api/reboot-log` alongside timed HTTP samples. Label this evidence as HTTP. An interval with no logger stays unobserved. See [log collection](../coredump.md#collection).
4. Retain private before/after snapshots of layout, KNX registry, persisted settings, authentication mode, relay commands and baud. Hash the raw layout and registry, compare persisted settings independently of live IP/time/counters. Archive only redacted references in the result. An identity mismatch stops device operations; missing proof leaves the affected test blocked.

## Administrator access and input validation

Use separate existing sessions for an administrator, installer, operator, viewer and an anonymous client.
`GET /api/auth/session` must show access control enabled and the expected role for each signed-in client.
Open access or missing accounts leave the corresponding role cases blocked. Keep credentials and cookies out of transcripts.
Use `Content-Type: application/json` and, for cookie writes, `X-Betta-Request: 1` with the correct origin.

| Operation | Anonymous | Viewer, operator, installer (each) | Administrator on an unloaded bench |
| --- | --- | --- | --- |
| `GET /api/board/io` | 401 | 403 | 200, two Boolean commands and the observed baud |
| `PUT /api/board/relay` with a valid channel and Boolean | 401 | 403 | 200; check both commands and both contacts in the sequence below |
| `POST /api/board/rs485` with each of `baud`, `tx`, `read` separately | 401 | 403 | 200 for valid input and an available UART; verify peer evidence below |

Use well-formed requests for denial tests, and log the response reason. A malformed request, origin error, rate limit or hidden editor button cannot establish role enforcement.
Start from both commands off. For denied relay writes request a change; check neither command nor contact changes. For denied baud/TX verify the original baud and peer silence. Queue an isolated peer marker before a denied read; the next authorized read must still return that marker.

As administrator, expect 400 for relay channel 0, 3 or 1.5, a numeric `on`, baud 1199 or 115201, a fractional baud, empty TX,
65 bytes, a negative/fractional byte or 256, `{"read":false}`, mixed operations and trailing JSON. Valid boundaries are integer baud 1200 and 115200 and TX sizes 1 and 64; exercise baud changes in the host fixture or on a dedicated matched peer.
Compare both commands, baud, peer traffic and the queued RX marker across rejections. A 503 with `accepted` is a separate transmission failure that can have sent bytes.

## Two independent relay contacts

Disconnect loads from both dry contacts. Identify each normally-open pair from the terminal markings.
Attach two continuity channels, one per pair. Record the meter IDs, shorted-lead and open-lead readings, units and the bench thresholds before testing.
At every step, issue exactly one `PUT /api/board/relay` (for example `{"channel":1,"on":true}`), then take a fresh `GET /api/board/io` and record **both** meter readings after settling.

| Step | Command | Expected API relay 1 / 2 | Measured contact 1 / 2 must be |
| --- | --- | --- | --- |
| Baseline | Observe | off / off | open / open |
| 1 | Channel 1 on | on / off | closed / open |
| 2 | Channel 2 on | on / on | closed / closed |
| 3 | Channel 1 off | off / on | open / closed |
| 4 | Channel 2 off | off / off | open / open |

Associate readings with request timestamps. An LED, click or HTTP acknowledgement cannot establish continuity.
A crossed channel or a change on the untouched pair fails. If an output is already on or has a connected load, defer this sequence.
Power-on/reset transients require a separately approved event and a continuous two-channel trace; a later off/off snapshot covers settled state only.

## RS485 request and independent reply

Use a dedicated two-wire peer on A/B, matched baud and 8N1. Use the wiring reference for both ends.
Disable adapter echo, give the panel and peer one reader each, and record the panel's starting baud. A USB debug UART is separate from the RS485 peer.

1. Drain stale data on the isolated port using `POST /api/board/rs485` with `{"read":true}` until `{"rx":""}`, with a two-second deadline. Reads consume shared data. If it never goes idle, record the extra traffic and stop.
2. Generate a fresh four-byte nonce. The eight-byte request is `A5 | nonce | 00 FF | XOR`; the last byte is the XOR of the first seven. The peer logs the complete valid request before replying once with tag `5A`, the same nonce and payload, and a recomputed XOR.
   For nonce `01 02 03 04`, the request is `A5 01 02 03 04 00 FF 5E` and the reply is `5A 01 02 03 04 00 FF A1`. Use a new nonce for a measurement.
3. Send the request as `{"tx":[165,1,2,3,4,0,255,94]}` for that example. Record `sent`, the peer's received frame and its transmitted reply.
   Poll `{"read":true}` and concatenate decoded hex chunks in order until the deadline (for example two seconds).
   Pass only when the peer received exactly the current request and the panel received exactly its valid reply. Repeat with another nonce. An echo, prior nonce, corrupt checksum or duplicate reply fails.
4. With the isolated peer deliberately silent, record a bounded timeout as the expected negative control. Restore the responder and verify a **new** challenge succeeds.
   On a transport timeout or 503, record `accepted` and inspect the peer transcript before further action. Even `accepted=8` can accompany a timeout; resending could duplicate a command.

## Ethernet, Wi-Fi fallback and KNX recovery

Use an isolated DHCP LAN and an **already provisioned** station on the same bench. Keep panel power independent of the Ethernet cable.
Keep the bench physically or logically separated from the real KNX network on both interfaces. Service recovery uses status reads and passive observation.
Leave KNX settings, objects and outputs alone. An unprovisioned station blocks the fallback case; an already disabled KNX service can only demonstrate that it stays disabled.

| Phase | Action on the authorized bench | Evidence to collect |
| --- | --- | --- |
| Wired DHCP | With DHCP available, connect RJ45. | Match a DHCP ACK or current server lease to the wired MAC and IPv4. `GET /api/version` or `/api/settings` reports `network.interface=ethernet`, `connected=true`, and `ethernet.initialized/link_up/has_ip=true` under `network`. Reach the same unit at that address. |
| Cable loss | Record the event time, unplug only the data cable and reach the panel at its station lease. | New HTTP samples show `interface=wifi`, Wi-Fi connected, Ethernet link and lease flags false, and the expected station IP. Re-identify the unit. A setup AP or an old page already open in the browser cannot satisfy this step. |
| Ethernet recovery | Reconnect the cable. Where the bench DHCP server permits, hold the lease briefly to distinguish link-up from a usable route, then allow DHCP. | While wired IPv4 is unavailable the station stays usable. After a wired lease, HTTP and the reported active route return to Ethernet. Check monotonic uptime, stable running slot and the reboot log. Label the link-only interval unobserved if it passed between samples. |
| KNX recovery | Before removal, on the station route and again on restored Ethernet, capture `GET /api/knx` and `GET /api/knx/objects?offset=0`. | Status should keep `enabled=true`, `configuration_valid=true`, `state=running`, the same `object_count` and a clear `last_error` after recovery. The objects response must show a new `routing_epoch` after each switchover. Record `received/sent/rejected` as context. On an isolated monitor, capture multicast membership on the new interface when available. |

Use fresh requests, for example every two seconds for up to 60 seconds per transition, and record two consistent samples.
These are bench observation windows. Record a timeout or loss of reachability separately from an observed service error.
With both upstreams down, the service's expected state is `waiting_for_network`; a missing HTTP reply cannot establish that state.
An intermediate `starting` can pass between polls. `running` reports local routing readiness; proving delivery on a bus requires separate peer evidence.
If the existing service is disabled, keep it disabled and mark enabled-service recovery blocked.

## Closeout

Return the isolated cable and peer to their original state. Verify the original relay commands **and** physical contacts, original baud, same running image and slot, and the original selected route.
Compare hashes of `GET /api/layout` and `GET /api/knx/config`, persisted device settings, login mode and reboot records with the baseline.
Keep evidence of any difference. A required case with missing equipment, credentials or measurements stays blocked in the [JSON result](panel86-acceptance-replay.md#acceptance-json).
