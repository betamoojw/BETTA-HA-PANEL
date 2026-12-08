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
| `panels3` | No | No | No | No | No | No | No |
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

## Extending support

1. Add or reuse a firmware support query that works before the driver is initialized. Expose a bounded boolean or count. Report transient errors through the existing status endpoint.
2. Declare the capability on the navigation, group or action that uses it. For mixed pages, retain unrelated controls. Guard programmatic actions, scheduled requests, serialization and the corresponding write handler.
3. Exercise an unsupported build, a supported but disabled build and a working build. Include one same-board build-option change. Cover current accounts, cached navigation, an old response arriving late, backup import and an unsupported field in a multi-field write.
4. Compare application size, OTA headroom and embedded gzip sizes. Inspect the browser request log with a synthetic panel. The [local editor](tools.md) serves test data on loopback and does not access devices or camera URLs.

The firmware packer shares translation keys between consecutive generated locale catalogs when their key order matches exactly. It reconstructs the ordinary dictionaries in the browser. Source-mode tools continue to use the individual language files. Add translations to the catalog as usual; a catalog with different keys or an unrecognized format is included verbatim.
