<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Waveshare S3 LCD-4 Wi-Fi setup

On 2026-12-15 COM29 matched the native USB identity of the [Waveshare touch panel](../hardware/panels3-ws4.md).
At that time the last verified application was [`61e715f0`](panels3-ws4-com29-validation.md), ESP-IDF 6.1.1.
The panel's setup AP assigned a client address. There was no confirmed phone response from
`/api/version` or `/`, and no confirmed connection from the panel to the home Wi-Fi network.

## Owner report

The owner joined the AP but could not open the editor. The partial boot line in the supplied excerpt
matches segment 1 of the archived image at flash address `0x25C44C` and load address `0x3FC97700`.
These addresses alone cannot verify the running build.

- The DHCP server assigned `192.168.4.2` to a client. This is the client's address, not the setup server.
- A later join at 113.944 s ended at 118.133 s with reason 15 (four-way handshake timeout).
- The server logged send error 11 at 01:02:08.293. An HTTP client timeout at 01:06:42.589 preceded
  send error 104 by 198 ms. No socket or request identifier ties these messages together.

The excerpt shows neither a management frame allocation warning nor an OTA mapping error.
A separate 601.154 s recording received zero bytes. It cannot establish uptime, error counts or memory use.

## Two passive serial captures

The host sent no commands and did not toggle reset.
Durations are host monotonic time. Entries below use the device clock within each capture.
Driver milliseconds and application wall time have different origins. Buffered USB lines can arrive together.

| Capture start (local) | Duration | AP joins | Disconnect reasons | DHCP assignments logged | OTA mapping errors |
| --- | ---: | ---: | --- | ---: | ---: |
| 09:52:09 | 222.895 s | 6 | 15 twice, 3 three times | 0 | 2 |
| 09:56:11 | 103.296 s | 1 | None observed | 1 | 2 |

In the first capture, two associations ended after 4.004 and 4.007 s with reason 15
([four-way handshake timeout](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-guides/wifi-driver/station-scenarios.html)).
Three later joins had block acknowledgements enabled and ended with reason 3 (leaving) after 18.189, 19.208
and 18.136 s. No departure was captured for the sixth join. Reason 15 alone cannot identify an incorrect passphrase.
The DHCP server logs an assignment after a successful ACK send. There was no packet trace of the earlier attempts.
The first two OTA errors were 90.100 s apart.

USB recording stopped at 09:55:52. The next observed driver time was 31.100 s, down from 8,629.961 s.
The reset cause was unavailable. The second capture ended with a USB read error at 09:57:54.
The two intervals totaled 326.191 s. Neither provided 600 s of continuous coverage.

| Second capture, device clock | Observed event |
| --- | --- |
| 01:00:30.767 | The setup AP assigned the client `192.168.4.2`. |
| 01:00:35.065 | `mmap otadata` failed with `0x101` (`ESP_ERR_NO_MEM`). |
| 01:01:09.091 | The panel HTTP client timed out waiting for data. |
| 01:01:10.303 / .315 | HTTP server sends failed with 11, then 104 after 12 ms. |
| 01:01:31.303 / .325 | Another pair of send failures, 22 ms apart. |
| 01:01:39.106 | Another OTA metadata mapping failed with `0x101`. |
| 01:01:41.153 | HTTP receive failed with 104. |

No station departure was logged between the DHCP assignment and these send failures.
The handshake failure and the later HTTP failure are separate observations. Neither capture logged `wifi:m f auth`.

## Interpretation and offline checks for the earlier image

- The HTTP server sends embedded gzip data synchronously. Its socket send timeout is 10 s.
  In the IDF lwIP blocking write path, a stalled write with no progress can return 11 (would block).
  A peer reset gives 104. Neither identifies a URI, a particular peer or a failed heap allocation.
- During setup, `net_watchdog_task` still probes the same server on loopback at `/api/version` after each 30 s delay.
  A slow response can hold up this probe. The first mapping error, client timeout and next mapping error
  were 34.026 and 30.015 s apart, consistent with one 4 s probe timeout. The log lacks request and socket IDs.
  The second pair of send errors had no preceding timeout of its own.
- In a host test of `net_wd_step`, a failed probe followed by success cleared the failure timer.
  Even continuous failure from uptime 36 through 122 s did not request a restart. The 299/300 s boundary passed.
  A single observed timeout does not explain the USB interruption.
- `api_version_get_handler` builds a JSON tree and reads heap counters before querying the OTA image state.
  `ota_validate_image_state()` returns `undefined` if the metadata lookup fails.
  IDF requests 12 and 4 internal bytes before MMU mapping. The log identifies a failed mapping, without
  identifying the failed allocation or establishing damaged OTA data.
- On the initial setup path, the PSRAM-first cJSON hooks in the update checker and HA client have not yet run.
  This build prefers internal memory for default allocations up to 1,024 bytes. Small JSON allocations can
  compete for internal memory during a probe. The effect on the radio and TCP send queues remains unmeasured.
  The 12-byte internal low-water mark in the earlier report belongs to previous boots.
  In the archived ELF, the call to `ieee80211_getmgtframe` at `0x421AD34A` leads to `m f auth` on
  a null result. A reason-15 disconnect alone is insufficient evidence of this failure.

### Browser control

Offline Chromium loaded the archived gzip HTML, CSS and JavaScript (626,279 compressed bytes in total)
with simulated initial settings. Wi-Fi setup appeared at 1440 × 900 and 390 × 844. Cutting the script
off after 16 KiB prevented setup. Six HTTP 503 settings responses produced the load error page.

### Local HTTP control

A single Windows loopback server sent the archived 548,226-byte gzip script to a reading client intact.
When a client stopped reading, one large socket write still completed in the host stack.
With 8 KiB writes and 8 KiB requested socket buffers, the server accepted 40,960 bytes including headers
before a send stalled. A second client requested a small synthetic version response 3.8 s into the transfer.
Its read timed out after 4.013 s and the test deliberately reset that connection. The first send timed out at
10.011 s. The queued response then encountered a peer reset. A fresh probe succeeded.
This reproduces the ordering without memory exhaustion. The Windows write sizes and forced client reset
are test conditions. The panel trace does not identify the stalled resource, the client that reset or the cause of the stall.

## Offline setup changes on d32a085

The 2026-12-19 rebuild uses the same ESP-IDF 6.1.1 configuration and S3 dependency lock as the clean build.
Both are local builds. The [six display checks](panels3-ws4-com29-validation.md) belong to `61e715f0`.

| WS4 default image | BIN bytes | Free per OTA slot | Application SHA-256 |
| --- | ---: | ---: | --- |
| Clean `d32a085e` | 4,641,200 | 2,174,544 | `fd3cab79f4338a41919473f5f90cf0542d00bcd4273357326c5dc1ec28f16c56` |
| `d32a085e-dirty` | 4,641,424 | 2,174,320 | `f5a957377e2e6e920f0ab3e07599d596e507bb21a102a98926ef8694e1767535` |

The patched image grew by 224 bytes. Its API build time is 17:35:31 (application descriptor 17:35:30),
ELF prefix `19907787d`. Both 6,815,744-byte OTA slots and the partition table match the clean build.

### Internal memory and authentication

In the archived `33fd8d2cb` ELF, the management-frame path reaches `esf_buf_alloc_dynamic` and the
internal allocator in the Wi-Fi adapter. On S3, `esp_coex_common_malloc_internal_wrapper` requires
internal, DMA-capable, byte-addressable RAM. Free PSRAM alone cannot satisfy that request.
The driver can also run out of frame buffers. The later reason-15 events have no corresponding
allocation warning. The captures cannot establish which resource ran out or why the handshake expired.

| Allocation or ELF section (bytes) | Clean build | Patched build |
| --- | ---: | ---: |
| Internal `.dram0.bss` | 79,824 | 62,720 |
| External `.ext_ram.bss` | 16,420 | 43,220 |
| Internal `.dram0.data` | 25,419 | 25,419 |
| Event payload allocated from the internal heap at startup | 9,600 | 0 |

WS4 places the 17,200-byte HA client state and 96 × 100-byte event storage in external BSS.
The publication flag and queue control block remain internal. The linker places the start of the
internal heap 17,104 bytes earlier. The old dynamic queue also needed a control block.
The new 92-byte static queue control block is already included in the BSS totals.
See [HTTP and memory](#http-and-memory) for runtime heap samples. Task stacks, Wi-Fi buffer counts,
the two five-line RGB buffers, pixel clock and VSYNC recovery are unchanged.

On WS4 the existing PSRAM-first cJSON allocator is installed before startup services create JSON.
The 30 s loopback check uses the guarded `/favicon.ico` handler (HTTP 204) instead of building a
version response and mapping OTA metadata. It still tests the HTTP server with a 4 s timeout and
the same 300 s recovery threshold. The separate pending-image health check still requires HTTP 200
from `/api/version`. User requests for that endpoint still read OTA state.

### Web setup

The old device-status timer checked only the section's own CSS class. It repeatedly requested
`/api/version` while the entire settings pane was hidden. An unfinished settings request also blocked
all subsequent attempts. The editor now polls device details only while visible and waits until
editor entry to load themes and OTA status. The network-only status poll remains active during setup.

Initial session and settings reads have 10 s deadlines. A stalled session offers reload without
granting access. A real login challenge or account error retains the sign-in path. Settings keep
the existing six attempts. Translation reads share the startup deadline and can fall back to the
built-in language. No network settings are submitted by this recovery path.

### Regression results

Chromium ran the embedded assets extracted from each BIN with synthetic WS4 responses and all requests
intercepted locally. Both forms opened at 1440 × 900 (English) and 390 × 844 (Simplified Chinese).
During desktop startup and 6.5 s on the form, requests fell from 18 to 12 including the three assets.
Full version reads fell from four to one. On mobile, the test withheld the first response for each
endpoint in separate runs. Times start at DOM readiness and describe this host only.

| Withheld response | Clean d32a085 after 13.4 s | Patched editor |
| --- | --- | --- |
| Session | Still waiting | Reload offered at 10.14 s, no settings access |
| Settings | Still waiting | Second read opened setup at 11.27 s |
| Effective translation | Still waiting | Setup opened at 10.22 s |

Six consecutive settings responses with HTTP 503 showed the load error. A signed-out session and an
account-store 503 both kept the editor closed. These tests start with intact assets. They do not
simulate radio traffic or recover a truncated script.

Host tests passed for JSON allocation and fallback, queue capacity and reuse, watchdog recovery,
HTTP access and idle tracking on three profiles, nine WS4 control cases and seven S3 configuration
checks. The Web suite passed all 819 tests, including the native KNX fixtures. No hardware was accessed.

## COM29 retest on 2026-12-19

### Flash and startup

The native USB identity matched the ESP32-S3 v0.2 on COM29. Before the first reset the panel displayed
setup and had no LAN address. The 16 MiB backup contained `61e715f0` in a valid `ota_0`, an empty layout
and no home Wi-Fi profile. The partition table matched the archived WS4 build. One USB read block during
backup and three during readback needed a smaller transfer size. The complete files passed on-device
digest checks, including the original application slot, NVS, OTA data, core dump region and filesystem.

Only the `f5a95737` application was written at `0x20000`. Before boot the entire readback matched the
expected image. All 9,961,472 bytes outside the slot matched the backup. SHA-256 values:

| Data | SHA-256 |
| --- | --- |
| Original full flash | `9389b9514069d8066573a74cfc22b5c4e1a6e763ada4882ac12134ae4a2adfb8` |
| New full `ota_0` including padding | `9682551f8e834f11b3d1506400701125249d018ac072d3fa5636563531d1d910` |
| Full flash after writing | `35a3faa5136c0bfd762471eedec7fbbb0a669962f12aec675e9c835321bc7429` |

The bootloader selected `0x20000`. Serial confirmed `betta-ha-panel-s3-ws4` v0.9.2, ELF prefix
`19907787d`, V2/V3 control wiring, ST7701S at 480 × 480 with two five-line bounce buffers, and GT911.
HTTP started on port 80 at +6.354 s and OTA reported `valid` at +6.526 s. The owner saw a stable
logo, progress indicator and setup screen. The 12-byte minimum reported at boot belongs to the
preceding 6,925 s run.

### Phone setup and network checks

The owner used the password shown for this boot throughout the test. Both `/api/auth/session` and
`/api/version` displayed JSON on the phone. The owner reached the Wi-Fi form at `/`, entered the
home network credentials privately, skipped Home Assistant setup and saw the main editor.
The physical display remained stable during network activity.

Serial times below are host monotonic seconds from reset, rounded to milliseconds. The association
durations use the Wi-Fi driver's millisecond counter. Device wall time changed during setup.

| Seconds | Evidence |
| --- | --- |
| 59.396–131.771 | One client had 16 reason-15 departures, 4.004–4.036 s after the last join. |
| 134.220 | The AP logged its first DHCP assignment. |
| 161.535–200.855 | Two HTTP client timeouts and three server send errors 104. No AP departure in this interval. |
| 251.128–251.135 | Client left with reason 2. Four server receive errors 113 followed. |
| 256.209 | The station obtained its home LAN address. |
| 316.234–316.282 | The same client rejoined the setup AP and received another lease. |
| 381.633–381.882 | Client left with reason 8. The radio switched to station-only mode. |
| 382.796–386.922 | One more HTTP client timeout, four receive errors 113 and one send error 104. |

The LAN station MAC matched COM29. The phone operator reported keeping the new network, but the
panel still returned `awaiting_confirmation` with 67 s left. One LAN `PUT /api/settings` containing only
`network_confirm: true` returned HTTP 200 and `rebooting: false`. The next read reported `confirmed`.
Beyond the original 180 s deadline the station still reported DHCP ready, the saved profile was
configured and connected, and the automatic AP was inactive. The empty layout still matched the
backup after allowing for the API's orientation and two canvas dimensions. HA remained unconfigured
and disabled. The boot and LAN checks agreed on `ota_0`, state `valid`, build `d32a085e-dirty` at
17:35:31. The next partition was `ota_1`.

### HTTP and memory

Independent LAN GETs returned HTTP 200 for HTML, CSS and JavaScript. All three gzip bodies matched
the embedded bytes and decompressed successfully. The phone's individual transfers were not captured.

| Asset | Compressed bytes | LAN transfer time (ms) |
| --- | ---: | ---: |
| HTML | 28,744 | 673 |
| CSS | 49,309 | 1,127 |
| JavaScript | 548,442 | 8,501 |

The JavaScript request overlapped the third client timeout and the last send error. All 548,442
bytes arrived. The first two timeouts were 34.009 s apart, consistent with the 30 s watchdog
delay plus its 4 s loopback timeout. The synchronous HTTP server can block a second request during
a long transfer. The log does not identify a socket or URL for the failures. At 436 s uptime the
loopback probe was successful again, with zero failure seconds and no watchdog restart.

The PC requested `/api/version` every 30 s for 300 s. All 11 samples returned HTTP 200, at
device uptimes 280–580 s. At +542.553 s the serial log recorded a KNX multicast join. The owner
confirmed using the editor then. The last two samples include that activity. The layout comparison
above was taken before these edits. The test harness made no changes beyond network confirmation.

| Measurement | Bytes |
| --- | ---: |
| Total internal heap reported by the API | 327,371 |
| Current free internal heap across the 11 reads | 88,991–99,447 |
| Lowest internal watermark observed | 26,296 |
| Largest free internal block at each read | 47,104 |
| Current free PSRAM | 1,674,204–1,714,532 |

At 437 s the task report showed 9,292 bytes of minimum free stack for HTTP, 13,164 for LVGL,
3,800 for Wi-Fi and 4,020 for the external-stack network watchdog. The internal watermark
sums per-region minima. It does not measure the memory available for a particular Wi-Fi frame.
The default image does not report free DMA memory. No forced allocation failure was attempted.

### Outcome and limits

COM29 stayed open continuously for **615.496 s** from reset, with 284 logged lines and no serial
read error. The last line arrived at +560.741 s. At 604 s uptime the LAN API still reported
`confirmed`, `ota_0`, `valid` and a successful HTTP self-probe. All 43 PC GETs and the single
network confirmation returned HTTP 200. No further reset or rollback was observed.

- No `wifi:m f auth`, OTA mapping failure, `ESP_ERR_NO_MEM` or send error 11 appeared in this capture.
  The earlier boots had different client activity, so the change in minimum heap is not an isolated
  measurement of the patch.
- Setup succeeded despite 16 reason-15 departures, three client timeouts, four send errors 104
  with four handler failures, and eight receive errors 113 clustered around interface changes.
  No evidence identifies a stale password, a failed allocation or a specific browser request as
  the cause. A further AP-only test should time each phone request against the server's path,
  byte count and heap samples without collecting credentials or request bodies.
- The operator confirmed seeing the editor. Phone-only confirmation of the network change and
  persistence across another power cycle remain untested.

## Offline HTTP follow-up on 2026-12-19

ESP-IDF 6.1.1 `wpa_auth.c` retries at 1 s intervals. Both waits for a peer response can end in reason 15
after four attempts. All 16 events preceded DHCP and the first heap sample. Neither the missing handshake
step nor a memory failure was identified. Wi-Fi protection, radio settings and RGB timing are unchanged.

On WS4 one sender handles guarded embedded files over 8 KiB, leaving HTTPD free for the watchdog and APIs.
The lazy task uses a 5,120-byte PSRAM stack. Up to four IDF request copies (at most 1,736 bytes each before
allocator overhead) reference the original assets. A fifth large request gets 503. Static RAM section sizes match.

Windows loopback used the two C handlers with host HTTPD and task stubs, 8 KiB socket buffers and reads
paced to the COM29 script transfer. Both gzip bodies matched all 548,442 bytes. The old probe timed out at
4,006 ms. The new probe returned 204 in 0.93 ms during an 8,522 ms download. A separate client reset
interrupted one send. The request was released once and a fresh download succeeded. These are host timings.
Both S3 handler tests, eight browser cases, seven configuration checks and 819 Web tests passed.

WS4 build 18:57:13 (ELF `33d659af`), 4,642,304 bytes (+880), 2,173,440 free per slot.
SHA-256 `1274cba12303c893cda5813beb80bd3e35d6f15222352d9d197ef099209899c0`.
The [COM29 LAN retest](panels3-ws4-http-validation.md) covers two editors and the sender stack. The AP stayed off.
