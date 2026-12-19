<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel86 mDNS validation

The 2026-12-19 test used a [Waveshare ETH-2RO](../hardware/panel86.md#wired-network) with P4 v1.3 on COM27.
See [Network settings](../editor.md#network-settings) for the editor controls.

## Build and backup

The original `ad2c369c` application reported `574e320b-dirty`, 15:21:12, valid `ota_0` and C6 3.1.0.
The panel had Ethernet and Wi-Fi DHCP leases on the same subnet. Ethernet was the preferred route.
There was no existing mDNS setting, no active network trial and no retained crash report.

The 32 MiB backup used device digests for each block, reusing matching bytes from the previous verified archive
and reading changed blocks over COM27. The whole image matched the chip digest and the separate application slot
matched the image on disk. Verification covered the partition table, OTA selection, 23 live NVS entries, 56 common
settings fields, the installed Chinese font, the layout and the KNX registry. Both the layout and registry were
empty. There were no chart samples to compare.

The candidate was built from `02f30745` with the local mDNS changes using ESP-IDF 6.1.1 and the
`panel86-v1` preset. The 6,636,608-byte application leaves 179,136 bytes per OTA slot.
Its SHA-256 is `362c0a3679f558310441dff18284f2ff8e450500e2007a00794f4ab8badd6143`.

Only `ota_0` at `0x20000` was written. All 104 readback blocks of 65,536 bytes matched, including
3,008 bytes of erased padding and 176,128 preserved tail bytes. The complete slot SHA-256 was
`70e9e477dd30c90fba9d612ff9d2e8694c22907c4a71e3627b8890658ca78beb`.
The six other partitions matched their original digests and the full chip matched the expected image before reset.
Startup loaded the expected offset and ELF prefix `4c1c402ad`. The API reported v0.9.2, `02f30745-dirty`,
20:44:12, valid `ota_0`, idle OTA and next `ota_1`. The served editor bundle matched the build.

## Test method

The expected name uses the final three bytes of the P4 factory MAC read from the chip. The Wi-Fi radio
has a separate address. Only the saved mDNS hostname was edited.

Test the resolver and the editor separately. Issue fresh IPv4 A queries to mDNS multicast from an ephemeral
port without known answers. Record the reply source and the returned addresses. A single reply can include
both addresses when both interfaces share the same link. Verify each reachable address against the board,
running build and editor page. Open the name in a fresh browser session to check normal resolution.
Previously resolved addresses may stay in a client's cache after a rename or disable.

## Name changes and link changes

The default label matched `betta-` plus the last six lowercase hexadecimal digits of the factory MAC.
Chrome opened the editor at the default name, then saved a different, unique label. The API returned
HTTP 200 without a restart. A new Chrome session opened the custom name and showed the saved value.
The former default name received no answers to three fresh queries.

The table counts queries with a matching response from the panel within 1.5 seconds. An HTTP service
answer contained a PTR and an SRV record for the expected host on port 80.

| State | A queries answered | Addresses returned | HTTP service queries answered |
| --- | ---: | --- | ---: |
| First boot, default name | 3/3 | Ethernet and Wi-Fi | 2/2 |
| Renamed, same boot | 2/3 | Ethernet and Wi-Fi | 2/2 |
| Custom name after power cycle | 3/3 | Ethernet and Wi-Fi | Not sampled |
| Ethernet unplugged | 3/3 | Wi-Fi only | 2/2 |
| Ethernet reconnected | 2/3 | Ethernet and Wi-Fi | 2/2 |
| Name cleared | 0/3 for each name | None | 0/2 |
| Still empty after power cycle | 0/3 for each name | None | 0/2 |
| Default name restored | 3/3 | Ethernet and Wi-Fi | 2/2 |

The operator saw the Wi-Fi address in the LCD popup after unplugging the cable and the original
Ethernet address after reconnecting. The API confirmed both changes on the same boot. A fresh browser
opened the custom name in both states. Both addresses served the correct firmware and editor once
Ethernet returned. All sampled mDNS replies came from the Wi-Fi address, even with Ethernet preferred.
This test did not isolate Ethernet-only multicast. The cause of the two missed replies is unknown.

The Ethernet drop also produced one KNX multicast leave warning (`errno=125`). The serial log recorded
a join immediately afterwards and another when Ethernet returned. No KNX command was sent by the test.

## Restart failure

The restart request after renaming returned HTTP 200. **The software restart failed.** Seven consecutive
boots logged `sd_host_wait_for_event` timeout `0x107`, a failed SDIO register read and an ESP-Hosted
transport failure forcing a host reset. Each abort was at `0x48193745`. The crash-loop guard selected
the built-in layout after the third failure. The stored layout was preserved.

Both retained crash reports were downloaded, verified by SHA-256 and decoded with the matching ELF.
Both showed `sdio_read_task` calling `eh_host_port_restart_host`. In each failed boot IP101 reported
link up, but no lease was logged before the 2.5 s wait in `apply_profiles()` expired. SDIO card
initialization succeeded and the receive task started. A register read failed about one second later,
before the mDNS task startup seen on a healthy boot. On the first successful boot and after power
removal, Ethernet received a lease in about one second, before Wi-Fi initialization. The traces identify
the reset path. They do not establish that DHCP timing or the hostname caused the SDIO timeout.

The operator disconnected all power for at least ten seconds. The clock then remained stable, both
DHCP leases returned, and the API reported the saved custom name, valid `ota_0` and safe mode off.
No second software restart was attempted.

## Disable and restore

Clearing the field stopped name and service responses. A new browser session over the Ethernet IP
showed a blank field. The operator removed power again for at least ten seconds and confirmed a stable
clock. Boot 77 retained the empty string and both DHCP leases. The mDNS task startup message appeared
only after the default name was saved again. Neither cold boot logged another SDIO timeout or abort.

Renaming, clearing and restoring each sent one settings PUT, received HTTP 200 and changed no unrelated
fields. The last browser session opened the restored name and showed the expected default. The retired
custom name received no responses to three fresh queries. The new firmware now stores the default label
explicitly in `mdns_hostname`. The old firmware had no such field.

The final check verified 23 archived files. The layout and KNX registry matched byte for byte.
The previous settings matched apart from live time and signal readings. Both interfaces used DHCP,
Ethernet was preferred and no trial remained active. C6 still reported 3.1.0. The panel was running
the candidate in valid `ota_0`, without rollback or safe mode.

Login protection remained off. The assistant stayed paired with voice wake enabled. The installed
10,178,080-byte font was ready, both relays remained off and RS485 stayed at 115200 baud. The two
crash reports remained on the panel. Available storage was 32,768 bytes lower than before the incident.
Private archives, raw logs and crash reports are kept locally.

## Offline reconstruction

One web restart preceded boots 68–74. Each reached the same abort. The recording for boot 75 ends
before another such failure. The two retained reports were imported on subsequent boots. They are
evidence for two crashes, while the serial recording provides the count of seven.

The table uses host serial receive timestamps, rounded to milliseconds. The successful controls are
boot 67 after flashing and cold boots 76 and 77. Only the first Ethernet link-up of each boot counts.

| Interval | Three successful boots | Seven aborted boots |
| --- | ---: | ---: |
| IP101 link up to Ethernet IPv4 address | 1,009–1,012 ms | No lease logged before abort |
| IP101 link up to C6 reset request | 1,049–1,051 ms | 2,522–2,524 ms |
| GPIO54 reset request to parked high | 1,513–1,515 ms | 1,513–1,515 ms |
| Reset complete to SDIO card ready | 136–139 ms | 138–141 ms |
| Data path open to C6 firmware version | 175 ms | No version received |
| Data path open to controller event timeout | None | 1,017–1,018 ms |
| Controller event timeout to abort | None | 63–64 ms |

Both 15,488-byte reports match their archive IDs. The application descriptor and matching ELF identify
`4c1c402ad1d4c4e36ca209eaaadf3d93dd1e9a2dbdf82f8da7b978b882f96be5`. In the optimized image, the
`sdio_read_task` return PC `0x4819199c` maps to a shared restart path. A source line alone might suggest
an RX staging allocation failure. The disassembly shows the register read at `0x4819194e`, the success
branch past the abort and the restart call at `0x48191998`. All seven logs report the register failure.

The reader had already passed the slave interrupt wait. Its combined 20-byte CMD53 register read
then timed out waiting for a host controller event. ESP-Hosted 3.1.0 released the lock, posted
transport failure and called `eh_host_port_restart_host()` before the main task's five-second
connect deadline. The crash guard switches layouts but still starts networking.

Ethernet gets up to 2.5 seconds before station setup. The failed starts exhausted that wait.
Station DHCP requires a working C6, and mDNS starts only after the initial network profiles return.
Neither a change of hostname nor a DHCP conflict is established as the cause. The reset log records
software timing only. There is no synchronized GPIO, SDIO bus or C6-side trace showing why the
controller event was missing.

## SDIO recovery candidate

On Panel86 v1.x with a finite return-on-timeout policy, a combined register timeout before any
received data or INIT now leaves teardown to the connection owner. The reader posts the failure
and parks outside the lock for cancellation. The writer can leave its wait for INIT when the bus
stops. Previously, teardown could wait forever for that writer. This second defect follows from
the source and was not reached in the seven aborts.

After a failed connection the station and setup AP share a 20-second cooldown. This prevents an
immediate second C6 reset during AP fallback or the first network tick. The existing network
worker can retry at its normal 60-second interval. GPIO timing, the Ethernet wait, DHCP profiles,
the C6 image and the runtime restart policy after INIT are unchanged.

The offline build uses ESP-IDF 6.1.1, the same `sdkconfig`, dependency lock and partition table.
The new BIN is 6,636,944 bytes (+336), leaving 178,800 bytes in each 6,815,744-byte slot.
SHA-256 is `5c80fb5e24ce83ae8092fb87d722f7935200b3c27a225eff057fcc5477e95f44`.
The ELF prefix is `215e8e47d`.

All 14 Panel86 host tests and the separate mDNS lifecycle test passed. The SDIO fixture compiles
the original and patched driver blocks. The original requested a host restart and its writer kept
waiting on stop. The patched v1 case released the lock, reported the failure and let the writer
exit. Other errors, pending RX data, INIT, a ready transport, v3 and other P4 presets retained
the previous restart decision. An unbounded deadline or a different timeout policy also bypassed
the new reader path.

A separate local replay compiled the locked ESP-Hosted bring-up loop and bus teardown against the
build configuration with a simulated clock and stubbed hardware and tasks. With INIT withheld,
25 polls of 200 ms ended in `-EIO`. The bus requested close, waited 3 ms and signalled four
simulated semaphores. No immediate AP or first-tick reconnect occurred. A simulated successful
INIT on the next scheduled attempt restored readiness. These timings exclude hardware transaction
and scheduler delays. Physical bus recovery and task cancellation still need a device test.

## COM27 recovery build check

On 2026-12-19, boot 77 still used the verified `362c0a36` slot. Both DHCP clients were online
and the saved label matched the factory default. A new 32 MiB backup matched the device digest.
The backup reused matching blocks and read 4,063,232 changed bytes over COM27. The separate
application slot matched the previous readback. The checks covered 24 live NVS entries,
56 common settings fields, the font, empty layout and empty KNX registry. The two crash reports
matched their previous SHA-256 IDs. No chart history was available for comparison.

Only `ota_0` was written. All 104 blocks of the 6,815,744-byte slot read back correctly, including
2,672 bytes of erased padding and 176,128 untouched tail bytes. Its SHA-256 was
`b207035667fa731a1cb38a50fe316140ad1382fc744a0f09216617597943ed7c`. All six other partitions
and the reconstructed whole-chip digest matched before reset.

Boot 78 loaded the new ELF from `0x20000`. The editor reported v0.9.2, `02f30745-dirty`,
21:46:08, valid `ota_0`, idle OTA, next `ota_1` and safe mode off. Both IPs served the editor.
All three fresh mDNS queries returned both addresses. Replies came from the Wi-Fi address.
The first boot logged a separate time synchronization timeout at 21.716 s. The clock was still
invalid at 200 s of uptime. The API reported valid local time at 391 s on the same boot, without
a settings change. The samples do not establish the exact synchronization time.

### Cold and software restart controls

The operator saw the flip clock after flashing, confirmed two manual power cycles and reported
the correct time on first display after the cold start. The clock returned normally after the
web restart. The recorder reattached after each USB disconnection. Both cold starts reported
power-on in the application log. The web test used the editor's restart button once over Ethernet.
The only POST to `/api/restart` returned HTTP 200. Serial showed one editor restart request,
`SW_CPU_RESET` and a manual restart in the previous-run record.

Times below are differences between host serial receive timestamps in milliseconds. The last
column starts at the application partition load message to avoid counting USB enumeration time.

| Boot | IP101 link to Ethernet IP | Link to C6 reset | Reset to parked high | Data path to C6 version | App load to Wi-Fi IP |
| --- | ---: | ---: | ---: | ---: | ---: |
| 78, after flash | 1,014 | 1,052 | 1,514 | 174 | 16,652 |
| 79, cold | 1,019 | 528 | 1,514 | 174 | 20,519 |
| 80, cold | 1,012 | 1,052 | 1,512 | 174 | 16,656 |
| 81, web restart | 1,013 | 1,053 | 1,514 | 175 | 16,641 |

The previous editor request to seventh abort spanned 117.818 s. At 134.803 s and 135.062 s
after the new POST, Ethernet and Wi-Fi still reported boot 81 with 130 and 131 s uptime,
respectively. Both reported a valid clock and valid `ota_0`. No additional restart was requested.

Boot 79 started the C6 reset 491 ms **before** the Ethernet lease. The card and handshake
still succeeded. The order alone cannot explain the previous failures. All four boots logged
one SDIO card initialization, C6 3.1.0 and valid OTA. There were no controller timeouts,
register failures, forced host resets or aborts. Both cold starts and the web restart logged
successful time synchronization. One HTTP receive warning (104) occurred during boot 79 near
the browser check. The editor opened successfully and there was no HTTP send failure.

After boots 79 and 81, all three fresh queries per boot returned the two original addresses.
The same editor opened by IP on both interfaces and by the unchanged name in fresh browser
sessions. Ethernet stayed preferred. The API showed both clients in DHCP mode, no network trial
and no safe mode. The two previous reports retained identical hashes. Layout, KNX registry,
peripheral settings, account state, assistant settings, font and themes matched byte for byte.
The final settings differed only in local time and Wi-Fi signal readings.

**Scope.** The restart sequence passed with the original default name. The previous incident
followed a rename. No name was changed here. The new pre-INIT recovery branch did not run on
the device. A future natural timeout should be checked for a bounded return, no immediate C6
reset, continued wired access and Wi-Fi recovery on the next scheduled attempt. Correlate C6
UART and GPIO54 with the SDIO bus if available. Stop further restart requests on recurrence.

## Pre-commit checks

The device results above apply to the two recorded images. Two later corrections were tested offline:

- Confirming a combined network and name change in another browser window updated the form
  but left the old name in the editor model. Rendering the settings again now keeps the confirmed
  name, including an empty name. The local network fixture checks the factory default on all nine presets.
- A host replay of the locked mDNS 1.15.1 conflict handler produced 64- and 65-byte labels
  for 62- and 63-byte names. Both now fit in 63 bytes, including the suffix. A 63-byte name
  ending in `-9` also stays within the limit when renamed to end in `-10`. The saved label
  is unchanged. Simultaneous conflicting announcements were not tested on the LAN.
