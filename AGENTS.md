<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Agent guide

BETTA HA Panel runs a Home Assistant dashboard/editor on ESP32-P4 and ESP32-S3. Version: `CMakeLists.txt`.
Read only task-relevant references. Saved prompts are examples unless explicitly requested.
Docs and navigation: `docs/`, `zensical.toml`.

## Commands

Direct entry points live in `scripts/`; internal checks, generators and shared modules live in `tools/`.

| Task | Command |
| --- | --- |
| Daily checks | `uv run --locked --only-group checks scripts/check.sh --changed` |
| Explain selection / fast stage | Add `--list` / `--quick` |
| All regression groups, uncached | Replace `--changed` with `--full --force`. Run strict docs separately. |
| Widget overview, all sizes with logs and browser | `scripts/layout_report.sh panel4 tab5 paneljc` |
| Larger text layout | `python3 tools/check_widget_layout.py --variant tab5 --text-step 2` |
| One SDL render | `scripts/simulator.sh panel4 --fixture <file> --page <id> --style <style> --screenshot <file>` |
| Gallery / widget guides | `python3 tools/generate_simulator_gallery.py` / `python3 tools/generate_widget_docs.py` |
| Strict docs | `uv run --locked --only-group docs zensical build --clean --strict` |
| Documentation examples | `uv run --locked --group screenshots python tools/generate_docs_examples.py` |
| One firmware variant, ESP-IDF 6.1.1 | Windows PowerShell: `./scripts/build.ps1 <variant> build`. Unix: `scripts/build.sh <variant> build`. |
| Explicit P4 build gate | `scripts/check.sh --build` with ESP-IDF 6.1.1 active |

Use check.sh stamp inputs as the only change map. No JSON interface or extra dispatcher. Unknown paths force the selected level.
Report cached, unavailable or unselected checks separately from fresh passes. SDL checks use the shared fixed test clock.
`BETTA_SIM_NOW=real` opts out. See `docs/development/tools.md` and `docs/development/testing.md` for scope and limits.

## Read by task

| Change | Read first |
| --- | --- |
| Widget/layout/font/gallery | `PRODUCT.md`, `DESIGN.md`, `docs/appearance.md`, `docs/appearance-implementation.md`, `docs/widget-anatomy.md`, `docs/simulator.md`, `docs/development/testing.md` |
| Editor/preview | `PRODUCT.md`, `DESIGN.md`, `docs/editor-source.md`, `docs/appearance.md` |
| Board/memory/build | `docs/choose-display.md`, matching `docs/hardware/` guide, `docs/development/build.md`, `docs/development/components.md` |
| HA/MQTT/API | `docs/home-assistant.md`, relevant `main/ha/` or `main/api/` code; `docs/notifications.md` when relevant. Browser-only diagnostic export: `docs/development/tools.md#home-assistant-template-export`. |
| User behavior | Matching user guide and current version in `docs/release-notes.md` |
| Docs/screenshots/Pages | `docs/documentation.md`, matching topic, `zensical.toml` |
| Device failures | `docs/coredump.md`, `docs/development/learnings.md`, board guide |

Ownership: `docs/development.md` and `docs/development/components.md`. Check dated evidence for the exact build.
P4 (`--build`): `panel4`, `panel86-v1`, `panel86-v3`, `panel10`, `paneljc`, `paneljc-v2`, `tab5`.
S3: Guition `panels3`, Waveshare `panels3-ws4`. Build each explicitly.
The ETH-2RO guide separates COM27 v1.3 JD9365DA display/touch evidence from v3.x build/host checks.
For Panel10 use the relevant COM24 report in `docs/development/`. Keep paneljc-v2 claims to compile coverage.

## Change map

- New widget: [New widget types](docs/development/conventions.md#new-widget-types). The current-type consistency
  check covers factory lifecycle, editor creation/preview/sizes/names and guide content/group membership;
  registration presence does not prove numeric, CMake, service or visual semantics.
- Rendering: affected SDL layout checks and Gallery must pass; preserve render hashes before/after refactoring.
  The standard runner covers panel4/tab5/paneljc at text step 0; --full adds steps 1/2.
- Widget cases: `tools/widget_catalog.json` is the shared case catalog. Gallery tags select previews;
  `gallery_only` cases do not enlarge packs. New types/validated enum values need cases; check.sh checks coverage.
  layout_report checks placement/content on all three sizes. Never load a test layout on a household panel as fallback:
  loading can delete panel-only graph history; see the test-layout guide.
- Text growth: calibrate with `tools/calibrate_text_caps.py --write` (Tab5 adaptive profile; --variant paneljc for
  wide boards). Keep the measured table in `main/ui/text_scale.c`. Nested `ui_fonts_tile_begin/end` contexts must
  remain nested; timer/event-driven relayout opens its own tile context.
- Fonts: semantic roles through `ui_font_role()`/`ui_text_set()`, line-height-based layout, APP_SYMBOL/APP_FONT_SYMBOL.
  No pixel-size call sites, bitmap font generation or LV_SYMBOL_* in widgets. Font/subset/emoji rules: `main/ui/fonts/README.md`.
- Controls: `ui_style_action_button()` and semantic colors; active/selected carries accent. Keep previewControlClass,
  state transitions and unavailable behavior in step; see Control semantics in the appearance implementation guide.
- Native dialogs: use `ui_popup_card_create()` and semantic `ui_popup_label_create()` roles; special colours remain explicit.
  Exercise opening/closing, content, theme contrast and bounds in SDL; see Popup contracts in the testing guide.
- Preview: align tilePreviewMarkup and LVGL order and geometry. For a separate preview audit see
  `tools/compare_editor_previews.py` in `docs/editor-source.md`. This does not prove physical display behavior.
- Editor source: update ordered WEBUI_JS_SOURCES/WEBUI_CSS_SOURCES and source index.html together; check_web compares
  them. Node tests derive that order and omit only main.js bootstrap. Match English/German keys and the five catalogs in `components/webui/i18n/`.
- Prefer a clear label, a sensible default and a visible control state. Add a settings summary only when it helps someone choose.
  Keep active warnings and status visible (`warn`/`no-shorten`). Put longer help behind the section info button.
  In Inspector help, follow a bold heading with a blank line and its explanation. Match English help to generated guide summaries and update German.
- Design review (Impeccable, `docs/development/tools.md#impeccable`): editor changes in `components/webui/www/` must pass the
  design hook (text >= 11 px, contrast >= 4.5:1, no side-stripe borders). On-device changes use `critique`/`audit`/`polish`
  as the criteria for SDL renders (all four styles, built-in themes) and `widget-visual-review`; new or changed widgets
  also get `tools/compare_editor_previews.py` against the editor preview. Findings are triaged, not blindly fixed.
- Navigation: `main/ui/nav_layout.c`, APP_MAX_PAGES, editor maxPages/navIconIssue and /api/version limits stay in sync.
- User-visible changes: update the matching guide and the current release delta. Tool/CI cleanup belongs in developer docs.

## Implementation rules

- Keep the normal path easy to read. Validate untrusted input at the API even when the editor guides the user.
  Reuse validated values internally. Tie extra retries, fallbacks and compatibility branches to a specific failure or supported version.
- Only the UI task, or code holding the display lock, calls LVGL. Never wait indefinitely for hardware/locks under
  that lock. ESP-Hosted Wi-Fi RPCs use wifi_mgr serialization. Deliberate esp_restart calls mark the reboot cause first.
- Internal RAM and task stacks are constrained. Keep large buffers in PSRAM, large structs off main task stacks;
  measure stack low-water after exercising the workload. Only tasks that never touch flash may use PSRAM stacks
  (xTaskCreateWithCaps); end them with vTaskDeleteWithCaps(NULL). LVGL allocates from PSRAM first on every variant.
  Keep the HTTP task at 14 KiB for screenshots. Follow the memory/watchdog rules in the learnings reference.
- Preserve board-specific invariants in the hardware/component references, including GPIO23/reset and GT911 probe,
  single ST7703 DMA2D enable, current LVGL rotation/touch pairing and CPU/PPA profile distinctions.
- Build variants serially with the platform wrapper above, never bare idf.py. Use each variant's manifest and lock.
  `managed_components` and `main/idf_component.yml` are shared generated inputs.
- Source modules should stay focused; review above 800 lines. 2999 is the hard ceiling except existing frozen
  legacy limits in check_source_sizes.py. Generated build-only bundles are not handwritten modules.
- New controls need event -> model -> saved JSON -> reload tests, including disable/re-enable and retained values.
  The event-registration test alone is not semantic coverage. Keep editor Reset aligned with firmware defaults.
- Group settings by use/inactivity/night, one complete reset per page, headings instead of nested boxes; hide dependent controls without losing values.
  Automatic brightness needs an explicit preview. Transient device tests expire device-side even if the browser dies;
  slider edits must not extend deadlines. Test start/update/stop separately from real settings saves; label simulations.

## Documentation

Follow `docs/documentation.md` for writing, audience separation, navigation, device-guide structure and captures.
Keep instructions terse and current; no marketing/filler or release chronology in user/developer references.
Match titles/navigation; retain stable index/type/device paths as exceptions. Keep prose around 250 lines;
check_source_sizes.py --docs fails above 300 except historical/generated exemptions.
`site/` is output. Preserve direct .html navigation and offline search; test changed pages over HTTP and file://,
wide and narrow, including links/images/zoom/overflow. Preserve image aspect ratio and relative pixel scale.

Generated widget guides change through widget_docs_content.py/generate_widget_docs.py only; Gallery and captures use
real LVGL/SDL or the current editor with public synthetic data, matching geometry and enabled extras. Label simulator
examples separately from dated device captures. Hardware image sources/prompts live in docs/img/hardware/README.md.
Maintain affected generated guides/PNGs when refreshing assets. Compare fork claims with upstream `420df764` (v0.8.2);
JC/Tab5 have no upstream hardware baseline. Label measurements by device/date/scope and verify versions in manifests/locks.

## Authorized work and checks

Standing authorization covers read-only device diagnostics, matching-ELF decoding, local checks, builds, generated
artifacts and Safari checks with required cache/network access, including file://, localhost, sizing and screenshots.
Do not ask again for these. Respect task restrictions and board scope. One board does not authorize other builds.
Flashing, resets, push, retained crash deletion and HA changes require owner instruction.
Run Zensical directly through locked uv without shell log redirection.

Repeat checks for changed inputs, failures or unresolved concerns. For editor JS, include
`node --test tests/webui/*.test.mjs` and `python3 tools/check_web.py` once. Skip firmware builds for docs-only changes. Batch edits before
build/flash, reconfigure for changed config/dependencies/release metadata, package finished images without rebuilding.
If Python changes, reuse the existing IDF environment and verify idf.py --version before installing another one.
Batch independent reads. Record exits, totals, failures and image source stamp. Use a per-task folder under the OS temp directory.

Prefer Safari where available. Otherwise use the locked Chromium checks and identify the tested browser.
For visible checks, use 90% of the screen and verify window size separately from the emulated viewport.
Check controls against their own group bounds with optional settings enabled, not just document overflow.

## Device evidence

Identify the board before USB/serial; opening serial can reset it. If HTTP works, collect version/tasks, log,
reboot-log and each retained coredump by SHA256 ID before resetting. Match elf_sha256 to .local/elf/<variant>,
not the current build. Decode deliberate abort cause/backtrace before inferring corruption. Preserve retained evidence.
The raw coredump partition is erased only after verified archive import; keep store tests, per-report editor actions
and display warning counts aligned. RTC diagnostic limitations and the two-report archive are in docs/coredump.md.
Before risky layout tests back up GET /api/layout to ignored .claude/layout-backups/; device API limits/recovery are
in docs/development/testing.md and learnings.md. Recovery/reset/restore requires the corresponding owner instruction.

After an explicitly authorized flash, verify running source stamp, OTA validation, connection and changed behavior;
reachability/upload alone can be a rollback. /api/screenshot.png and .jpg are LVGL snapshots, not physical framebuffer/touch proof.
Missing startup text in a bounded log is not proof of failed initialization. Backlight software values are not optical measurements.
Do not add routine stress tests; the owner declined the 10-inch stress test. A hardware claim needs board-specific evidence.

## Repository rules

Read git status before edits; preserve unrelated tracked/untracked work. Keep local plans/build artifacts out of commits.
Apply the root `.clang-format` to C/C++ source and header files under `main/` when editing them.
Limit formatting to changed code; do not reformat unrelated code, generated assets or third-party sources.
Use the root `doxygen.conf` to generate API documentation for C/C++ source and header files under `main/`.
Run `doxygen doxygen.conf` from the repository root.
Retain SPDX headers and third-party attribution (LICENSE section 12). Write code, commits, comments and docs in English.
Follow the user's language in conversation.
Use andre68723 for fork authorship; one logical change per commit; when commits are separately authorized, use Conventional Commits and an English rationale.
With shared checkouts, coordinate path/index ownership and prefer separate worktrees; explicit git add paths, inspect staged diff, git commit --only owned paths.
Never unstage or rewrite others' work. Another agent can take staged files, so verify the resulting commit's file list.

Only open Markdown plans belong in .local/plans, named plan-<topic>-MM-DD.md (no year); remove completed plans
with owner approval. Clean task logs/captures/helpers/reports from task tmp when finished. Preserve the owner's
linked Studio studies until that design decision. For peer, hardware, publication or plan work, read the matching
`.local/skills/{peer-project-review,hardware-diagrams,publication-review,plan-maintenance}/SKILL.md` when installed.
Otherwise use the task references above. Local data is ignored and is not a cleanup deletion target.

Never modify backup* branches. origin is the owner's repository,
betta-backup is private CI; do not treat a firmware build as deploy permission. Use the configured ha-mcp only for HA;
keep access read-only unless asked to change it, and never print/store its token. Review narrowly; do not infer extra scope.
