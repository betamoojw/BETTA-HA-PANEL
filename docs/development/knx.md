<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# KNX

`main/knx` owns one UDP Routing handle and an eight-command queue. A low-priority worker follows
the active Ethernet or Wi-Fi interface, retries failed starts after ten seconds and uses idle turns
for optional [initial reads](knx-initial-sync.md) once Routing starts. The receive task only validates
and updates the cache under the registry lock. Transport shutdown never holds that lock.

Disabled KNX opens no socket and sends no telegrams. The 32-socket configuration has spare capacity
after 12 HTTP sessions and prior reservations. Builds with fewer than 24 sockets refuse enablement.

## Persistence

NVS stores `enabled` in namespace `knx`. Save `/littlefs/interfaces/knxConfig.json` through the shared
flash gate and atomic file helper. Publish only after a successful rename. A missing file starts an
empty in-memory registry. Boot never overwrites or formats unreadable or invalid files.

All boards accept 512 objects in 256 KiB of UTF-8 and preserve input order for exports and pagination.
Before start, each Routing handle installs one group listener. A sorted index of 16-bit object indices
dispatches each address to all matching aliases. Other handles can still register per-address callbacks.
Each fixed registration costs 28 bytes on the 32-bit ESP32-P4 ABI (14,336 bytes for 512 per handle).
The project reserves one entry regardless of object count.

Reconnects reuse the validated endpoint and individual address. Registry and enable changes advance
the configuration generation. Before sending, the worker checks the configuration, Routing epoch and
object permissions. Requests expire with their connection. The service ignores self-address telegrams
and never assumes confirmation. RAM-only caches use monotonic `last_update_ms` timestamps.

## Widget bindings

Store stable object IDs in `binding.roles`. A Slider's `binding` can be
`{"source":"knx","roles":{"brightness_command":"A","brightness_feedback":"B"}}`.
The objects API derives `widget_roles` from the worker's DPT and permission checks. `widget_types`
retains the single-object contract. Layout validation checks role names, shape and ID bounds without
the registry so layouts can be restored first. Legacy `binding.object_id` and HA `entity_id` remain valid.

| Widget | Roles |
| --- | --- |
| Button in switch mode | `switch_command` and `switch_feedback` |
| Slider | `brightness_command` / `brightness_feedback` (DPT 5.001) or `angle_command` / `angle_feedback` (5.003). Mixing fails. |
| Light | Brightness roles plus `switch_command` and `switch_feedback` |
| Sensor | `value_feedback` |
| Gauge, Graph | `number_feedback` |
| Binary, Contact | `switch_feedback` |
| Scene | `action` with a string in `binding.value` |
| Cover | `move_command`, `stop_command`, `position_command`, `position_feedback` |
| Climate | `target_temperature_command`, `target_temperature_feedback`, `current_temperature_feedback`, `hvac_mode_command`, `hvac_mode_feedback` |
| Fan | Switch roles plus `fan_speed_command` and `fan_speed_feedback` |
| Select | `preset_command` and `preset_feedback` (DPT 20.102) |

Cover, Climate, Fan and Select adapt native HA widgets and require `roles` because a single object
is ambiguous. Only Cover accepts the boolean `position_open_at_100` (default false). Feedback may
be omitted, null or empty. Assign at least one object. See [subtypes and commands](../knx.md#cover).

`knx_widget_model.cc` projects roles into the HA view. The thermostat keeps a separate editing draft.

- An assigned feedback ID permits only live, readable bus data, even if the ID stops resolving.
  Without a feedback ID, paired roles can show the last command after transport accepts the write.
  Queue admission, failed sends and loopback leave both sources intact.
- External writes update matching writable aliases. Responses update only readable feedback. The API
  separates `last_command` from `value` and `live_feedback`. Missing fields mean unknown.
  Disconnect or registry replacement invalidates both caches and pending commands tagged with the epoch.
- External DPT 9 `0x7FFF` or a reserved code in a complete DPT 20.102/20.105 report clears every readable
  alias. Truncation preserves the last observation. Both preserve the last valid command.

Each PSRAM-preferred widget context owns and frees its control IDs. Four extra roles cost 196 bytes
per interactive KNX context. HA contexts skip this table. Each registry object stores an eight-byte
scalar/revision pair. Command caching never writes layout or graph storage. Composite views track
every bound revision, including aliases. Registry replacement refreshes capabilities for removed
or retyped IDs.

The Routing callback decodes each external write or response once per address and publishes value,
receive timestamp and revision to all readable aliases under the registry lock. The UI checks revisions
each turn (20 ms delay), applies up to four changed views under the display lock and defers on either
busy lock. Widgets on every page have individual cursors. Arrivals during a scan trigger another pass.
Bus-to-LCD latency also depends on router transit, scheduling, rendering and scanout.

The mapping follows the supplied [KNX DPT reference, v02.02.01](https://support.knx.org/hc/en-us/article_attachments/15392631105682),
especially pages 26–32, 39 and 115–117, and the [HA KNX cover convention](https://www.home-assistant.io/integrations/knx/#cover).
Actuator capabilities and ETS parameters determine which optional objects apply.

## API

All routes use the existing authentication, origin, content-type and rate guards.

| Route | Operation |
| --- | --- |
| GET /api/knx | Enable preference, Routing state, counters and last error |
| PUT /api/knx | JSON containing only boolean enabled |
| GET /api/knx/config | Saved knxConfig.json |
| PUT /api/knx/config | Complete replacement registry, up to 512 objects and 262,144 UTF-8 bytes |
| GET /api/knx/objects | Directory pages by `offset`, or cached updates by `watch`, `since` and `offset` |
| POST /api/knx/command | Exact object_id, action read/write, string value for writes |

Both object queries return up to 20 entries per page. Incomplete allocation returns HTTP 500.
The picker retries the directory once if the service instance, registry, Routing epoch or state changes.
The [KNX Web preview](knx-web-preview.md) batches bound roles and tracks feedback and commands separately.

HTTP 202 means `queued=true`, `completion=asynchronous` and `bus_confirmed=false`. Status reports
queue/send rejection counts and transport errors. No route exposes raw APDUs or arbitrary addresses.
Restore submits optional `knx.configuration` before `knx.enabled`, languages, themes or the dashboard.

## AI Assistant MCP {#xiaozhi-mcp}

The WebSocket hello advertises MCP. The assistant worker handles JSON-RPC `initialize`, `ping`,
`tools/list` and `tools/call` using current registry metadata. Commands enqueue without waiting for
feedback. `self.knx` offers `get_status`, `list_objects`, `get_object`, `set_object`, `read` and `write`.
Lists return at most five objects to bound audio frames. AI cannot import configuration or enable KNX.

## Checks

Fetch the dependency first. Standalone checkouts can override `ESP_KNX_IP_DIR` and `CJSON_DIR`.
Install Node before configuring CMake. CTest sets `BETTA_KNX_SERVICE_TEST` to the built worker for
the registry import and slider tests. Standalone Node runs skip those two unless you set the same variable.

~~~sh
cmake -S tests/knx -B .local/knx-host
cmake --build .local/knx-host
ctest --test-dir .local/knx-host --output-on-failure
node --test tests/webui/knx.test.mjs tests/webui/knx_widget_picker.test.mjs
python tools/check_web.py
scripts/build.sh panel10 build
~~~

Host tests cover wire packets, subtype/enum boundaries, JSON fields and limits, MCP arguments and errors.
Composite cases check polarity, percentage inversion, temperature invalidation, reconnects, partial
bindings and independent feedback. `tests/host/test_layout_compat.c` checks complete layouts and serialization.
SDL drives real Slider, Select, Cover, Climate and Fan handlers through synthetic KNX adapters with HA
offline. Editor tests cover import, role changes, permission-aware controls, save/reload, all seven
translations and real-cache previews without sample state. See [KNX datapoint coverage](knx-dpt-coverage.md)
for capacity, fixtures and unsupported types.

Real Routing reception, reconnects, voice control and concurrent audio/display stability need authorized trials.

## Command and feedback validation, 2026-11-25

Windows tests used `dev` based on `e24c81a0`, host C/C++, Node and Panel10 SDL with LVGL 9.6.
The editor created, saved and reloaded a command-only slider, then assigned independent feedback and
saved again. The real KNX worker ran both layouts against simulated Routing. Its snapshots drove the
editor and native projections drove two LVGL sliders. All 16 labels matched across eight observations.

| Observation | Command only | Independent feedback |
| --- | --- | --- |
| 80% queued, send still pending | Unknown | Unknown |
| 80% sent, then 0% sent | 80%, then 0% | Unknown |
| Next send fails or a local echo arrives | 0% | Unknown |
| Send 80%, actuator returns raw 158 on its status address | 80% | 62% |
| External command writes 20%, then the queue is full | 20% | 62% |
| Registry is replaced | Unknown | Unknown |

KNX CTest passed 12/12, the editor passed 685/685 and Panel10 LVGL passed 292 KNX assertions on this trace.
The C layout validator passed save/reload and legacy bindings. Repeat with `BETTA_KNX_SIMULATOR` pointing to
the built SDL executable in CTest. For Node alone also set `BETTA_KNX_SERVICE_TEST` to `knx_service_test`.

ESP-IDF 6.1.1 built `panel10` v0.9.2 with the editor and verified ESP32-C6 3.1.0 image. The panel stamp
was 23:36:56 and the IDF descriptor recorded 23:22:53. The 6,812,512-byte app left 3,232 bytes in the
6,815,744-byte OTA slot, consuming 5,168 of the previous 8,400 spare bytes. Application SHA-256 was
`dfd7244610e350a5d47a4f6f3386913ea7f9b65b99280aec8f7be7ce7d63f4ca`.

Local fixtures left physical feedback, multicast loopback timing and real bus/router outage recovery
unverified. The [COM24 follow-up](panel10-knx-feedback-validation.md) used an isolated simulated actuator.

## Local validation, 2026-10-25

Tests on `dev` at `f7084ce3` with uncommitted KNX changes used no panel flash or real KNX traffic.

- Six host suites passed (codecs, configuration, MCP, wire protocol, service lifecycle, guarded HTTP).
  They covered permission changes, stale commands, disconnect/reconnect, startup failure, nested JSON
  rejection and bounded MCP pagination.
- All 337 browser tests, WebUI checks and strict documentation build passed. Seven catalogs included
  KNX controls and status. At 1280 and 390 px the synthetic editor passed edit/save, enable/disable,
  retained configuration, read-only controls and unknown cached values. Captures stayed local.
- ESP-IDF 6.1 built panel10 with the existing table. The 6,724,224-byte app left 91,520 bytes in the
  smallest OTA slot. Other manifests included the shared component but those boards were not rebuilt.
  OTA SHA256 was `9788b23c6489b7d41fccb14c5942b5922277c1768b58cae95a8ecc3748358d53`.

English, Classic Emoji, 180-degree rotation, all other settings and local backups stayed untouched.
These local checks establish no hardware or display-stability result.

## Panel10 device validation, 2026-10-25

Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 on COM24 ran ESP-IDF 6.1 with KNX based on `f7084ce3-dirty`.
Both app-only updates used the supported 32 MB stub. Readback verified each app. Metadata/NVS, retained
core dump and LittleFS checksums matched across each flash before boot. Running stamps and ELF prefixes
matched, with valid OTA state.

| Build | ELF prefix | Application SHA256 |
| --- | --- | --- |
| 21:45:09 | `9ce3b1273` | `95d49e8059eca4d8e2b1ba8901b09564f172f83b4575b3f0a237755a9d89e643` |
| 22:23:55, repaired (6,724,640 bytes) | `1fd567ead` | `da54263e7c4b75b36e870ecc34be7fe7b3e0802aa4f3764c8dd951519ef7e088` |

**Registry and power**

- The owner's updated 30-object WLED registry passed the production parser. Import and save through
  the device editor intentionally changed storage after checksum comparison. Saved and exported JSON
  matched the file. A controlled restart retained the registry and enabled state and reopened Routing.
- Invalid configuration, unknown objects and commands while disabled were rejected without telegrams.
  Disabling retained the registry and re-enabling restarted Routing.
- Passive capture confirmed GroupValueRead for `2/0/1`. No initial feedback meant unknown actuator state.
  The authorized power test wrote `1/0/1` and received fresh feedback on `2/0/1`. The editor showed
  the value. WLED's read-only JSON confirmed off → on → off and complete restoration including
  brightness, color and segments. No other objects were commanded in this test.

**Voice control**

First-trial speech sent no KNX command. Microphone startup discarded queued MCP handshakes with stale
speech. The repaired purge handles MCP messages up to the initial queue length. Disconnect still drops
the old session. All six host suites passed, including interleaved speech/initialize/tools-list envelopes.
Method-only diagnostics show handshake and call results without arguments, credentials or session IDs.

The retest logged successful `initialize`, `tools/list` and `tools/call` responses, real power commands
and fresh feedback. WLED independently confirmed power on. The owner confirmed spoken on/off control,
replies, idle auto-close and stable physical output, then exercised color and effect commands.
On request the panel restored power off, brightness 51/255, RGB 255/0/72 and effect 0 through KNX.
Complete WLED JSON matched the pre-voice baseline including every segment and untouched field.

Across 48 state changes in 269 seconds uptime never decreased. At 383 seconds diagnostics showed
no retained crash, 20 sent / 36 received / zero rejected telegrams and the assistant idle with local
wake rearmed. This bounded trial leaves all-day stability, other DPTs and other boards unverified.

Final settings (except live time/RSSI), layout, themes, assistant preferences and transcript font size
and SHA256 matched. The panel kept English, Classic Emoji and 180-degree rotation with local wake enabled.
Routing stayed enabled with the owner's latest registry. Private configurations, flash backups, captures
and logs remain local and ignored by Git.

## Unresolved white flashes

The owner saw intermittent full-screen white flashes before KNX on this Waveshare P4, even while idle
with Live Display closed. The `f7084ce` trial reproduced them. Stable output and no new crash during
the bounded voice trial leave the cause unresolved. KNX and MCP changes do not address scanout.
Keep the issue open for separate display investigation.

## Provenance

Codecs and validation adapted from
[xiaozhi-esp32 feat/knx_ip at 61fc9d0b](https://github.com/betamoojw/xiaozhi-esp32/tree/61fc9d0b619f39ed20356b8de2f9c0edd954472d/main/knx)
retain MIT terms in `main/knx/LICENSE.xiaozhi`. BETTA supplies lifecycle,
storage integration, guarded API, editor and Routing media parameter validation.

All manifests pin `esp_knx_ip` from
[esp32_knx_ip at 19059496](https://github.com/betamoojw/esp32_knx_ip/tree/19059496b9c8230cf7473f6b729d2176350d1eb6)
(the reference's v1.0.0 tag). That revision has no explicit license file. The XiaoZhi MIT notice
does not replace its terms. Device formatting avoids C++ streams and locale to fit existing OTA slots.
