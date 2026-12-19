<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Waveshare S3 LCD-4 Wi-Fi setup

On 2026-12-15 COM29 matched the native USB identity of the [Waveshare touch panel](../hardware/panels3-ws4.md).
The last verified application was [`61e715f0`](panels3-ws4-com29-validation.md), ESP-IDF 6.1.1.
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

## Interpretation and offline checks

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

## Open checks

Capture 600 uninterrupted seconds with a known phone. Record the response to the small `/api/auth/session`
control, then `/api/version` and the setup page separately. Keep the setup AP address distinct from the phone lease.
Check the version, hardware revision, OTA state and display during traffic. After successful setup, sample
current and minimum internal heap and largest internal block for five minutes. The default API does not report free DMA memory.
