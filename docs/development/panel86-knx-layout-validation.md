<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel86 KNX layout validation

On 2026-12-04, the [Waveshare ETH-2RO](../hardware/panel86.md) on COM27
(P4 v1.3) loaded all three KNX sensors after a web save and power cycle
with `entity_id` absent. On 2026-12-03 the same panel running clean
`ceab8e7b` loaded zero widgets with the field absent and three with
an empty string on each widget. The old loader required an
entity string before inspecting the binding. The corrected loader and save
validator share the [KNX binding rule](../knx.md#dashboard-widgets).

## Flash and startup

The USB serial number, chip revision, device ID, Ethernet MAC, partition
table, active slot and old application matched the bench records. The
32 MiB backup reused archived blocks only where on-chip MD5 matched.
Changed blocks came from COM27. Full-chip MD5 and disk SHA-256 checks
passed. The old slot, factory backup, HTTP export and logs remain private.

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| Application | 6,576,608 | `9401d893d059f7617b00500318439831cc2017d8fcc8ef61258d118fd7e7f0cf` |
| Entire slot readback | 6,815,744 | `ab81d0ee988612323ecde02d4a43df6f4e04d9d019366c79343af66798b4d1c2` |

Only `ota_0` was programmed. Erased sectors spanned `0x20000–0x665fff`.
All bytes read back from the slot matched the expected result. Whole-chip
MD5 matched the backup with only those sectors replaced, before reboot.
Each OTA slot has 239,136 bytes of headroom.

The first UART capture lasted 130.807 s. The bootloader selected `0x20000`,
the ELF hash started with `529864d0e`, and the driver selected JD9365DA.
HTTP reported `betta-ha-panel-86-v1` v0.9.2, `ceab8e7b-dirty`,
2026-12-04 07:10:21, `ota_0` valid. The empty original layout initially
loaded zero widgets. Both the initial API save and the browser save then
loaded three. The image stayed valid through the cold boot and restoration.

## Editor and cold boot

The owner confirmed isolation of both networks. The temporary registry
had three readable, non-writable objects on a private multicast group.
Initial reads were disabled. The layout API seeded the three test cards.
Chrome loaded the editor from the panel and clicked Save. The first
capture stalled waiting for the HTTP response body. A second save checked
HTTP 200 and an independent GET. The request, readback and cold-boot GET
matched as JSON with all three primary entity fields absent.

The owner confirmed complete power removal for at least 10 s. USB
disappeared for 10.616 s. After power-on, UART reported three loaded
widgets. The reopened editor, registry and bindings matched the saved data.

## Physical display and software evidence

The owner observed all four rows on the physical LCD. The editor preview
and LVGL screenshots independently confirmed the card states. The English
LCD showed `unavailable` for missing readings and the editor showed `--`.

| Stage | Early | Late | Silent |
| --- | --- | --- | --- |
| Cold boot | No reading | No reading | No reading |
| First feedback | 0% | 62% | No reading |
| Ethernet reconnected, before new feedback | No reading | No reading | No reading |
| New feedback | 62% | 0% | No reading |

The test peer sent four GroupValueResponse frames. DPT 5.001 byte 158
decoded to about 61.96%. The panel reported four received, zero sent,
zero rejected and no last commands. Unplugging Ethernet produced a
multicast leave warning (`errno=125`). DHCP and multicast membership
recovered. The routing epoch advanced from 1 to 2 without a restart.
Cached values remained available for diagnostics with `live_feedback=false`
until the new responses arrived. MAC type query errors also appeared,
as in earlier boots. Neither diagnostic prevented the observed recovery.

## Compatibility and restoration

- During the same boot, the editor saved and reloaded empty strings with
  `binding.roles` and absent IDs with legacy `binding.object_id`. Each
  request preserved the field form, and UART reported three widgets.
  Card pixels and preview values matched the last feedback row.
- Four layout API requests returned HTTP 400 for an empty required role,
  an empty legacy ID, mixed KNX/HA sources or a missing HA entity. Each
  rejection left layout and registry GETs byte-identical. Preview and card
  pixels still matched the last feedback row.
- The original empty layout and registry were restored byte-for-byte on
  HTTP readback, with KNX enabled. Editor exports differed only in creation
  time. Login state, pairing, enabled assistant and wake, theme, settings,
  relay states (both off) and RS485 (115200) matched the baseline.
  Uptime continued after the serial observer closed.

## Limits

Only the omitted-ID role layout underwent a power cycle. The compatibility
and rejection checks used software evidence on the running device.
There was no physical actuator, bus write, relay operation or LCD timing
measurement. LittleFS contained no graph history files before testing,
so no stored samples were available for comparison.
