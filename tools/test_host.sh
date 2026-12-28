#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
#
# Host tests (tests/host): pure logic compiled with the system C compiler, no device, no ESP-IDF run.
# VARIANT selects the panel geometry. Uses a local cJSON source if fetched; otherwise the system
# libcjson development package (used in CI). No ESP-IDF build or generated sdkconfig is required.
set -eu
cd "$(dirname "$0")/.."
variant="${VARIANT:-panel4}"
cjson="managed_components/espressif__cjson/cJSON"
panels3_flags=(-DCONFIG_IDF_TARGET_ESP32S3=1 -DCONFIG_APP_PANEL_VARIANT_S3_480=1
               -DCONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=1 -DCONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE=4096)
panel86_flags=(-DCONFIG_IDF_TARGET_ESP32P4=1 -DCONFIG_APP_PANEL_VARIANT_4INCH_720=1 -DCONFIG_APP_PANEL_86_ETH_2RO=1 -DCONFIG_APP_ETHERNET_IP101=1)
case "$variant" in
  panels3-ws4) variant_flags=("${panels3_flags[@]}" -DCONFIG_APP_PANEL_S3_WS4=1) ;;
  panels3) variant_flags=("${panels3_flags[@]}") ;;
  panel4) variant_flags=(-DCONFIG_IDF_TARGET_ESP32P4=1 -DCONFIG_APP_PANEL_VARIANT_4INCH_720=1) ;;
  panel86-v1|panel86-v3)
    variant_flags=("${panel86_flags[@]}")
    if [[ "$variant" == panel86-v1 ]]; then variant_flags+=(-DCONFIG_ESP32P4_SELECTS_REV_LESS_V3=1); fi ;;
  tab5) variant_flags=(-DCONFIG_IDF_TARGET_ESP32P4=1 -DCONFIG_APP_PANEL_VARIANT_TAB5_1280=1) ;;
  panel10) variant_flags=(-DCONFIG_IDF_TARGET_ESP32P4=1 -DCONFIG_APP_PANEL_VARIANT_10INCH_1280=1) ;;
  paneljc) variant_flags=(-DCONFIG_IDF_TARGET_ESP32P4=1 -DCONFIG_APP_PANEL_VARIANT_10INCH_JC=1 -DCONFIG_APP_PANELJC_PANEL_V2=0) ;;
  paneljc-v2) variant_flags=(-DCONFIG_IDF_TARGET_ESP32P4=1 -DCONFIG_APP_PANEL_VARIANT_10INCH_JC=1 -DCONFIG_APP_PANELJC_PANEL_V2=1) ;;
  *) echo "unknown host-test variant: $variant"; exit 2 ;;
esac

cjson_sources=()

# Firmware jobs replay their actual C6 archive with the same zlib as the board.
if (( $# )) && [[ $# != 3 || $1 != --c6-only ]]; then
  echo 'usage: tools/test_host.sh [--c6-only ARCHIVE ORIGINAL]' >&2
  exit 2
fi
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
zlib_dir="managed_components/espressif__zlib/zlib"
zlib_sources=(); zlib_flags=(); zlib_libs=()
if [ -f "$zlib_dir/inflate.c" ]; then
  zlib_flags=(-I "$zlib_dir")
  for source in adler32 crc32 compress deflate trees uncompr inflate inffast inftrees zutil; do
    zlib_sources+=("$zlib_dir/$source.c")
  done
elif (( $# )); then
  echo 'C6 firmware check requires the managed zlib sources from the build' >&2; exit 2
elif command -v pkg-config >/dev/null 2>&1 && pkg-config --exists zlib; then
  read -r -a zlib_flags <<< "$(pkg-config --cflags zlib)" || true
  read -r -a zlib_libs <<< "$(pkg-config --libs zlib)"
else
  echo 'zlib development files or the fetched zlib component are required' >&2; exit 2
fi
c6_args=("${@:2}")
run_c6_test() {
  local test=$1
  shift
  cc -std=c11 -Wall -Wextra -Werror "$@" -I "$out" -I main -I tests/host/c6_image_stubs -I tests/host/stubs \
    "${zlib_flags[@]}" "tests/host/$test.c" main/net/c6_image.c main/util/sha256_soft.c \
    "${zlib_sources[@]}" "${zlib_libs[@]}" -o "$out/$test"
  "$out/$test" "${c6_args[@]}"
}
run_c6_test test_c6_image
python3 tests/host/extract_c6_update.py > "$out/c6_update.inc"
run_c6_test test_c6_update
run_c6_test test_c6_update -DCONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS=1 -I tests/host/c6_image_stubs/diag
if (( $# )); then exit 0; fi

# Replay synthetic channel profiles without a radio or FreeRTOS.
csi_test="${TMPDIR:-/tmp}/betta-test-wifi-csi-$$"
cc -std=c11 -Wall -Wextra -Werror -I main tests/host/test_wifi_csi.c main/net/wifi_csi_detector.c -lm -o "$csi_test"
"$csi_test"
rm -f "$csi_test"

# Ambient sensing decisions and the OV5647 register readback need no device.
ambient_test="${TMPDIR:-/tmp}/betta-test-ambient-$$"
cc -std=c11 -Wall -Wextra -Werror -I main \
  -I components/esp_cam_sensor/sensors/ov5647/private_include \
  tests/host/test_ambient_camera.c main/drivers/ambient_camera_policy.c -lm -o "$ambient_test"
"$ambient_test"
rm -f "$ambient_test"
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host -I tests/host/stubs \
  -DCONFIG_APP_FEATURE_AMBIENT_CAMERA=1 -DCONFIG_APP_PANEL_VARIANT_10INCH_1280=1 -DAMBIENT_CAMERA_TEST \
  tests/host/test_ambient_camera_runtime.c main/drivers/ambient_camera_policy.c main/camera/camera_motion.c -lm -o "$ambient_test"
"$ambient_test"
rm -f "$ambient_test"
cjson_flags=()
cjson_libs=()
if [ -f "$cjson/cJSON.c" ]; then
  cjson_sources=("$cjson/cJSON.c")
  cjson_flags=(-I "$cjson")
elif command -v pkg-config >/dev/null 2>&1 && pkg-config --exists libcjson; then
  read -r -a cjson_flags <<< "$(pkg-config --cflags libcjson)"
  read -r -a cjson_libs <<< "$(pkg-config --libs libcjson)"
else
  echo "need managed_components/espressif__cjson or the system libcjson development package"
  exit 2
fi
cc -std=gnu11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_layout_capacity.c main/ui/nav_layout.c main/ui/display_geometry.c \
  main/layout/layout_validate.c main/layout/layout_orientation.c main/layout/widget_types.c \
  main/layout/alarm_panel_config.c main/layout/room_air_slots.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c \
  main/util/entity_id.c main/util/room_extra.c main/util/chime_synth.c main/ha/ha_alarm_state.c main/ha/ha_sensor_value.c \
  main/ui/widgets/room_air_model.c main/ha/ha_timestamp_format.c \
  main/util/panel_date.c main/ha/ha_datetime_value.c main/util/iso_time.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_layout_capacity"
"$out/test_layout_capacity"
cc -std=c11 -Wall -Wextra -Werror -I main "${cjson_flags[@]}" \
  tests/host/test_camera_config.c main/camera/camera_config.c main/camera/camera_motion.c main/camera/camera_image.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_camera_config"
"$out/test_camera_config"
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host -I tests/host/stubs -I tests/host/screenshot_stubs \
  "${panels3_flags[@]}" -DSOC_WIFI_SUPPORTED=1 -DCONFIG_ESP_WIFI_CSI_ENABLED=1 -DWIFI_CSI_TEST "${cjson_flags[@]}" \
  tests/host/test_wifi_csi_runtime.c main/net/wifi_csi_detector.c "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_wifi_csi_runtime"
"$out/test_wifi_csi_runtime"
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host -I tests/host/stubs -I tests/host/screenshot_stubs \
  "${panels3_flags[@]}" -DSOC_WIFI_SUPPORTED=1 -DCONFIG_ESP_WIFI_CSI_ENABLED=1 -DWIFI_CSI_TEST \
  tests/host/test_wifi_csi_probe.c -o "$out/test_wifi_csi_probe"
"$out/test_wifi_csi_probe"

cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host/stubs -DWIFI_CSI_PEER_TEST \
  -DCONFIG_ESP_HOSTED_HOST_FEAT_PEER_DATA=1 -DCONFIG_APP_PANEL_VARIANT_4INCH_720=1 \
  tests/host/test_wifi_csi_peer.c -o "$out/test_wifi_csi_peer"
"$out/test_wifi_csi_peer"
cc -std=c11 -Wall -Wextra -Werror -I main tests/host/test_wifi_csi_watchdog.c -o "$out/test_wifi_csi_watchdog"
"$out/test_wifi_csi_watchdog"
# Compile the real conditional and callbacks without pulling in the IDF-only watchdog task.
sed -n '/^static volatile int s_ping_result/,/^#endif/p' main/util/net_watchdog_esp.c > "$out/gateway_watchdog.inc"
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host/stubs -I tests/host/screenshot_stubs -I "$out" \
  "${panel86_flags[@]}" -DCONFIG_ESP_HOSTED=1 -DCONFIG_ESP_WIFI_REMOTE_ENABLED=1 \
  -DCONFIG_ESP_WIFI_REMOTE_LIBRARY_HOSTED=1 tests/host/test_gateway_watchdog.c -o "$out/test_gateway_watchdog"
"$out/test_gateway_watchdog"

check_device_capabilities() {
  cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host/stubs -I tests/host/screenshot_stubs "$@" "${cjson_flags[@]}" \
    tests/host/test_device_capabilities.c main/device_capabilities.c "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_device_capabilities"
  "$out/test_device_capabilities"
}
check_device_capabilities "${variant_flags[@]}"
if [[ "$variant" == panel4 ]]; then
  check_device_capabilities "${panels3_flags[@]}" -DSOC_WIFI_SUPPORTED=1 -DCONFIG_ESP_WIFI_CSI_ENABLED=1 -DEXPECT_WIFI_CSI
  check_device_capabilities "${panel86_flags[@]}" -DCONFIG_ESP_HOSTED=1 \
    -DCONFIG_ESP_WIFI_REMOTE_ENABLED=1 -DCONFIG_ESP_WIFI_REMOTE_LIBRARY_HOSTED=1 \
    -DCONFIG_ESP_HOSTED_HOST_FEAT_PEER_DATA=1 -DEXPECT_WIFI_CSI
  echo "Panel86 ETH-2RO capabilities with Ethernet and hosted Wi-Fi"
  check_device_capabilities "${panel86_flags[@]}" -DCONFIG_ESP_HOSTED=1 \
    -DCONFIG_ESP_WIFI_REMOTE_ENABLED=1 -DCONFIG_ESP_WIFI_REMOTE_LIBRARY_HOSTED=1
fi
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host/camera_stubs "${cjson_flags[@]}" \
  tests/host/test_camera_store_capabilities.c main/camera/camera_config.c "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_camera_store_capabilities"
"$out/test_camera_store_capabilities"
cc -std=gnu11 -Wall -Wextra -Werror -I main tests/host/test_http_socket_budget.c -o "$out/test_http_socket_budget"
"$out/test_http_socket_budget"
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host/mdns_stubs -I tests/host/stubs -I tests/host/storage_stubs "${variant_flags[@]}" \
  tests/host/test_mdns_manager.c main/net/mdns_manager.c -o "$out/test_mdns_manager"
"$out/test_mdns_manager"
cc -std=gnu11 -Wall -Wextra -Werror -I main -I tests/host/remote_display_stubs -I tests/host/auth_stubs -I tests/host/storage_stubs \
  tests/host/test_remote_display_send.c main/api/remote_display_send.c -o "$out/test_remote_display_send"
"$out/test_remote_display_send"
cc -std=gnu11 -Wall -Wextra -Werror -DXIAOZHI_FONT_TEST -I main tests/host/test_xiaozhi_font_store.c \
  main/xiaozhi/xiaozhi_font_store.c main/util/sha256_soft.c -o "$out/test_xiaozhi_font_store"
"$out/test_xiaozhi_font_store" "$out/font-resource.ttf"
cc -std=gnu11 -Wall -Wextra -Werror -DXIAOZHI_CUSTOM_MODEL_TEST -I main tests/host/test_xiaozhi_custom_model.c \
  main/xiaozhi/xiaozhi_custom_model_store.c main/util/sha256_soft.c -o "$out/test_xiaozhi_custom_model"
"$out/test_xiaozhi_custom_model" "$out/custom-wake-resource.bin"
cc -std=c11 -Wall -Wextra -Werror -I main tests/host/test_xiaozhi_session.c \
  -o "$out/test_xiaozhi_session"
"$out/test_xiaozhi_session"
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host/duplex_stubs \
  tests/host/test_xiaozhi_activity.c main/xiaozhi/xiaozhi_activity.c main/xiaozhi/xiaozhi_farewell.c \
  -o "$out/test_xiaozhi_activity"
"$out/test_xiaozhi_activity"
cc -std=c11 -Wall -Wextra -Werror -I main/xiaozhi -I tests/host/duplex_stubs \
  tests/host/test_xiaozhi_spectrum.c main/xiaozhi/xiaozhi_spectrum_dsp.c -lm \
  -o "$out/test_xiaozhi_spectrum"
"$out/test_xiaozhi_spectrum"
cc -std=c11 -Wall -Wextra -Werror -I main tests/host/test_xiaozhi_text.c -o "$out/test_xiaozhi_text"
"$out/test_xiaozhi_text"
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/simulator/stubs \
  -DCONFIG_APP_PANEL_VARIANT_10INCH_1280=1 -DCONFIG_IDF_TARGET_ESP32P4=1 \
  tests/host/test_panel10_audio_owner.c main/drivers/audio_out.c -o "$out/test_panel10_audio_owner"
"$out/test_panel10_audio_owner"
cc -std=c11 -Wall -Wextra -Werror -Wno-sign-compare -I tests/host/xiaozhi_api_stubs -I tests/host/stubs \
  -I main "${cjson_flags[@]}" tests/host/test_xiaozhi_api.c main/xiaozhi/xiaozhi_api.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_xiaozhi_api"
"$out/test_xiaozhi_api"
cc -std=c11 -Wall -Wextra -Werror -I tests/host/panel86_stubs -I tests/host/xiaozhi_api_stubs -I tests/host/stubs \
  -I main "${cjson_flags[@]}" tests/host/test_panel86_io.c main/drivers/panel86_io.c main/api/api_panel86_io.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_panel86_io"
"$out/test_panel86_io"
bash tools/test_voice_host.sh --if-available
cc -std=c11 -Wall -Wextra -Werror -I main \
  -I components/esp_cam_sensor/sensors/ov5647/private_include \
  tests/host/test_ov5647_meter.c -o "$out/test_ov5647_meter"
"$out/test_ov5647_meter"

cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Dtime=host_test_time -g \
  -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  main/util/ota_capabilities.c \
  main/settings/network_settings.c \
  tests/host/test_main.c tests/host/test_layout_validation.c tests/host/test_ha_attributes.c \
  tests/host/test_ha_entities.c tests/host/test_ha_history.c tests/host/test_presentation.c \
  tests/host/test_updates.c tests/host/test_watchdogs.c tests/host/test_settings.c \
  tests/host/test_energy_timeline_colors.c tests/host/test_sensor_value.c tests/host/test_quote.c \
  main/ha/ha_quote.c main/ui/theme/matte_title.c main/ui/theme/ui_style_registry.c \
  main/settings/brightness_model.c main/settings/settings_restart.c main/settings/settings_validate.c \
  main/layout/layout_validate.c main/layout/alarm_panel_config.c main/layout/room_air_slots.c \
  main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c \
  main/layout/layout_orientation.c main/layout/widget_types.c main/util/atomic_file.c \
  tests/host/flash_gate_stub.c main/util/cover_scale.c main/drivers/display_policy.c \
  main/util/json_util.c main/util/cover_guard.c main/util/boot_guard.c main/util/entity_id.c \
  main/util/distance_units.c main/util/iso_time.c main/util/room_extra.c main/util/ota_health.c \
  main/util/auto_update.c main/util/sha256_soft.c main/util/auto_update_state.c \
  main/util/user_activity.c main/ui/nav_layout.c main/util/reboot_log.c main/util/net_watchdog.c \
  main/util/ui_watchdog.c main/util/ota_chip_rev.c main/util/history_feed_policy.c \
  main/util/chart_scale.c main/ha/energy_timeline_model.c main/util/url_decode.c \
  main/util/notification_parse.c main/ui/notification_text.c main/util/chime_synth.c \
  main/ha/ha_attrs_compact.c main/ha/ha_attr_serialize.c main/ha/ha_price_series.c \
  main/ha/ha_history_stats.c main/ha/ha_layout_entities.c main/ha/ha_display_precision.c \
  main/ha/ha_discovery_domains.c main/ha/ha_registry_discovery.c main/ha/ha_auth_state.c \
  main/ha/ha_select_options.c main/ha/ha_control_options.c main/util/panel_date.c \
  main/ha/ha_datetime_value.c main/ha/ha_timestamp_format.c main/ha/ha_sensor_value.c \
  main/ha/ha_history_reduce.c main/ha/ha_lock_state.c main/ha/ha_alarm_state.c \
  main/ha/ha_room_registry.c main/ui/widgets/weather_value_parse.c \
  main/ui/widgets/weather_condition_icon.c main/net/wifi_signal_level.c main/net/setup_passphrase.c \
  main/net/update_check_parse.c "${cjson_sources[@]}" \
  "${cjson_libs[@]}" -lm -o "$out/test_host"

# Navigation bar: the shown tab of a compact bar keeps its title.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main tests/host/test_nav_layout.c main/ui/nav_layout.c -o "$out/test_nav_layout"
"$out/test_nav_layout"

# Theme contrast: text roles and state colours as text, per built-in theme (palette sources, no LVGL).
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/simulator/stubs -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_theme_contrast.c main/ui/theme/color_contrast.c main/ui/theme/theme_palette.c main/ui/theme/theme_store.c \
  main/util/atomic_file.c tests/host/flash_gate_stub.c "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_theme_contrast"
"$out/test_theme_contrast"

# Room air: pure evaluation and every named subscription, without HA or LVGL.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_room_air.c main/ui/widgets/room_air_model.c main/layout/room_air_slots.c \
  main/ha/ha_layout_entities.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_room_air"
"$out/test_room_air"

# Entity picker discovery: bounded production queries and capability metadata.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_entity_search.c main/ha/ha_entity_source.c main/ha/ha_discovery_domains.c main/ha/ha_registry_discovery.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_entity_search"
"$out/test_entity_search"

# HA worker and JSON sender with a deterministic clock and a fake WebSocket.
python3 tests/host/generate_ha_request_fixture.py "$out/ha_request_fixture.h"
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I "$out" -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_ha_requests.c main/ha/ha_requests.c main/ha/ha_service_request.c main/ha/ha_energy_prefs.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" \
  -pthread -lm -o "$out/test_ha_requests"
"$out/test_ha_requests"

# Keep the constrained profile covered by the ordinary P4 host/CI runs too.
discovery_variants=("$variant")
if [[ "$variant" != panels3* ]]; then discovery_variants+=(panels3); fi
for discovery_variant in "${discovery_variants[@]}"; do
  discovery_flags=("${variant_flags[@]}")
  if [ "$discovery_variant" = panels3 ]; then
    discovery_flags=("${panels3_flags[@]}")
  fi
  cc -std=gnu11 -Wall -Wextra -Werror -I main -I tests/host/stubs "${discovery_flags[@]}" \
    tests/host/test_discovery_policy.c main/ha/ha_discovery_policy.c -o "$out/test_discovery_policy"
  "$out/test_discovery_policy"
  cc -std=gnu11 -Wall -Wextra -Werror -DCONFIG_MBEDTLS_CERTIFICATE_BUNDLE=1 \
    -I tests/host/discovery_stubs -I main -I tests/host/stubs "${discovery_flags[@]}" \
    tests/host/test_ha_http_session.c main/ha/ha_http_session.c main/ha/ha_discovery_policy.c -o "$out/test_ha_http_session"
  "$out/test_ha_http_session"
  cc -std=gnu11 -Wall -Wextra -Werror -DESP_PLATFORM -I tests/host/discovery_stubs -I main -I tests/host/stubs \
    "${discovery_flags[@]}" "${cjson_flags[@]}" tests/host/test_discovery_request.c main/ha/ha_discovery_request.c \
    main/ha/ha_entity_source.c main/ha/ha_discovery_domains.c main/ha/ha_registry_discovery.c "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_discovery_request"
  "$out/test_discovery_request"
  cc -std=gnu11 -Wall -Wextra -Werror -I tests/host/discovery_stubs -I main -I tests/host/stubs \
    "${discovery_flags[@]}" "${cjson_flags[@]}" tests/host/test_discovery_api.c main/api/api_entities.c \
    main/ha/ha_discovery_policy.c main/util/url_decode.c "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_discovery_api"
  "$out/test_discovery_api"
done

# Shared display-name cache: use the simulator's allocation/lock adapters.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/simulator/stubs "${variant_flags[@]}" \
  tests/host/test_entity_names.c main/ha/ha_model.c -o "$out/test_entity_names"
"$out/test_entity_names"
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/simulator/stubs "${variant_flags[@]}" \
  tests/host/test_model_changes.c -o "$out/test_model_changes"
"$out/test_model_changes"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_display_preview.c main/drivers/display_policy.c main/settings/brightness_model.c \
  -o "$out/test_display_preview"
"$out/test_display_preview"
cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_display_rotation.c main/drivers/display_rotation.c \
  -o "$out/test_display_rotation"
"$out/test_display_rotation"
cc -std=gnu11 -Wall -Wextra -Werror -g -Itests/host/display_present_stubs -Imain \
  tests/host/test_display_present.c main/drivers/display_present.c \
  -o "$out/test_display_present"
"$out/test_display_present"
cc -std=gnu11 -Wall -Wextra -Werror -DBETTA_PANEL10_CAMERA_TRACE=1 -Itests/host/display_present_stubs -Imain \
  tests/host/test_display_present.c main/drivers/display_present.c main/drivers/panel10_camera_trace.c \
  -o "$out/test_panel10_camera_trace"
"$out/test_panel10_camera_trace"
cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_display_timing.c -o "$out/test_display_timing"
"$out/test_display_timing"
cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_wifi_qr.c main/net/wifi_qr.c -o "$out/test_wifi_qr"
"$out/test_wifi_qr"
cc -std=c11 -Wall -Wextra -Werror -I main \
  tests/host/test_setup_portal.c main/net/setup_portal_protocol.c -o "$out/test_setup_portal"
"$out/test_setup_portal"
TZ=Europe/Berlin "$out/test_host"

# C6 diagnostic snapshots: lifecycle/retry policy and versioned incident records, no radio.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main "${cjson_flags[@]}" \
  tests/host/test_c6_memory.c main/net/c6_memory_state.c main/util/reboot_log.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_c6_memory"
"$out/test_c6_memory"

cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-variable -g -I main \
  -I tests/host/storage_stubs -I tests/host/stubs "${cjson_flags[@]}" \
  tests/host/test_c6_memory_store.c main/net/wifi_diag_store.c main/net/c6_memory_state.c main/util/reboot_log.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_c6_memory_store"
"$out/test_c6_memory_store"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  -DCONFIG_IDF_TARGET_ESP32P4=1 "${cjson_flags[@]}" \
  tests/host/test_ha_controls.c main/ha/ha_registry_discovery.c main/ha/ha_control_options.c \
  main/ha/ha_attr_serialize.c main/ha/ha_price_series.c main/ha/ha_history_stats.c main/util/iso_time.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_ha_controls"
"$out/test_ha_controls"

# Exercise S3 identity, memory limits and navigation independently of the host variant.
for compact in panels3 panels3-ws4; do
  s3_flags=("${panels3_flags[@]}")
  if [[ "$compact" == panels3-ws4 ]]; then s3_flags+=(-DCONFIG_APP_PANEL_S3_WS4=1); fi
  cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${s3_flags[@]}" "${cjson_flags[@]}" \
    tests/host/test_panels3.c main/layout/widget_types.c main/ui/nav_layout.c main/ui/text_scale.c main/net/update_check_parse.c \
    "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_panels3"
  "$out/test_panels3"
  cc -std=gnu11 -Wall -Wextra -Werror "${s3_flags[@]}" "${cjson_flags[@]}" -I tests/host/ws4_stubs -I tests/host/storage_stubs \
    -I tests/host/user_auth_stubs -I tests/host/stubs -I main -I components/webui \
    tests/host/test_ws4_assets.c main/net/setup_portal_protocol.c -o "$out/test_ws4_assets"
  "$out/test_ws4_assets"
done
cc -std=c11 -Wall -Wextra -Werror -I main -I tests/host/ws4_stubs -I tests/host/stubs \
  tests/host/test_panels3_ws4.c main/drivers/panels3_ws4.c -o "$out/test_panels3_ws4"
for mode in v1 v23 v4 absent conflict timeout timeout-second timeout-v1 reset-error; do "$out/test_panels3_ws4" "$mode"; done
for profile in panels3 panels3-ws4; do
  setup_flags=("${panels3_flags[@]}" -DCONFIG_ESP_WIFI_CSI_ENABLED=1)
  if [[ "$profile" == panels3-ws4 ]]; then setup_flags+=(-DCONFIG_APP_PANEL_S3_WS4=1); fi
  cc -std=gnu11 -Wall -Wextra -Werror -DESP_PLATFORM "${setup_flags[@]}" \
    -I tests/host/storage_stubs -I main -I tests/host/stubs "${cjson_flags[@]}" \
    tests/host/test_ws4_setup.c main/app_events.c main/util/json_util.c main/util/net_watchdog.c \
    "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_${profile}_setup"
  "$out/test_${profile}_setup"
done
# Electricity price lists: both source shapes, the regular grid, the attribute budget, day statistics and cheap windows.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  -DCONFIG_IDF_TARGET_ESP32P4=1 "${cjson_flags[@]}" \
  tests/host/test_price_series.c main/ha/ha_price_series.c main/ha/ha_history_stats.c main/util/iso_time.c \
  main/ha/ha_attr_serialize.c main/ha/ha_control_options.c main/ha/ha_registry_discovery.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_price_series"
TZ=Europe/Berlin "$out/test_price_series"

# Hourly weather: bounded real forecast samples, exact entity, invalid data and repeated DST hour.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main "${cjson_flags[@]}" \
  tests/host/test_weather_hourly.c main/ha/ha_weather_hourly.c main/util/iso_time.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_weather_hourly"
"$out/test_weather_hourly"

# Stocks & ETFs histories: Easy Stock's reply, periods with their reference, Home Assistant sources, change and reduction.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  -DCONFIG_IDF_TARGET_ESP32P4=1 "${cjson_flags[@]}" \
  tests/host/test_quote_series.c main/ha/ha_quote_series.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_quote_series"
TZ=Europe/Berlin "$out/test_quote_series"

# Touch input: the contact tracker with its counters and the queue that hands every tap to LVGL.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  tests/host/test_touch.c main/drivers/touch_track.c main/drivers/touch_latch.c -o "$out/test_touch"
"$out/test_touch"

# Parqet portfolio sensors: the total value attributes (top holdings, interval), numbers, gain percentage and interval labels.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  -DCONFIG_IDF_TARGET_ESP32P4=1 "${cjson_flags[@]}" \
  tests/host/test_parqet.c main/ha/parqet_portfolio.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_parqet"

# The reply of parqet/get_performance reduced for the portfolio widget: figures, holdings of the interval and the value curve.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  -DCONFIG_IDF_TARGET_ESP32P4=1 "${cjson_flags[@]}" \
  tests/host/test_parqet_perf.c main/ha/parqet_performance.c main/ha/parqet_portfolio.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_parqet_perf"
"$out/test_parqet_perf"
"$out/test_parqet"

# Exercise Tab5 geometry and orientation independently of the default host variant.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  -DCONFIG_IDF_TARGET_ESP32P4=1 -DCONFIG_APP_PANEL_VARIANT_TAB5_1280=1 "${cjson_flags[@]}" \
  tests/host/test_orientation.c main/drivers/orientation_policy.c main/ui/display_geometry.c \
  main/layout/layout_orientation.c main/layout/widget_types.c "${cjson_sources[@]}" \
  "${cjson_libs[@]}" -lm -o "$out/test_orientation"
"$out/test_orientation"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_cover_request_lifetime.c main/ha/cover_request_lifetime.c \
  -o "$out/test_cover_request_lifetime"
"$out/test_cover_request_lifetime"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_cover_auth.c main/util/cover_guard.c main/ha/ha_auth_state.c -o "$out/test_cover_auth"
"$out/test_cover_auth"

cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -g -I main \
  tests/host/test_mjpeg_parser.c main/ha/mjpeg_parser.c -o "$out/test_mjpeg_parser"
"$out/test_mjpeg_parser"

cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -g -I tests/host/camera_stubs -I main \
  tests/host/test_camera_stream.c main/ha/ha_camera_stream.c main/ha/mjpeg_parser.c main/ha/ha_auth_state.c -o "$out/test_camera_stream"
"$out/test_camera_stream"
cc -std=gnu11 -Wall -Wextra -Werror -I tests/host/camera_stubs -I main \
  tests/host/test_camera_source.c main/camera/camera_source_fetch.c -o "$out/test_camera_source"
"$out/test_camera_source"
cc -std=gnu11 -Wall -Wextra -Werror -I tests/host/camera_stubs -I tests/host/stubs -I main \
  -DCONFIG_APP_FEATURE_AMBIENT_CAMERA=1 -DCONFIG_APP_PANEL_VARIANT_10INCH_1280=1 \
  tests/host/test_camera_output.c main/camera/camera_output.c main/camera/camera_image.c -lm -o "$out/test_camera_output"
"$out/test_camera_output"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  "${variant_flags[@]}" "${cjson_flags[@]}" tests/host/test_camera_layout.c \
  main/layout/layout_validate.c main/layout/alarm_panel_config.c main/ha/ha_timestamp_format.c main/ha/ha_sensor_value.c main/util/panel_date.c main/ha/ha_datetime_value.c main/util/iso_time.c main/layout/widget_types.c main/layout/layout_orientation.c \
  main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c \
  main/ha/ha_alarm_state.c main/util/entity_id.c main/util/room_extra.c main/util/chime_synth.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_camera_layout"
"$out/test_camera_layout"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  "${variant_flags[@]}" "${cjson_flags[@]}" tests/host/test_stock_layout.c \
  main/layout/layout_validate.c main/layout/alarm_panel_config.c main/ha/ha_timestamp_format.c main/ha/ha_sensor_value.c main/util/panel_date.c main/ha/ha_datetime_value.c main/util/iso_time.c main/layout/widget_types.c main/layout/layout_orientation.c \
  main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c \
  main/ha/ha_alarm_state.c main/util/entity_id.c main/util/room_extra.c main/util/chime_synth.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_stock_layout"
"$out/test_stock_layout"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs \
  "${variant_flags[@]}" "${cjson_flags[@]}" tests/host/test_price_layout.c \
  main/layout/layout_validate.c main/layout/alarm_panel_config.c main/ha/ha_timestamp_format.c main/ha/ha_sensor_value.c main/util/panel_date.c main/ha/ha_datetime_value.c main/util/iso_time.c main/layout/widget_types.c main/layout/layout_orientation.c \
  main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c main/ha/ha_layout_entities.c \
  main/ha/ha_alarm_state.c main/util/entity_id.c main/util/room_extra.c main/util/chime_synth.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_price_layout"
"$out/test_price_layout"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_text_scale.c main/ui/text_scale.c \
  -o "$out/test_text_scale"
"$out/test_text_scale"

# Alarm panel state: parsing, actions per state and feature set, when a code is required.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main "${cjson_flags[@]}" \
  tests/host/test_alarm_state.c main/ha/ha_alarm_state.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_alarm_state"
"$out/test_alarm_state"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_alarm_panel_config.c main/layout/alarm_panel_config.c main/util/entity_id.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_alarm_panel_config"
"$out/test_alarm_panel_config"

# Recorder refreshes must not reclassify previously imported graph samples as live.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_graph_history_merge.c -lm -o "$out/test_graph_history_merge"
"$out/test_graph_history_merge"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_bambu_printer.c main/ui/widgets/bambu_printer_policy.c main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_bambu_printer"
"$out/test_bambu_printer"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_printer_lookup.c main/ha/ha_printer_lookup.c main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_printer_lookup"
"$out/test_printer_lookup"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_notification_text.c main/ui/notification_text.c \
  -o "$out/test_notification_text"
"$out/test_notification_text"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
  tests/host/test_notification_markup.c main/ui/notification_markup.c main/ui/notification_text.c \
  -o "$out/test_notification_markup"
"$out/test_notification_markup"

# Built-in DE/EN translations: strict JSON, one "lvgl" root, equal keys, working ui_i18n_get() lookup.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_i18n_builtin.c main/settings/i18n_store.c main/ui/ui_i18n.c main/util/atomic_file.c tests/host/flash_gate_stub.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_i18n_builtin"
"$out/test_i18n_builtin"

# Panel10 packed catalogs: the same seven-language lifecycle, exact trees and allocation/corruption failures.
python3 tools/pack_i18n.py --output "$out/i18n_packed_catalogs.h"
for test in test_i18n_builtin test_i18n_packed; do
  i18n_ui_source=(main/ui/ui_i18n.c)
  if [ "$test" = test_i18n_packed ]; then i18n_ui_source=(); fi
  cc -std=gnu11 -Wall -Wextra -Werror -g -DAPP_I18N_COMPRESSED=1 -I "$out" -I main \
    -I tests/host/c6_image_stubs -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" "${zlib_flags[@]}" \
    "tests/host/$test.c" tests/host/i18n_packed_alloc.c main/settings/i18n_packed.c \
    main/settings/i18n_store.c "${i18n_ui_source[@]}" main/util/atomic_file.c tests/host/flash_gate_stub.c \
    "${cjson_sources[@]}" "${cjson_libs[@]}" "${zlib_sources[@]}" "${zlib_libs[@]}" -lm -o "$out/$test-packed"
  "$out/$test-packed"
done

# Energy dashboard preferences: flat grid sources, power-only grid, battery power sensors, two solar sources, legacy flow arrays.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main "${cjson_flags[@]}" \
  tests/host/test_energy_prefs.c main/ha/ha_energy_prefs.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_energy_prefs"
"$out/test_energy_prefs"

# Timeline registration changes while an admitted Recorder request is still waiting.
cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/request_stubs -I tests/host/week_stubs \
  -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_ha_energy_timeline.c main/ha/energy_timeline_model.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_ha_energy_timeline"
"$out/test_ha_energy_timeline"

# Recorder statistics: metadata and hourly reply parsing, eligibility, windows and local-day sums across DST.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main "${cjson_flags[@]}" \
  tests/host/test_history_stats.c main/ha/ha_history_stats.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_history_stats"
"$out/test_history_stats"

# The real 7-day history worker with pthread-backed FreeRTOS stubs and a scriptable WebSocket: busy gate, silence, late
# and failing replies, partial sources, units, queue overflow and no allocation left behind after a thousand requests.
cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -Dtime=history_test_time -g -pthread \
  -DWEEK_REPLY_TIMEOUT_MS=300 -DWEEK_GATE_POLL_MS=10 -DWEEK_CHECK_GATE_WAIT_MS=100 -DWEEK_REQUEST_GATE_WAIT_MS=100 \
  -I tests/host/week_stubs -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_history_week.c main/ha/ha_history_week.c main/ha/ha_history_stats.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_history_week"
TZ=Europe/Berlin "$out/test_history_week"

# Real HTTP workers: bounded gate/slow transfers, auth rejection, cleanup and retry after task creation fails.
for worker in recorder easy; do
  worker_flags=()
  worker_sources=(main/ha/ha_history_reduce.c main/util/iso_time.c)
  if [ "$worker" = easy ]; then worker_flags=(-DTEST_EASY_STOCK=1); worker_sources=(); fi
  cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -g \
    -I tests/host/request_stubs -I tests/host/week_stubs -I main -I tests/host/stubs \
    "${variant_flags[@]}" "${worker_flags[@]}" "${cjson_flags[@]}" \
    tests/host/test_aux_history.c main/util/transfer_deadline.c "${worker_sources[@]}" \
    "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_aux_$worker"
  "$out/test_aux_$worker"
done

# Use the production scheduler, rather than the simulator's immediate Parqet reply stub.
cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -g \
  -I tests/host/request_stubs -I tests/host/week_stubs -I main -I tests/host/stubs \
  "${variant_flags[@]}" "${cjson_flags[@]}" tests/host/test_parqet_request.c main/ha/parqet_performance.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_parqet_request"
"$out/test_parqet_request"

cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -g \
  -I tests/host/request_stubs -I tests/host/week_stubs -I main -I tests/host/stubs \
  "${variant_flags[@]}" "${cjson_flags[@]}" tests/host/test_quote_feed.c main/ha/ha_quote_series.c \
  main/util/history_feed_policy.c "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_quote_feed"
"$out/test_quote_feed"

# The admin password store against a fake NVS with injected faults (finding 16: an unreadable credential closes the panel).
cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/auth_stubs -I main \
  tests/host/test_admin_auth.c -o "$out/test_admin_auth"
"$out/test_admin_auth"

# User account migration, bounded sessions, revocation and the real HTTP guard.
for auth_variant in p4 s3 ws4; do
  auth_flags=()
  if [[ "$auth_variant" != p4 ]]; then auth_flags=(-DCONFIG_APP_PANEL_VARIANT_S3_480=1); fi
  if [[ "$auth_variant" == ws4 ]]; then auth_flags+=(-DCONFIG_APP_PANEL_S3_WS4=1); fi
  cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/user_auth_stubs -I tests/host/auth_stubs -I main \
    "${auth_flags[@]}" tests/host/test_user_auth.c -o "$out/test_user_auth_$auth_variant"
  "$out/test_user_auth_$auth_variant"
  cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/user_auth_stubs -I tests/host/auth_stubs -I main \
    "${auth_flags[@]}" "${cjson_flags[@]}" tests/host/test_user_http.c "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_user_http_$auth_variant"
  "$out/test_user_http_$auth_variant"
done

# License persistence and real HTTP authorization; crypto vectors have a separate PSA target.
cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/license_stubs -I tests/host/user_auth_stubs -I tests/host/auth_stubs -I main \
  tests/host/test_license_manager.c -o "$out/test_license_manager"
"$out/test_license_manager"
cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/user_auth_stubs -I tests/host/auth_stubs -I main \
  "${cjson_flags[@]}" tests/host/test_license_http.c "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_license_http"
"$out/test_license_http"

# Assistant font management uses the real account guard and file store.
cc -std=gnu11 -Wall -Wextra -Werror -DXIAOZHI_FONT_TEST \
  -I tests/host/user_auth_stubs -I tests/host/auth_stubs -I tests/host/xiaozhi_api_stubs -I main \
  "${cjson_flags[@]}" tests/host/test_xiaozhi_font_http.c main/xiaozhi/xiaozhi_font_store.c main/util/sha256_soft.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_xiaozhi_font_http"
"$out/test_xiaozhi_font_http" "$out/http-font.ttf"

# Production screenshots: shared layer capture, PNG pixels/CRCs, failures and JPEG engine cleanup.
cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/screenshot_stubs -I main \
  tests/host/test_screenshot.c -lz -o "$out/test_screenshot"
"$out/test_screenshot"
# ESP32-S3 has no JPEG engine; PNG and the explicit unsupported response remain available.
cc -std=gnu11 -Wall -Wextra -Werror -g -DSOC_JPEG_ENCODE_SUPPORTED=0 -I tests/host/screenshot_stubs -I main \
  tests/host/test_screenshot.c -lz -o "$out/test_screenshot_png"
"$out/test_screenshot_png"
# The same test under AddressSanitizer and UndefinedBehaviorSanitizer: freed buffers, bounds, overflows.
cc -std=gnu11 -Wall -Wextra -Werror -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -I tests/host/screenshot_stubs -I main tests/host/test_screenshot.c -lz -o "$out/test_screenshot_san"
"$out/test_screenshot_san"

# Crash evidence: two-report rotation, raw-byte downloads, failed writes, restart/dedup and individual deletion.
cc -std=gnu11 -Wall -Wextra -Werror -g -I main "${cjson_flags[@]}" \
  tests/host/test_coredump_store.c main/util/coredump_store.c main/util/coredump_diagnostics.c main/util/sha256_soft.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -o "$out/test_coredump_store"
"$out/test_coredump_store"

# Transactional settings and preservation on storage failures, using the actual stores.
cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -g \
  -I tests/host/storage_stubs -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_runtime_storage.c main/util/sha256_soft.c main/ui/text_scale.c main/settings/brightness_model.c main/util/panel_date.c main/settings/display_clock.c main/ui/theme/ui_style_registry.c \
  main/settings/network_settings.c main/settings/wifi_csi_settings.c \
  main/layout/widget_types.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_runtime_storage"
"$out/test_runtime_storage"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_graph_history_store.c main/ui/graph_history_store.c main/util/atomic_file.c \
  tests/host/flash_gate_stub.c main/util/transfer_deadline.c "${cjson_sources[@]}" "${cjson_libs[@]}" \
  -o "$out/test_graph_history_store"
"$out/test_graph_history_store"

# Actual automatic-update worker: no OTA starts before the durable attempt is committed.
cc -std=gnu11 -Wall -Wextra -Werror -Wno-unused-parameter -g \
  -I tests/host/storage_stubs -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_auto_update_storage.c main/util/auto_update.c main/util/auto_update_state.c main/util/ota_health.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_auto_update_storage"
"$out/test_auto_update_storage"

cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/storage_stubs -I main -I tests/host/stubs "${variant_flags[@]}" \
  tests/host/test_config_events.c main/app_events.c main/util/flash_gate.c main/util/atomic_file.c \
  -o "$out/test_config_events"
"$out/test_config_events"

cc -std=gnu11 -Wall -Wextra -Werror -g -I tests/host/storage_stubs -I main \
  tests/host/test_ota_transfer.c main/api/ota_transfer.c main/util/transfer_deadline.c main/util/sha256_soft.c \
  -o "$out/test_ota_transfer"
"$out/test_ota_transfer"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  -DHA_EVCC_SESSIONS_TEST_HOOKS=1 -Dtime=ha_evcc_sessions_test_time \
  tests/host/test_evcc.c tests/host/test_evcc_sessions.c main/ha/ha_evcc_sessions.c main/ha/ha_evcc_vehicle_names.c main/util/iso_time.c main/layout/layout_validate.c main/layout/alarm_panel_config.c main/ha/ha_timestamp_format.c main/ha/ha_sensor_value.c main/util/panel_date.c main/ha/ha_datetime_value.c main/ha/ha_alarm_state.c main/layout/widget_types.c main/layout/layout_orientation.c main/util/entity_id.c main/util/room_extra.c main/util/chime_synth.c main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c main/ha/ha_layout_entities.c main/ha/ha_evcc_lookup.c main/ha/ha_evcc_value.c main/layout/evcc_slots.c main/ha/ha_select_options.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_evcc"

check_backup_layout() {
  cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "$@" "${cjson_flags[@]}" \
    tests/host/test_backup_layout.c main/layout/layout_validate.c main/layout/alarm_panel_config.c main/ha/ha_timestamp_format.c main/ha/ha_sensor_value.c main/util/panel_date.c main/ha/ha_datetime_value.c main/util/iso_time.c main/ha/ha_alarm_state.c main/layout/widget_types.c main/layout/layout_orientation.c main/util/entity_id.c main/util/room_extra.c main/util/chime_synth.c main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c main/ha/ha_layout_entities.c main/ha/ha_select_options.c \
    "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_backup_layout"
  "$out/test_backup_layout"
}
check_backup_layout "${variant_flags[@]}"
if [[ "$variant" == panel4 ]]; then
  echo "S3 compact backup layout round trip"
  check_backup_layout "${panels3_flags[@]}"
fi
"$out/test_evcc"

cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/host/stubs "${variant_flags[@]}" "${cjson_flags[@]}" \
  tests/host/test_layout_compat.c main/layout/layout_validate.c main/layout/alarm_panel_config.c main/ha/ha_timestamp_format.c main/ha/ha_sensor_value.c main/util/panel_date.c main/ha/ha_datetime_value.c main/util/iso_time.c main/ha/ha_alarm_state.c main/layout/widget_types.c main/layout/layout_orientation.c main/util/entity_id.c main/util/room_extra.c main/util/chime_synth.c main/layout/room_air_slots.c main/ui/widgets/room_air_model.c main/layout/bambu_printer_slots.c main/layout/evcc_slots.c main/ha/ha_layout_entities.c main/ha/ha_select_options.c \
  "${cjson_sources[@]}" "${cjson_libs[@]}" -lm -o "$out/test_layout_compat"
"$out/test_layout_compat"

cc -std=gnu11 -Wall -Wextra -Werror -I main \
  tests/host/test_timezone_catalog.c main/net/timezone_catalog.c main/util/panel_date.c -o "$out/test_timezone_catalog"
"$out/test_timezone_catalog"
