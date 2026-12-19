<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Hardware-aware settings

The editor reads the capability manifest from its existing `GET /api/version` request. The plain version URL is public under the route policy in `main/settings/user_auth_policy.c`. Hardware operations retain their own access checks. A board name identifies the build to the user.

```text
Kconfig and driver support queries
  -> main/device_capabilities.c
     -> /api/version capabilities
        -> capabilities.js -> navigation, controls, actions and outgoing settings
     -> device-side validation before persistence and hardware operations
```

## Default build profiles

These entries describe the firmware selected by the maintained presets. All include manual brightness, night mode, manual rotation, Wi-Fi, external camera sources, HA, KNXnet/IP, MQTT, screenshots, OTA and Live Display. Board-specific physical coverage is recorded in [Choose your display](../choose-display.md).

| Build | Notification chimes | Voice assistant | Ambient and presence sensing | Built-in JPEG / MJPEG | Auto rotation | Ethernet | Relay / RS485 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `panels3`, `panels3-ws4` | No | No | No | No | No | No | No |
| `panel4` | Yes | No | No | No | No | No | No |
| `panel86-v1` | Yes | Yes | No | No | No | IP101 | 2 / 1 |
| `panel86-v3` | Yes | Yes | No | No | No | IP101 | 2 / 1 |
| `tab5` | Yes | No | Yes | No | Yes | No | No |
| `panel10` | No | Yes | Yes | Yes | No | Off by default | No |
| `paneljc` | No | No | Yes | No | No | No | No |
| `paneljc-v2` | No | No | Yes | No | No | No | No |

### Feature sources and runtime evidence

| Editor feature or API action | Firmware source of support | Runtime evidence and controls |
| --- | --- | --- |
| Wi-Fi and C6 diagnostics | `main/net/wifi_mgr.c` uses native Wi-Fi on S3 and ESP-Hosted on these P4 presets. `hosted_c6` reports the compiled transport. | `/api/version` exposes network status. C6 memory reports also depend on host monitor support and the running coprocessor firmware. See the `c6_memory.state` field. |
| Ethernet | `CONFIG_APP_ETHERNET_IP101` builds the optional driver in `main/net/eth_mgr.c`. The ETH-2RO presets enable their onboard PHY. The LCD-X overlay requires an external PHY. | `/api/version` reports interface initialization, link and IP in `network.ethernet`. [LCD-X Ethernet option](build.md#panel10-ethernet) |
| Brightness and orientation | `main/drivers/display_brightness.c` applies common brightness settings through each board's backlight driver. `display_orientation_auto_supported()` follows the Tab5 IMU driver. | `/api/settings` sets levels and rotation. `/api/display/test` temporarily previews brightness. `/api/version` reports applied rotation and sensor readiness. |
| Ambient sensing and local image output | `CONFIG_APP_FEATURE_AMBIENT_CAMERA` compiles luma and motion sensing in `main/drivers/ambient_camera.c`. Automatic brightness and presence detection share the camera. `main/camera/camera_output.c` supplies picture output only on an ambient-enabled LCD-X build. | `/api/camera/test` samples presence. `/api/camera/status` reports readiness, failure and motion. Built-in snapshots and MJPEG require the matching output opt-ins. Saved HA and HTTP JPEG sources use `/api/camera/config` on all boards. [Camera settings](../cameras.md) |
| Chimes and voice audio | `audio_out_available()` identifies a chime backend. `CONFIG_APP_FEATURE_VOICE_ASSISTANT` builds microphone capture, speaker playback and wake recognition for the assistant. ETH-2RO schedules chimes on the same audio owner. LCD-X reserves that owner for voice. | `/api/sound/test` previews a chime. `/api/xiaozhi` reports enablement, pairing and wake readiness. A board's speaker connector alone does not establish an audible result. [Per-board audio evidence](../hardware/peripherals.md) |
| Relay outputs and RS485 | `CONFIG_APP_PANEL_86_ETH_2RO` includes `main/drivers/panel86_io.c` and its API routes. The limits count physical channels and ports. | `GET /api/board/io` returns commanded relay levels and UART baud. Null levels or zero baud indicate an initialization failure. HA switches and KNX objects remain available on other boards. [I/O commands](../hardware/panel86.md#local-http-api) |
| Live Display and remote touch | `CONFIG_APP_REMOTE_DISPLAY` includes the WebSocket transport and pointer input. It defaults on for every preset. | `POST /api/display/remote/session` checks whether the dashboard and memory can serve a viewer. The WebSocket checks session, role and control opt-in. The legacy `remote_display_supported` includes eligibility in the current display mode. |
| Screenshots and storage | The presets enable `LV_USE_SNAPSHOT`. PNG and BMP are available on S3 and P4. JPEG screenshots require `SOC_JPEG_ENCODE_SUPPORTED` on P4. | Use `/api/screenshot.png` on either target. Persistent settings and history use internal flash. These presets implement no SD-card mount or editor storage action. [Flash partitions and storage](../hardware/storage.md) |

The JC presets enable camera-based automatic brightness and wake on approach by default. Tab5 and LCD-X start these options off. Local image output starts off on LCD-X. The manifest reflects support across these setting changes.

## API and compatibility

Schema 1 contains boolean `features`, numeric `limits` for I/O channel counts and `defaults` for display reset. The manifest describes the running image, including build options. It is read-only and contains no credentials. Existing fields such as `hardware.sound_supported`, `/api/camera/config`'s `motion_supported`, and `remote_display_supported` keep their existing meanings. Runtime status and authorization continue to be enforced at their normal entry points.

For older images, the editor uses existing support fields where available. Unknown optional controls stay unavailable while the user can still use common settings. The visible navigation is the intersection of device capabilities and the authenticated role. Unsupported inputs are omitted from live display updates, full saves and restores. Selecting an external camera, changing brightness or saving a layout must work after loading an old configuration with dormant local settings.

## Network API

Schema 1 adds `features.wifi_ipv4`, `ethernet_ipv4` and `wifi_ap`. Native Wi-Fi requires the corresponding
radio support; Hosted Wi-Fi follows the enabled remote library and ESP-Hosted transport, not the host's native
SoftAP switch. On the P4 presets AP and AP+STA run on the C6. The manifest is compiled support, not a probe of the
coprocessor, IP101 PHY, cable or associated station. Check [build profiles](#default-build-profiles) for IP101 eligibility.

Administrators (including the intentional unclaimed-panel setup role) can read or merge settings through `/api/settings`.
All boards expose `mdns_hostname` as a top-level field. New panels and stored settings without this field default to
`betta-` plus the last three bytes of the SoC's factory MAC in lowercase hex, including leading zeros. Switching interfaces
does not change the name. An omitted PUT field preserves the saved value. A saved `""` keeps advertising off after restart.
Supply a single label of up to 63 ASCII letters, digits or internal hyphens. The panel stores it in lowercase.
The network worker publishes the host and `_http._tcp` after saving, or after confirmation for a combined network trial.
Check changes with an uncached lookup on the same link. A name conflict may add a numeric suffix.

Here is a partial PUT on firmware with Ethernet support:

```json
{
  "wifi": {"ipv4": {"enabled": true, "mode": "dhcp"}},
  "ethernet": {"ipv4": {"enabled": true, "mode": "static",
    "address": "192.0.2.20", "netmask": "255.255.255.0",
    "gateway": "", "dns1": "", "dns2": ""}},
  "reboot": false
}
```

Both IPv4 objects use dotted-decimal strings; omitted values keep their previous setting. Empty gateway and DNS
fields permit local-only use. Static profiles use a contiguous `/1` through `/30` mask with usable host and gateway
addresses. The uplinks may share a subnet but cannot be configured with the same static address. `wifi.ap.policy`
is `auto` or `always`. An administrator can provide an AP `password` (8–63 printable ASCII characters), or set
`clear_password: true` to return to a random passphrase. The read response carries only `password_set`.
STA retains its existing credential fields; an explicit empty `wifi.password` selects an open network.

For a network trial, the merged candidate must enable supported Ethernet or a Wi-Fi station with a nonblank SSID.
Wi-Fi-only panels must keep the station enabled. Both AP policies follow this rule. Otherwise the API returns
HTTP 400 with `no_management_path` before starting the trial. Older AP-only configurations still load at boot.
The editor allows re-enabling an uplink and checks restored profiles after filtering unsupported interfaces.
Unrelated settings remain editable.

The public file is version 2. Version 1 and missing network fields migrate to enabled DHCP clients on supported
interfaces and automatic AP policy. Public JSON never carries the AP password. The AP NVS record uses the same
alternating generation as the other secrets, without changing the older secret record's binary layout. Backup
and restore include only portable configuration. On downgrade, older firmware ignores the new profiles and uses DHCP.

The API returns a field path and machine-readable `error` for rejected network fields. No driver or storage operation
is attempted for an invalid candidate. A disruptive change returns before the interfaces are changed:

```json
{"ok":true,"rebooting":false,"network_apply":{"state":"pending","seconds_remaining":180,
  "confirmable":false,"error":"ESP_OK","reconnect":["192.0.2.20"]}}
```

Poll `GET /api/settings?network_only=1` after reconnecting or signing in. Its `network` object contains the selected
upstream, effective addressing, AP details, and `apply` state, without settings or passwords. The existing public
`/api/version` still supplies basic network diagnostics. `network.ethernet.enabled` is the legacy compile-time flag;
`configured_enabled` is the live preference, independently of initialization, link and address readiness.
`wifi.provisioning_required` distinguishes automatic recovery from a management AP. `scan_available` reports current
eligibility separately from `scan_supported`; scanning retains the existing installer authorization.

Once `apply.confirmable` is true, PUT `{"network_confirm":true}` alone on that address. Confirmation requires a request
on a ready management address and each changed, enabled upstream with a configured target to be ready. If an intended
interface changed and remains enabled, confirm there, not via an unchanged fallback. Changing a persistent AP also
requires it to be up. When disabling an uplink, the retained one must be ready. If only the uplink is disabled,
confirm at the remaining address. Confirmation does not test Internet or Home Assistant access. An administrator may PUT
`{"network_cancel":true}` alone to restore the previous live profiles. No second write is accepted while applying a trial.

The candidate stays in RAM. Timeout, driver error, a rejected commit or an interrupted power supply before confirmation
leaves the last confirmed file and matching secret generation intact. While powered, the device restores those profiles;
if a driver cannot be restored, `failed` reports that separately and the next boot uses the saved settings. `reboot:false`
applies network settings without restart. `reboot:"auto"` only considers remaining boot-owned settings at confirmation;
explicit `true` schedules the usual restart **after** confirmation and persistence. The trial does not restart or reset relays.
Native Wi-Fi uses RAM storage. The pinned ESP-Hosted storage setter is a no-op; the host disables Wi-Fi NVS in the
coprocessor initialization request instead.

## Addressing and acceptance

- IPv4 readiness requires link or association and a usable address. Ethernet wins only when ready; the AP is local only.
  Enable `CONFIG_ESP_NETIF_SET_DNS_PER_DEFAULT_NETIF` on existing saved sdkconfigs or regenerate from defaults. IDF
  keeps DHCP DNS per netif; the selector restores the selected interface's DNS on route/link and DNS changes. No global DNS
  is written as an interface's static configuration. DHCP and static use the same netif throughout reconfiguration.
- The AP starts at `192.168.4.1/24` if possible; it can move to `172.31.255.1/24` or `10.255.255.1/24` to avoid an
  uplink subnet. After a move, have clients rejoin to obtain a new lease and use the panel's displayed address.
  An automatic AP is retired after the uplink is stable and no AP clients remain. An always-on AP shares the associated
  station's channel. These are not routed or bridged networks.
- Use a test router, an unused static address and an authorized fixture. Check address/mask, local access without a
  gateway, DNS with two different resolvers, DHCP → static → DHCP, and rollback both after browser loss and power loss
  prior to confirmation. Verify that an associated client independently acquires a lease from the AP.

| Physical check | Additional scenario |
| --- | --- |
| Native `panels3` and `panels3-ws4` | Wi-Fi switch locked under both AP policies, AP+STA, recovery after signal loss, minimum free heap and network/HTTP stack after a trial |
| Hosted P4: `panel4`, `paneljc`, `paneljc-v2`, `tab5` | AP+STA on the pinned C6 adapter; actual channel, failed C6 and recovery. Check Tab5 cold start and radio power ordering |
| ETH-2RO v1 and v3 | Start without Wi-Fi credentials; cable down/up, no DHCP, fallback/failback, multicast and HA/MQTT/SNTP reconnection. Observe both relay outputs throughout |
| `panel10` with the explicit IP101 overlay | Repeat cable/failover with the external PHY; also verify the default image offers no Ethernet controls |

Host tests and firmware builds do not qualify these physical checks.

## Extending support

1. Add or reuse a firmware support query that works before the driver is initialized. Expose a bounded boolean or count. Report transient errors through the existing status endpoint.
2. Declare the capability on the navigation, group or action that uses it. For mixed pages, retain unrelated controls. Guard programmatic actions, scheduled requests, serialization and the corresponding write handler.
3. Exercise an unsupported build, a supported but disabled build and a working build. Include one same-board build-option change. Cover current accounts, cached navigation, an old response arriving late, backup import and an unsupported field in a multi-field write.
4. Compare application size, OTA headroom and embedded gzip sizes. Inspect the browser request log with a synthetic panel. The [local editor](tools.md) serves test data on loopback and does not access devices or camera URLs.

The firmware packer shares translation keys between consecutive generated locale catalogs when their key order matches exactly. It reconstructs the ordinary dictionaries in the browser. Source-mode tools continue to use the individual language files. Add translations to the catalog as usual; a catalog with different keys or an unrecognized format is included verbatim.
