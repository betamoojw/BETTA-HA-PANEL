<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel86 IPv4 cancellation validation

The [Waveshare ETH-2RO](../hardware/panel86.md#wired-network) test on 2026-12-12 used P4 v1.3 on COM27.
Both images ran on the panel. The original cancellation incident and the revised image's
dual-interface trials are recorded separately from the simulated failures.
See [Network settings](../editor.md#network-settings) for the user procedure.

## Original COM27 evidence

The panel ran `50611a0d` from `ota_0`. Both interfaces had DHCP addresses. With exclusive use of the leased
Ethernet address confirmed, the trial used the same address and subnet settings as a static profile.
Ethernet could confirm the trial. The unchanged Wi-Fi interface remained reachable and could not confirm it.

- The HTTP client sent one `PUT /api/settings` with `network_cancel` through Ethernet. Its 7 s read timeout
  expired after 7.034 s. A separate read-only editor already showed DHCP restored 3.871 s after cancellation.
  Both interfaces subsequently reported `rolled_back` and `ESP_OK`. The boot sequence stayed at 45.
- UART time since boot was 114.541 s at Ethernet down, 114.553 s at `httpd_txrx: httpd_sock_err: error in send : 113`,
  114.558 s at handler failure and 117.259 s at Ethernet DHCP ready. In ESP-IDF 6.1.1 lwIP, 113 means
  `EHOSTUNREACH`. The log has no request ID, so the association with this PUT is plausible but unproven.
- A separate unconfirmed trial expired at the device's 180 s limit. The API first showed DHCP restored
  after 184.205 s, including link recovery and sampling delay, with `rolled_back` and `ESP_ERR_TIMEOUT`.

## Ordering and offline checks

Previously, `network_service_cancel()` requested rollback and woke the worker before
`handle_network_control()` built and sent the reply. A periodic `network_trial_step()` could also
restore the saved profile during that interval. The reply could lose its route while DHCP restarted.

The revised service reserves cancellation under the trial lock. Confirmation and repeated cancellation
then fail with HTTP 409. The handler sends JSON outside the lock and releases its own reply reservation.
The worker observes the following rules.

- If the candidate has not started, discard it without reconfiguring either interface.
- After a successful send, allow 400 ms for TCP to drain before rollback. Send success cannot guarantee
  client receipt. A detected disconnect or response construction failure releases rollback immediately.
- If the sender never returns, the worker can roll back after 10 s or at the original 180 s deadline,
  whichever comes first. Neither the send nor the drain extends that deadline. The worker normally checks
  every 500 ms. Driver and DHCP time are additional. A stale completion cannot release a newer trial.

The Windows host harness ran the firmware control and trial functions with a simulated clock, interfaces
and HTTP sends. Forcing a worker step during reply construction on the original code removed the reply
route and triggered the simulated 113 failure. This reproduces the ordering hazard. The measured client
and editor timings above come only from the original panel run.

| Offline regression | Result |
| --- | --- |
| Ethernet trial with Wi-Fi up | A simulated 7 s send kept its route. The handler returned 200 with `rolling_back`, then restored Ethernet once after the drain. |
| Disconnect, JSON allocation/serialization failure, missing callback | Cancel restored the baseline. An unsuccessful initial response never applied the candidate. |
| Expiry, cancellation during apply, late completion | The original deadline prevailed even across a driver call. The next trial was unaffected. |
| Competing operations | The first accepted operation won in either order. The other operation returned 409. |
| Editor | One cancel PUT, then status GETs after lost replies or brief outages. Stale results did not revive the trial. Terminal status cleared the transient error and retained genuine device errors. |

The Panel86, network DVT and offline editor Python suites passed 37/37. The Web suite passed 785/785
with the native KNX test service, including 14 network settings cases. No tests were skipped.
The local Chrome editor check passed all 16 desktop/mobile cases in English and Simplified Chinese.

In a separate Chrome loopback replay, the simulated server accepted one cancel PUT. The test intercepted
its 200 response, sampled the server independently at 3.886 s and dropped the reply at 7.009 s.
Both interfaces were already DHCP-ready at the sample. One subsequent status GET restored the editor's
success message with no warning or second PUT. The sampling and drop times were deliberately scheduled
to resemble the incident. They do not measure DHCP or firmware performance.

## Build comparison

Both Windows builds used ESP-IDF 6.1.1 and the repository wrapper for `panel86-v1`.
The effective sdkconfig, dependency lock and binary partition table matched. Each OTA slot is 6,815,744 bytes.
The revised BIN contains the matching ELF digest.

| Build | BIN bytes | Free in ota_0 | Free in ota_1 |
| --- | ---: | ---: | ---: |
| Original `50611a0d` | 6,602,864 | 212,880 | 212,880 |
| Revised `50611a0d-dirty`, 2026-12-12 18:41:38 | 6,603,312 | 212,432 | 212,432 |

The change adds 448 bytes. SHA-256 digests follow in original BIN, revised BIN and revised ELF order.

```text
0bb1a6aedf0dd5dfa4402d28b948583298d7433909509cd98584c523597587ad
ad3eef8bddf3a77cdf9223639dea4cc96bd1cdb7c24412acbed0ab81e7a4ded0
49aa869f36e0052d9b7499315f146fceadb94d820af4ac7bbc9d52a2172eb70b
```

## Revised image on COM27

On 2026-12-12 the HTTP snapshot matched the original build at 17:45:17. The application and full
`ota_0` digest matched the previous readback. The 32 MiB backup combined serial reads with blocks
whose device digests matched archived copies. Its whole-flash MD5 matched the chip. The backup check
verified 23 live NVS entries, 56 shared settings fields, the LittleFS layout, KNX registry and font.

Only the running slot at `0x20000` was updated. A complete 6,815,744-byte readback matched the revised
BIN, 3,536 bytes of sector padding and 208,896 untouched tail bytes. All six other partitions and the
expected whole-flash digest matched before reset. The full slot SHA-256 was
`f1c01fbb7f7ac454e61bdc7d77759e4e96ed2bed89abc11dc2bcd0df27407a19`.

- The serial log identified the application at `0x20000` and ELF prefix `49aa869f3`. The API reported
  `50611a0d-dirty` at 18:41:38, `ota_0` valid, OTA idle and safe mode off. Boot sequence advanced
  once from 45 to 46. The C6 reported 3.1.0. No rollback to the previous image occurred.
- Host UART timestamps from the reset marker put IP101 link up at 10.570 s, Ethernet ready at
  11.588 s, splash hidden at 15.700 s and Wi-Fi station IPv4 at 17.992 s.
- Two independent Chrome sessions loaded the editor through Ethernet and Wi-Fi. Both showed the two
  DHCP addresses, with Ethernet preferred and no pending trial. Each made two network status polls.
  All requests in this baseline were read-only. The served editor bundle matched the local build.
- The saved profiles matched, including the access point policy. The default clock layout had no
  configured pages or widgets, and the enabled KNX registry had no objects. There were no saved graph
  samples to compare. Login protection remained off. The voice pairing, assistant and wake settings,
  installed Chinese font, both retained crash reports and their hashes matched. Both relays read off
  and RS485 remained at 115200 baud. The post-flash reset cleared the previous trial's transient
  timeout status to `idle` and `ESP_OK`.

## Revised dual-interface trials

The owner confirmed exclusive use of the Ethernet lease for the test. Each temporary Ethernet profile
copied its DHCP address, mask, gateway and both DNS servers. Wi-Fi stayed on DHCP. Two independent
Chrome contexts loaded the panel editor, one via Ethernet for actions and one via Wi-Fi for observation.
The active Ethernet address offered confirmation. The unchanged Wi-Fi address did not. The stored
profiles still read DHCP during the trials. No confirmation was sent.

Browser request dispatch and host UART receipt used the same Windows monotonic clock. The editor
times use browser timestamps relative to dispatch. Times include transport, serial buffering and
browser sampling. A link event is the first matching UART line, with duplicate down notifications
grouped. Editor completion requires the restored message and both DHCP addresses. The original
3.871 s observation used a separate Ethernet editor. The new observer used Wi-Fi, so these times
cannot establish a change in DHCP speed.

All times below are seconds after cancel dispatch for the first two trials and after the initial
trial PUT for automatic expiry. Link up means the IP101 was waiting for a DHCP address.

| Trial | Ethernet down | Link up | DHCP ready | Ethernet editor | Wi-Fi observer |
| --- | ---: | ---: | ---: | ---: | ---: |
| Normal cancel | 0.516 | 2.112 | 3.135 | 4.665 | 3.449 |
| Window closed | 0.518 | 2.213 | 3.236 | Closed | 6.845 |
| Automatic expiry | 180.238 | 181.934 | 182.957 | 183.945 | 184.739 |

### Normal cancellation and duplicate protection

The cancel PUT returned HTTP 200 headers in 48 ms and complete `rolling_back` JSON in **51 ms**.
The first Ethernet down line followed the complete reply by **465 ms**. The original client timed
out after 7.034 s. Both revised editors eventually showed the restored settings without an error.

The browser harness delayed delivery of one genuine pre-cancel `awaiting_confirmation` JSON result
to the editor without changing its contents. Both actions were disabled immediately after the first
click. A second native click on the disabled control emitted no PUT. Releasing the old result after
both editors showed DHCP did not bring back confirmation or change the displayed result.

### Closing the action window

The action window closed 20 ms after cancel dispatch, before the browser recorded a response.
The independent observer saw `rolling_back` at 1.210 s, then `rolled_back` with Ethernet still
awaiting its address at 2.799 s. The message appeared at 2.855 s. DHCP became ready at 3.236 s,
and the next regular poll showed both addresses at 6.845 s. Closing a window proves recovery without
the action window. It does not prove that the panel's send call failed.

### Automatic expiry and request counts

The start response advertised 180 seconds. The last confirmable poll showed one second remaining.
With no confirmation or cancellation, the Wi-Fi observer then saw `rolling_back` with zero seconds left.
Both editors reported `rolled_back` and `ESP_ERR_TIMEOUT` after DHCP recovered. Both manual trials
instead ended with `rolled_back` and `ESP_OK`.

Counts cover both windows from editor load through the end of each trial. Status polls are included
in editor API GETs. The additional verification GETs are counted separately. Assets, the read-only
baseline and final backup exports are excluded.

| Trial | Start PUT | Cancel PUT | Confirm PUT | Editor API GETs | Status polls | Verification GETs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Normal cancel | 1 | 1 | 0 | 50 | 11 | 16 |
| Window closed | 1 | 1 | 0 | 48 | 8 | 16 |
| Automatic expiry | 1 | 0 | 0 | 356 | 237 | 16 |

### Serial diagnostics and final checks

- The 1,021.542 s capture had **zero** `error in send : 113` messages and no URI handler failure.
  There were 26 `error in recv : 113` warnings. The three static transitions accounted for 7, 6 and 6,
  and the corresponding rollbacks for 2, 1 and 4. Three `recv : 104` warnings preceded the trial PUTs,
  one per session pair. These socket messages do not identify individual requests. All 256 recorded
  network status polls returned HTTP 200.
- Six KNX multicast leave warnings (`errno=125`) each had a subsequent join. The final routing state
  was `running` with zero objects and zero sent, received or rejected telegrams. No KNX control or
  actuator test was performed.
- Both interfaces returned their original DHCP addresses, mask, gateway and DNS values. The saved
  profiles and AP policy matched. The only differences in the settings response were local time and
  Wi-Fi signal strength. The layout, registry, login state, voice settings, pairing, Chinese font,
  two reports and I/O state matched the baseline. After serial capture ended, both management addresses
  still reported boot sequence 46, uptime 1,075 s and a valid `ota_0`.
- Forced send failure, a stalled send reaching the 10 s limit, and simultaneous competing confirmation
  and cancellation have host coverage only. These trials used one physical v1.3 panel, one run per
  scenario and the same reserved address. No persistent static change or address migration was tested.
