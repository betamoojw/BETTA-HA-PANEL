<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Checks and device tests

## Checks without a device

Run `uv run --locked --only-group checks scripts/check.sh --changed` daily. Add `--list` for selection,
`--quick` for the fast stage or replace `--changed` with `--full --force` for all groups.
[Run levels](tools.md#checks) explain stamp inputs (the only path map), logs and cache.
See [native settings validation](native-settings-validation.md) for settings, clock and remote-display evidence.

![Checks in scripts/check.sh feed firmware builds, CI and device checks](../img/development/checks.svg)

- **Host C** tests panel4/paneljc policies, parsers, stores and workers with injected faults, plus a
  fixed Tab5 orientation, Panel86 dual-network capabilities, S3 compact backup reload, setup QR encoding,
  portal probes and theme contrast. CI runs password/license vectors against ESP-IDF 6.1.1's PSA implementation.
- **Node** checks editor functions, event → model → JSON/reload, translations, firmware parity and controls.
  CI uses Chromium fixtures for camera, clock, page animation and network editing.
- **Python** tests local HTTP isolation, persistence/preview expiry, catalog projection and checker/cache
  failures. Flash capture and font installation use doubles. CI matches individual results to discovery,
  including Chromium tests and the separate HA collection and recovery suite on 127.0.0.1.
- **Metadata** covers HTML/i18n, bundle/gzip roundtrips, links, ceilings, fonts, cases and simulator
  field names. Matching names do not guarantee matching parsing.
- **SDL** checks real LVGL controls, popups, service payloads, memory and lifecycle (including camera)
  at three sizes. Guition covers license warnings, legacy weather, alerts, page and popup transitions,
  and all 12 square remote-display cases with S3 memory limits. History and Energy
  compare retained memory after 300 popup/page cycles. `test_cover_request_lifetime.c` tests ownership
  separately from the simulator's synchronous cover adapter.
- **Layout** checks overlap, bounds, clipping, readability and selected content. Failed checkers fail the overview.
- **Docs** require a separate strict build and HTTP/file browser checks for image loading, zoom and overflow.

Web requires a complete numbered TAP plan. Only the two native KNX editor tests may skip in Web.
KNX and simulator checks reject missing, duplicate, disabled or skipped CTest results using fresh JUnit reports.
Host requires passing TAP records and 20/302/512-object
previews. After building panel4 repeat the 16-label LVGL comparison with
`python tools/test_knx_host.py --slider-simulator build/simulator/panel4/betta-widget-sim`.

Host and Python alarm checks need fetched cJSON or system libcjson via `pkg-config`. CI needs Node and SDL.
In a disposable checkout **fast (web)** runs `python tools/ci_regressions.py prepare` to verify component
hashes (`dependencies.lock.panel10`) and two IDF source digests. Replay with `BETTA_IDF_SOURCE=$PWD/build/ci-idf`.
CI requires passing tests for LVGL migration, touch scans, I²C recovery, WebSocket faults/patches, audio gain,
duplex teardown, wake, custom wake, pinned model and dialog policy. Audio, transport and hardware are simulated.
Physical touch, rotation, color and backlight tests require authorization and never run on source changes.

## Popup contracts

Native dialogs share `ui_popup_card_create()` and semantic labels. Controls exercise six built-in themes
and four styles at Standard/Largest text, an unstyled legacy label and the real close event. They open
connectivity, Room, weather-report/day and Energy-detail dialogs. Tapping the network chip checks titles,
rows and stale-address removal across Ethernet, station, setup AP and link loss.

`sim_popup_contract_check()` audits cards in control, wallbox, printer, history, energy, notification
and price suites. The fixture paths `tap_widget`, `history_popup`, `notification` and `open_popup` audit
production widgets during captures. Solar tests cover content, theme colors, missing values, repeated
updates and timeout. Picker/PIN, climate, date/time, light, printer and charging retain behavior tests.

The audit checks opaque cards, inherited text, screen bounds and nonzero labels. It flags contrast below 1.5
on composited ancestor backgrounds and non-scrolling labels outside cards. Review overlap, clipping, scrolling
and comfort visually. The audit cannot assess gradients/images or certify accessibility. Fullscreen camera
has separate rules. Flip clock uses the system palette. Other opaque protection views use black.

## Test clocks

SDL, Gallery and test pages share Thursday 2026-10-15 12:00 Berlin time. Layout checks accept `--now`.
Use `BETTA_SIM_NOW=real` with `--force` for diagnostics. The runner stamps each clock separately.
Virtual time affects delays. Compare timings at the same setting.

Price fixtures follow local days, including normal, spring and autumn boundaries, both 02:00 hours (label
unchanged) and post-rollback selection. Assertions cover wide/narrow controls, no data, average and history
popups. Host weather/history workers fix calendars separately, leaving pthread deadlines and late replies
real. Node solar/crash tests inject VM-local dates without changing parsing. HTTP-worker and EVCC tests
retain virtual clocks. None uses live HA or a panel.

## Widget layout check

`python3 tools/check_widget_layout.py` renders all Gallery widgets in four styles and reads `--dump-layout`
rectangles. Failures include overlapping texts, text on buttons or partly on panels/bars/pictures, and
content outside a tile. Mark states, readings and button words with `ui_text_record(label, role, true)`
to fail on clipping. Names may end in dots. Inspect images for missing content and text on arcs or knobs.

`check.sh`, CI and `tools/generate_simulator_gallery.py` run the check. Use panel4 (default) or
`--variant paneljc|tab5` (1280 px, skips panel4 readability fixtures). `tests/simulator/matte_reference.json`
and `tests/simulator/tile_size_cases.json` cover Matte, minimum/large sizes and every variant.

- Add new or changed layouts to `tools/widget_catalog.json` with a `gallery` tag projected by
  `build_spec()` in `tools/gallery_content.py`. Add minimum size and variants to `tile_size_cases.json`.
- `--variant panels3` renders one card per page within 456 × 336, plus real detail popups and date/time
  scrolling in English and German. Explicit `--fixture` keeps coordinates. Run steps 0, 1 and 2.
  Calibrate separately with `python3 tools/calibrate_text_caps.py --variant panels3 --write`.
- `lv_obj_set_pos()` offsets from the retained `lv_obj_align()` anchor. Use
  `lv_obj_align(obj, LV_ALIGN_TOP_LEFT, x, y)`. New sizes stay zero until `lv_obj_update_layout()`.
- The [simulator](../simulator.md) uses local layouts and states at panel resolution. Compare a device
  screenshot before claiming hardware verification.

## Semantic readability checks

JSONL records role, font (including Poppins fallback wrappers), nominal size, line height, H/x/0 ink boxes
and H angles at 30/40 cm (71.93 mm active panel4 width). `python3 tools/check_readability.py --strict <dump.jsonl>`
checks reviewed essential text for clipping and capitals below 16 arcminutes. It reports compact 20 px fits.
Unassigned labels remain diagnostic. Height alone cannot establish comfort.

`tests/simulator/readability.json` covers saved/less dense layouts, negative/large values, German titles,
unknown/unavailable states, missing dates and rain. Two `readability_history_*.json` cover numeric/discrete details.

## Screenshots

`scripts/panel_screenshot.sh <panel-ip> [out.png]` saves lossless `GET /api/screenshot.png` with popups
and update screens. Compare pixels with PNG or `/api/screenshot.bmp`. P4 hardware encodes `/api/screenshot.jpg`.
S3 returns 501 and Live view falls back to PNG.

Active screen and top layer use one RGB snapshot for opaque full-screen covers and alpha for partial
overlays. Incomplete/invalid captures fail with HTTP 500. Native tests cover PNG decoding/CRCs, overlays,
allocation/send failures, JPEG cleanup and no-engine builds. See [resource review](screenshot-resources.md)
for 1280 × 800 failures, buffer lifetimes, scheduling limits and pending Panel10 measurements.

Real LVGL handler tests `screenshot-bmp-dark` and `screenshot-bmp-light` each cover 30 cases including
the 480 × 480 flip saver with one buffer, popup composition, hidden/rounded/offset/translucent covers,
BMP row order/padding, capture/format/capacity failures, lock timeout, send failures and cleanup.
Denying the second snapshot reproduces the old omitted overlay. Earlier logs could not distinguish
allocation from drawing failure. S3 opaque snapshot pixels fell from 1,612,800 to 691,200 bytes excluding
LVGL rendering/heap overhead. The [2026-11-07 S3 OTA trial](panels3-bmp-validation.md) captured the
complete flip saver in both themes.

## Test layouts

**Cases**

`tools/widget_catalog.json` feeds `tools/test_layouts.py`. Each widget case defines a topic, 10-inch
`w`/`h` and `{role}` entities from `tools/test_layout_entities_demo.json` (`_states` supplements Gallery data).
`gallery` selects title, size and order. `gallery_caps` shares descriptions. `gallery_only` images never
enter packs, generated edge/state cases or coverage counts. Add a case for every type and validated enum.

Panel layouts omit `expect` texts and simulator-only `sim` fields such as to-do `items`. `tools/widget_cases.py`
assigns each `sim_state` override a synthetic entity preserving attributes and room membership.
Shared readings and device layouts stay unchanged. See `tests/tools/test_simulator_state_cases.py`.

Packs cover all widgets and variants in energy, climate, controls, status, devices and finance.
They keep 10-inch sizes, tallest first, splitting at page limits or 32 KB for `paneljc` (1280 × 680),
`tab5` (1280 × 600) and `panel4` (720 × 600). Generated topics cover every type at minimum (`grenzen`,
long name, no name and missing entity) and maximum (`maximal`). `zustaende` adds idle, running, paused,
returning, selected Off, alert, unavailable and the legacy Roborock name.

**Simulator**

From the repo root `scripts/layout_report.sh panel4 tab5 paneljc` (`test_layouts.py view`) builds requested
sizes, renders demo pages, prints progress and logs to `${TMPDIR:-/tmp}/betta-test-pages/simulator.log`.
Enter opens the browser (`--no-open` skips). Reload the static page after each run. A fixed size/style bar
and step/language controls top the links to States & controls, Small tiles & edge cases and Large tiles.
`simulate <board> [--suite NAME]` prints the same results.

`--styles` defaults to all four in `view` and `flat` in `simulate`. Both default to `--text-steps 0 --languages de`.
`--now` overrides the fixed clock (`--now real` uses host time). Each step reports these findings.

- `check_widget_layout.py` findings in every style, German and English.
- Loading/unavailable text despite a valid entity in the first style. Missing `expect` text counts at step 0
  because larger text can omit optional rows.
- **Popups** for original catalog cases marked `"popup": true`, excluding derived copies. One tap must open
  a dialog that passes audit in each selected style and language. Suites also tap Printer status and Air quality value.
- Missing demo states (`Demo-Daten`) and types or validated values without cases.

**Panel**

Use a test panel. **Saving deletes removed graphs' panel-only history.** `restore` cannot recover it.
`load` refuses such layouts without `--discard-graph-history`. Back up `GET /api/layout` first.
`generate <board>` writes `.local/test-layouts/<board>/` using ignored `.local/test-layouts/entities.json` if present.
Only after `load <panel-ip> <file>` and readback is the original saved to `.claude/layout-backups/testenv-<ip>.json`.
`status <panel-ip>` identifies the topic. `restore <panel-ip>` restores and verifies the original layout.

## Device page captures

`tools/capture_device_pages.py <panel-ip> [--reference-dir DIR]` saves a PNG per saved page, returns to
page one and never overwrites a set. `manifest.json` records firmware commit, layout hash and, with
`--reference-dir`, SHA-256 of compared images. Keep household images and metadata in ignored `.local/`.

`python3 tools/import_device_captures.py [--board panel4|paneljc] --from <set>` replaces `docs/img/<board>/` and
`docs/gallery-<board>.md`. Import only public synthetic data and owned/licensed art. Review every image and manifest.

## Gallery

`python3 tools/generate_simulator_gallery.py` renders published `docs/gallery.md` widgets in every style
from `tests/simulator/gallery_data.json` using the [simulator](../simulator.md) without HA or hardware.
Each tile gets a page up to 720 × 600. `build_spec()` packing matters only on hardware. House uses
`house`, Energy uses `energy` sensors and the `doorbell` notification uses `tests/simulator/doorbell_camera.png`
as a `file:` entity_picture. `--variant paneljc|panel10|paneljc-v2|tab5` writes only House and Energy at
that geometry to `docs/img/gallery-<variant>/` and `docs/gallery-sim-<variant>.md`.

- Never hand-edit generated files or `docs/img/gallery/*.png`. Runs prune unused images, keep stable
  `<slug of the title>_<style>.png` names and hash rendering inputs in `docs/img/gallery/sources.json`.
  `check.sh` runs `tools/gallery_freshness.py`. Changed inputs warn (`--strict` fails). Regenerate on
  a warning after visual changes and commit images separately as `docs(gallery): ...`. After a visually
  unchanged refactor use `generate_simulator_gallery.py --stamp-only`.
- Both generators use `build_rows()` in `tools/gallery_content.py`. Discard changes limited to the three fan rotors.
- `python3 tools/generate_gallery.py <panel-ip>` captures every widget/page on real panel4 using ignored
  `tools/gallery_entities.json` (copy `.example.json`). It backs up and restores layout/style, replacing
  simulator images until the next simulator run. Extras (car precondition row, segmented gauge) silently
  disappear without compatible entities. Keep real household captures local.

## Analog clock protection

CTest drives production digital/analog protection at 480 × 480, 720 × 720, 1280 × 800, 720 × 1280,
800 × 1280 and 1280 × 720. Cases cover saved style changes, date/seconds, movement bounds, night priority,
auto-off and wake. Native settings use LVGL events and scoped save. Browser handlers cover change, reload,
disable/re-enable and reset. JSON rejects non-boolean analog values and preserves old digital defaults.
Panel10 build, 318 browser tests, font/catalog checks and strict docs passed before the device trial.

On 2026-10-24 Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 (COM24) ran `87cf016c-dirty`, ELF SHA256 prefix
`22e870f75`. The supported stub verified app and unchanged protected storage checksums before boot.
Native toggle/save/reload passed. The clock appeared after 60 s at saved 5% brightness and turned off
300 s later. Captures showed changing hands and bounded movement. The owner confirmed clear time/date,
stable output, local wake, restored brightness, aligned touch and page switching. After restoring English
and the weather screensaver, original settings, layout and theme were compared. A 603 s monitor recorded
40 samples without reboot or new crash reports. Other boards remain unqualified by this trial.

## Panel10 CPU rotation regression

Simulator CTest `display-cpu-rotation` compares shared-port LVGL packed RGB565 rotation with native
rectangle mapping. Its 49 cases cover retained COM24 crash rectangles, odd and single-pixel regions,
large strips, all nonzero rotations, byte swapping and output guards. It does not emulate PPA hardware.

On 2026-10-24 `54829bdd-dirty` passed this and the standalone rotation host test, strict docs and
Panel10 ESP-IDF 6.1 build. COM24 app-only stub flash preserved metadata/NVS, coredump and full LittleFS
checksums before boot. ELF `f04dd6be7` reported `rotation=CPU` and valid OTA. Three unchanged layout
saves, native settings save/reopen, three page switches and moving clock captures passed. English,
Matte, Dark, brightness and clock settings matched the preflash snapshot.

Over 606 s (41 samples) uptime increased, HA stayed connected and no new crash IDs appeared. The owner
confirmed stable output, aligned touch, normal page switching and no reboot. By 997 s uptime no new
crash appeared. Owner touch reset the idle timer, so the next natural cycle verified automatic off at
0% and remote wake tap back to the dashboard at 85%. These software readings establish neither optical
brightness nor all-day stability. Original and new preflash crash evidence remains backed up locally
([Learnings](learnings.md)).

## Memory and stability stress test

`tools/stress_test.py <panel-ip>` rapidly switches pages, repeats Room/House discovery and loads all
`index.html` assets (six connections, `--webui-concurrency`) using GETs and page switches only, never USB.
`--no-navigate --no-discovery` isolates editor load. `--no-webui-load` restores the older test.
The script counts failures and exits nonzero on any failed request or memory probe, even after recovery.
`GET /api/version` tracks memory before, during and after cool-down. Cache use levels off while leaks grow.
Load and cool-down reports include each core's busy share and busiest tasks (`?tasks=1` run times).

## Bottom navigation: full and compact tabs

Host-tested `ui/nav_layout.c` places tabs and `ui_pages.c` draws them. Full tabs show icon and title
at `NAV_FULL_TAB_MIN_W` (112 px) or wider. `nav_layout_full_pages()` and `full_nav_pages` in `/api/version`
report 5 pages on 4-inch and 10 on 10-inch. In compact mode the active tab keeps both within a quarter
of the bar. Other tabs are 64–96 px wide with icons or fallback page numbers. `navIconIssue()` requests
distinct icons. Check them in the editor or on hardware because the simulator uses the list glyph.

`nav_layout_max_pages()` limits 64 px tabs to 8 pages at 720 px and 12 at 1280 px (`APP_MAX_PAGES`,
`max_pages`). At 254/150 ppi that spans 6.4/10.8 mm on 4- and 10-inch panels. The owner declined a “More”
list or lazy page building for extra tabs on 2026-10-01. `APP_MAX_WIDGETS_TOTAL` remains 224.

Dense stock tests validate full page sets under 32 KiB and collect through the last quote. Undersized
buffers must report every omission. Registry tests cover 1,056 concurrent quotes and more layout changes
than cache capacity. Pruning scratch stays in PSRAM to spare the HA task stack.
