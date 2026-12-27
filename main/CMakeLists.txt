# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 Cpt_Kirk
# Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
# Modified 2026 by BetaMoojw

# ESP-IDF 6.0 removed the built-in "json" (cJSON) component in favor of the
# "espressif/cjson" managed component; the registered component name changed
# accordingly. Variants still building on IDF 5.x keep using "json".
if(IDF_VERSION_MAJOR GREATER_EQUAL 6)
    set(JSON_COMPONENT_NAME cjson)
else()
    set(JSON_COMPONENT_NAME json)
endif()

# ---- Panel-variant-specific driver sources --------------------------------
# The 4" (smart86) and 10.1" (LCD-X) panels use different BSPs and different
# touch controllers, so their display_init/touch_init implementations live
# in separate source files.  Exactly one pair is compiled per build.
if(CONFIG_APP_PANEL_VARIANT_S3_480)
    set(PANEL_DRIVER_SRCS
        "drivers/display_init_panels3.c"
        "drivers/display_panels3_dma.c"
        "drivers/touch_init_panels3.c"
    )
    if(CONFIG_APP_PANEL_S3_WS4)
        list(APPEND PANEL_DRIVER_SRCS "drivers/panels3_ws4.c")
    endif()
elseif(CONFIG_APP_PANEL_VARIANT_10INCH_1280)
    set(PANEL_DRIVER_SRCS
        "drivers/display_init_panel10.c"
        "drivers/display_present.c"
        "drivers/touch_init_panel10.c"
    )
elseif(CONFIG_APP_PANEL_VARIANT_TAB5_1280)
    set(PANEL_DRIVER_SRCS
        "drivers/display_init_tab5.c"
        "drivers/touch_init_tab5.c"
    )
elseif(CONFIG_APP_PANEL_VARIANT_10INCH_JC)
    set(PANEL_DRIVER_SRCS
        "drivers/display_init_paneljc.c"
        "drivers/touch_init_paneljc.c"
        # GSL3680 (Silead) touch driver — vendored from Espressif's Apache-2.0 ESP32_Display_Panel
        "drivers/gsl3680/esp_lcd_gsl3680.c"
    )
else()
    set(PANEL_DRIVER_SRCS
        "drivers/display_init_panel4.c"
        "drivers/touch_init_panel4.c"
    )
endif()

if(CONFIG_APP_PANEL_86_ETH_2RO)
    list(APPEND PANEL_DRIVER_SRCS "drivers/panel86_io.c" "api/api_panel86_io.c" "net/panel86_sntp.c")
endif()

# Report exactly which managed-component versions the build system actually
# resolved (not just what the manifest requested) via /api/version - useful
# for support/diagnostics, e.g. confirming an ESP-IDF 6.x migration picked up
# the expected esp_lvgl_port/esp_lcd_jd9365 versions. Regenerated on every
# configure from the same dependencies.lock file the root CMakeLists.txt
# already selects for this variant.
if(CONFIG_APP_PANEL_VARIANT_S3_480)
    set(APP_DEPENDENCIES_LOCK "${CMAKE_SOURCE_DIR}/dependencies.lock.panels3")
elseif(CONFIG_APP_PANEL_VARIANT_10INCH_1280)
    set(APP_DEPENDENCIES_LOCK "${CMAKE_SOURCE_DIR}/dependencies.lock.panel10")
elseif(CONFIG_APP_PANEL_VARIANT_10INCH_JC)
    set(APP_DEPENDENCIES_LOCK "${CMAKE_SOURCE_DIR}/dependencies.lock.paneljc")
elseif(CONFIG_APP_PANEL_VARIANT_TAB5_1280)
    set(APP_DEPENDENCIES_LOCK "${CMAKE_SOURCE_DIR}/dependencies.lock.tab5")
elseif(CONFIG_APP_PANEL_86_ETH_2RO)
    set(APP_DEPENDENCIES_LOCK "${CMAKE_SOURCE_DIR}/dependencies.lock.panel86")
else()
    set(APP_DEPENDENCIES_LOCK "${CMAKE_SOURCE_DIR}/dependencies.lock")
endif()
set(APP_COMPONENT_VERSIONS_HEADER "${CMAKE_CURRENT_BINARY_DIR}/component_versions.h")

# Embed the exact source commit this build was compiled from, for the same
# support/diagnostics purpose - falls back to "unknown" outside a git
# checkout (e.g. a release tarball with no .git directory). Captured before
# the script call below so it can be written in the SAME pass as the
# component versions - the script's own "skip rewrite if unchanged"
# comparison only works if the whole file is produced by one process in one
# write; writing this separately via a later file(APPEND ...) would make
# the on-disk file never match the script's freshly-computed content again
# after the first configure, defeating that optimization on every rebuild.
execute_process(
    COMMAND git -C "${CMAKE_SOURCE_DIR}" describe --always --dirty --abbrev=8
    OUTPUT_VARIABLE APP_GIT_COMMIT_SHA
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET
    RESULT_VARIABLE APP_GIT_DESCRIBE_RESULT
)
if(NOT APP_GIT_DESCRIBE_RESULT EQUAL 0 OR NOT APP_GIT_COMMIT_SHA)
    set(APP_GIT_COMMIT_SHA "unknown")
endif()

idf_build_get_property(APP_GEN_PYTHON PYTHON)
if(CONFIG_APP_PANEL_VARIANT_10INCH_1280)
    set(APP_WAVESHARE_BSP_PACKAGE "waveshare/esp32_p4_wifi6_touch_lcd_x")
else()
    set(APP_WAVESHARE_BSP_PACKAGE "waveshare/esp32_p4_wifi6_touch_lcd_4b")
endif()
execute_process(
    COMMAND "${APP_GEN_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/generate_component_versions.py"
        --lock "${APP_DEPENDENCIES_LOCK}"
        --out "${APP_COMPONENT_VERSIONS_HEADER}"
        --package "lvgl/lvgl=LVGL"
        --package "espressif/esp_lvgl_port=ESP_LVGL_PORT"
        --package "espressif/esp_lvgl_adapter=ESP_LVGL_ADAPTER"
        --package "espressif/esp_lcd_jd9365=ESP_LCD_JD9365"
        --package "espressif/esp_lcd_touch=ESP_LCD_TOUCH"
        --package "espressif/esp_hosted=ESP_HOSTED"
        --package "espressif/esp_wifi_remote=ESP_WIFI_REMOTE"
        --package "espressif/esp_websocket_client=ESP_WEBSOCKET_CLIENT"
        --package "joltwallet/littlefs=LITTLEFS"
        --package "espressif/mqtt=MQTT"
        --package "espressif/cjson=CJSON"
        --package "espressif/esp_serial_slave_link=ESP_SERIAL_SLAVE_LINK"
        --package "${APP_WAVESHARE_BSP_PACKAGE}=WAVESHARE_BSP"
        --package "espressif/m5stack_tab5=M5STACK_BSP"
        --package "waveshare/esp_lcd_st7703=ESP_LCD_ST7703"
        --package "espressif/esp_lcd_touch_gt911=ESP_LCD_TOUCH_GT911"
        --package "espressif/esp_video=ESP_VIDEO"
        --package "espressif/esp_ipa=ESP_IPA"
        --package "espressif/esp_sccb_intf=ESP_SCCB_INTF"
        --package "esp_cam_sensor=ESP_CAM_SENSOR"
        --define "APP_GIT_COMMIT_SHA=${APP_GIT_COMMIT_SHA}"
    RESULT_VARIABLE APP_GEN_COMPONENT_VERSIONS_RESULT
)
if(NOT APP_GEN_COMPONENT_VERSIONS_RESULT EQUAL 0)
    # main/api/api_version.c references every APP_COMPONENT_VERSION_* macro
    # (and APP_GIT_COMMIT_SHA) unconditionally with no #ifdef guard, so this
    # fallback must define all of them - a bare "#pragma once" here would
    # turn a script failure into a hard compile error instead of the
    # graceful "/api/version omits these fields" degradation this warning
    # describes.
    message(WARNING "generate_component_versions.py failed (${APP_GEN_COMPONENT_VERSIONS_RESULT}); /api/version will report empty component versions")
    file(WRITE "${APP_COMPONENT_VERSIONS_HEADER}"
"#pragma once
#define APP_COMPONENT_VERSION_LVGL \"\"
#define APP_COMPONENT_VERSION_ESP_LVGL_PORT \"\"
#define APP_COMPONENT_VERSION_ESP_LVGL_ADAPTER \"\"
#define APP_COMPONENT_VERSION_ESP_LCD_JD9365 \"\"
#define APP_COMPONENT_VERSION_ESP_LCD_TOUCH \"\"
#define APP_COMPONENT_VERSION_ESP_HOSTED \"\"
#define APP_COMPONENT_VERSION_ESP_WIFI_REMOTE \"\"
#define APP_COMPONENT_VERSION_ESP_WEBSOCKET_CLIENT \"\"
#define APP_COMPONENT_VERSION_LITTLEFS \"\"
#define APP_COMPONENT_VERSION_MQTT \"\"
#define APP_COMPONENT_VERSION_CJSON \"\"
#define APP_COMPONENT_VERSION_ESP_SERIAL_SLAVE_LINK \"\"
#define APP_COMPONENT_VERSION_WAVESHARE_BSP \"\"
#define APP_COMPONENT_VERSION_M5STACK_BSP \"\"
#define APP_COMPONENT_VERSION_ESP_LCD_ST7703 \"\"
#define APP_COMPONENT_VERSION_ESP_LCD_TOUCH_GT911 \"\"
#define APP_COMPONENT_VERSION_ESP_VIDEO \"\"
#define APP_COMPONENT_VERSION_ESP_IPA \"\"
#define APP_COMPONENT_VERSION_ESP_SCCB_INTF \"\"
#define APP_COMPONENT_VERSION_ESP_CAM_SENSOR \"\"
#define APP_GIT_COMMIT_SHA \"unknown\"
")
endif()

# Voice profiles use LVGL's lossless on-demand decoder to fit in the existing slots.
set(NOTIFICATION_EMOJI_SOURCE "${CMAKE_CURRENT_LIST_DIR}/ui/fonts/notification_emoji_data.c")
if(CONFIG_APP_FEATURE_VOICE_ASSISTANT)
    if(NOT CONFIG_LV_USE_LZ4 OR NOT CONFIG_LV_USE_LZ4_INTERNAL OR NOT CONFIG_LV_BIN_DECODER_RAM_LOAD)
        message(FATAL_ERROR "Voice profiles require LV_USE_LZ4, LV_USE_LZ4_INTERNAL and LV_BIN_DECODER_RAM_LOAD. Back up and regenerate sdkconfig from defaults.")
    endif()
    if(CONFIG_APP_PANEL_86_ETH_2RO AND (NOT CONFIG_LV_USE_GIF OR NOT CONFIG_LV_TINY_TTF_FILE_SUPPORT))
        message(FATAL_ERROR "ETH-2RO voice requires LV_USE_GIF and LV_TINY_TTF_FILE_SUPPORT. Back up and regenerate sdkconfig from defaults.")
    endif()
    set(PACKED_IMAGES_DIR "${CMAKE_CURRENT_BINARY_DIR}/packed_images")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${PROJECT_DIR}/tools/pack_lvgl_images.py" "${NOTIFICATION_EMOJI_SOURCE}"
        "${CMAKE_CURRENT_LIST_DIR}/ui/assets/Temp.c" "${CMAKE_CURRENT_LIST_DIR}/ui/assets/RGB.c"
        "${CMAKE_CURRENT_LIST_DIR}/ui/assets/visiblecolor.c")
    execute_process(COMMAND ${PYTHON} "${PROJECT_DIR}/tools/pack_lvgl_images.py"
        --output-dir "${PACKED_IMAGES_DIR}" COMMAND_ERROR_IS_FATAL ANY)
    set(NOTIFICATION_EMOJI_SOURCE "${PACKED_IMAGES_DIR}/notification_emoji_data.c")
endif()

# Recompile build_stamp.c on every build so /api/version reports the real build time.
idf_component_register(
    SRCS
        "app_main.c"
        "build_stamp.c"
        "util/log_buffer.c"
        "app_events.c"
        "api/http_server.c"
        "api/http_guard.c"
        "api/http_user_auth.c"
        "api/api_license.c"
        "settings/license_crypto.c"
        "settings/license_manager.c"
        "xiaozhi/xiaozhi.c"
        "xiaozhi/xiaozhi_mcp_tools.c"
        "xiaozhi/xiaozhi_mcp_network.c"
        "xiaozhi/xiaozhi_mcp_ha.c"
        "xiaozhi/xiaozhi_ha_control.c"
        "knx/knx_api.c"
        "knx/knx_service.cc"
        "knx/knx_storage.cc"
        "knx/knx_config.cc"
        "knx/knx_object.cc"
        "knx/knx_validation.cc"
        "knx/knx_json.cc"
        "knx/knx_widget_model.cc"
        "knx/knx_mcp.c"
        "xiaozhi/xiaozhi_api.c"
        "xiaozhi/xiaozhi_ui.c"
        "xiaozhi/xiaozhi_dialog.c"
        "api/api_routes.c"
        "ui/theme/ui_style.c"
        "ui/theme/ui_style_registry.c"
        "ui/theme/matte_title.c"
        "ui/theme/color_contrast.c"
        "settings/brightness_model.c"
        "settings/settings_restart.c"
        "settings/night_mode.c"
        "settings/device_identity.c"
        "settings/admin_auth.c"
        "settings/user_auth.c"
        "settings/user_auth_policy.c"
        "settings/user_password.c"
        "api/api_layout.c"
        "api/api_energy.c"
        "api/api_entities.c"
        "api/api_state.c"
        "api/api_settings.c"
        "api/api_i18n.c"
        "api/api_wifi.c"
        "api/api_version.c"
        "api/api_log.c"
        "api/api_coredump.c"
        "api/api_navigate.c"
        "api/api_ui_tap.c"
        "api/api_reboot_log.c"
        "api/api_camera.c"
        "device_capabilities.c"
        "api/api_camera_local.c"
        "camera/camera_config.c"
        "camera/camera_store.c"
        "camera/camera_motion.c"
        "camera/camera_image.c"
        "camera/camera_output.c"
        "camera/camera_source_fetch.c"
        "api/api_display_test.c"
        "api/api_factory_reset.c"
        "api/api_restart.c"
        "api/api_screenshot.c"
        "api/screenshot_region.c"
        "api/screenshot_jpeg_join.c"
        "api/api_screenshot_image.c"
        "api/api_remote_display.c"
        "api/remote_display_send.c"
        "ui/ui_remote_display.c"
        "api/api_ota.c"
        "api/ota_transfer.c"
        "api/api_theme.c"
        "api/api_ha_diagnostics.c"
        "api/api_ha_printers.c"
        "api/api_ha_evcc.c"
        "api/api_notifications.c"
        ${PANEL_DRIVER_SRCS}
        "drivers/ambient_camera.c"
        "drivers/ambient_camera_policy.c"
        "drivers/display_orientation.c"
        "drivers/orientation_policy.c"
        "ui/display_geometry.c"
        "layout/layout_orientation.c"
        "ha/ha_client.c"
        "ha/ha_requests.c"
        "ha/ha_service_request.c"
        "ha/ha_attr_serialize.c"
        "ha/ha_layout_entities.c"
        "ha/ha_display_precision.c"
        "ha/ha_printer_lookup.c"
        "ha/ha_evcc_lookup.c"
        "ha/ha_discovery_domains.c"
        "ha/ha_discovery_policy.c"
        "ha/ha_discovery_request.c"
        "ha/ha_http_session.c"
        "ha/ha_entity_source.c"
        "ha/ha_registry_discovery.c"
        "ha/ha_auth_state.c"
        "ha/ha_select_options.c"
    "ha/ha_evcc_value.c"
    "ha/ha_evcc_vehicle_names.c"
    "ha/ha_evcc_sessions.c"
        "ha/ha_control_options.c"
        "ha/ha_datetime_value.c"
        "ha/ha_timestamp_format.c"
        "ha/ha_sensor_value.c"
        "ha/ha_history.c"
        "ha/ha_history_reduce.c"
        "ha/ha_energy_prefs.c"
        "ha/ha_history_stats.c"
        "ha/ha_price_series.c"
        "ha/parqet_portfolio.c"
        "ha/parqet_performance.c"
        "ha/parqet_request.c"
        "ha/ha_quote.c"
        "ha/ha_quote_series.c"
        "ha/ha_easy_stock.c"
        "ha/ha_history_week.c"
        "ha/ha_lock_state.c"
        "ha/ha_alarm_state.c"
        "ha/ha_room_registry.c"
        "ha/ha_attrs_compact.c"
        "ha/ha_ws.c"
        "ha/ha_model.c"
        "ha/ha_energy_model.c"
        "ha/ha_light_capabilities.c"
        "ha/ha_cover_fetcher.c"
        "ha/ha_cover_http.c"
        "ha/ha_cover_jpeg.c"
        "ha/ha_cover_png.c"
        "ha/ha_cover_png_stream.c"
        "ha/ha_cover_scaler.c"
        "ha/ha_camera_stream.c"
        "ha/mjpeg_parser.c"
        "ha/cover_request_lifetime.c"
        "layout/layout_store.c"
        "layout/layout_validate.c"
        "layout/widget_types.c"
        "layout/room_air_slots.c"
        "ui/widgets/room_air_model.c"
        "ui/widgets/w_room_air.c"
        "layout/bambu_printer_slots.c"
        "layout/evcc_slots.c"
        "settings/runtime_settings.c"
        "settings/network_settings.c"
        "settings/wifi_csi_settings.c"
        "settings/display_clock.c"
        "settings/screen_settings_model.c"
        "settings/screen_settings_service.c"
        "ui/ui_screen_settings.c"
            "settings/runtime_secrets.c"
        "settings/i18n_store.c"
        "net/wifi_mgr.c"
        "net/wifi_csi.c"
        "net/wifi_csi_probe.c"
        "net/wifi_csi_detector.c"
        "net/wifi_csi_peer.c"
        "net/eth_mgr.c"
        "net/net_mgr.c"
        "net/ipv4_client.c"
        "net/network_service.c"
        "net/mdns_manager.c"
        "net/network_info.c"
        "net/wifi_diag_store.c"
        "net/c6_memory.c"
        "net/c6_memory_state.c"
        "net/time_sync.c"
        "net/timezone_catalog.c"
        "util/panel_date.c"
        "api/api_time_status.c"
        "net/mqtt_mgr.c"
        "net/wifi_signal_level.c"
        "net/setup_passphrase.c"
        "net/setup_portal_dns.c"
        "net/setup_portal_protocol.c"
        "net/wifi_qr.c"
        "net/update_check.c"
        "net/update_check_parse.c"
        "ui/ui_runtime.c"
        "ui/ui_knx_sync.c"
        "ui/graph_history_store.c"
        "ui/ui_display_protection.c"
        "ui/ui_analog_clock.c"
        "ui/ui_boot_splash.c"
        "ui/ui_wifi_setup_screen.c"
        "ui/ui_notification_popup.c"
        "ui/ui_popup.c"
        "ui/ui_sonos_alarm.c"
        "ui/ui_camera_view.c"
        "ui/ui_ota_progress.c"
        "ui/ui_pages.c"
        "ui/ui_license_warning.c"
        "ui/ui_flip_clock.c"
        "ui/ui_transition.c"
        "ui/ui_conn_popup.c"
    "ui/ui_alert_center.c"
    "ui/alert_policy.c"
        "ui/nav_layout.c"
        "ui/ui_energy_page.c"
        "ui/ui_house_page.c"
        "ui/ui_i18n.c"
        "ui/ui_widget_factory.c"
        "ui/ui_bindings.c"
        "ui/widgets/w_sensor.c"
        "ui/widgets/w_sensor_list.c"
        "ui/widgets/w_button.c"
        "ui/widgets/w_slider.c"
        "ui/widgets/w_gauge.c"
        "ui/widgets/w_graph.c"
        "ui/graph_history_feed.c"
        "util/history_feed_policy.c"
        "ui/widgets/w_empty_tile.c"
        "ui/widgets/w_light_tile.c"
        "ui/widgets/w_heating_tile.c"
        "ui/widgets/w_weather_tile.c"
        "ui/widgets/weather_tile_lottie.c"
        "ui/widgets/weather_tile_text.c"
        "ui/widgets/weather_tile_icon.c"
        "ui/widgets/weather_tile_values.c"
        "ui/widgets/weather_tile_forecast.c"
        "ui/widgets/weather_tile_layout.c"
        "ui/widgets/weather_tile_popup.c"
        "ui/widgets/weather_tile_render.c"
        "ui/widgets/weather_value_parse.c"
        "ui/widgets/weather_condition_icon.c"
        "ui/widgets/weather_now_view.c"
        "ui/widgets/weather_hourly.c"
        "ha/ha_weather_hourly.c"
        "ui/widgets/w_solar_forecast.c"
        "ui/widgets/w_energy_price_forecast.c"
        "ui/widgets/w_parqet_portfolio.c"
        "ui/widgets/w_stock_quotes.c"
        "ui/quote_history_feed.c"
        "ui/widgets/w_car_widget.c"
        "ui/widgets/w_bambu_printer.c"
        "ui/widgets/w_wallbox_evcc.c"
        "ui/widgets/bambu_printer_illustration.c"
        "ui/widgets/bambu_printer_policy.c"
        "ui/widgets/w_todo.c"
        "ui/widgets/w_media_player.c"
        "ui/widgets/w_sonos_favorites.c"
        "ui/widgets/w_vacuum.c"
        "ui/widgets/vacuum_controls.c"
        "ui/widgets/vacuum_layout.c"
        "ui/widgets/vacuum_map.c"
        "ui/widgets/vacuum_position.c"
        "ui/widgets/vacuum_state.c"
        "ui/widgets/w_cover.c"
        "ui/widgets/w_fan.c"
        "ui/widgets/w_camera.c"
        "ui/widgets/w_contact.c"
        "ui/widgets/w_climate.c"
        "ui/widgets/w_room.c"
        "ui/widgets/w_room_controls.c"
        "ui/widgets/w_scene.c"
        "ui/widgets/w_select.c"
        "ui/widgets/w_datetime.c"
        "ui/ui_history_popup.c"
    "ui/ui_evcc_sessions_view.c"
        "ui/ui_days_view.c"
        "ui/widgets/w_lock.c"
        "ui/widgets/w_alarm.c"
        "ui/widgets/w_alarm_panel.c"
        "ha/ha_alarm_panel_client.c"
        "layout/alarm_panel_config.c"
        "ui/ui_pin_pad.c"
        "ui/widgets/w_energy_timeline.c"
        "ui/ui_energy_timeline_popup.c"
        "ui/ui_option_picker.c"
        "ui/widgets/w_binary.c"
        "ui/fonts/mdi_font_registry.c"
        "ui/text_font.c"
        "ui/reply_font_file.c"
        "ui/notification_text.c"
        "ui/notification_markup.c"
        "ui/notification_message.c"
        "ui/notification_emoji.c"
        "${NOTIFICATION_EMOJI_SOURCE}"
        "ui/text_scale.c"
        "ui/theme/theme_default.c"
        "ui/theme/theme_palette.c"
        "ui/theme/theme_store.c"
        "util/atomic_file.c"
        "util/cover_scale.c"
        "util/cover_guard.c"
        "settings/settings_validate.c"
        "util/json_util.c"
        "util/chip_temperature.c"
        "util/ringbuf.c"
        "util/boot_guard.c"
        "util/boot_guard_esp.c"
        "util/coredump_report.c"
        "util/coredump_store.c"
        "util/coredump_archive.c"
        "util/coredump_diagnostics.c"
        "util/coredump_diagnostics_esp.c"
        "util/entity_id.c"
        "util/distance_units.c"
        "util/iso_time.c"
        "util/room_extra.c"
        "util/ota_health.c"
        "util/auto_update.c"
        "util/sha256_soft.c"
        "util/auto_update_state.c"
        "net/auto_update_task.c"
        "util/user_activity.c"
        "util/reboot_log.c"
        "util/reboot_log_esp.c"
        "util/flash_gate.c"
        "util/transfer_deadline.c"
        "util/net_watchdog.c"
        "util/net_watchdog_esp.c"
        "util/ui_watchdog.c"
        "util/ota_chip_rev.c"
        "util/ota_capabilities.c"
        "util/ui_watchdog_esp.c"
        "util/chart_scale.c"
        "ui/lvgl_alloc.c"
        "util/ota_validate.c"
        "ha/energy_timeline_model.c"
        "ha/ha_energy_timeline.c"
        "util/url_decode.c"
        "util/notification_parse.c"
        "util/chime_synth.c"
        "drivers/chime.c"
        "drivers/display_brightness.c"
        "drivers/display_port.c"
        "drivers/display_rotation.c"
        "drivers/display_policy.c"
        "drivers/touch_track.c"
        "drivers/touch_latch.c"
        "drivers/audio_out.c"
        "api/api_sound.c"
    INCLUDE_DIRS
        "."
        "${CMAKE_CURRENT_BINARY_DIR}"
        "api"
        "drivers"
        "ha"
        "layout"
        "net"
        "ui"
        "ui/theme"
        "util"
    REQUIRES
        esp_knx_ip
        nvs_flash
        bootloader_support
        esp_netif
        lwip
        esp_event
        esp_wifi
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_ledc
        esp_lvgl_adapter
        esp_websocket_client
        mqtt
        esp_http_client
        esp_http_server
        esp_rom
        esp_timer
        app_update
        esp_app_format
        esp_lcd
        lvgl
        espressif__zlib
        ${JSON_COMPONENT_NAME}
        littlefs
        webui
        esp_driver_i2s
        esp_driver_tsens
        espcoredump
)

target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,-u,betta_ota_capability_record")

# Opt-in lab image only. A normal reconfigure removes every trace hook.
if("$ENV{BETTA_PANEL10_CAMERA_TRACE}" STREQUAL "1")
    if(NOT CONFIG_APP_PANEL_VARIANT_10INCH_1280)
        message(FATAL_ERROR "BETTA_PANEL10_CAMERA_TRACE requires panel10")
    endif()
    message(WARNING "Panel10 camera trace enabled for offline display diagnosis")
    target_sources(${COMPONENT_LIB} PRIVATE drivers/panel10_camera_trace.c)
    set_property(SOURCE drivers/panel10_camera_trace.c drivers/display_present.c drivers/display_brightness.c drivers/ambient_camera.c
        camera/camera_output.c ha/ha_camera_stream.c ui/ui_runtime.c ui/ui_camera_view.c ui/widgets/w_camera.c
        APPEND PROPERTY COMPILE_DEFINITIONS BETTA_PANEL10_CAMERA_TRACE=1)
endif()

# Hardware accelerators exist only on P4; S3 uses RGB and software JPEG.
if(CONFIG_APP_PANEL_86_ETH_2RO)
    idf_component_optional_requires(PRIVATE esp_driver_uart)
endif()
if(IDF_TARGET STREQUAL "esp32p4")
    idf_component_optional_requires(PRIVATE esp_driver_ppa esp_driver_jpeg esp_eth ip101)
endif()
if(CONFIG_APP_PANEL_VARIANT_S3_480)
    idf_component_optional_requires(PRIVATE esp_driver_dma)
    target_link_options(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=gdma_new_ahb_channel"
        "-Wl,--wrap=esp_intr_alloc_intrstatus")
    if(NOT CONFIG_LCD_RGB_RESTART_IN_VSYNC AND (NOT CONFIG_APP_PANEL_S3_WS4 OR CONFIG_APP_WS4_RGB_DIAGNOSTICS))
        target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=gdma_reset")
    endif()
    target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/drivers/panels3_bsp_shim")
endif()

if(CONFIG_APP_FEATURE_VOICE_ASSISTANT)
    set(otto_source "${CMAKE_CURRENT_BINARY_DIR}/otto_assets.c")
    file(GLOB otto_inputs "${PROJECT_DIR}/main/ui/assets/otto/*")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${otto_inputs} "${PROJECT_DIR}/tools/generate_otto_assets.py")
    set(otto_options "")
    if(CONFIG_APP_PANEL_VARIANT_10INCH_1280)
        set(otto_options --compact)
    endif()
    execute_process(COMMAND ${PYTHON} "${PROJECT_DIR}/tools/generate_otto_assets.py" --embed "${otto_source}" ${otto_options}
        COMMAND_ERROR_IS_FATAL ANY)
    target_sources(${COMPONENT_LIB} PRIVATE "${otto_source}")
    target_sources(${COMPONENT_LIB} PRIVATE "xiaozhi/xiaozhi_audio.c" "xiaozhi/xiaozhi_wake.c" "xiaozhi/xiaozhi_duplex.c")
    target_sources(${COMPONENT_LIB} PRIVATE "xiaozhi/xiaozhi_spectrum.c" "xiaozhi/xiaozhi_spectrum_dsp.c"
        "xiaozhi/xiaozhi_activity.c" "xiaozhi/xiaozhi_farewell.c" "xiaozhi/xiaozhi_tx.c")
    target_sources(${COMPONENT_LIB} PRIVATE "xiaozhi/xiaozhi_font_store.c" "xiaozhi/xiaozhi_font_api.c")
    idf_component_optional_requires(PRIVATE 78__esp-opus espressif__esp_codec_dev espressif__esp-sr)
    # Both voice boards reopen stopped channels when switching between wake and dialog.
    idf_component_get_property(codec_lib espressif__esp_codec_dev COMPONENT_LIB)
    target_compile_definitions(${codec_lib} PRIVATE i2s_channel_disable=xiaozhi_codec_i2s_disable)
    idf_component_get_property(sr_dir espressif__esp-sr COMPONENT_DIR)
    target_sources(${COMPONENT_LIB} PRIVATE "xiaozhi/xiaozhi_wake_model.c"
        "xiaozhi/xiaozhi_custom_wake.c" "xiaozhi/xiaozhi_custom_model_store.c" "xiaozhi/xiaozhi_custom_model_api.c")
    set(custom_wake_resource "${CMAKE_BINARY_DIR}/xiaozhi-custom-wake.bin")
    file(GLOB custom_wake_inputs "${sr_dir}/model/multinet_model/mn7_cn/*")
    add_custom_command(OUTPUT "${custom_wake_resource}"
        COMMAND ${PYTHON} "${PROJECT_DIR}/tools/prepare_custom_wake_model.py" --output "${custom_wake_resource}"
        DEPENDS ${custom_wake_inputs} "${PROJECT_DIR}/tools/prepare_custom_wake_model.py"
            "${PROJECT_DIR}/tools/pack_xiaozhi_model.py" "${PROJECT_DIR}/main/xiaozhi/xiaozhi_custom_resource.h" VERBATIM)
    add_custom_target(custom_wake_resource ALL DEPENDS "${custom_wake_resource}")
    foreach(model wn9_nihaoxiaozhi wn9_hiesp wn9_jarvis_tts)
        set(wake_model "${CMAKE_CURRENT_BINARY_DIR}/${model}.bin")
        set(wake_source "${sr_dir}/model/wakenet_model/${model}")
        add_custom_command(OUTPUT "${wake_model}"
            COMMAND ${PYTHON} "${PROJECT_DIR}/tools/pack_xiaozhi_model.py" "${wake_source}" "${wake_model}" --compress
            DEPENDS "${PROJECT_DIR}/tools/pack_xiaozhi_model.py" "${wake_source}/wn9_data"
                "${wake_source}/wn9_index" "${wake_source}/_MODEL_INFO_" VERBATIM)
        add_custom_target(${model}_resource DEPENDS "${wake_model}")
        add_dependencies(${COMPONENT_LIB} ${model}_resource)
        target_add_binary_data(${COMPONENT_LIB} "${wake_model}" BINARY)
    endforeach()

endif()

# P4 uses ESP-Hosted; S3 has native Wi-Fi.
idf_component_optional_requires(PRIVATE esp_wifi_remote esp_hosted)
if(CONFIG_APP_PANEL_VARIANT_10INCH_JC AND NOT CONFIG_APP_PANELJC_PANEL_V2)
    target_sources(${COMPONENT_LIB} PRIVATE "drivers/display_timing_dpi.c")
    target_sources(${COMPONENT_LIB} PRIVATE "drivers/display_timing.c")
    # Keep the wrapper even when its only callers are in the later adapter archive.
    target_link_options(${COMPONENT_LIB} INTERFACE
        "-Wl,--wrap=esp_lcd_dpi_panel_register_event_callbacks"
        "-Wl,-u,__wrap_esp_lcd_dpi_panel_register_event_callbacks")
endif()
if(CONFIG_APP_FEATURE_AMBIENT_CAMERA)
    idf_component_optional_requires(PRIVATE espressif__esp_video)
endif()

# paneljc has no upstream ESP-BSP package: provide a minimal local
# shim of `bsp/display.h` so files including it (e.g. api_settings.c,
# api_ota.c) compile. Stub implementations live in display_init_paneljc.c.
if(CONFIG_APP_PANEL_VARIANT_10INCH_JC)
    target_include_directories(${COMPONENT_LIB} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/paneljc_bsp_shim"
        # Vendored GSL3680 headers (esp_lcd_gsl3680.h, esp_lcd_gsl3680_fw.h)
        "${CMAKE_CURRENT_SOURCE_DIR}/drivers/gsl3680"
    )
endif()

# Keep catalog contents intact while fitting the voice profiles in their OTA slots.
if(CONFIG_APP_FEATURE_VOICE_ASSISTANT)
    set(PACKED_I18N_DIR "${CMAKE_CURRENT_BINARY_DIR}/packed_i18n")
    set(_catalog_inputs "${CMAKE_SOURCE_DIR}/tools/pack_i18n.py")
    foreach(_language es fr pl zh-cn zh-tw)
        list(APPEND _catalog_inputs "${CMAKE_CURRENT_LIST_DIR}/i18n/${_language}.json")
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_catalog_inputs})
    execute_process(COMMAND "${PYTHON}" "${CMAKE_SOURCE_DIR}/tools/pack_i18n.py"
        --output "${PACKED_I18N_DIR}/i18n_packed_catalogs.h" COMMAND_ERROR_IS_FATAL ANY)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${PACKED_I18N_DIR}")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_I18N_COMPRESSED=1)
    target_sources(${COMPONENT_LIB} PRIVATE "settings/i18n_packed.c")
    idf_component_optional_requires(PRIVATE zlib)
endif()

set(APP_HAVE_HOSTED_C6_FW_IMAGE 0)
set(HOSTED_C6_FW_BIN "")
set(HOSTED_C6_FW_EMBED_DIR "${CMAKE_CURRENT_BINARY_DIR}/hosted_c6_fw")
set(HOSTED_C6_FW_BIN_RELEASE_GENERIC "${CMAKE_SOURCE_DIR}/release/network_adapter_esp32c6.bin")
file(MAKE_DIRECTORY "${HOSTED_C6_FW_EMBED_DIR}")

# esp_hosted 3.x relocated/reduced host/esp_hosted_host_fw_ver.h to a legacy
# compat shim (host/compat/include/) whose ESP_HOSTED_VERSION_* macros are a
# hardcoded stale placeholder, not the real component version -- read the
# authoritative version straight from the resolved component's own manifest
# instead (accurate on both the 2.x and 3.x component layouts).
set(HOSTED_C6_HOST_MANIFEST_FILE
    "${CMAKE_CURRENT_LIST_DIR}/../managed_components/espressif__esp_hosted/idf_component.yml")
set(HOSTED_C6_EXPECTED_VERSION "unknown")
if(CONFIG_ESP_HOSTED AND EXISTS "${HOSTED_C6_HOST_MANIFEST_FILE}")
    file(READ "${HOSTED_C6_HOST_MANIFEST_FILE}" HOSTED_C6_HOST_MANIFEST_TEXT)
    string(REGEX MATCH "\nversion:[ \t]*\"?([0-9]+\\.[0-9]+\\.[0-9]+)\"?"
        _HOSTED_C6_VER_MATCH "${HOSTED_C6_HOST_MANIFEST_TEXT}")
    if(NOT CMAKE_MATCH_1 STREQUAL "")
        set(HOSTED_C6_EXPECTED_VERSION "${CMAKE_MATCH_1}")
    endif()
endif()

if(NOT HOSTED_C6_EXPECTED_VERSION STREQUAL "unknown")
    set(HOSTED_C6_FW_BIN_RELEASE_VERSIONED
        "${CMAKE_SOURCE_DIR}/release/network_adapter_esp32c6_${HOSTED_C6_EXPECTED_VERSION}.bin")
endif()
if(CONFIG_ESP_HOSTED AND DEFINED HOSTED_C6_FW_BIN_RELEASE_VERSIONED AND EXISTS "${HOSTED_C6_FW_BIN_RELEASE_VERSIONED}")
    set(HOSTED_C6_FW_BIN "${HOSTED_C6_FW_BIN_RELEASE_VERSIONED}")
    message(STATUS "Using release C6 firmware image: ${HOSTED_C6_FW_BIN_RELEASE_VERSIONED}")
elseif(CONFIG_ESP_HOSTED AND EXISTS "${HOSTED_C6_FW_BIN_RELEASE_GENERIC}")
    set(HOSTED_C6_FW_BIN "${HOSTED_C6_FW_BIN_RELEASE_GENERIC}")
    message(STATUS "Using release C6 firmware image: ${HOSTED_C6_FW_BIN_RELEASE_GENERIC}")
elseif(NOT HOSTED_C6_EXPECTED_VERSION STREQUAL "unknown")
    message(WARNING
        "Missing release C6 firmware image for host version ${HOSTED_C6_EXPECTED_VERSION}. "
        "Expected: ${CMAKE_SOURCE_DIR}/release/network_adapter_esp32c6_${HOSTED_C6_EXPECTED_VERSION}.bin")
endif()

if(HOSTED_C6_FW_BIN)
    set(HOSTED_C6_FW_EMBED "${HOSTED_C6_FW_EMBED_DIR}/hosted_c6_fw.bin")
    # These boards already link zlib. Matching C6 versions skip decompression.
    if(CONFIG_APP_FEATURE_VOICE_ASSISTANT OR CONFIG_APP_PANEL_VARIANT_TAB5_1280 OR CONFIG_APP_PANEL_VARIANT_10INCH_JC)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${HOSTED_C6_FW_BIN}" "${CMAKE_SOURCE_DIR}/tools/pack_c6_image.py")
        execute_process(COMMAND "${PYTHON}" "${CMAKE_SOURCE_DIR}/tools/pack_c6_image.py"
            "${HOSTED_C6_FW_BIN}" "${HOSTED_C6_FW_EMBED}" RESULT_VARIABLE HOSTED_C6_PACK_RESULT)
        if(NOT HOSTED_C6_PACK_RESULT EQUAL 0)
            message(FATAL_ERROR "Could not validate and compress the C6 firmware image")
        endif()
        target_sources(${COMPONENT_LIB} PRIVATE "net/c6_image.c")
        idf_component_optional_requires(PRIVATE zlib)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_HOSTED_C6_FW_COMPRESSED=1)
    else()
        configure_file("${HOSTED_C6_FW_BIN}" "${HOSTED_C6_FW_EMBED}" COPYONLY)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_HOSTED_C6_FW_COMPRESSED=0)
    endif()
    target_add_binary_data(${COMPONENT_LIB} "${HOSTED_C6_FW_EMBED}" BINARY)
    set(APP_HAVE_HOSTED_C6_FW_IMAGE 1)
    message(STATUS "Embedding ESP-Hosted C6 firmware image: ${HOSTED_C6_FW_BIN}")
elseif(CONFIG_ESP_HOSTED)
    message(WARNING
        "No ESP-Hosted C6 firmware image found in release/. "
        "Runtime C6 auto-update will be skipped until a release image is provided.")
endif()

target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_HAVE_HOSTED_C6_FW_IMAGE=${APP_HAVE_HOSTED_C6_FW_IMAGE})
target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_HOSTED_C6_EXPECTED_VERSION="${HOSTED_C6_EXPECTED_VERSION}")

set(SPLASH_HOUSE_IMAGE_SOURCE "${CMAKE_CURRENT_LIST_DIR}/ui/assets/splash_house_image.c")
if(EXISTS "${SPLASH_HOUSE_IMAGE_SOURCE}")
    target_sources(${COMPONENT_LIB} PRIVATE "${SPLASH_HOUSE_IMAGE_SOURCE}")
endif()

set(SPLASH_SMART86_BETTA_SOURCE "${CMAKE_CURRENT_LIST_DIR}/ui/assets/SMART86OS_Betta.c")
set(SPLASH_SMART86_BETTA_PNG "${CMAKE_CURRENT_LIST_DIR}/ui/assets/SMART86OS_Betta.png")
set(SPLASH_SMART86_BETTA_PNG_SOURCE "${CMAKE_CURRENT_LIST_DIR}/ui/assets/SMART86OS_Betta_png.c")
set(SPLASH_SMART86_BETTA_AVAILABLE 0)
if(CONFIG_APP_PANEL_VARIANT_S3_480 AND NOT CONFIG_APP_PANEL_S3_WS4)
    # Decode and resize offline. Boot and OTA draw directly from the mapped image.
    set(guition_logo "${CMAKE_CURRENT_LIST_DIR}/ui/assets/SMART86OS_Betta_s3.rgb565")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${guition_logo}")
    file(SIZE "${guition_logo}" logo_size)
    if(NOT logo_size EQUAL 47360)
        message(FATAL_ERROR "Expected a 160 x 148 RGB565 Guition logo")
    endif()
    target_add_binary_data(${COMPONENT_LIB} "${guition_logo}" BINARY)
    target_sources(${COMPONENT_LIB} PRIVATE "ui/assets/SMART86OS_Betta_s3.c")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_GUITION_NATIVE_LOGO=1)
    set(SPLASH_SMART86_BETTA_AVAILABLE 1)
elseif(EXISTS "${SPLASH_SMART86_BETTA_PNG}" AND EXISTS "${SPLASH_SMART86_BETTA_PNG_SOURCE}" AND CONFIG_LV_USE_LODEPNG)
    # The descriptor must track the embedded length even on an incremental build.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${SPLASH_SMART86_BETTA_PNG}")
    file(SIZE "${SPLASH_SMART86_BETTA_PNG}" SPLASH_SMART86_BETTA_PNG_SIZE)
    target_add_binary_data(${COMPONENT_LIB} "${SPLASH_SMART86_BETTA_PNG}" BINARY)
    target_sources(${COMPONENT_LIB} PRIVATE "${SPLASH_SMART86_BETTA_PNG_SOURCE}")
    set_property(SOURCE "${SPLASH_SMART86_BETTA_PNG_SOURCE}" APPEND PROPERTY
        COMPILE_DEFINITIONS SMART86OS_BETTA_PNG_SIZE=${SPLASH_SMART86_BETTA_PNG_SIZE})
    set(SPLASH_SMART86_BETTA_AVAILABLE 1)
elseif(EXISTS "${SPLASH_SMART86_BETTA_SOURCE}")
    target_sources(${COMPONENT_LIB} PRIVATE "${SPLASH_SMART86_BETTA_SOURCE}")
    set(SPLASH_SMART86_BETTA_AVAILABLE 1)
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_HAVE_SMART86OS_BETTA_IMAGE=${SPLASH_SMART86_BETTA_AVAILABLE})

# Colored weather icons (Meteocons, MIT) as embedded PNGs for the weather tile's
# column view. Used only if the whole set is present and PNG decoding is on.
set(WEATHER_PNG_DIR "${CMAKE_CURRENT_LIST_DIR}/ui/assets/weather")
set(WEATHER_PNG_IDS clear_day clear_night partly_cloudy_day partly_cloudy_night overcast fog hail thunderstorms thunderstorms_rain rain extreme_rain snow sleet wind extreme)
set(APP_HAVE_WEATHER_PNG_ICONS 0)
if(CONFIG_LV_USE_LODEPNG)
    set(WEATHER_PNG_ALL_PRESENT TRUE)
    foreach(WEATHER_PNG_ID IN LISTS WEATHER_PNG_IDS)
        foreach(WEATHER_PNG_SIZE 64 112)
            if(NOT EXISTS "${WEATHER_PNG_DIR}/wxicon_${WEATHER_PNG_ID}_${WEATHER_PNG_SIZE}.png")
                set(WEATHER_PNG_ALL_PRESENT FALSE)
            endif()
        endforeach()
    endforeach()
    if(WEATHER_PNG_ALL_PRESENT AND EXISTS "${WEATHER_PNG_DIR}/weather_icons.c")
        foreach(WEATHER_PNG_ID IN LISTS WEATHER_PNG_IDS)
            foreach(WEATHER_PNG_SIZE 64 112)
                target_add_binary_data(${COMPONENT_LIB}
                    "${WEATHER_PNG_DIR}/wxicon_${WEATHER_PNG_ID}_${WEATHER_PNG_SIZE}.png" BINARY)
            endforeach()
        endforeach()
        target_sources(${COMPONENT_LIB} PRIVATE "${WEATHER_PNG_DIR}/weather_icons.c")
        set(APP_HAVE_WEATHER_PNG_ICONS 1)
    endif()
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_HAVE_WEATHER_PNG_ICONS=${APP_HAVE_WEATHER_PNG_ICONS})

set(LIGHT_TEMP_BUTTON_IMAGE_SOURCE "${CMAKE_CURRENT_LIST_DIR}/ui/assets/Temp.c")
set(LIGHT_RGB_BUTTON_IMAGE_SOURCE "${CMAKE_CURRENT_LIST_DIR}/ui/assets/RGB.c")
set(LIGHT_RGB_SLIDER_IMAGE_SOURCE "${CMAKE_CURRENT_LIST_DIR}/ui/assets/visiblecolor.c")
if(CONFIG_APP_FEATURE_VOICE_ASSISTANT)
    set(LIGHT_TEMP_BUTTON_IMAGE_SOURCE "${PACKED_IMAGES_DIR}/Temp.c")
    set(LIGHT_RGB_BUTTON_IMAGE_SOURCE "${PACKED_IMAGES_DIR}/RGB.c")
    set(LIGHT_RGB_SLIDER_IMAGE_SOURCE "${PACKED_IMAGES_DIR}/visiblecolor.c")
endif()
set(LIGHT_COLOR_BUTTON_IMAGES_AVAILABLE 0)
set(LIGHT_RGB_SLIDER_IMAGE_AVAILABLE 0)
if(EXISTS "${LIGHT_TEMP_BUTTON_IMAGE_SOURCE}" AND EXISTS "${LIGHT_RGB_BUTTON_IMAGE_SOURCE}")
    target_sources(${COMPONENT_LIB} PRIVATE "${LIGHT_TEMP_BUTTON_IMAGE_SOURCE}" "${LIGHT_RGB_BUTTON_IMAGE_SOURCE}")
    set(LIGHT_COLOR_BUTTON_IMAGES_AVAILABLE 1)
endif()
if(EXISTS "${LIGHT_RGB_SLIDER_IMAGE_SOURCE}")
    target_sources(${COMPONENT_LIB} PRIVATE "${LIGHT_RGB_SLIDER_IMAGE_SOURCE}")
    set(LIGHT_RGB_SLIDER_IMAGE_AVAILABLE 1)
endif()
target_compile_definitions(
    ${COMPONENT_LIB}
    PRIVATE
        APP_HAVE_LIGHT_COLOR_BUTTON_IMAGES=${LIGHT_COLOR_BUTTON_IMAGES_AVAILABLE}
        APP_HAVE_LIGHT_RGB_SLIDER_IMAGE=${LIGHT_RGB_SLIDER_IMAGE_AVAILABLE})

# Every text, symbol, icon and emoji is rendered at run time by lv_tiny_ttf from five committed subsets,
# see ui/text_font.c and tools/generate_widget_fonts.py. No bitmap font is compiled any more.
if(CONFIG_APP_FEATURE_VOICE_ASSISTANT)
    set(FONT_DIR "${CMAKE_CURRENT_LIST_DIR}/ui/fonts")
    set(PACKED_FONT_DIR "${CMAKE_CURRENT_BINARY_DIR}/packed_fonts")
    foreach(stem poppins_medium poppins_bold mdi noto_emoji noto_cjk)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${FONT_DIR}/${stem}_subset.ttf" "${FONT_DIR}/${stem}_subset.ttf.zlib")
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/tools/pack_ui_fonts.py" "${CMAKE_SOURCE_DIR}/tools/generate_widget_fonts.py")
    execute_process(COMMAND "${PYTHON}" "${CMAKE_SOURCE_DIR}/tools/pack_ui_fonts.py"
        "${FONT_DIR}" "${PACKED_FONT_DIR}" COMMAND_ERROR_IS_FATAL ANY)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${PACKED_FONT_DIR}")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_TTF_COMPRESSED=1)
    target_sources(${COMPONENT_LIB} PRIVATE "ui/font_data.c")
    idf_component_optional_requires(PRIVATE zlib)
else()
    target_sources(${COMPONENT_LIB} PRIVATE
        "ui/fonts/ttf_poppins_data.c" "ui/fonts/ttf_poppins_bold_data.c"
        "ui/fonts/ttf_mdi_data.c" "ui/fonts/ttf_emoji_data.c" "ui/fonts/ttf_cjk_data.c")
endif()

set(APP_UI_WEATHER_LOTTIE_ASSETS 0)
set(APP_UI_BETTA_LOTTIE_ASSET 0)
if(CONFIG_LV_USE_LOTTIE)
    set(APP_UI_WEATHER_LOTTIE_ASSETS 1)
    set(WEATHER_LOTTIE_DIR "${CMAKE_CURRENT_LIST_DIR}/ui/weather_icons/fill/lottie")
    set(WEATHER_LOTTIE_EMBEDS
        "clear-day:clear_day"
        "clear-night:clear_night"
        "cloudy:cloudy"
        "fog:fog"
        "hail:hail"
        "partly-cloudy-day:partly_cloudy_day"
        "partly-cloudy-night:partly_cloudy_night"
        "sleet:sleet"
        "wind:wind"
        "overcast-day:overcast_day"
        "extreme:extreme"
        "extreme-rain:extreme_rain"
        "rain:rain"
        "snow:snow"
        "thunderstorms:thunderstorms"
        "thunderstorms-rain:thunderstorms_rain")

    if(NOT IS_DIRECTORY "${WEATHER_LOTTIE_DIR}")
        # The animated icons are not part of this repository (main/ui/weather_icons/UPSTREAM_LINK.txt):
        # expected, the static PNG weather icons are used instead.
        set(WEATHER_LOTTIE_EMBEDS "")
        set(APP_UI_WEATHER_LOTTIE_ASSETS 0)
        message(STATUS "Weather lottie assets not present, using the static PNG weather icons")
    endif()

    foreach(WEATHER_LOTTIE_PAIR IN LISTS WEATHER_LOTTIE_EMBEDS)
        string(REPLACE ":" ";" WEATHER_LOTTIE_PARTS "${WEATHER_LOTTIE_PAIR}")
        list(GET WEATHER_LOTTIE_PARTS 0 WEATHER_LOTTIE_SRC_STEM)
        list(GET WEATHER_LOTTIE_PARTS 1 WEATHER_LOTTIE_DST_STEM)

        set(WEATHER_LOTTIE_SRC_FILE "${WEATHER_LOTTIE_DIR}/${WEATHER_LOTTIE_SRC_STEM}.json")
        set(WEATHER_LOTTIE_EMBED_FILE "${CMAKE_CURRENT_BINARY_DIR}/weather_${WEATHER_LOTTIE_DST_STEM}.json")
        if(EXISTS "${WEATHER_LOTTIE_SRC_FILE}")
            configure_file("${WEATHER_LOTTIE_SRC_FILE}" "${WEATHER_LOTTIE_EMBED_FILE}" COPYONLY)
            target_add_binary_data(${COMPONENT_LIB} "${WEATHER_LOTTIE_EMBED_FILE}" TEXT)
        else()
            set(APP_UI_WEATHER_LOTTIE_ASSETS 0)
            message(WARNING "Missing weather lottie asset: ${WEATHER_LOTTIE_SRC_FILE}")
        endif()
    endforeach()

    # Easter-egg betta fish lottie (shown after 7 taps on the nav-bar home button); opt-in, see Kconfig.
    if(CONFIG_APP_BETTA_EASTER_EGG)
    set(BETTA_LOTTIE_SRC_FILE "${CMAKE_CURRENT_LIST_DIR}/ui/assets/betta.json")
    set(BETTA_LOTTIE_EMBED_FILE "${CMAKE_CURRENT_BINARY_DIR}/betta.json")
    if(EXISTS "${BETTA_LOTTIE_SRC_FILE}")
        configure_file("${BETTA_LOTTIE_SRC_FILE}" "${BETTA_LOTTIE_EMBED_FILE}" COPYONLY)
        target_add_binary_data(${COMPONENT_LIB} "${BETTA_LOTTIE_EMBED_FILE}" TEXT)
        set(APP_UI_BETTA_LOTTIE_ASSET 1)
    else()
        message(WARNING "Missing betta lottie asset: ${BETTA_LOTTIE_SRC_FILE}")
    endif()
    endif()
endif()

target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_UI_WEATHER_LOTTIE_ASSETS=${APP_UI_WEATHER_LOTTIE_ASSETS})
target_compile_definitions(${COMPONENT_LIB} PRIVATE APP_UI_BETTA_LOTTIE_ASSET=${APP_UI_BETTA_LOTTIE_ASSET})

# Keep strict warnings in project code, but silence an upstream ThorVG warning in lvgl.
if(TARGET __idf_lvgl__lvgl)
    target_compile_options(__idf_lvgl__lvgl PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wno-type-limits>)
endif()

# Recompile build_stamp.c on every build so /api/version reports the real build time.
if(CONFIG_APP_PANEL_VARIANT_S3_480)
    # Tie the effective compiler header to the linked application, even after
    # copying a matched binary/ELF pair between same-version build trees.
    set(s3_config_header "${CMAKE_BINARY_DIR}/config/sdkconfig.h")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${s3_config_header}")
    file(SHA256 "${s3_config_header}" s3_header_sha256)
    set_property(SOURCE "build_stamp.c" APPEND PROPERTY
        COMPILE_DEFINITIONS "APP_S3_CONFIG_SHA256=\"${s3_header_sha256}\"")
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=app_s3_config_stamp")
endif()
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    add_custom_target(app_touch_build_stamp
        COMMAND ${CMAKE_COMMAND} -E touch "${CMAKE_CURRENT_LIST_DIR}/build_stamp.c")
    add_dependencies(${COMPONENT_LIB} app_touch_build_stamp)
endif()

if(CONFIG_APP_PANEL_VARIANT_4INCH_720 OR CONFIG_APP_PANEL_VARIANT_10INCH_JC)
    idf_component_optional_requires(PRIVATE espressif__esp_codec_dev)
endif()

if(CONFIG_APP_PANEL_VARIANT_TAB5_1280)
    idf_component_optional_requires(PRIVATE espressif__bmi270)
endif()
