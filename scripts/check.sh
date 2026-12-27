#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
# One input list per step drives both stamps and --changed; usage: --help.
set -u
cd "$(dirname "${BASH_SOURCE[0]}")/.."
usage() {
  echo 'usage: scripts/check.sh [--quick|--full] [--changed] [--list] [--force] [--verbose] [--keep-going] [--build] [--group web|docs|host|sim-panel4|sim-paneljc|sim-tab5|sim-panels3]'
}
build=0; full=0; quick=0; changed=0; list=0; force=0; verbose=0; keep=0; group=""
while [ $# -gt 0 ]; do
  case "$1" in
    --help|-h) usage; exit 0 ;;
    --group) [ $# -gt 1 ] && [ -n "$2" ] || { usage >&2; exit 2; }; group="$2"; shift ;;
    --build) build=1 ;; --full) full=1 ;; --quick) quick=1 ;; --changed) changed=1 ;;
    --list) list=1 ;; --force) force=1 ;; --verbose) verbose=1 ;; --keep-going) keep=1 ;;
    *) usage >&2; exit 2 ;;
  esac
  shift
done
case "$group" in ""|web|docs|host|sim-panel4|sim-paneljc|sim-tab5|sim-panels3) ;; *) usage >&2; exit 2 ;; esac
if ((quick && (full || build))) || { ((build)) && [ -n "$group" ]; } || { [ -n "${CI:-}" ] && ((quick || changed)); }; then usage >&2; exit 2; fi
[ -z "${CI:-}" ] || { force=1; full=1; }
in_group() { [ -z "$group" ] || [ "$group" = "$1" ]; }
status=0; passed=0; cached=0; missing=0; warned=0; selected=0; fallback=0; planning=1; all_inputs=""; started=$SECONDS
logdir="${BETTA_CHECK_LOG_DIR:-$(mktemp -d "${TMPDIR:-/tmp}/betta-check.XXXXXX")}"
stampdir="build/check-stamps"; mkdir -p "$logdir" "$stampdir"
((list)) || rm -f "$logdir"/.files-*
common="scripts/check.sh pyproject.toml uv.lock .gitignore"
sha_cmd=(shasum -a 256); command -v shasum >/dev/null 2>&1 || sha_cmd=(sha256sum)
sha() { "${sha_cmd[@]}" "$@"; }
# Listing never consults stamps or needs tool versions.
((list)) || runtime=$( {
  python3 -c 'import os,sys; sys.path.insert(0,"tools"); from generate_simulator_gallery import FIXED_NOW,use_fixed_clock; use_fixed_clock(os.environ.get("BETTA_SIM_NOW",FIXED_NOW)); print("TZ=%s BETTA_SIM_NOW=%s" % (os.environ.get("TZ","system"),os.environ["BETTA_SIM_NOW"]))'
  uv --version; uname -sr; pkg-config --modversion libcjson; pkg-config --modversion zlib; printf 'CC=%s\n' "${CC:-cc}"
  python3 -c "import importlib.metadata as m; print(sorted((d.metadata['Name'],d.version) for d in m.distributions() if d.metadata.get('Name','').lower() in ('pillow','fonttools','brotli')))";
  python3 --version; node --version; cc --version | head -1;
  cmake --version | head -1; sdl2-config --version;
} 2>/dev/null)
summary() {
  local rc=$?
  ((list)) || printf 'check: exit=%s duration=%ss passed=%s cached=%s unavailable=%s warnings=%s selected=%s logs=%s\n' "$rc" "$((SECONDS-started))" "$passed" "$cached" "$missing" "$warned" "$selected" "$logdir"
}
((list)) || printf '%s\n' "$runtime" >"$logdir/tool-versions.log"
trap summary EXIT
matches() {
  local file="$1" input
  for input in $2; do case "$file" in "$input"|"$input"/*) return 0 ;; esac; done
  return 1
}
fingerprint() {
  local inputs="$1" key cache p
  key=$(printf '%s' "$inputs" | sha | cut -c1-16); cache="$logdir/.files-$key"
  if [ ! -f "$cache" ]; then
    for p in $inputs; do
      if [ -d "$p" ]; then find "$p" -type f -not -name '*.pyc' -not -path '*/__pycache__/*' -print0
      elif [ -f "$p" ]; then printf '%s\0' "$p"; fi
    done | LC_ALL=C sort -z | xargs -0 "${sha_cmd[@]}" >"$cache"
  fi
  { printf '%s\n' "$runtime" "$*"; cat "$cache"; } | sha | cut -c1-24
}
step() {
  local name="$1" inputs="$2 $common"; shift 2
  all_inputs="$all_inputs $inputs"
  ((planning)) && return 0
  local file hit=0 dep slug log stamp fp="" rc start=$SECONDS
  if ((changed && !fallback)); then
    for file in "${changed_files[@]}"; do matches "$file" "$inputs" && hit=1; done
    ((hit)) || return 0
  fi
  selected=$((selected+1))
  if ((list)); then printf '%s <- %s\n' "$name" "$inputs"; return 0; fi
  for dep in ${REQUIRE:-$1}; do
    if ! command -v "$dep" >/dev/null 2>&1; then
      missing=$((missing+1)); echo "unavailable: $name requires $dep" >&2
      if [ -n "${CI:-}" ]; then status=1; ((keep)) || exit 1; fi
      return 0
    fi
  done
  slug=$(printf '%s' "$name" | tr -cs 'A-Za-z0-9\n' '-'); log="$logdir/$slug.log"; stamp="$stampdir/$slug"
  if [ "${NO_CACHE:-0}" = 0 ]; then
    fp=$(fingerprint "$inputs" "$@")
    if ((!force)) && [ -f "$stamp" ] && [ "$(cat "$stamp")" = "$fp" ]; then
      cached=$((cached+1))
      if [ -f "$stamp.log" ]; then cp "$stamp.log" "$log"; warned=$((warned+$(grep -c '^WARN' "$log"))); fi
      return 0
    fi
  fi
  if ((verbose)); then echo "== $name"; "$@" 2>&1 | tee "$log"; rc=${PIPESTATUS[0]}
  else "$@" >"$log" 2>&1; rc=$?; fi
  if [ -n "${SKIP_RC:-}" ] && [ "$rc" -eq "$SKIP_RC" ]; then
    missing=$((missing+1)); echo "unavailable: $name (${SKIP_WHY:-prerequisite unavailable}); log: $log" >&2
    if [ -n "${CI:-}" ]; then status=1; ((keep)) || exit 1; fi
    return 0
  fi
  warned=$((warned+$(grep -c '^WARN' "$log")))
  if [ "$rc" -eq 0 ]; then passed=$((passed+1))
    if [ -n "$fp" ]; then cp "$log" "$stamp.log"; printf '%s' "$fp" >"$stamp"; fi
  else
    rm -f "$stamp"; status=1
    printf 'FAIL %s (exit %s, %ss); log: %s\nRepeat: ' "$name" "$rc" "$((SECONDS-start))" "$log" >&2
    [ "$1" = uv ] || printf 'uv run --locked --only-group checks ' >&2
    printf '%q ' "$@" >&2; echo >&2
    ((verbose)) || awk '!seen[$0]++' "$log" | tail -20 >&2
    ((keep)) || exit "$rc"
  fi
}
checks() {
  local test_verbose=$verbose; [ -z "${CI:-}" ] || test_verbose=1
  local voice_inputs='dependencies.lock.panel10 managed_components/espressif__cjson managed_components/espressif__esp-sr/include/esp32p4 managed_components/espressif__esp-sr/model/multinet_model/mn7_cn'
  if in_group web; then
    REQUIRE=node step 'editor JavaScript syntax' 'components/webui/www/js' bash -c 'for f in components/webui/www/js/*.js; do node --check "$f" || exit 1; done'
    verbose=$test_verbose REQUIRE=node step 'editor unit tests' 'components/webui tests/webui tests/knx/knxConfig.json tests/knx/sensor-layout.json main tools/editor_local CMakeLists.txt docs/widgets' bash -c 'node --test ${CI:+--test-reporter=tap} tests/webui/*.test.mjs'
    local panel_inputs='CMakeLists.txt config/sdkconfig.defaults.panel86.v1 config/sdkconfig.defaults.panel86.v3 main/Kconfig.projbuild main/app_main.c main/app_config.h main/device_capabilities.h main/CMakeLists.txt main/net main/settings main/api main/util main/layout main/i18n main/xiaozhi main/drivers/audio_out.c main/drivers/audio_out.h main/drivers/touch_init_panel10.c main/drivers/touch_track.c main/drivers/touch_track.h main/ha/ha_alarm_panel_client.c main/ha/ha_alarm_panel_client.h main/ha/ha_request_epoch.h'
    local ui_inputs='main/ui/ui_boot_splash.c main/ui/ui_widget_factory.c main/ui/theme/theme_palette.c main/ui/assets main/ui/fonts main/ui/font_data.c main/ui/font_data.h docs/img/brand/BETTA-OS.jpg'
    local native_tests='tests/host/stubs tests/host/storage_stubs tests/host/duplex_stubs tests/host/xiaozhi_api_stubs tests/host/panel10_touch tests/host/c6_image_stubs tests/knx/stubs/network tests/host/test_panel86_ota.c tests/host/test_panel86_provisioning.c tests/host/test_panel86_lcd_probe.c tests/host/test_panel86_lcd_transport.c tests/host/test_panel86_jd9365da.c tests/host/test_panel86_lcd_selection.c tests/host/test_boot_network_status.c tests/host/test_panel86_audio.c tests/host/test_xiaozhi_connection.c tests/host/test_xiaozhi_dialog_policy.c tests/host/test_xiaozhi_tx.c tests/host/test_device_identity_mac.c tests/host/test_ipv4_client.c tests/host/test_time_sync.c tests/host/test_panel86_sntp.c tests/host/test_panel86_sdio.c tests/host/test_mdns_conflict.c tests/host/test_network_trial.c tests/host/test_screenshot_jpeg_join.c tests/host/test_websocket_transport.c tests/host/test_cjk_font_data.c'
    local deps="third_party/waveshare__esp32_p4_wifi6_touch_lcd_4b third_party/waveshare__esp32_p4_wifi6_touch_lcd_x/esp32_p4_wifi6_touch_lcd_x.c managed_components/espressif__esp_websocket_client/esp_websocket_client.c managed_components/espressif__esp_lvgl_adapter/src/adapter/esp_lv_adapter.c managed_components/espressif__esp_lvgl_adapter/src/input/esp_lv_adapter_input_touch.c managed_components/espressif__zlib/zlib build/ci-idf $voice_inputs"
    local lock_inputs='CMakePresets.json main/idf_component.panel4.yml main/idf_component.panel86.yml main/idf_component.panel10.yml main/idf_component.paneljc.yml main/idf_component.tab5.yml main/idf_component.panels3.yml dependencies.lock dependencies.lock.panel86 dependencies.lock.paneljc dependencies.lock.tab5 dependencies.lock.panels3'
    verbose=$test_verbose step 'tooling tests' "tools scripts .github/workflows/build.yml .github/workflows/check.yml $lock_inputs tests/tools tests/network_dvt tests/webui/knx.test.mjs tests/webui/knx_widget_picker.test.mjs tests/webui/load_editor.mjs tests/knx/knxConfig.json components/webui tests/simulator config/sdkconfig.defaults.panels3 config/partitions.csv config/partitions.paneljc.csv config/partitions.panels3.csv config/partitions.tab5.csv $panel_inputs $ui_inputs $native_tests $deps" python3 -m unittest discover -s tests/tools -p 'test_*.py' -v
    SKIP_RC=2 SKIP_WHY='fontTools not installed' step 'font subsets' 'tools/generate_widget_fonts.py main/i18n main/ui/fonts components/webui/www/styles.css' python3 tools/generate_widget_fonts.py --check
    step 'translation catalog assets' 'tools/generate_i18n.py main/i18n components/webui/i18n components/webui/www/js' python3 tools/generate_i18n.py --check
    step 'time zone catalog' 'tools/generate_timezones.py tools/update_timezone_dates.mjs main/net/tzdb main/settings components/webui/www/js/timezones.js' python3 tools/generate_timezones.py --check
    verbose=$test_verbose step 'source file sizes' 'main components/webui tools scripts tests/host tests/webui tests/tools' python3 tools/check_source_sizes.py
    step 'simulator layout fields' 'main tests/simulator tools/check_simulator_fields.py' python3 tools/check_simulator_fields.py
    step 'test page cases' 'main/layout tools tests/simulator' python3 tools/test_layouts.py check
    verbose=$test_verbose step 'gallery freshness' "$sim_inputs docs/img/gallery tools/gallery_freshness.py" python3 tools/gallery_freshness.py
  fi
  if in_group web || in_group docs; then
    step 'HTML and translation tables' 'components/webui main tools scripts docs README.md AGENTS.md CLAUDE.md .github/workflows' python3 tools/check_web.py
    verbose=$test_verbose step 'documentation page sizes' 'docs tools/check_source_sizes.py' python3 tools/check_source_sizes.py --docs
  fi
  if ((!quick)); then
    if { [ -z "$group" ] && ((changed)); } || [ "$group" = docs ]; then
      NO_CACHE=1 step 'documentation build' 'docs zensical.toml README.md' uv run --locked --only-group docs zensical build --clean --strict
    fi
    local variant s steps='0' controls_inputs="$sim_inputs tests/knx/sensor-layout.json" gate=tools/check_ctest.py
    ((full)) && steps='0 1 2'
    if in_group sim-panels3; then
      local dir=build/simulator/panels3 testcase
      REQUIRE='cmake ctest sdl2-config' step 'Guition simulator build' "$controls_inputs" bash -ec '
        cmake -S tests/simulator -B "$1" -DSIM_VARIANT=panels3 -DCMAKE_BUILD_TYPE=Debug
        cmake --build "$1" --parallel --target betta-widget-sim betta-remote-test betta-splash-test betta-clock-test' _ "$dir"
      for testcase in knx-layout-and-controls energy-480x480 ota-progress-layout boot-splash-deferred-hide wifi-csi-display-wake \
          screen-settings-events-and-layout screen-settings-fixed-clock-events-and-layout remote-480x480-{0..2}-{0..3} \
          license-warning-lifecycle-and-layout weather-legacy-layout-compat alert-center-events-and-layout page-transition-lifecycle popup-transition-lifecycle; do
        verbose=$test_verbose REQUIRE='cmake ctest python3 sdl2-config' step "Guition CTest $testcase" "$controls_inputs $gate" python3 "$gate" "$dir" "$testcase"
      done
    fi
    for variant in panel4 paneljc tab5; do
      in_group "sim-$variant" || continue
      verbose=$test_verbose REQUIRE='cmake sdl2-config' step "simulator regressions $variant" "$controls_inputs tests/host/screenshot_stubs" bash -c '
        for r in controls wallbox bambu history energy fonts notification price parqet screen-settings transitions popups alerts; do
          args=()
          if [ "$r" = screen-settings ] || [ "$r" = transitions ]; then args=(--fixture tests/simulator/screen_settings.json); fi
          scripts/simulator.sh "$0" --regression "$r" "${args[@]}" || exit 1
        done' "$variant"
      verbose=$test_verbose REQUIRE='ctest python3' step "simulator CTest $variant" "$sim_inputs tests/host/screenshot_stubs $gate" python3 "$gate" "build/simulator/$variant"
      for s in $steps; do
        REQUIRE='cmake sdl2-config' step "widget layout $variant step $s" "$sim_inputs" python3 tools/check_widget_layout.py --variant "$variant" --text-step "$s"
      done
    done
    if in_group host; then
      verbose=$test_verbose REQUIRE='cmake ctest python3 node' step 'KNX host CTest' \
        "tests/knx tests/host/stubs tests/webui components/webui main dependencies.lock tools/generate_component_versions.py tools/test_knx_host.py $gate managed_components/esp_knx_ip managed_components/espressif__cjson" python3 tools/test_knx_host.py
      for variant in panel4 paneljc; do
        verbose=$test_verbose REQUIRE=cc step "host tests $variant" "main components/webui/webui_assets.h components/esp_cam_sensor/sensors/ov5647/private_include tests/host tests/simulator/stubs tests/simulator/generate_panel10_lock_fixture.py tools/apply_component_patches.py tools/wifi_csi_c6/main/csi_filter.h tools/test_host.sh tools/test_voice_host.sh tools/prepare_custom_wake_model.py tools/pack_i18n.py $voice_inputs managed_components/espressif__zlib/zlib managed_components/espressif__esp_codec_dev/include managed_components/espressif__esp_codec_dev/interface managed_components/espressif__esp-sr/src/include" env VARIANT="$variant" tools/test_host.sh
      done
    fi
  fi
  if ((build)) && [ -z "$group" ]; then
    local variant
    for variant in panel4 panel86-v1 panel86-v3 panel10 paneljc paneljc-v2 tab5; do
      REQUIRE=idf.py NO_CACHE=1 step "build $variant" 'main components config third_party CMakeLists.txt dependencies.lock dependencies.lock.panel86 dependencies.lock.panel10 dependencies.lock.paneljc dependencies.lock.tab5 scripts/build.sh tools/apply_component_patches.py tools/patch_panel86_st7703.py' bash -ec 'scripts/build.sh "$0" build; case "$0" in panel4|panel86-v[13]|panel10) want=32MB;; *) want=16MB;; esac; head -1 "build/$0/flash_args" | grep -q -- "--flash-size $want"' "$variant"
    done
  fi
}
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-dummy}" SDL_RENDER_DRIVER="${SDL_RENDER_DRIVER:-software}"
sim_inputs='main tests/simulator scripts/simulator.sh tools/check_widget_layout.py tools/check_readability.py tools/ui_styles.py tools/generate_simulator_gallery.py tools/gallery_content.py tools/generate_otto_assets.py tools/pack_lvgl_images.py tools/prepare_reply_font.py tools/widget_cases.py tools/widget_catalog.json tools/test_layout_entities_demo.json tools/apply_component_patches.py tools/patch_websocket_transport.py'
changed_files=()
# Register inputs first without executing checks; reuse these exact lists for selection.
checks
planning=0
if ((changed)); then
  git diff --name-only --no-renames -z HEAD >"$logdir/changed-files" || exit 2
  git ls-files --others --exclude-standard -z >>"$logdir/changed-files" || exit 2
  while IFS= read -r -d '' file; do
    changed_files+=("$file")
    if ! matches "$file" "$all_inputs"; then fallback=1; force=1; fi
  done <"$logdir/changed-files"
fi
checks
exit "$status"
