<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Components and patches

## Module ownership

[Development](../development.md#architecture) maps boot, configuration, networking, API, display and editor.
Home Assistant/MQTT/Wi-Fi feed the model/event queue and `ui_runtime.c`. API layout saves rebuild the UI.

| Responsibility | Source under main/ |
| --- | --- |
| HA transport/task, layout/settings loading and overflow logs | `ha/ha_client.c` |
| Domain attribute compaction and forecast extraction | `ha/ha_attr_serialize.c` (host-tested) |
| Layout-driven subscriptions | `ha/ha_layout_entities.c` |
| Area/floor registry and display precision | `ha/ha_room_registry.c`, `ha/ha_display_precision.c` |
| Editor discovery domains (one table entry per new domain) | `ha/ha_discovery_domains.c` |
| Fallback names and parent-device areas | `ha/ha_registry_discovery.c` (host-tested) |
| Bounded effect/fan options and escaped service values | `ha/ha_control_options.c` (host-tested) |
| Seven-day history and Energy Gas/Water/Solar statistics | `ha/ha_history_stats.c` (pure, host-tested), `ha/ha_history_week.c` (serialized WebSocket worker) |
| Daily bars in popups and Energy details | `ui/ui_days_view.c` |
| Weather parsing | `ui/widgets/weather_value_parse.c` |
| Weather rendering entry points and private modules | `ui/widgets/w_weather_tile.c`, `weather_tile_{lottie,text,icon,values,forecast,layout,popup,render}.c`, `weather_tile_internal.h` |
| Shared firmware/simulator House and Energy configuration | `ui/ui_house_page.c`, `ui_energy_page_config_from_json()` |
| Brightness/wake/inactivity, pure policy | `drivers/display_brightness.c`, `drivers/display_policy.c` |

[Recorder statistics](learnings.md#recorder-statistics) shows measured replies. Timestamps use UTC
and days follow panel local time. Compare before/after SDL hashes for rendering refactors including
weather (`SDL_VIDEODRIVER=dummy`, simulator `--screenshot`). The [WebUI build](../editor-source.md)
bundles and fingerprints ordered JS/CSS, then gzips and embeds three assets. Edit the sources only.

## Vendored camera component and the P4 silicon cap

`components/esp_cam_sensor` retains Espressif's core, DW9714 motor and the required drivers only.
OV02C10 serves JC8012P4A1, OV5647 serves LCD-X with read-only AEC/AGC statistics and SC202CS/SC2356
serve Tab5. `tools/vendor_cam_sensor.py <version>` stages a registry core, preserving all three sensor
directories and `project_include.cmake`. `esp_video` selects the compatible sensor line.

Camera variants lock `esp_video` 2.6.0, `esp_cam_sensor` 2.7.0, `esp_ipa` 2.5.0 and `esp_h264` 1.4.1.
Update all four entries in affected locks, rebuild and check `POST /api/camera/test` and the
`ambient_cam: luma ...` log on each panel. Earlier trials do not qualify new dependencies.
Retest Tab5 with these dependencies. Its `m5stack_tab5` 1.3.4 requires `esp_video ~2.6` directly
(locally copied 1.3.2 required `~2.0`). Panel10 pins `esp_sccb_intf` 1.0.0 for IDF 6.1.1.

P4 v1.x faults in `create_ipa_array` on RISC-V Zba/Zbb instructions such as `sh2add` in esp_ipa
2.3.0–2.4.x. Before upgrading, recheck `libesp_ipa.a` with `objdump`. Counts were 0 through 2.2.0,
163 in 2.3.0, 193 in 2.4.0 and 297 in 2.5.0 (linked only by `panel10` v3.x). IDF builds for P4
< 3.0 and ≥ 3.0 are mutually exclusive. In 2.5.0 `CONFIG_ESP32P4_SELECTS_REV_LESS_V3` selects
`libesp_ipa_p4_less_v3.a` with zero such instructions on IDF 5.5 and 6.0+, including newlib.

Tab5 uses identity CCM matrices in `sensors/sc202cs/cfg/sc202cs_default.json`. Gain blending in
esp_ipa 2.5.0 produced 4.79, beyond ±4. ISP startup failed with `ISP_CCM ... out of range`.
Ambient sensing needs only luma.

## Shared LVGL adapter

`main/drivers/display_port.c` registers display and touch with `esp_lvgl_adapter` 0.8.0~1 on P4 and
0.7.3 on S3. Board files initialize hardware only. The priority-20 adapter task on core 1 keeps
its internal-RAM stack. LVGL allocations, two partial draw buffers and rotation scratch prefer PSRAM.
BETTA handles brightness, wake and inactivity with adapter sleep disabled.

Register with zero rotation. The custom bitmap callback uses `lv_display_get_rotation()` at boot and runtime,
keeping Tab5 auto-rotation aligned with native LVGL touch mapping. DPI framebuffer counts stay unchanged
without an extra full-screen buffer. `APP_DISPLAY_PPA` selects PPA on P4 except LCD-X Panel10, which
uses LVGL CPU rotation and synchronized presentation. S3 also rotates on CPU. PPA completion has a
one-second deadline. On timeout preserve crash evidence and never submit or reuse uncertain output.

BSP helpers can pull in `esp_lvgl_port`. BETTA never starts its task or registers display/touch through
it. Earlier acceptance does not qualify the updated adapter. JC V2 still lacks hardware qualification.

On 2026-10-13 source `650fd258` ran adapter 0.7.3 on panel4, original paneljc and one ST7121/v1.3
Tab5 with valid OTA, live HA and unchanged layouts/settings. The owner confirmed physical orientation
and touch navigation on all three. Tab5 was mounted at 270 degrees, leaving other orientations unverified.

## Chip temperature diagnostics

All P4 variants expose cached internal `chip_temperature` via `GET /api/version` with `available`,
`celsius`, `sample_age_ms` and `error`. The IDF sensor covers 20–100 °C (nominal error up to 2 °C)
and measures neither room nor case temperature. `util/chip_temperature.c` samples at startup and every
ten seconds on the existing ESP timer task. Failed reads set `available=false` and `celsius=null`.
Age tracks the last success or -1 if none. Initialization failure logs once and allows boot.
There is no new task, UI field, HA entity, alarm or persistent history.

## Original JC display timing

Original `paneljc` exposes `display_timing` in `/api/version`. It measures lock waits, outermost recursive
holds, LVGL refreshes, rotation, bitmap callbacks, transfer submission and DMA completion separately.

- Each metric reports count, total/max milliseconds, slow count (≥100 ms), errors and peak caller PC.
  The last 16 slow operations or lock failures retain uptime, duration, caller/owner PCs, known
  application-owner task and refresh state. Decode PCs with the running image's archived ELF.
- Owner tracking covers `display_lock()` only. The adapter's private mutex can be held when `untracked`.
  Refresh includes partial transfer waits. Aggregates overlap and cannot be summed as CPU time.
- Minute warnings summarize new timeouts and slow records. Rendering and lock deadlines stay unchanged.
  No per-frame logs, WebUI row, persistent history, frame sampler or DSI register overrides are added.
- ISR completion uses fixed internal RAM and IRAM code. JSON snapshots use a short copy and PSRAM.
  `display_timing_dpi.c` wraps only DMA completion, preserving other callbacks, user context and returns.

## Incremental model recovery

A separate PSRAM table tracks HA cache revisions. `ha_model_changes()` returns small ordered batches
of the latest changed entities. Events apply immediately. The UI skips applied slot revisions and
recovers at most one unapplied entity per turn, releasing the display lock between entries. A failed
lock retains entry and cursor. Mid-batch updates remain eligible next time. Rename and cache reset
are covered. The cursor uses serial uint32 ordering with consumer lag below 2^31 revisions.

The former periodic layout replay held the JC display lock for about two seconds. Initial priming,
HA reconnect and failed-event fallback still refresh fully. Timing diagnostics can isolate slow
individual entity/widget updates.

## Waveshare LCD-4B BSP override

Panel4 uses BSP 3.0.1 in `third_party/waveshare__esp32_p4_wifi6_touch_lcd_4b` with official source,
Apache-2.0 license and registry hash/commit in `BETTA.md`. The local manifest pins `esp_lvgl_adapter`
0.8.0~1 for LVGL 9.6 and `esp_codec_dev` 1.6.2 for shared audio. Dependency solving precedes the configure
patch hook, so change the manifest and leave `managed_components/` alone.

Select 720 × 720 and two DPI framebuffers. Only the ST7703 constructor enables IDF 6's DMA2D copy hook.
Keep GPIO23 touch reset with the 0x5D/0x14 probe despite BSP reset NC. Display timing and the separate
ES8311 chime path stay board-specific.

## Waveshare LCD-X BSP override

Panel10 targets the ready-made ESP32-P4-WIFI6-Touch-LCD-10.1. Waveshare BSP 2.0.3 in
`third_party/waveshare__esp32_p4_wifi6_touch_lcd_x` replaces the Nano BSP, compatibility patches and
separate DSI kit. `BETTA.md` records the official hash and local adapter, codec and DSI-clock changes.
Vendor notes record manufacturer examples and source hashes.

- P4 Rev3.0+, JD9365, RGB565, two synchronized DPI framebuffers and configurable CPU rotation via
  the shared adapter. GT9271 uses a non-null BSP configuration and GT911-family driver with LVGL
  rotation. PWM brightness uses GPIO26. Touch reset/interrupt stay NC.
- OV5647 shares BSP I2C and retains Espressif modes/ISP profile with read-only metering. AI Assistant
  owns ES8311/ES7210 playback and capture. Independent chimes stay disabled. Camera and assistant
  default off. The [panel guide](../hardware/panel10.md) covers earlier tests. Updated dependencies
  await validation.

## Tab5 BSP override

Tab5 uses `m5stack_tab5` 1.3.4 from `third_party/espressif__m5stack_tab5` (provenance and Apache-2.0 license included).
The BSP fixes two ST7123 command lengths and keeps BETTA's null display-configuration guard, the detected panel's default DSI lane rate
and `esp_codec_dev` 1.6.2. The app pins `esp_lcd_touch_gt911` 1.2.1 and `esp_lvgl_port` 2.9.2
to keep camera dependency resolution from changing the display stack. The C6 updater reuses zlib 1.4.0.
Tab5 uses station and setup AP for mDNS. Panel10 keeps a third interface for optional IP101 Ethernet.

## Patches to fetched components

Refetching overwrites ignored `managed_components/` when manifests change or differ from the lock.
Keep edits in `tools/apply_component_patches.py`. Root `CMakeLists.txt` runs it after `project()` on
every configure. The script also supports standalone use.

```bash
tools/apply_component_patches.py --check   # what is applied, what is missing (touches nothing)
tools/apply_component_patches.py           # apply without a build
```

- mDNS 1.15.1 caps advertised DNS labels at 63 bytes when adding or incrementing conflict suffixes.
- P4 ESP-Hosted uses SDIO byte-mode TX and bounded queue waits. ETH-2RO v1.x lets the connection owner
  [stop the bus on pre-INIT timeout](panel86-mdns-validation.md#sdio-recovery-candidate).
- Compatibility fixes cover older fetched Waveshare BSPs including panel10.
- The KNX group listener dispatches through the panel address index and preserves per-address callbacks
  on ordinary transport handles.
- `tools/patch_websocket_transport.py` serializes poll/close, rechecks connection under lock and handles stalls.
- `esp_lvgl_port` bounds PPA rotation waits ([UI stall watchdog](learnings.md#watchdogs-and-crash-evidence)).
- `esp_lv_adapter_lock()` timeouts skip error logging. `display_lock(20)` intentionally polls and retries.
  `display_timing` counts timeouts (a few per minute on an animated energy page).

If a patch site moves, the build reports `FATAL_ERROR` naming the script. Adjust `PATCHES`.
Build older commits in a separate clone or worktree because an old `dependencies.lock` can fetch
incompatible versions and trigger a false `MISSING`.

**Cover requests** retain cancellation tickets until final LVGL callbacks (`ha/cover_request_lifetime.c`).
Destroying a widget cancels all tickets. Heap address reuse gets fresh ones. This fixed the 2026-10-05
Tab5 rotation failure when rebuilt media widgets received a late callback into deleted context.
Despite an “Illegal instruction” panic PC, the decoded dump showed a double free (`tlsf_free` assertion
in `mp_release_cover`, OTA rollback after 20 s).

### WebSocket TLS ownership

Keep `CONFIG_ESP_WS_CLIENT_SEPARATE_TX_LOCK` disabled. Receive-buffer replacement, send, poll and close
share one TLS context. Regenerate saved sdkconfig from defaults. Panel10 rejects the old unsafe setting.

On 2026-11-06 COM24 crashed during audio upload on `de6dc171` at `ssl_check_ctr_renegotiate()`
(ELF `bd29dfb0f`, dump `9d73336a83529206...`). Evidence confirmed a null receive-counter read and
unprotected context. Exact receive interleaving remains unknown. The owner's acoustic test passed separately.

- The patch polls under the shared lock for 20 ms and yields after each receive pass. Nonempty
  zero-progress frames fail. Reads share the receive budget, though transport calls retain individual
  timeouts. Sends recheck the connection after acquiring the lock.
- AI Assistant allows 20 ms per lock attempt, 500 ms for transport writes and 5 s for network timeout.
  The fork send API signals busy only for pre-write lock contention. Only that case gets bounded PSRAM
  outbox retries within 5 s of enqueue. Transport failures cannot return busy. Short writes abort the
  frame without continuation or replay. The upstream public send API keeps its timeout and return contract.
- The worker frees an incoming slot and tries queued sends before waiting up to 150 ms for playback
  space. This lets the receive callback release TLS before another audio frame can block the worker.
  Receive waits check cancellation every 50 ms and fail after 5 s without space. A real long reply
  exceeded the former 250 ms deadline ([COM24 investigation](assistant-transport-validation.md)).
- Voice session, capture and playback tasks use core 0, leaving priority-20 LVGL on core 1. TLS remains
  serialized, queues bounded and audio ownership and normal-close error precedence unchanged. Teardown
  marks the connection stopping before joining audio tasks so local stop cancels a full receive queue
  promptly without a false stall error.

`python -m unittest discover -s tests/tools -p test_websocket_transport.py` uses a host C compiler
(`CC`) to test the fetched send/receive/poll functions with injected scheduling, partial-frame and
timeout faults plus negative controls against the original implementation.

### AI Assistant connection endings {#xiaozhi-connection-endings}

WebSocket client 1.8.0 on S3 runs DATA before updating `close_status_code`. Read raw CLOSE payload there
and use the field in CLOSED. Codes 1000/1001 and valid empty CLOSE return to standby. Other codes,
malformed frames, transport failures, unexpected disconnects and send/handshake timeouts remain errors.
Normal CLOSE suppresses only send rejection caused by closing while upload waits on the shared lock.
Earlier and concurrent faults retain diagnostics even during intentional user/idle stop.

`GET /api/xiaozhi` retains `connection_end`, `connection_close_code` (0 if absent), transport error type,
TLS/socket errors and HTTP handshake status across wakes. Normal peer closes update these until the
first fault. Only a later fault replaces its details. `normal_closes` and `connection_errors` count
peer endings and failures since boot, excluding local user/idle stops. Numeric logs omit server reasons
and credentials. A wake clears active transport state and opens a fresh connection.
[Session policy](assistant-session.md) reports local farewell, silence and manual endings separately.

`python -m unittest discover -s tests/tools -p test_xiaozhi_connection.py` compiles real callback, send,
teardown and worker-ending functions. Host tests inject normal, abnormal and malformed closes, queued
sends, late errors, timeouts and reconnection. Negative controls cover ignored CLOSE, stale codes
and early diagnostic snapshots. These tests do not measure Wi-Fi reliability.

### Variant lock files

Root `CMakeLists.txt` selects the committed lock for dependency resolution and `/api/version` reporting.
Before `project()` it passes exact registry versions, including revisions, to `IDF_COMPONENT_CONSTRAINTS`.
This keeps optional camera dependencies from upgrading unrelated packages during a fresh solve.
Git and local sources retain their own pins. Windows and release CI reject changes to any tracked lock.

| Variant | Lock file |
| --- | --- |
| Panel4 | `dependencies.lock` |
| ETH-2RO P4 v1.x and v3.x | `dependencies.lock.panel86` |
| Panel10 | `dependencies.lock.panel10` |
| JC V1 and V2 | `dependencies.lock.paneljc` |
| Tab5 | `dependencies.lock.tab5` |
| Guition and Waveshare S3 | `dependencies.lock.panels3` |

BSPs and transitive versions differ. Build serially (shared `managed_components/`). Review and commit
only the matching lock with manifest changes. Experiment in a disposable checkout.

## Keeping components current

`python3 tools/check_component_updates.py` lists each managed component with locked version, constraint and newest
registry version (see `tools/README.md`). Run it before touching `dependencies.lock*` or the manifests.

## Dependency pins

P4 uses LVGL 9.6.1, LittleFS 1.23.4, MQTT 1.2.0 and WebSocket client 1.9.0.
Manifests and locks pin P4 `esp_codec_dev` 1.6.2. JC/Tab5 use `esp_sccb_intf` 1.0.0 and `libpng` 1.6.59~1.
Panel10 retains SCCB 1.0.0, `libpng` 1.6.58~2 and `zlib` 1.3.2~1. Panel4 and ETH-2RO lock `libpng` 1.6.59~1.
S3 has no camera or codec dependency. The first configure supplies Waveshare's split ESP-IDF drivers.
Build and CI scripts can reconfigure for other reasons.
