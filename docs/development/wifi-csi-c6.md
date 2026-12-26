<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Wi-Fi CSI on ESP32-C6

The camera-free [LCD-4B](../hardware/panel4.md) and [ETH-2RO](../hardware/panel86.md)
use an ESP32-C6 radio over SDIO. The P4 cannot capture channel measurements itself.
The standard [C6 adapter](build.md) does not report CSI. These panels need both
the optional host build and a separately installed C6 application. The S3 presets
use native Wi-Fi and do not need this procedure.

This is an experimental development configuration. Keep the stock builds for normal
releases. Confirm the board revision, C6 flash size and direct C6 recovery access
before attempting hardware trials. The panel's USB programming port normally targets
the P4. A C6 application image cannot be installed through the panel OTA page.

## Build the pair

Use ESP-IDF 6.1.1 with tools for both targets. In an ESP-IDF PowerShell terminal
at the repository root, build the radio application separately.

```powershell
idf.py -C tools/wifi_csi_c6 build
```

The independent project selects ESP32-C6, ESP-Hosted 3.1.0, MCU RPC v2, SDIO and
the 4 MiB dual-slot layout. Its application is `tools/wifi_csi_c6/build/betta_csi_c6.bin`.
It provides Wi-Fi, memory monitoring and the CSI relay. Bluetooth and enterprise Wi-Fi are disabled.
It is not a drop-in replacement for every feature of the ESPHome image.

For the P4, follow [Build firmware](build.md) including the standard C6 image in
`release/`. Start from fresh defaults so a cached configuration cannot silently
disable the peer channel. Select the exact panel preset.

```powershell
$env:EXTRA_DEFAULTS = 'config/sdkconfig.defaults.wifi-csi-c6'
./scripts/build.ps1 panel4 reconfigure build
Remove-Item Env:EXTRA_DEFAULTS
```

Use `panel86-v1` or `panel86-v3` for the matching ETH-2RO board. Confirm
`CONFIG_ESP_HOSTED_HOST_FEAT_PEER_DATA=y` in the generated P4 configuration.
Leave the release adapter and its version checks intact. The P4 does not auto-build
this project or replace a running 3.1.0 adapter with another image of that version.
Provision the radio separately using the board's C6 programming interface and
the matching project outputs. After a C6 firmware change, repeat the checks below.

## Transport and checks

The P4 first sends a versioned probe with sampling disabled over ESP-Hosted
[peer data](https://github.com/espressif/esp-hosted-mcu/tree/235aca95b52e3501b55eeb610b0275d288edc8c2/examples/peer_data_transfer).
The P4 build advertises `features.wifi_csi` independently of peer availability.
Only a matching acknowledgement sets `wifi_csi_available` in the administrator's settings response.
Saved `wifi_csi` preferences remain available to backups when the lease expires.
Sampling requires an associated station and the saved detection setting. The P4 waits for the sampling acknowledgement before
starting gateway probes or processing measurements. A renewal every three seconds keeps the nine-second
lease alive. Loss of the host ends sampling when the lease expires.

The network worker queues the latest requested state. The C6 diagnostics worker
sends it under the Wi-Fi manager lock with a 250 ms RPC response timeout.
The watchdog checks the default gateway with a separate two-second deadline per
attempt, so unrelated Wi-Fi replies cannot extend a missing gateway reply.

The C6 copies at most 20 samples per second through a one-slot queue. Each sample
contains a source MAC and 128 signed I/Q bytes. Packet payloads are excluded.
The C6 filters by the connected AP's BSSID before rate limiting, so clients
on the panel's own access point cannot consume sampling slots. The C6 keeps
a consistent radio format during a burst. A change of training field
requires five seconds without matching samples. The P4 checks the associated
BSSID and ignores the first four bytes before comparing subcarriers.

1. With the stock C6, verify normal network operation and a hidden CSI page.
2. With the matched pair, enable the station and check availability after association.
   Confirm detection stays off until enabled in the editor.
3. Enable detection. Check for valid samples while idle and movement on approach.
   Check that stopping movement allows the presence hold to expire. Repeat at night
   with night wake off and on.
4. Disable the station, reconnect and change access points. Confirm old samples
   cannot wake the screen. On ETH-2RO, repeat with Ethernet active as the default route.
5. During a controlled bench trial, interrupt renewals. Verify the C6 stops within
   nine seconds of the last renewal and the P4 reports the peer unavailable.
   On Ethernet, verify that returning to Settings preserves an unsaved room name
   and that a backup still contains the saved sensitivity and hold time.
