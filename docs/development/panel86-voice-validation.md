<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel86 voice and chime validation

The 2026-12-03 trial used a [Waveshare ETH-2RO](../hardware/panel86.md#audio-checks)
with ESP32-P4 v1.3 on COM27. The operator confirmed an attached speaker.
The IP101 Ethernet interface had a DHCP address throughout the checks. Wi-Fi was unconfigured.

## Installed image

| Item | Result |
| --- | --- |
| Application | `betta-ha-panel-86-v1`, v0.9.2, `0353790f-dirty`, ESP-IDF 6.1.1 |
| Application build stamp | 2026-12-03 12:58:07 |
| Application size | 6,576,512 bytes |
| Application SHA-256 | `0c9709e27c6d38e4522a8e284df713103259225de51db72f3d1ae28b26562688` |
| ELF SHA-256 | `6bb5c2f116dda6b6add2a6e3f24d7fefec034c6c0f9cb1f7d2b1554b8dd9a7bf` |
| Capacity and headroom per OTA slot | 6,815,744 bytes and 239,232 bytes |
| Full `ota_0` readback SHA-256 | `6436e698ca42b554d10e6e9492c49190f4ae63c2fc2b92973a42c55e3243b9f3` |

Before opening COM27, the USB identity, Ethernet MAC, device ID and running build
matched the previous installation. The ROM confirmed silicon revision 103.
The 32 MiB backup reused blocks only after device MD5 checks. The complete
device digest and local archive readback matched. The factory backup was retained.

Only the active application's sectors `0x20000–0x665FFF` were written.
The entire slot matched the application, 1,664 erased padding bytes and
237,568 unchanged trailing bytes. Before reboot the device MD5 over all Flash
matched the backup with just these sectors replaced. No separate wake model was installed.
After reboot the running stamp matched the table, the boot log reported the matching
ELF prefix, and `ota_0` was valid with `ota_1` next. No rollback was observed.

## Pairing and conversations

At first boot the assistant and wake detection were off, the local pairing
flag was false, full duplex was selected and volume was 50%. An initial
pairing check briefly returned Ready. A later check displayed an activation
code before returning to Ready. The operator confirmed pairing in the editor.
The following conversations exercised the resulting cloud connection over Ethernet.

The table shows differences between cumulative audio counters at successive
dialogue ends. TX and RX count frames sent to and received from the service.
Overlap counts TX frames during playback. The operator supplied the audible results.

| Dialogue | TX | RX | Overlap | Operator observation |
| --- | ---: | ---: | ---: | --- |
| 1 · Hold to talk | 70 | 74 | 0 | Correct recognition and audible answer after release. Closed with ×. |
| 2 · Voice wake | 659 | 449 | 451 | Counted continuously to 30 without audible chime, self-response or interruption. |
| 3 · Voice wake | 456 | 212 | 220 | Heard the standby chime, woke the assistant and interrupted counting with a question. |
| 4 · Voice wake | 287 | 80 | 85 | Woke it again after exit and heard a fresh answer. |
| 5 · Voice wake | 1,082 | 863 | 866 | Interrupted a slow count to 50. The speaker switched to the answer 7 before finishing the count. |

All four voice dialogues began with the default phrase 你好小智 and ended with
`farewell`. The manual dialogue ended with `manual`. Across one boot, 1,774
status samples recorded four wake hits, zero conversation connection errors
and zero reported capture drops. Status polling recorded no failures.

## Audio evidence and limits

- The log identified MIC1 and the MIC3 playback reference and reported local
  acoustic echo cancellation (AEC) in all four voice sessions. Dialogue 2
  recorded 451 AEC frames during playback and a peak reference amplitude of
  1,899. The operator heard no self-interruption. Echo attenuation was not measured.
- The local `barge_ins` counter stayed at zero in both interruption trials.
  In dialogue 5, two distinct recognition updates were sampled in
  `speaking_listening`. After the second update, cumulative RX rose from
  1,640 to 1,678. At 14:04:02.831 the panel was listening without playback.
  At 14:04:03.824 it reported speech again. The second recognition update
  was sampled at 14:04:04.069. Dialogue 3 also had listening gaps, but its
  individual recognition updates were not recorded.
- `barge_ins` counts a local cancellation when a new recognized utterance
  arrives during an active reply or while decoded audio is still playing.
  If the server ends the reply and playback drains before recognition arrives,
  the count stays unchanged. Both audible interruptions are consistent with
  zero local cancellations. The samples cannot reconstruct the server's packet
  order or establish what caused it to stop.
- Two temporary 30% chime previews returned `queued`. Speaker activity was true
  immediately before and after the first request, with no audible chime or gap.
  During the second request the panel was idle with wake detection running.
  The operator heard the chime and successfully woke the assistant afterward.
- The smallest nonzero stack margins observed for capture and playback were
  6,284 and 3,340 bytes. The final internal heap low-water mark was 99,220 bytes.

## Serial diagnostics

In 899.146 seconds the log showed one application boot, three consistent
JD9365DA reads, splash handoff, Ethernet link up and four local wake detections.
There was no recorded link loss, LVGL lock timeout, playback failure, panic or
watchdog restart. The retained crash list stayed empty.

- The codec library attempted to disable an already stopped I²S channel
  when setting its format on reopen. Each of the 27 errors was followed
  by a successful codec open within 42–74 ms by host timestamps. The driver
  also reported 24 adjustments from 240 to 256 DMA frames for alignment.
- Three ECDSA errors reported an unsupported accelerator. ESP-IDF 6.1.1
  falls back to software signature verification on this revision. Pairing
  completed despite three HTTP read timeouts during activation.
- The 17 MAC type lookup errors are consistent with the existing station
  address fallback for the device name on an Ethernet-only panel. The
  assistant uses the P4 base MAC. The naming fallback remains unchanged.

## Restoration and remaining checks

At the operator's request, the new pairing was retained and both the assistant
and wake detection were switched off. Listening and playback stopped.
The wake counter held at 7,483 frames in the final disabled samples.
The phrase, volume, full-duplex preference and emotion style matched the
initial defaults. Pairing persistence after a second reboot was not tested.

The layout (zero custom pages), KNX registry, authentication state, themes
and board I/O responses matched the pre-flash responses byte for byte.
The settings differed only in the live clock reading. English, Asia/Shanghai,
24-hour time, both relays off and RS485 at 115200 were retained. The backup
contained no local chart history samples for a record-by-record comparison.

Wi-Fi failover, the other wake phrases, forced network failures, cancellation
during pairing and v3.x acoustics remain untested on hardware. The
[board checklist](../hardware/panel86.md#audio-checks) covers further trials.
Raw backups and diagnostic logs remain local.

## Follow-up review

The operator's screenshot showed two placeholder boxes in the recognized
sentence `请从一慢慢数到50。`. The original compact font lacked 慢 (U+6162).
All other characters in the sentence were present. A read-only resource check
confirmed the optional transcript font was absent. The assistant and wake
switches were still off and the pairing flag was true.

The revised compact font adds 慢 and preserves the outlines and metrics of
the original 988 codepoints. It adds 296 bytes to the raw font and 191 bytes
to the compressed stream. The [optional extended font](xiaozhi-resources.md#local-transcript-font)
remains necessary for broader vocabulary. The LVGL regression checks each
glyph at both bubble sizes with and without the extended resource.

The revised ETH-2RO codec path checks the driver's channel state before
stopping an owned channel, requests 256 DMA frames and starts microphone
capture only when needed. Host tests cover idle and active channels, driver
errors, partial opens, chimes and speech. Packet-order tests distinguish
an active reply, a draining playback queue and a reply that has already
ended. The firmware counter is unchanged. The v1.x defaults select software
ECDSA verification. The v3.x profile retains hardware acceleration.

These changes were tested locally. The installed image in the first table
predates them. No firmware or font was uploaded during review. Physical checks
of the revised glyphs, codec reopening, chime-only startup and TLS are pending.

Both Windows review builds used ESP-IDF 6.1.1 and the same `0353790f-dirty`
source label as the installed image. Use the BIN digest to distinguish them.
Both contained the revised compressed font and retained the partition table.

| Local profile | BIN bytes | Free bytes per slot | BIN SHA-256 |
| --- | ---: | ---: | --- |
| `panel86-v1` | 6,573,664 | 242,080 | `c8f1540670570c2af55c5ea11e46c466e5a9f49e45c812ee5e33c408fdb9587a` |
| `panel86-v3` | 6,550,480 | 265,264 | `33a84871bcb9cdeba3d2839846cc888a226a3f55caa30f668a9d70ad80d4868a` |

The two LVGL font and dialogue CTests, the Panel86 host suite, packet-order
regression and wake-model packaging tests passed on Windows. All 700 standalone
web tests passed. The two web cases requiring a KNX worker passed in the
15-test KNX suite.
