<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Web editor source

[Use the web editor](editor.md) · [Entity search rules](development/entity-search.md) ·
[Hardware-aware settings](development/hardware-capabilities.md)

Serve `components/webui/www/` directly. On static servers `source.js` loads `parts/*.html` before the scripts below run.
The local editor and firmware build use `bundle_assets.py` to assemble `index.html` up front. Panels request no fragments.
CMake embeds gzip files from `build/<variant>/` for HTML, CSS, JS, the Alerts image and, on ETH-2RO, `board/panel86.js`.
Browsers reload HTML and cache `app.<hash>.js` and `styles.<hash>.css` until the next build.
Refresh `www/img/doorbell-example.png` when `docs/img/gallery/gallery_doorbell_glow.png` changes.

## Source map

```text
styles.css                 Base editor, canvas and shared layout preview
css/editor-refinements.css Sentence case, settings, light theme, add-widget menu and previews
css/style-*.css            Appearance rules after the base (depth shared by Glow and Glass)
css/readability.css        Readability controls after the appearance styles
css/preview-fit.css        Container sizing and panel-matched tile styles
css/settings.css           Compact settings forms and offline alert example
css/layout-toolbar.css     Layout header, icon actions and JSON menu
css/layout-actions.css     Widget context menu and page-transfer dialog
css/preview-roles.css      Panel roles (--r-meta … --r-key from /api/version) after preview-fit
css/inspector.css          Compact fields, tabs and independently scrolling desktop lists
css/users.css              Account bar, login, account forms and restricted viewer
css/license-warning.css    Measured gap on login, setup, editor and viewer until license is valid

js/config.js               Constants and entity picker configurations
js/i18n.js, js/i18n-de.js  English and German catalogs
js/i18n-camera.js, js/i18n-knx.js   Camera and KNX additions to both catalogs
js/i18n-{es,fr,pl,zh-*}.js Five catalogs generated from components/webui/i18n/
js/i18n-users.js, js/i18n-license.js  Account UI, license and Agreement in all seven languages
js/state.js                Size limits, editor state and el DOM map
js/util.js                 Normalizers (including layout), status line, t() and storage
js/ui-basics.js            Style cards, firmware info, HA diagnostics and canvas geometry
js/layout-capacity.js      Width budgets, capacity strip and rotation polling
js/inspector-hints.js      Inspector info icons, help popups and settings summaries
js/translations.js         Loading and applying translations and language files
js/timezones.js            Searchable location picker and bounded device clock polling
js/ha-switch.js            HA switch, confirmed state, widget availability and session changes
js/network-{settings,apply}.js  Interface drafts, validation, live trials and rollback
js/settings-workspace.js   Navigation, collapsible sections and editor theme
js/settings-provisioning.js First-run Wi-Fi and HA setup, network scans
js/settings-display.js     Display, sound and top bar controls, live writes and resets
js/settings-status.js      Device identity, version polling, memory, logs and restart
js/settings-ota.js         URL updates, uploads and progress
js/settings-alerts.js      Doorbell rules saved with the layout
js/settings-backup.js      Backup, restore and factory reset
js/settings.js             Bootstrap, form rendering, drafts, stored credentials and explicit saves
js/brightness-test.js      Temporary tests, shared controls, serialized requests and countdown
js/update-check.js         Daily firmware check, banner, OTA URL and two settings
js/entity-search-rules.js  Field eligibility and visible picker rules
js/room-air.js             Air quality bindings, evaluation fields and measured-value preview
js/layout-model.js         Model, domains, suggestions and layout/entity loading
js/vacuum-sources.js       Robot-scoped map, cleaning mode and battery suggestions
js/pickers.js              Entity pickers and + Widget type/entity search
js/knx-widget-picker.js    Registry object selection, rebinding and KNX previews
js/knx-control-preview.js  Composite Cover, Climate and Fan previews from confirmed role values
js/readability.js          Panel4 preview role sizes, day counts and gauge-width hints
js/bambu-printer.js        Inspector entity bindings and canvas preview
js/evcc-wallbox.js         Bindings, loadpoint discovery, optional power/flow header and preview
js/stock-quotes.js         Stocks & ETFs quote ordering and Inspector options
js/sensor-list.js          Bounded Sensor lists and shared ordered entity picker
js/optional-entities.js    Role-based optional bindings and editable Room rows
js/energy-timeline-colors.js  Energy flow palette, compact controls and HEX editing
js/tile-previews.js        Solar, car, Sonos, tilePreviewMarkup and house page grid
js/layout-history.js       Bounded layout/selection snapshots, edit grouping, Undo/Redo and deletion toast
js/widget-actions.js       Placement, creation, duplication, deletion, menu and validated transfer dialog
js/energy-canvas-preview.js   Energy page schematic preview
js/page-transfer.js        Single-page JSON export, validation and import
js/page-editor.js          Page order, editing, panel follow, House and Energy settings
js/widget-list.js          Translated widget names, filtering and list selection
js/inspector-fields.js     Entity choices, metadata and conditional fields
js/inspector-{render,apply}.js  Selection to form, validation and live form edits to model
js/layout-io.js            Save, export and import with device limits
js/canvas.js               Editor refresh, previews, pointer capture, resizing and overlap marks
js/inspector-layout.js     Tabs, optional groups, wrapping entity fields and Appearance fit
js/room-import.js          Area picker, role assignment dialog with preview and zone layout
js/bind.js                 Event binding, startup and bootstrap
js/theme.js, js/menus.js   Theme editor and dropdown menus
js/remote-display.js       Live Display with css/remote-display.css
js/xiaozhi.js              Optional panel microphone assistant and bounded status polling
js/knx.js                  Optional KNX Routing configuration, status and commissioning
js/camera-editor.js        Camera settings, timed preview, motion zones and saved sources
js/device-bars.js          Optional panel bars for layout preview
js/image-copy.js           Preview and snapshot clipboard actions
js/lvgl-preview.js         Local Preview and panel Live view
js/users.js                Cookie sessions, role-specific workspace and account lifecycle
js/license-{agreement,warning}.js  Generated LICENSE text and revision, public polling and measured warning until valid
js/license.js              System license/Agreement tabs, signed key import and bounded polling
js/main.js                 Calls userBootstrap() after all scripts load
```

## Adding a file

Keep the licence header. Include each complete `www/parts/name.html` once with `<template data-part="name"></template>`
in `www/index.html`. Keep settings, Inspector groups and dialogs in their own fragments. Avoid nested includes.
Match `www/js/` and `www/css/` order in HTML to `WEBUI_JS_SOURCES` and `WEBUI_CSS_SOURCES` in `components/webui/CMakeLists.txt`.
Style files follow `styles.css` and `css/editor-refinements.css`. Classic scripts share globals and depend on earlier definitions.
Bundling preserves order, inserts semicolons and shares English key runs, retaining unmatched keys and unknown formats.
`scripts/check.sh` runs `tools/check_web.py` for lists, tags, order, syntax, fingerprints and gzip round-trips.
Handwritten sources warn above 800 lines and fail above 2,999. `node --test tests/webui/*.test.mjs` uses
`load_editor.mjs` to run app scripts in HTML order in a Node `vm` with a DOM stub, skipping browser bootstrap in `main.js`.

## Local test server

Run `scripts/editor_local.sh` (Python only). It forwards arguments and signals to `tools/editor_local.py`.
Press Enter or visit the printed URL (default `http://127.0.0.1:8766/`). Non-interactive runs only print it.
Without `ui`, `/` opens the startup view. The toolbar identifies the demo. Refresh after edits. Ctrl+C stops it.

- `--variant panel4|panel86-v1|panel86-v3|panel10|paneljc|paneljc-v2|tab5|panels3|panels3-ws4` selects geometry
  and capabilities. S3 includes Wallbox, printer, forecast and Energy pages on a 480 × 360 canvas.
- `--demo all` selects the wide default. `--demo compact` saves separately and defaults on Panel4, ETH-2RO and S3.
- `--fixture path/to/layout.json` loads a layout. Omitting `states` supplies readings only for demo bindings.
  Supply `main_device` and `area_name` on states for same-name picker cases.
- `--state-file path` separates saves (per variant by default). Saves override fixtures until `--reset` reloads the chosen or default fixture.
- `--port 0` finds a free port. See [Offline network demo](development/tools.md#offline-network-demo)
  for Windows startup, scenarios, clock controls and Playwright.
- `--ui spike` opens the bundled prototype and enables **View** for comparison with Classic.
  `--spike path/to/adapter` overrides `spike.css`, `widget-icons.js` and `spike.js`.

The eleven-page wide demo uses Gallery and docs templates, synthetic states for all widgets, extra Inspector
bindings and house, energy and alarm dashboards. Stocks & ETFs shows List, Charts and cards for the same sensors.
Search lists ten quotes including unbound ones. **Save** uses `.local/editor-local/paneljc-all-widgets-state.json`
by default. **Export** downloads JSON. Docs captures are separate.

**Preview** approximates LVGL with unsaved edits, style, text size and language. Local `lvgl_preview` builds
the simulator on first render. Neither view requests panel screenshots or verifies hardware.
The API validates demo inputs, stores layouts and confirmed settings and simulates network and brightness trials.
CSP allows local requests only. There are no device commands, firmware uploads, HA calls or proxy.

## Parallel development

Only the local server injects the workspace, labelled Save/Export, icons and history from `tools/editor_local/spike/`.
Keep experiments there and fixtures, saves, plans and captures under `.local/`. Firmware ships the assembled page
and its assets. Both views share sources, API and history. Switching transfers selection and unsaved layout via session
storage and resets history without saving. Layout JSON excludes view preferences and transfer data. Production
needs a reversible adapter sharing one model, validation, save path and history.

## Device-backed preview

For live readings, serve `www/` locally and proxy `/api` to a panel. Saves reach it. Back up the layout or use a
read-only proxy. Check the board and canvas. Visit Settings → Device, Network and Home Assistant, then return without saving.
Check console errors and built `styles.<hash>.css`/`js/app.<hash>.js` as in [device tests](development/testing.md).

Panel **Live view** replaces **Preview**. `/api/screenshot.jpg` and its HTTP 501-only PNG fallback share an
abort controller and timeout. Closing prevents late fallback. The view owns the pending URL until decode succeeds.
Closing or timeout aborts decode and frees the URL. Failed refreshes keep the image. Downloads retain its format.

### Live Display

Live Display decodes acknowledged RGB565 tiles separately from layout preview. `ui/ui_remote_display.c` observes
LVGL flushes alongside the adapter callback, assembling partial, direct and full refreshes in logical coordinates
before driver rotation or byte swapping.

- One viewer owns one RGB565 mirror in eight-row PSRAM bands. Each flushed row is compared with acknowledged
  pixels to mark changed 32 × 32 tiles before copying. Complete captures stay immutable until acknowledged.
- First capture redraws the screen. Later captures redraw the union of regions changed in flight, retaining
  unchanged pixels. Every requested row must flush. Busy captures retry on the same connection.
- Transport sends tiles directly from bands in batches up to 16 KiB with epoch, sequence and tile validation.
  A 750 ms deadline covers all partial writes of each WebSocket header or payload. The tile cursor advances
  only after a complete batch. Five seconds without request or transfer progress triggers reconnection
  even with heartbeats.
- The HTTP guard and exact Origin check protect `POST /api/display/remote/session`. Its single-use token
  lasts 30 seconds for `/api/display/remote`. Disconnect, navigation or a 5 s timeout cancels a pending ticket.
- Input requires opt-in and a separate LVGL pointer. Physical touch has priority. Heartbeats check or renew
  the one-second lease independently of the display lock. Expiry or revocation discards queued gestures.
  OTA suspension cancels input. Geometry changes force reconnection. Disable `CONFIG_APP_REMOTE_DISPLAY`
  to omit the routes and hide the pane.

## Rules for the editor

Entity searches expose unit, state class and source flags through both `/api/entities` and the on-demand discovery API.
Discovery adds optional `main_device` and the effective `room`. A search may return same-name peers in `context`
alongside the selectable `items`. Apply the picker's domain and slot rules to both before disambiguating names.
Energy timeline fields distinguish cumulative counters, battery SOC and Solcast data; price sources require a supported
time/price list. Keep the popup, autocomplete and local demo metadata aligned. Empty filtered results must never fall
back to all sensors. The popup explains its domains, hard restrictions and soft ranking separately from loading status;
saved incompatible bindings remain visible with a warning.

`entityDisplayInfo()` merges list and live metadata for Inspector and previews. Keep class and unit from either.
Badges cover HA class-capable domains including unknown class names. Omit “none” on classless locks and scenes.
Distinguish binary Power from sensor Power and Blind from measurements.

| Use | Device-class effect |
| --- | --- |
| Sensor | Timestamp, date, duration, monetary, temperature, power/energy units and enum labels |
| Binary/contact | State words, contact drawing and alert category. Events use trigger time. |
| Gauge/Room | Retain units, scale distance extras from m to km and classify temperature, humidity, battery and contacts. |
| Controls | Descriptive only. Domain, features and state govern actions and optional controls. |

Keep Sensor formats off actors (cover position and player volume use percentages). Classes cannot add
unsupported controls. Use explicit shared Gallery classes unchanged in documentation captures.

- **Layout** keeps finding, editing and saving widgets close together at 80–90% desktop size.
  Check Device and Layout at that size. Group or fold rarely used options.
- **Translations** in `WEB_I18N_BUILTIN` (`en` and `de`) must match keys and interpolation variables, including
  dynamic colour, time-zone and picker labels. Only the hidden disabled-update state allows an empty string.
  See [New widget types](development/conventions.md#new-widget-types).
- **Time zones** use `net/timezone_catalog.c` and `net/tzdb/` recurring rules. Run `tools/generate_timezones.py`
  and retain attribution. The visible picker alone polls `/api/settings?time_only=1` from `api/api_time_status.c`.
- **Text size** (`settingsUiTextStep`) beside Save refreshes previews and role-size hints live. Appearance reset keeps it.
- **Show name** sits beside Name on every type. Inspector, normalization and previews share `widgetShowsName()`
  with legacy Sensor fallback. Hidden names leave no preview element but remain in the widget list.
  `autoGaugeName` in `js/layout-model.js` hides names on narrow gauges.
- **Entity search** covers editable bindings. Wallbox bindings come read-only from the selected evcc instance.
  `inspectorEntityPickerTarget()` supplies domain and Room filters. Picking triggers the manual change event.
  Wrapping editors forward events to original fields and mirror picker assignments back.
- **Inspector** reserves the right column without a collapse button. Entities, Display and Controls precede
  folded Placement (position and size). Hide empty sections. Widget and special-page title info icons show
  a description and guide link. Use a label and info icon for extended help. Separate `**Section heading**`
  from its body with a blank line, never a colon. Standalone bold headings render separately from paragraphs.
  Hidden groups add no help. Keep warnings and status visible (`warn`/`no-shorten`) and settings summaries
  in sentences. Modal keys bypass editor shortcuts. The spike shares help popups with its own presentation.
- **Energy timeline and Room extras** in `js/inspector-apply.js` use `js/layout-model.js` validation matching
  `layout_validate.c`. An extra must belong to the card and match the mode's domain.
- **Sound** has its own page on audio boards only. Tests use the selected volume even when disabled or muted at night.

## Layout preview

Match panel size, proportions, order and visibility at each geometry and text step. Change `w_*.c` thresholds
and previews together (media covers, vacuum robots, solar rows). Use the simulator for pixel comparisons.

- `themeApplyCanvasPalette()` in `js/theme.js` maps `/api/themes/active` to `--pv-*` on `#canvas`.
  Keep surrounding UI neutral. Card and inner shapes use “Layout preview” in `styles.css` and `css/style-<style>.css`.
- `tools/generate_widget_fonts.py --web` embeds the panel Poppins Medium subset as WOFF2 in the `betta-poppins`
  data URI in `styles.css`. CSP permits `font-src data:`. Scale with `.widget-box` units `cqw`, `cqh` and `cqmin`.
- Panel4 and Tab5 use text roles. 10-inch boards keep fixed rows (`UI_TEXT_ADAPTIVE`). `previewTextAdaptive()`
  reads `text.adaptive` from `/api/version`. `#canvas.text-fixed` applies `css/preview-roles.css` rules.
  `previewLineHeight()` uses panel metrics. Readability mirrors Panel4 role sizes at 720 × 600.
- Weather offers Auto or 1–7 days. Aligned vertical solar bars offer Auto, 1–5 or 7. Saving keeps size and rain settings.
  Panel4 gauge width hints measure the reading, range and unit at the current `key` size (38 px fallback).

Compare Gallery tiles against LVGL images and contact sheets in `/private/tmp/`. Check clipping, overlaps,
missing or extra elements, German text in English and size-dependent hiding.

```bash
uv run --locked --group screenshots python tools/compare_editor_previews.py [--style matte] [widget ids]
... --cases [tile names] [--all-sizes]   # fresh smallest/largest renders from tile_size_cases.json
... --pages                              # whole house and energy page
```

## Orientation and layout storage

`GET /api/layout?limits=1` and `/api/version` report geometry, editing limits, static capacity and full-tab
threshold without loading the layout. Poll only while Layout is visible. `maxPages()` caps width limits (5, 8 or 12)
by `max_pages` and tab fit. Above `full_nav_pages` visible pages (fallback 5 or 10), `navIconIssue()` warns of
missing or duplicate icons in [bottom navigation](development/testing.md#bottom-navigation-full-and-compact-tabs).

A full `GET /api/layout` returns `orientation`, `canvas_w` and `canvas_h`. Portrait maps `portrait_rect` to `rect`
and adds canonical `landscape_rect`. PUT restores landscape `rect` and stores portrait edits separately.
Stored JSON is limited to 32 KiB (`layout_max_bytes`), wire aliases to 64 KiB total. Load accepts wider saved
layouts within static limits. PUT enforces current-width and total widget budgets. Orientation mismatch
returns HTTP 409. Metadata refresh never resizes or replaces loaded edits. Reload after rotating.

See [Users](users.md) and [Security implementation](security-implementation.md) for account policy and migration.
