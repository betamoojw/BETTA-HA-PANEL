<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Waveshare S3 LCD-4 Wi-Fi setup

On 2026-12-15 COM29 matched the [Waveshare touch panel](../hardware/panels3-ws4.md) by native USB ID.
The last verified app was [`61e715f0`](panels3-ws4-com29-validation.md) (ESP-IDF 6.1.1). The setup AP leased
an address. Neither phone access to `/api/version` or `/` nor the panel's home Wi-Fi connection was confirmed.

## Owner report

The owner joined the AP but could not open the editor. The partial boot line matches archived segment 1
(flash `0x25C44C`, load `0x3FC97700`). These addresses alone cannot verify the running build.

- DHCP assigned `192.168.4.2` to the client. The setup server has a different address.
- A later join at 113.944 s ended at 118.133 s with reason 15 (four-way handshake timeout).
- The server logged send error 11 at 01:02:08.293. A client HTTP timeout at 01:06:42.589 preceded send
  error 104 by 198 ms. No request or socket ID links the events.

The excerpt showed no management frame allocation warning or OTA mapping error. A separate 601.154 s
recording received zero bytes, leaving uptime, error counts and memory use unknown.

## Two passive serial captures

The host sent no commands or reset signals. Durations use host monotonic time. Device events use separate
driver and wall clocks within each capture. Buffered USB lines can arrive together.

| Capture start (local) | Duration | AP joins | Disconnect reasons | DHCP assignments logged | OTA mapping errors |
| --- | ---: | ---: | --- | ---: | ---: |
| 09:52:09 | 222.895 s | 6 | 15 twice, 3 three times | 0 | 2 |
| 09:56:11 | 103.296 s | 1 | None observed | 1 | 2 |

In the first capture two associations ended with reason 15 after 4.004 and 4.007 s.
Reason 15 ([four-way handshake timeout](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-guides/wifi-driver/station-scenarios.html))
alone cannot prove a wrong passphrase. Three joins with block acknowledgements ended with reason 3 (leaving)
after 18.189, 19.208 and 18.136 s. No departure was captured for the sixth join. DHCP logs leases after successful ACK sends.
No packet trace covers these attempts. The OTA errors were 90.100 s apart.

Recording stopped at 09:55:52. Driver time dropped from 8,629.961 to 31.100 s with no known reset cause.
A USB read error ended the second capture at 09:57:54. Coverage totaled 326.191 s, short of 600 s continuous.

| Second capture, device clock | Observed event |
| --- | --- |
| 01:00:30.767 | The setup AP assigned the client `192.168.4.2`. |
| 01:00:35.065 | `mmap otadata` failed with `0x101` (`ESP_ERR_NO_MEM`). |
| 01:01:09.091 | The panel HTTP client timed out waiting for data. |
| 01:01:10.303 / .315 | HTTP server sends failed with 11, then 104 after 12 ms. |
| 01:01:31.303 / .325 | Another pair of send failures, 22 ms apart. |
| 01:01:39.106 | Another OTA metadata mapping failed with `0x101`. |
| 01:01:41.153 | HTTP receive failed with 104. |

No departure was logged between DHCP and send failures. The earlier handshake failure was a separate event.
Neither capture logged `wifi:m f auth`.

## Interpretation and offline checks for the earlier image

- **HTTP.** Synchronous gzip sends have a 10 s socket timeout. A stalled IDF lwIP blocking write can return
  11 (would block) without progress. A peer reset returns 104. Neither reveals the URI, peer or a heap failure.
- **Loopback.** During setup `net_watchdog_task` probes the same server at `/api/version` after each 30 s delay.
  Slow replies can delay probes. Gaps of 34.026 and 30.015 s from mapping error to timeout to mapping error fit
  one 4 s probe timeout. No socket or request IDs confirm it. No new timeout preceded the second send-error pair.
- **Recovery.** Host `net_wd_step` tests passed the 299/300 s boundary. Success after failure cleared the timer.
  Continuous failure from uptime 36 through 122 s requested no restart. One timeout cannot explain the USB gap.
- **OTA.** `api_version_get_handler` builds JSON and reads heap counters before querying OTA state.
  A failed lookup returns `undefined` from `ota_validate_image_state()`. IDF requests 12 and 4 internal bytes
  before MMU mapping. The log confirms mapping failed but cannot identify the allocation or prove OTA corruption.
- **Memory.** Initial setup precedes PSRAM-first cJSON hooks in the update checker and HA client. Probe JSON can compete
  for internal RAM (preferred up to 1,024 bytes), with unmeasured radio/TCP queue effects. The 12-byte minimum
  came from earlier boots. In the archived ELF a null `ieee80211_getmgtframe` result at `0x421AD34A` leads to
  `m f auth`. Reason 15 alone cannot prove this failure.

### Browser control

Offline Chromium opened setup at 1440 × 900 and 390 × 844 with simulated initial settings and archived
gzip HTML, CSS and JavaScript (626,279 compressed bytes). Truncating the script at 16 KiB blocked setup.
Six HTTP 503 settings responses showed the load error page.

### Local HTTP control

A Windows loopback server delivered the archived 548,226-byte gzip script intact. One large host write completed
even with a stalled reader. With 8 KiB writes and 8 KiB requested socket buffers, the send stalled at 40,960
bytes including headers. At 3.8 s another client requested a small synthetic version response. Its read timed
out after 4.013 s and the test reset it. The first send timed out at 10.011 s. The queued response hit a peer
reset, then a fresh probe succeeded. These writes and forced reset reproduced the sequence without exhausting
memory. The panel trace leaves the stalled resource, resetting client and cause unknown.

## Offline setup changes on d32a085

The 2026-12-19 local rebuild kept the clean ESP-IDF 6.1.1 configuration and S3 lock.
Only `61e715f0` had the [six display checks](panels3-ws4-com29-validation.md).

| WS4 default image | BIN bytes | Free per OTA slot | Application SHA-256 |
| --- | ---: | ---: | --- |
| Clean `d32a085e` | 4,641,200 | 2,174,544 | `fd3cab79f4338a41919473f5f90cf0542d00bcd4273357326c5dc1ec28f16c56` |
| `d32a085e-dirty` | 4,641,424 | 2,174,320 | `f5a957377e2e6e920f0ab3e07599d596e507bb21a102a98926ef8694e1767535` |

The patch added 224 bytes (API build time 17:35:31, application descriptor 17:35:30, ELF prefix `19907787d`).
Both 6,815,744-byte OTA slots and the partition table matched the clean build.

### Internal memory and authentication

ELF `33fd8d2cb` routes management frames via `esf_buf_alloc_dynamic` to the Wi-Fi adapter's internal allocator.
S3 `esp_coex_common_malloc_internal_wrapper` needs byte-addressable internal DMA RAM. PSRAM cannot substitute.
Driver buffers can run out too. Later reason-15 events lacked allocation warnings and leave the cause unknown.

| Allocation or ELF section (bytes) | Clean build | Patched build |
| --- | ---: | ---: |
| Internal `.dram0.bss` | 79,824 | 62,720 |
| External `.ext_ram.bss` | 16,420 | 43,220 |
| Internal `.dram0.data` | 25,419 | 25,419 |
| Event payload allocated from the internal heap at startup | 9,600 | 0 |

WS4 moved 17,200 bytes of HA client state and 96 × 100 bytes of events to external BSS. The internal heap starts
17,104 bytes earlier. The publication flag and queue control block remain internal. The old queue allocated its
block dynamically. BSS includes the new 92-byte block. Stacks, Wi-Fi buffer counts, both five-line RGB buffers,
pixel clock and VSYNC recovery stayed unchanged. See [HTTP and memory](#http-and-memory) for heap samples.

WS4 installs the PSRAM-first cJSON allocator before startup services create JSON. The 30 s loopback probe now
uses guarded `/favicon.ico` (HTTP 204), avoiding version JSON and OTA mapping. Its 4 s timeout and 300 s recovery
threshold still apply. Pending images still require HTTP 200 from `/api/version`, which still reads OTA state.

### Web setup

- Checking only the section's CSS class kept `/api/version` polling when settings were hidden. Device details
  now poll only when visible. Setup polls network status, deferring themes and OTA status until editor entry.
- Stalled settings reads used to block retries. Initial session and settings reads now time out after 10 s. Settings
  allow six attempts. A stalled session offers reload without access. Challenges and account errors keep sign-in.
- Translations share the startup deadline and can fall back to the built-in language. Recovery submits no network settings.

### Regression results

Chromium ran both BINs' assets with local WS4 mocks at 1440 × 900 (English) and 390 × 844 (Simplified Chinese).
Both opened setup. Over desktop startup plus 6.5 s, requests fell from 18 to 12 including three assets, full version
reads from four to one. Each mobile run withheld one endpoint's first reply (host time from DOM readiness).

| Withheld response | Clean d32a085 after 13.4 s | Patched editor |
| --- | --- | --- |
| Session | Still waiting | Reload offered at 10.14 s, no settings access |
| Settings | Still waiting | Second read opened setup at 11.27 s |
| Effective translation | Still waiting | Setup opened at 10.22 s |

- Six HTTP 503 settings replies showed the load error. Signed-out sessions and account-store 503 kept the editor closed.
- Host checks passed for JSON allocation/fallback, queue capacity/reuse, watchdog recovery, HTTP access and idle tracking
  on three profiles, nine WS4 control cases, seven S3 configuration checks and all 819 Web tests including native KNX fixtures.
- Tests used intact assets without hardware, radio simulation or truncated-script recovery.

## COM29 retest on 2026-12-19

### Flash and startup

- COM29 matched the ESP32-S3 v0.2 native USB ID. Before reset the panel showed setup with no LAN address.
  The 16 MiB backup held `61e715f0` in valid `ota_0`, an empty layout, no home Wi-Fi profile and the archived WS4 partition table.
- One USB backup block and three readback blocks needed smaller transfers. Full files passed on-device digest checks
  covering the original app slot, NVS, OTA data, core dump region and filesystem.
- Only app `f5a95737` was written at `0x20000`. Preboot readback matched, including 9,961,472 unchanged bytes outside the slot.

| Data | SHA-256 |
| --- | --- |
| Original full flash | `9389b9514069d8066573a74cfc22b5c4e1a6e763ada4882ac12134ae4a2adfb8` |
| New full `ota_0` including padding | `9682551f8e834f11b3d1506400701125249d018ac072d3fa5636563531d1d910` |
| Full flash after writing | `35a3faa5136c0bfd762471eedec7fbbb0a669962f12aec675e9c835321bc7429` |

The bootloader selected `0x20000`. Serial confirmed `betta-ha-panel-s3-ws4` v0.9.2, ELF SHA-256 prefix `19907787d`,
V2/V3 control wiring, ST7701S at 480 × 480 with two five-line bounce buffers and GT911. HTTP started on port
80 at +6.354 s and OTA reported `valid` at +6.526 s. The owner saw a stable logo, progress indicator and setup
screen. The boot log's 12-byte minimum came from the preceding 6,925 s run.

### Phone setup and network checks

The owner used this boot's displayed password throughout, saw JSON at `/api/auth/session` and `/api/version` on the phone,
opened `/`, entered Wi-Fi credentials privately, skipped Home Assistant and reached the editor. The display stayed stable.
Device wall time changed. Serial times use host monotonic seconds from reset (rounded to ms). Association times use driver ms.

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

- The LAN MAC matched COM29. The operator reported keeping the network, yet `awaiting_confirmation` showed 67 s left.
  A LAN `PUT /api/settings` with only `network_confirm: true` returned HTTP 200 and `rebooting: false`. The next read showed `confirmed`.
- Past the original 180 s deadline DHCP was ready, the saved profile configured and connected, and the automatic AP inactive.
  The empty layout matched backup apart from API orientation and two canvas dimensions. HA stayed unconfigured and disabled.
- Boot and LAN checks agreed on `ota_0`, `valid`, `d32a085e-dirty` at 17:35:31. The next partition was `ota_1`.

### HTTP and memory

LAN GETs returned HTTP 200. Each gzip body matched embedded bytes and decompressed. Phone transfers were not captured.

| Asset | Compressed bytes | LAN transfer time (ms) |
| --- | ---: | ---: |
| HTML | 28,744 | 673 |
| CSS | 49,309 | 1,127 |
| JavaScript | 548,442 | 8,501 |

- All 548,442 script bytes arrived despite overlap with the third client timeout and last send error. The first two
  timeouts were 34.009 s apart, consistent with a 30 s watchdog delay and 4 s loopback timeout. Long synchronous sends
  can block other requests. No socket or URL identifies the failures. At 436 s the probe passed again with zero failure
  seconds and no watchdog restart.
- All 11 PC `/api/version` reads every 30 s for 300 s returned HTTP 200 at uptimes 280–580 s. A KNX multicast join at
  +542.553 s coincided with owner-confirmed editor use. The last two samples include it. The layout comparison preceded
  those edits. The harness changed only network confirmation.

| Measurement | Bytes |
| --- | ---: |
| Total internal heap reported by the API | 327,371 |
| Current free internal heap across the 11 reads | 88,991–99,447 |
| Lowest internal watermark observed | 26,296 |
| Largest free internal block at each read | 47,104 |
| Current free PSRAM | 1,674,204–1,714,532 |

At 437 s minimum free stack bytes were 9,292 for HTTP, 13,164 for LVGL, 3,800 for Wi-Fi and 4,020 for the
external-stack network watchdog. The internal watermark sums region minima and cannot show RAM available for
a given Wi-Fi frame. The default image omits free DMA memory. No allocation failure was forced.

### Outcome and limits

COM29 stayed open **615.496 s** from reset with 284 lines, the last at +560.741 s, and no serial read error.
At 604 s the LAN API reported `confirmed`, `ota_0`, `valid` and a successful HTTP self-probe. All 43 PC GETs
and the single network confirmation returned HTTP 200. No further reset or rollback was observed.

- No `wifi:m f auth`, OTA mapping failure, `ESP_ERR_NO_MEM` or send error 11 appeared. Earlier client activity
  differed, so the minimum heap change cannot be attributed to the patch alone.
- Setup succeeded despite 16 reason-15 departures, three client timeouts, four send errors 104 with four
  handler failures and eight receive errors 113 near interface changes. No evidence implicates a stale password,
  failed allocation or specific browser request. A further AP-only test should correlate phone request times
  with server paths, byte counts and heap samples without collecting credentials or request bodies.
- The operator saw the editor. Phone-only network confirmation and persistence across power cycles remain untested.

## Offline HTTP follow-up on 2026-12-19

ESP-IDF 6.1.1 `wpa_auth.c` retries every 1 s. Either peer-response wait can end with reason 15 after four
attempts. All 16 events preceded DHCP and heap sampling. The missing handshake step and any memory failure
remain unknown. Wi-Fi protection, radio settings and RGB timing stayed unchanged.

One WS4 sender handles guarded embedded files over 8 KiB, freeing HTTPD for probes and APIs. Its on-demand
task uses a 5,120-byte PSRAM stack. Up to four IDF request copies (at most 1,736 bytes each before allocator
overhead) reference original assets. A fifth large request gets 503. Static RAM section sizes match.

Windows loopback ran both C handlers with HTTPD/task stubs, 8 KiB socket buffers and COM29-paced reads. Both gzip
bodies matched all 548,442 bytes. The old probe timed out at 4,006 ms. The new probe returned 204 in 0.93 ms during
an 8,522 ms download. A client reset interrupted another send. The request was released once and a fresh download passed.
These host checks passed both S3 handler tests, eight browser cases, seven configuration checks and 819 Web tests.

WS4 build 18:57:13 (ELF `33d659af`), 4,642,304 bytes (+880), 2,173,440 free per slot.
SHA-256 `1274cba12303c893cda5813beb80bd3e35d6f15222352d9d197ef099209899c0`.
The [COM29 LAN retest](panels3-ws4-http-validation.md) covers two editors and the sender stack. The AP stayed off.
