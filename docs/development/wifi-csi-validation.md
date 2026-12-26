<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Wi-Fi CSI validation

## Scope

The [motion wake setting](../display.md#wi-fi-csi) uses changes in the signal from the
associated access point. The presence state lasts for a configurable interval after motion.
A stationary occupant, distance and direction cannot be inferred from this state.

Both S3 profiles have native CSI. Motion wake and night wake default to off. The station
must be enabled. An access point on the panel alone cannot provide the signal.
Camera panels use their camera controls. Stock P4 radios do not provide CSI.
The [optional C6 pair](wifi-csi-c6.md) needs a live radio acknowledgement.

## Guition field evidence, 2026-12-26

Phase E.4 used v0.9.3, built at 07:58:47 with ESP-Clang 21.1.3 and ESP-IDF 6.1.1.
Boot 224 ran from `ota_0` and marked the image valid at 61 seconds.
The owner confirmed a complete, centred logo.
The settings read back as enabled, sensitivity 5, hold 30 seconds, night wake off.
Refreshing the score preserved a 31-second draft. Discarding it left 30 seconds saved.

| Window | Usable frames | Motion events | Wake requests | Screen wakes |
| --- | ---: | ---: | ---: | ---: |
| Confirmed quiet, 83 s by device uptime (82.4 s host) | 657 | 0 | 0 | 0 |
| One labelled walk, 18 s by device uptime | 143 | 2 | 1 | 1 |

During 64.2 seconds without host requests the panel collected 509 usable frames.
The walk used station ACK samples at about 8 Hz. Brightness rose from 15% to 100%
and the owner saw the screen brighten. The recorded 453 ms covers the interval from
firmware wake request to the software backlight increase. Physical motion onset and
light output were not timed. A prior wake had no label. A later wake during other
activity is excluded from both windows.

At 227 seconds the panel reported 36,611 bytes free internally, minimum 7,796,
largest block 10,752 and free PSRAM 661,020. Stack low-water marks in bytes were
1,812 for the event task, 2,892 for Wi-Fi and 8,572 for HTTP. No Wi-Fi disconnect,
queue drop, calibration reset or watchdog restart was counted. The log included
seven HA WebSocket timeouts. TLS timeouts occurred before and after the update.
This short run cannot establish long-term memory margins or a false-wake rate.

## Offline review, 2026-12-26

The original editor could leave the CSI page after a newer status poll confirmed an
unchanged C6 lease. An older full response could also restore a hidden page. Both
new Node regressions failed against the staged editor. A delayed manual
response reproduced the navigation error in Chrome.

The editor now orders lease evidence and measurements separately. A poll with the
same availability supersedes older contradictory replies. It still allows a pending
measurement for the same live lease. A real loss hides the page and invalidates the
reading. Reconnection restores the unsaved draft. Network fields still update.

| Check | Evidence |
| --- | --- |
| Host | Detector, runtime, probe, radio peer, CSI and stock gateway watchdogs, network trial. Includes late ACK and data from a previous association, rejected rate changes and rollback. |
| Settings | Four capability profiles, both S3 setup paths and storage round trips. The storage suite includes 298 NVS and allocation faults. |
| Editor | 914 Node tests passed, none skipped. Web and translation catalog checks passed. |
| Browser | 18 Chrome tests on loopback. Guition at 1,440 px and LCD-4 at 390 px across seven languages, save and reload, camera and stock radio exclusions and a simulated C6 lease loss and return. |
| LVGL | Synthetic I/Q through the detector and display timers. Covered a dimmed backlight, flip saver, both night policies, brightness preview, touch priority, stale samples and disconnect. |
| Tooling | 105 distinct tests across S3 configuration, release assets, logo, local editor, network, Panel86 and simulator selection. Includes all 12 release tests using Git Bash where required. |

The Windows reruns used Clang for C input on stdin, Git Bash for the selection case
that failed to start and a native compiler with an executable suffix for the Node
navigation comparison. Test expectations were unchanged.

### Simulator results and limitation

The Guition group passed 22 of 24 cases with Windows Zig 0.14.1 Debug and SDL2.
The new `wifi-csi-display-wake`, `boot-splash-deferred-hide` and `ota-progress-layout`
all passed the individual CTest result checks. Nine existing clock and BMP cases passed.
The final group used the locked time zone database for Europe/Berlin.

`knx-layout-and-controls` and `popup-transition-lifecycle` both stopped with
`0xc000001d` in LVGL's `lv_roller.c` at line 630. A standalone 480 × 480 LVGL
snapshot with ten options and three visible rows reproduced the trap without any
panel or CSI code. At index 0 the label offset was zero and rendering succeeded.
Indices 4 and 9 gave offsets of −100 and −225. The signed left shift of a negative
offset in `draw_main` trips the Debug check. Both failures remain open. The
dependency and the checks are unchanged.

## S3 build comparison

The independent build tree started at `a8e0b7b2` with the reviewed source overlaid.
The two repository builds used ESP-IDF 6.1.1, Xtensa GCC 15.2.0 and the same S3 lock.
The prior E.4 row used a different compiler. Size differences include toolchain effects.
Both OTA slots hold 6,815,744 bytes each.

| Build | Application bytes | Free per slot | DIRAM used | External BSS |
| --- | ---: | ---: | ---: | ---: |
| Guition E.4 | 5,349,312 | 1,466,432 | 165,227 | 43,284 |
| Guition GCC | 4,704,752 | 2,110,992 | 157,330 | 43,292 |
| Waveshare LCD-4 GCC | 4,745,584 | 2,070,160 | 156,250 | 43,292 |

Application SHA-256 values, in table order

```text
bdb9216ba845f165b4eb51e3be8f639c05d124b5252d5bb5bee105e800d0356f
162226678dfc7600689ec00f2e5e510322b869f7eb0e2bf4423f7c12d927f667
92f42b22be9643e8f3c507d0d99aa6f543df8345bd8978928c6eba1e2ea6d771
```

DIRAM is the linker map total from `esp_idf_size`. External BSS is the ELF
`.ext_ram.bss` section. The native capture buffer uses 3,208 bytes of PSRAM
before allocator overhead, comprising 16 samples of 136 bytes and two profiles
of 516 bytes. Allocation is conditional on a connected station with detection
enabled. The network worker detaches the queue before freeing the buffer.
The system event task stack increased from 2,304 to 4,096 bytes.
The GCC images have no runtime heap, stack or physical display measurements.

The Guition and LCD-4 application descriptors report 08:42:54 and 08:54:12 on
2026-12-26 respectively. Both use 16 MiB flash, octal PSRAM at 80 MHz, external BSS,
CSI enabled in the driver, IRAM-safe RGB interrupts and no per-VSYNC restart.
Guition uses UART. LCD-4 uses USB Serial/JTAG and the WS4 board flag.

The local release script used the ESP-IDF environment's esptool 5.3.1. Git Bash
initially selected an older system executable that rejected `merge-bin`. With the
IDF tools first on its search path, the script verified both factory images
(4,835,824 and 4,876,656 bytes respectively), both OTA images and `SHA256SUMS`.
The check compared the generated configuration and compiler header, embedded
configuration digest, board identifiers, bootloaders, application bytes and ELF hashes.
No P4, C6 or hardware update was part of this review.

## Phase F field protocol

1. Start with Guition. Repeat on LCD-4 as a separate series. Verify the board,
   approved image, recovery copy, settings, display timings, station and OTA state.
   Keep the existing layout and log the boot identifier. Obtain approval before
   updating firmware or changing network or display settings.
2. Use sensitivity 5, a 30-second hold and night wake off. Confirm no sampling
   while disabled. Enable detection, wait for 24 usable samples, then wait through
   the hold and normal dim delay before each independent trial.
3. Record counters before and after quiet intervals with the editor closed and
   again with it open. Separate fan and door activity. Compare usable rate, ACK
   and data source, gateway replies, gaps and calibration resets. Repeat under
   sparse traffic near 1 Hz if available. Record the achieved cadence.
4. Mark walk starts independently. Repeat approach, retreat, lateral and diagonal
   walks at 0.5, 1, 2, 3, 4 and 5 m with slow, normal and fast passes. Report
   attempts, detections, missed walks and physical wakes by condition. Separate
   movement-to-light timing from request-to-backlight timing. Report timing
   uncertainty and leave unmeasured intervals blank.
5. Exercise both night policies, touch and brightness preview. Check reconnect
   and recalibration where approved. Old samples must never wake the display.
   Compare manual sensitivity settings before considering adaptive tuning.
6. Monitor one unchanged build continuously for 24 hours. Record CPU, free and
   minimum internal heap, largest block, PSRAM, stack margins, probe replies,
   drops, resets, Wi-Fi and HA continuity. Record observation gaps. Restore
   temporary settings and compare readback with the original configuration.

Proposed targets are at least 95% detection within 2 m, a physical wake within
2 seconds, fewer than 0.1% queue drops and at most one false wake per 24 verified
quiet hours. Report the actual labelled quiet duration separately from uptime.
Investigate any crash, unexpected restart, sustained memory decline or unexplained
HA loss. None of these long-run or physical targets has been established here.
