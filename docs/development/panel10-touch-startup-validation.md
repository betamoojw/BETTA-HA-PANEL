<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Panel10 touch startup validation

**COM24 · 2026-12-24 · boot 342** ran `2ac3e6a1` (v0.9.3, ESP-IDF 6.1.1, P4 v3.2).
The app descriptor matched ELF SHA-256
`c83f46f69c96d8673a45b87a4c81353fdc0e43c50058bff2279d506044db47df`.
Times below are host UART arrival times within one 139.588 s capture.

| Elapsed | Observation |
| --- | --- |
| 8.294 s | LCD-X display initialized. |
| 16.613–16.668 s | GT9271 found at `0x5d`, registered for 10 ms polling through the GT911 driver. |
| 19.421 / 19.510 s | Both audio codec opens succeeded on the shared bus. |
| 26.755–26.818 s | Bus busy timeout, failed hardware clear, then failed touch status read. |
| 26.884–27.280 s | Seven more failed reads, each preceded by a failed clear and `reset hardware failed`. |
| 28.290 / 28.396 s | OV5647 detected and ready. Six light samples followed from 29.543 to 137.478 s. |
| 38.667 / 96.821 s | Page change and later network icon tap. The owner confirmed navigation and one tap each to open and close Wi-Fi. |

## What the errors establish

The eight `GT911:232` errors were attempts to read register `0x814e`, spaced 66 ms apart over 462 ms.
The device timestamps also span 462 ms (20:24:30.825–20:24:31.287). This measures the error
reports only. The first transaction started earlier.
In IDF's synchronous path, only a NACK followed by BUS_BUSY beyond the 50 ms transfer
setting emits this busy message. Hardware clear has its own 50 ms limit. The next seven
attempts failed during pre-transfer recovery, before issuing another command. A bus lock
timeout would return earlier. The UART cannot identify which device or signal caused the
first NACK, measure lock hold time or date the first successful scan after the burst.

Touch (400 kHz), camera SCCB (100 kHz) and audio share I2C1 on GPIO7/8. The matching ELF
starts the ambient task after display initialization and delays camera access by 20,000
ticks at 1 kHz. Its first possible access around 28.29 s falls after the last touch error.
The [1,031 s incident on 84a936af](local-camera.md#com24-camera-retest) included SCCB errors.
This capture showed no such overlap or further touch failures. The previous `1b6133ad`
boot capture had no touch errors. These two boots cannot establish a version regression.

## Offline replay

The `/api/version` snapshot at 63 s reported zero touch reads and errors despite the UART burst.
Panel10 now feeds the existing poll counters. `i2c_errors` counts failures returned by
`esp_lcd_touch_read_data()`. It cannot capture bus errors the driver does not propagate.
Only a valid scan with no points counts as empty. Coordinate extraction errors count
only towards polls and timing. The [gesture and polling policy](panel10-i2c-validation.md#shared-bus)
and camera startup are unchanged.

The host fixture ran the IDF clear, reset and transaction paths with simulated ticks and
registers. One NACK with a stuck bus and seven pre-transfer failures each released the bus
lock. Clearing the fault allowed two reads on the same handle. Replaying the eight timestamps
failed the counter assertion before the change and passed afterwards. Touch, adapter and
ambient camera checks passed. Both touch sources cross-compiled with the archived Panel10 flags.

## COM24 counter verification

**2026-12-24 · boots 343–346.** The Panel10 build used the same base and IDF with
the workspace changes (`2ac3e6a1-dirty`, API build time 21:02:59). All 1,745 active
SDK options, the dependency lock, partition table and embedded C6 3.1.0 image matched
the previous build. The three host I2C, lifecycle and adapter checks passed again.

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Application | 6,727,840 | `9c65a25bcf9b048fb4d0a2d6db27c438a1b48dc794275ce9a0975c1580904b38` |
| Full slot readback | 6,815,744 | `32347f677999c102e05b8b938f531f1f744c217ab54eab78807f6538df87295a` |
| Matching ELF | — | `00a9d53a6bb72f0574d1a080ee39de5e96afec8d647952d8e3f5775bd6f30edf` |

The 32 MiB backup used device-checked blocks from the previous archive, known erased
blocks and fresh serial reads for changed blocks. The full device digest matched before
writing. Only `ota_0` at `0x20000` was written. The slot matched byte for byte including
sector padding and the preserved tail. All six other partition digests and the expected
whole-flash digest matched before reset. Each slot has 87,904 bytes of headroom.

### Startup observations

One continuous 395.328 s UART capture covered the first boot and three web restarts.
Each restart returned HTTP 200, followed by one software reset marked manual. All four
boots loaded the expected ELF prefix from `ota_0`, reported a valid image and idle OTA,
and reached the dashboard without rollback. Times are relative to host receipt of
each ROM `rst:` line. The first three timings use UART arrival. The last three columns
use the final `/api/version` poll in each round, timed at HTTP request start.

| Boot | GT9271 ready | OV5647 ready | First light sample | Polls at elapsed seconds | Late polls | Max gap (ms) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 343 · first | 18.024 | 28.266 | 29.408 | 4,717 at 73.168 | 30 | 2,001 |
| 344 · restart 1 | 15.513 | 28.275 | 29.419 | 8,073 at 104.831 | 32 | 2,011 |
| 345 · restart 2 | 15.525 | 28.277 | 29.420 | 4,972 at 72.676 | 29 | 2,002 |
| 346 · restart 3 | 15.843 | 28.274 | 29.416 | 4,886 at 72.523 | 28 | 2,011 |

- No busy timeout, failed clear or failed hardware reset appeared. All 37 recorded
  samples reported zero `touch.i2c_errors`. Reads increased between samples in each boot.
  At about 26, 27 and 28 s the counts were 267/365/463 (343), 529/628/729 (345) and
  493/590/694 (346). Late counts held steady across those three windows.
- DHCP changed the address on boot 344. Requests to the previous address timed out.
  The owner confirmed the new address. Sampling resumed on the same boot after matching
  the UART lease, MAC and running image. The first sample was at 93.627 s. Only UART
  and later cumulative counters cover the early interval on this boot.
- `late` counts gaps over 50 ms between completed polls. The maximum was already
  present by 22.705 s on boots 343, 345 and 346, before the earlier failure window.
  Boot 344 lacks this timing evidence. Layout construction could delay polling
  while holding the display lock. Its logged 1,286–1,300 ms covers only part of
  startup and does not measure the full lock interval. The counters cannot date
  an individual gap, identify the lock owner or measure I2C transaction duration.

### Reset boundary and physical checks

In the continuous capture, UART logged the third restart request at 254.289 s
and Wi-Fi disconnection at 255.096 s. One panel I/O transaction failed at
255.213 s and GT911 reported a failed
status read at 255.223 s, 123 ms before the next reset marker. This single failure
on boot 345 followed its last HTTP sample. No corresponding busy timeout or clear
failure appeared. The counter reset at boot, so the error increment and recovery
within that session could not be checked. WebSocket errors during network shutdown
cleared on restart. HA authentication was healthy at the end.

The owner confirmed the logo, Wi-Fi message and dashboard on the first boot and
single-touch opening and closing of the Wi-Fi popup after camera startup in all four
rounds. Each round had a network icon event and subsequent ambient readings. Boot
344 logged two icon events 6.433 s apart. The event log does not count close taps.
The API reads counters individually, so differences between fields cannot establish
the number of physical taps.

The final layout (10 pages, 61 saved widgets, two graph bindings) and 302-object KNX
registry matched the originals byte for byte. No saved graph history files were
available for sample comparison. DHCP settings, login protection, camera configuration,
voice pairing, wake settings and stored font matched. No new crash report appeared.

The eight-read startup burst did not recur. Recovery from that burst is covered by
host replay only. If it recurs, correlate SDA/SCL traces with the UART to locate
the first successful poll. Sample the counters before any reset.
