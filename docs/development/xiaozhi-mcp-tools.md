<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# AI Assistant MCP tools

The Common Tools and User Only Tools model follows
[`betamoojw/xiaozhi-esp32`](https://github.com/betamoojw/xiaozhi-esp32/tree/c435f99a88066029ec2dbd2d758c8cc9d051565b),
commit `c435f99a88066029ec2dbd2d758c8cc9d051565b`.

## Inventory

`panel10`, `panel86-v1` and `panel86-v3` share this inventory. Other variants lack
assistant audio support and report no device-tool capabilities.

| Group | Tools |
| --- | --- |
| Common | `self.get_device_status`, `self.audio_speaker.set_volume`, `self.screen.set_brightness`, `self.screen.set_theme`, `self.get_network_info` |
| Home Assistant (Common) | `self.ha.list_entities`, `self.ha.get_entity`, `self.ha.control_entity` |
| Board | `self.knx.get_status`, `self.knx.list_objects`, `self.knx.get_object`, `self.knx.set_object`, `self.knx.read`, `self.knx.write` |
| User Only | `self.get_system_info`, `self.reboot`, `self.upgrade_firmware`, `self.screen.get_info` |

Common tools precede board tools to keep the cloud prompt prefix stable.
The panel lacks safe runtime support for upstream camera, snapshot upload,
remote image preview and asset-download URL tools, so it omits them.

## Dispatch

`main/knx/knx_mcp.c` dispatches JSON-RPC `initialize`, `ping`, `tools/list` and
`tools/call`. It orders and paginates the inventory in bounded responses. Schema
validation rejects unknown or duplicate properties, wrong types and out-of-range integers.

`main/xiaozhi/xiaozhi_mcp_tools.c` adapts calls to existing services. Callbacks
run in the assistant worker, never the WebSocket event task. Theme changes post a
UI rebuild event. Storage runs outside the display lock. Keep explicit fallbacks
for unsupported variants in the adapter file. Weak fallbacks in the dispatcher
can cause the static-library linker to omit the supported board adapter.

By default, `tools/list` omits User Only Tools. Setting `withUserTools: true` lists them
with `annotations.audience = ["user"]`. User-only calls fail until the current initialized
connection requests that list. Disconnect and `initialize` clear the opt-in. These
protocol signals prevent accidental model access but cannot authenticate a separate
local user. The panel still relies on trust in the paired Xiaozhi service.
`self.upgrade_firmware.url` is required for the existing bounded HTTPS OTA path.
The port removes the accidental upstream default of using the description as the URL.

## Home Assistant queries

`self.ha.list_entities` shares `ha_layout_entities_collect()` with HA subscriptions.
Only saved layout bindings qualify, including widgets and secondary bindings,
house rooms, explicit energy sources and alerts. Editor-only search results,
settings-only top-bar/saver bindings and implicit HA Energy statistics are excluded.
`self.ha.get_entity` rechecks this allowlist on every call. Removing a layout entity
immediately revokes read and control access. Queries send no HA request or config write.

Discovery accepts optional `search` (ID or HA friendly name), exact `domain`,
`offset` and `limit` (1–5, default 5). Results sort by ID. While `has_more` is true,
use `next_offset` with the same `layout_signature` and filters. If the entity set
changes, the call fails and discovery must restart at offset zero. Collector
saturation fails closed. ID/state scratch buffers use PSRAM. Serialized data
stays within 2,800 bytes before MCP string escaping.

Queries read the shared HA model. WebSocket subscriptions refresh values and
names, including attribute-only changes. Both the compact and fallback event
streams mark removed entities `unavailable`. Check `connected`, `sync_complete`
and `state_revision`. Retry if `consistent` is false. Per-entity `known`, `valid`
and `stale` distinguish missing, unknown/unavailable and disconnected/unsynced data.
Detail timestamps separate panel receipt uptime from HA Unix change time.

Details expose selected scalar attributes from the compact cache with
`attributes_complete: false`. Queries omit tokens, the HA URL, camera/media URLs
and arbitrary integration attributes. Cached values cannot prove physical actuation.
State changes leave `tools/list` unchanged. With no cloud push or resource
subscription advertised, the assistant must query again for current values.

**Host checks, 2026-10-26.** Tests linked the production collector, model and MCP
reader to cover layout changes, renames, state/attribute updates, paging, invalid
cursors, unknown/deleted entities, disconnect/reconnect sync, filtering and allocation
failures. All nine MCP/KNX suites, strict docs and source-size checks passed, as did
extra cases for escaped replies, collector saturation and full 17-tool discovery.

**COM24 query trial, 2026-10-26.** App readback matched after the authorized
update. Voice wake, 180-degree rotation and the installed Chinese font matched
pre-flash snapshots. Cloud discovery and eight tool calls succeeded. The assistant
identified nine distinct layout entities and reported WLED-MTech as `off` with
unknown brightness. After a manual change, the captured reply reported `on` and
brightness 137. The owner restored the light to off and confirmed fresh on/off
readings, normal replies, auto-close, touch and physical output. Only host tests
added or removed layout bindings.

By 403 seconds uptime, 83 samples over 340 seconds showed no HTTP failure,
unexpected restart or retained crash. Xiaozhi had 7,140 bytes of observed stack
margin. Transient LVGL-lock and already-disabled I2S messages predated the update
and persisted. See [Checks](#checks) for build and display limits across trials.

## Home Assistant control

Before calling `self.ha.control_entity`, the model must discover the target,
check `controllable` and inspect `get_entity.controls` for actions, numeric limits,
steps and cached choices. Supply the exact layout `entity_id`, `action` and optional
string `value`. The panel lists a bounded sample of available choices. When
`options_complete: false`, the list omits some choices. Never guess a missing option.

Controls cover lights (power, percent brightness, RGB hex, Kelvin, effect),
switches/input booleans, fans (power, percent speed, oscillation, preset), covers
(open/close/stop/position), climate (single target temperature, HVAC/fan/swing/preset
mode), numbers, selects, buttons, scenes and scripts. Capability flags follow HA's
[fan](https://contributors.home-assistant.io/core/entities/fan/) and
[climate](https://contributors.home-assistant.io/core/entities/climate/) contracts.
Climate compaction retains flags, temperature step and presets. Sensors and unsupported
domains/actions remain query-only. Arbitrary services, toggles, wildcards, areas,
devices and multiple-entity targets are rejected.

Every command rechecks saved layout membership, HA connection and synchronization,
availability and capabilities. Match the cached range and step or an exact option.
Use integer percentages (0–100), `#RRGGBB` and HA temperature units. HA tools reuse
the existing connection, credentials and permissions and never change configuration.

The worker sends escaped JSON once via the HA WebSocket. If data is invalid or
allocation fails, the shared request builder aborts to avoid sending without a target.
Service sends bypass automatic transport retries to avoid repeating scene, script
or button actions after ambiguous failures. Query retries stay unchanged.
`submitted: true` confirms submission only. `state_confirmed` stays false. The
worker neither writes optimistic state nor waits synchronously under a model or
display lock. Query again for HA feedback before reporting completion.

**Host checks, 2026-10-26.** Tests used the production request builder to cover
the control matrix, capabilities, ranges, exact choices, JSON escaping, offline
and sync states, layout revocation, feedback, transport and allocation failures.
All nine MCP/KNX suites passed, then both affected MCP suites passed again after
capability and boundary changes. Strict docs, source-size checks and 49 separate HA
control/attribute checks (Windows time shim) passed. No local test sent a real HA
command or wrote device configuration.

**COM24 control trial, 2026-10-26.** The authorized update preserved 180-degree
rotation, Chinese font metadata and all local backups. A misheard name prompted
clarification before execution. Voice control switched `light.wled_mtech` off and
back on. HA traces showed `light.turn_off` and `light.turn_on`, each followed by
state feedback after 128 ms. KNX's transmit count stayed zero. Blue RGB (0, 0, 255) and
brightness 137/255 matched the initial state. The owner confirmed physical switching,
retained color and brightness, replies, idle close and stable output. The assistant
returned to ready about 32 seconds after the final listening phase.

All twelve MCP calls succeeded without logged service-send errors. Thirty-eight
samples from 80 to 243 seconds uptime showed no HTTP errors, unexpected restarts or
retained crashes. Final checks at 245 seconds agreed. Hardware coverage here extends
only to WLED power. See [Checks](#checks) for build and display limits.

## Network query

`self.get_network_info` takes no arguments and needs no User Only opt-in.
`interface` is `ethernet`, `wifi` or `none`. `connected` indicates a usable local
route with IPv4. Internet access is unverified. Ethernet takes priority when
both routes are usable. IP101 builds include `ethernet_connected` alongside
`wifi_connected` in `self.get_device_status`.

`xiaozhi_mcp_network.c` reads `ip_address`, `netmask`, `gateway`, `dns_servers`,
`hostname` and `mac_address` from the selected ESP-NETIF interface. It checks
`setup_ap_active` separately. Only Wi-Fi uses the serialized AP query for
`ssid`, `bssid`, `rssi_dbm` and `channel`. A timeout preserves readable IP data.
Unknown scalars are `null`. The DNS list contains available IPv4 servers.

If the route switches during collection, the response reports `none` and
discards the previous interface details. Query again for the new route.
Offline station MAC and hostname may remain available. Pairing uses the P4
base MAC and saved client UUID regardless of the route. The worker never scans,
reconnects or reads credentials for this query. Allocation failure returns an MCP error.

## Checks

`knx_mcp` covers default and user-only discovery, annotations, session reset,
cursors, argument validation, KNX permissions and bounded responses. It tests
network dispatch without opt-in, rejection of unexpected arguments and capability
filtering on unsupported boards. `knx_mcp_link` exercises public MCP discovery and
dispatch with separate dispatcher and adapter objects in one static library.
It reproduces the missing Common Tools in `45ef89d`. Verify strong ESP adapter
symbols in the final `panel10` ELF. Cloud calls need hardware trials.

`xiaozhi_mcp_network` tests the production collector with interface stubs for
wired-only, Wi-Fi fallback, offline/setup, mid-query route changes, failed reads,
zero lease, IPv4 DNS filtering, JSON escaping and allocation failure. All eight
MCP/KNX suites and strict docs passed for the network build on 2026-10-26.

**Builds, 2026-10-26.** ESP-IDF 6.1 built three `panel10` images with source
stamp `1bea71a8-dirty` and the same OTA partition. Use the ELF to identify each.

| COM24 trial | ELF | App bytes | Free OTA bytes |
| --- | --- | ---: | ---: |
| Network | `1f55bd26` | 6,731,776 | 83,968 |
| HA queries | `46c0f2ec` | 6,737,280 | 78,464 |
| HA control | `0f367eef` | 6,743,792 | 71,952 |

The network image linked the production collector and device adapter. The HA
query ELF had strong HA, network and device adapter symbols. The control ELF had
strong HA control and adapter symbols. The incremental query build and requested
control rebuild each matched the original byte for byte.

**COM24 verification.** All four app-only updates used the supported P4 stub. App
verification passed and metadata/NVS, coredump and full LittleFS digests matched
before boot. Running ELF and valid OTA matched each build. Source stamps also
matched for network, HA queries and the earlier Waveshare trial. Settings (including
English and Classic Emoji), layout, themes and KNX configuration matched each baseline.

**Display limits.** None of these bounded trials established all-day stability.
Intermittent full-screen white flashes remain unresolved, including reports
while idle with Live Display closed. The cause is unconfirmed.

### Network voice trial, 2026-10-26

The splash closed after transient display-lock retries. Logs showed successful
cloud discovery and a tool response. The owner's network query returned the LAN
IP, SSID and -75 dBm signal strength. Captured speech and replies matched the
independent settings snapshot and boot IP. The owner confirmed accurate network
data, normal replies, auto-close and stable physical output. Gateway, DNS, subnet
and MAC had host/build coverage only, without individual voice confirmation.

Final comparisons also matched the font, 90-degree rotation and owner's NTP.
All local backups were retained. The assistant returned to ready. Thirty-eight
samples through 190 seconds uptime showed no HTTP polling failure, unexpected
restart or new crash report.

## Waveshare trial, 2026-10-26

COM24 is a Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1, P4 v3.2 with 32 MiB flash.
The initial clean `45ef89d` build selected the weak unsupported adapters and was
not flashed. The local adapter-link fix built as `45ef89dd-dirty`, app SHA256
`e087e34fdcaedc2938d18cfaf6dd3eabf2178b56dc33912667433be0bb247548`, ELF SHA256
`b1189df9f0985665cf75275a5fade5a6cb9f84c94c2a7818a6f36864f68755eb`.

Seven host suites, 337 browser tests and web-source checks passed. The archive-link
test failed with weak fallbacks and passed with the fix. The ELF contained strong
adapter symbols. App readback matched. After boot, assistant preferences, Chinese
font metadata, 180-degree rotation, volume 60, active brightness 75 and the Classic
palette matched the baseline. The splash closed and all 30 KNX objects loaded.

Cloud voice calls returned the correct initial status and lowered volume from 60 to 50
and active brightness from 75 to 55. The panel rejected a misheard `oan` theme ID
and accepted the corrected `ocean`. MCP logs agreed with independent HTTP parameter
reads. The owner confirmed the functions and identified the existing white flashes
as the remaining symptom. No new restart, freeze or touch problem was reported.
Screen stability remains unverified.

With volume 60, active brightness 75 and `classic_v1` restored, final settings matched
the baseline. The assistant returned to `ready`. No new crash report or unexpected
restart appeared through 463 seconds uptime. After the owner stopped using the panel,
a read-only recheck at 2,183 seconds found the original configuration, unchanged
boot sequence and no retained crash report. User-only discovery and denial have
host coverage. Cloud restart and OTA calls remain untested on this image.
