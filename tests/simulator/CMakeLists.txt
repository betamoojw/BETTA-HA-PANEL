# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
cmake_minimum_required(VERSION 3.21)
project(betta_widget_simulator C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(REPO_ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
get_filename_component(REPO_ROOT "${REPO_ROOT}" ABSOLUTE)
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(OTTO_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/otto_assets.c")
file(GLOB OTTO_INPUTS "${REPO_ROOT}/main/ui/assets/otto/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${OTTO_INPUTS} "${REPO_ROOT}/tools/generate_otto_assets.py")
execute_process(COMMAND ${Python3_EXECUTABLE} "${REPO_ROOT}/tools/generate_otto_assets.py" --embed "${OTTO_SOURCE}" COMMAND_ERROR_IS_FATAL ANY)

set(SIM_VARIANT "panel4" CACHE STRING "Panel geometry: panel4, panel10, paneljc, paneljc-v2, tab5, panels3, panels3-ws4")
set_property(CACHE SIM_VARIANT PROPERTY STRINGS panel4 panel10 paneljc paneljc-v2 tab5 panels3 panels3-ws4)
if(SIM_VARIANT MATCHES "^panels3(-ws4)?$")
    set(SIM_VARIANT_DEFINE CONFIG_APP_PANEL_VARIANT_S3_480=1)
    if(SIM_VARIANT STREQUAL "panels3-ws4")
        list(APPEND SIM_VARIANT_DEFINE CONFIG_APP_PANEL_S3_WS4=1)
    endif()
elseif(SIM_VARIANT STREQUAL "panel4")
    set(SIM_VARIANT_DEFINE CONFIG_APP_PANEL_VARIANT_4INCH_720=1)
elseif(SIM_VARIANT STREQUAL "panel10")
    set(SIM_VARIANT_DEFINE CONFIG_APP_PANEL_VARIANT_10INCH_1280=1)
elseif(SIM_VARIANT STREQUAL "paneljc" OR SIM_VARIANT STREQUAL "paneljc-v2")
    set(SIM_VARIANT_DEFINE CONFIG_APP_PANEL_VARIANT_10INCH_JC=1)
elseif(SIM_VARIANT STREQUAL "tab5")
    set(SIM_VARIANT_DEFINE CONFIG_APP_PANEL_VARIANT_TAB5_1280=1)
else()
    message(FATAL_ERROR "Unknown SIM_VARIANT: ${SIM_VARIANT}")
endif()

# Prefer the exact LVGL sources resolved by the ESP-IDF component manager.
# A fresh checkout can fetch the corresponding upstream release on first use.
set(SIM_LVGL_DIR "${REPO_ROOT}/managed_components/lvgl__lvgl" CACHE PATH "LVGL 9.6 source tree")
if(NOT EXISTS "${SIM_LVGL_DIR}/CMakeLists.txt")
    include(FetchContent)
    FetchContent_Declare(sim_lvgl
        GIT_REPOSITORY https://github.com/lvgl/lvgl.git
        GIT_TAG v9.6.1
        GIT_SHALLOW TRUE)
    FetchContent_GetProperties(sim_lvgl)
    if(NOT sim_lvgl_POPULATED)
        FetchContent_Populate(sim_lvgl)
    endif()
    set(SIM_LVGL_DIR "${sim_lvgl_SOURCE_DIR}")
endif()

set(SIM_CJSON_DIR "${REPO_ROOT}/managed_components/espressif__cjson/cJSON" CACHE PATH "cJSON source directory")
if(NOT EXISTS "${SIM_CJSON_DIR}/cJSON.c")
    include(FetchContent)
    FetchContent_Declare(sim_cjson
        GIT_REPOSITORY https://github.com/DaveGamble/cJSON.git
        GIT_TAG v1.7.19
        GIT_SHALLOW TRUE)
    FetchContent_GetProperties(sim_cjson)
    if(NOT sim_cjson_POPULATED)
        FetchContent_Populate(sim_cjson)
    endif()
    set(SIM_CJSON_DIR "${sim_cjson_SOURCE_DIR}")
endif()

# The host is an independent CMake project. It does not use esp_lvgl_port,
# ESP-IDF, board display drivers, or a firmware sdkconfig.
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_LIST_DIR}/lv_conf.h" CACHE PATH "" FORCE)
set(LV_BUILD_INSTALL OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_SDL ON CACHE BOOL "" FORCE)
set(LV_FETCH_DEPENDENCIES OFF CACHE BOOL "" FORCE)
add_subdirectory("${SIM_LVGL_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/lvgl")
# Screenshot checks use SDL's headless dummy driver, which has no GPU renderer.
set_property(SOURCE "${SIM_LVGL_DIR}/src/drivers/sdl/lv_sdl_sw.c" DIRECTORY "${SIM_LVGL_DIR}"
    APPEND PROPERTY COMPILE_DEFINITIONS LV_SDL_ACCELERATED=0)
find_package(SDL2 CONFIG REQUIRED)

add_library(sim_cjson STATIC "${SIM_CJSON_DIR}/cJSON.c")
target_include_directories(sim_cjson PUBLIC "${SIM_CJSON_DIR}")

set(WIDGET_LOADER_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/widget_loader_fixture.h")
add_custom_command(OUTPUT "${WIDGET_LOADER_FIXTURE}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_LIST_DIR}/generate_widget_loader_fixture.py" "${WIDGET_LOADER_FIXTURE}"
    DEPENDS generate_widget_loader_fixture.py generate_panel10_lock_fixture.py
        "${REPO_ROOT}/main/ui/ui_runtime.c" "${REPO_ROOT}/tests/knx/sensor-layout.json"
    VERBATIM)
set_source_files_properties(knx_controls_regression.c PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_BINARY_DIR}")
add_executable(betta-widget-sim
    "${WIDGET_LOADER_FIXTURE}"
    "${REPO_ROOT}/main/ui/display_geometry.c"
    "${REPO_ROOT}/main/layout/layout_orientation.c"
    simulator.c
    simulator_frame.c
    typography_dump.c
    host_adapters.c
    camera_stream_stub.c
    room_air_regression.c
  controls_regression.c
    knx_controls_regression.c
  alarm_panel_regression.c
    weather_now_regression.c
    popup_contract_regression.c
    camera_regression.c
    wallbox_regression.c
    bambu_regression.c
    history_regression.c
    energy_regression.c
    font_budget_regression.c
    notification_regression.c
    page_transition_regression.c
    flip_clock_regression.c
    popup_transition_regression.c
    screen_settings_regression.c
    license_warning_regression.c
    alert_center_regression.c
    "${REPO_ROOT}/main/settings/brightness_model.c"
    price_regression.c
    chart_refresh_regression.c
    car_refresh_regression.c
    parqet_regression.c
    pages_stubs.c
    sim_clock.c
    "${REPO_ROOT}/main/build_stamp.c"
    "${REPO_ROOT}/main/net/wifi_signal_level.c"
    "${REPO_ROOT}/main/layout/widget_types.c"
    "${REPO_ROOT}/main/layout/room_air_slots.c"
        "${REPO_ROOT}/main/ui/widgets/room_air_model.c"
        "${REPO_ROOT}/main/ui/widgets/w_room_air.c"
        "${REPO_ROOT}/main/layout/bambu_printer_slots.c"
    "${REPO_ROOT}/main/layout/evcc_slots.c"
    "${REPO_ROOT}/main/ui/widgets/w_empty_tile.c"
    "${REPO_ROOT}/main/ui/widgets/w_sensor.c"
    "${REPO_ROOT}/main/ui/widgets/w_sensor_list.c"
    "${REPO_ROOT}/main/ui/widgets/w_button.c"
    "${REPO_ROOT}/main/ui/widgets/w_slider.c"
    "${REPO_ROOT}/main/ui/widgets/w_gauge.c"
    "${REPO_ROOT}/main/ui/widgets/w_graph.c"
    "${REPO_ROOT}/main/ui/graph_history_feed.c"
    "${REPO_ROOT}/main/util/history_feed_policy.c"
    "${REPO_ROOT}/main/ui/widgets/w_light_tile.c"
    "${REPO_ROOT}/main/ui/widgets/w_heating_tile.c"
    "${REPO_ROOT}/main/ui/widgets/w_cover.c"
    "${REPO_ROOT}/main/ui/widgets/w_fan.c"
    "${REPO_ROOT}/main/ui/widgets/w_contact.c"
    "${REPO_ROOT}/main/ui/widgets/w_scene.c"
    "${REPO_ROOT}/main/ui/widgets/w_select.c"
    "${REPO_ROOT}/main/ui/widgets/w_datetime.c"
    "${REPO_ROOT}/main/ui/ui_history_popup.c"
    "${REPO_ROOT}/main/ui/ui_evcc_sessions_view.c"
    "${REPO_ROOT}/main/ui/ui_days_view.c"
    "${REPO_ROOT}/main/ha/ha_history_reduce.c"
    "${REPO_ROOT}/main/ha/ha_history_stats.c"
    "${REPO_ROOT}/main/ha/ha_price_series.c"
    "${REPO_ROOT}/main/ha/parqet_portfolio.c"
    "${REPO_ROOT}/main/ha/parqet_performance.c"
    "${REPO_ROOT}/tests/simulator/parqet_request_sim.c"
    "${REPO_ROOT}/main/ha/ha_attr_serialize.c"
    "${REPO_ROOT}/main/ui/ui_option_picker.c"
    "${REPO_ROOT}/main/ha/ha_select_options.c"
    "${REPO_ROOT}/main/ha/ha_evcc_value.c"
    "${REPO_ROOT}/main/ha/ha_evcc_vehicle_names.c"
    "${REPO_ROOT}/main/ha/ha_evcc_sessions.c"
    "${REPO_ROOT}/main/ha/ha_control_options.c"
    "${REPO_ROOT}/main/ha/ha_datetime_value.c"
    "${REPO_ROOT}/main/ha/ha_timestamp_format.c"
    "${REPO_ROOT}/main/ha/ha_sensor_value.c"
    "${REPO_ROOT}/main/ui/widgets/w_lock.c"
    "${REPO_ROOT}/main/ui/widgets/w_alarm.c"
    "${REPO_ROOT}/main/ui/widgets/w_alarm_panel.c"
    "${REPO_ROOT}/main/layout/alarm_panel_config.c"
    "alarm_panel_stub.c"
    "${REPO_ROOT}/main/ui/ui_pin_pad.c"
    "${REPO_ROOT}/main/ui/widgets/w_energy_timeline.c"
    "${REPO_ROOT}/main/ui/ui_energy_timeline_popup.c"
    "${REPO_ROOT}/main/ha/energy_timeline_model.c"
    "${CMAKE_CURRENT_LIST_DIR}/energy_timeline_stub.c"
    "${REPO_ROOT}/main/ha/ha_lock_state.c"
    "${REPO_ROOT}/main/ha/ha_alarm_state.c"
    "${REPO_ROOT}/main/ui/widgets/w_binary.c"
    "${REPO_ROOT}/main/ui/ui_popup.c"
    "${REPO_ROOT}/main/ui/ui_sonos_alarm.c"
    "${REPO_ROOT}/main/ui/ui_camera_view.c"
    "${REPO_ROOT}/main/ui/ui_widget_factory.c"
    "${REPO_ROOT}/main/ui/ui_pages.c"
    "${REPO_ROOT}/main/ui/ui_license_warning.c"
    "${REPO_ROOT}/main/ui/ui_flip_clock.c"
    "${REPO_ROOT}/main/ui/ui_transition.c"
    "${REPO_ROOT}/main/ui/ui_screen_settings.c"
    "${REPO_ROOT}/main/settings/display_clock.c"
    "${REPO_ROOT}/main/util/panel_date.c"
    "${REPO_ROOT}/main/settings/screen_settings_model.c"
    "${REPO_ROOT}/main/net/timezone_catalog.c"
    "${REPO_ROOT}/main/ui/ui_conn_popup.c"
    "${REPO_ROOT}/main/ui/ui_alert_center.c"
    "${REPO_ROOT}/main/xiaozhi/xiaozhi_ui.c"
    "${REPO_ROOT}/main/xiaozhi/xiaozhi_dialog.c"
    "${OTTO_SOURCE}"
    "${REPO_ROOT}/main/ui/alert_policy.c"
    "${REPO_ROOT}/main/ha/ha_auth_state.c"
    "${REPO_ROOT}/main/ui/nav_layout.c"
    "${REPO_ROOT}/main/ui/ui_house_page.c"
    "${REPO_ROOT}/main/ui/ui_energy_page.c"
    "${REPO_ROOT}/main/ui/ui_notification_popup.c"
    "${REPO_ROOT}/main/ui/ui_boot_splash.c"
    "${REPO_ROOT}/main/ui/ui_ota_progress.c"
    "${REPO_ROOT}/main/ui/ui_wifi_setup_screen.c"
    "${REPO_ROOT}/main/net/wifi_qr.c"
    "${REPO_ROOT}/main/drivers/chime.c"
    "${REPO_ROOT}/main/util/chime_synth.c"
    "${REPO_ROOT}/main/util/entity_id.c"
    "${REPO_ROOT}/main/util/distance_units.c"
    "${REPO_ROOT}/main/util/iso_time.c"
    "${REPO_ROOT}/main/util/json_util.c"
    "${REPO_ROOT}/main/util/room_extra.c"
    "${REPO_ROOT}/main/util/chart_scale.c"
    "${REPO_ROOT}/main/ui/widgets/w_room.c"
    "${REPO_ROOT}/main/ui/widgets/w_room_controls.c"
    "${REPO_ROOT}/main/ui/widgets/w_climate.c"
    "${REPO_ROOT}/main/ui/widgets/w_sonos_favorites.c"
    "${REPO_ROOT}/main/ui/widgets/w_media_player.c"
    "${REPO_ROOT}/main/ui/widgets/w_camera.c"
    "${REPO_ROOT}/main/ui/widgets/w_vacuum.c"
    "${REPO_ROOT}/main/ui/widgets/vacuum_controls.c"
    "${REPO_ROOT}/main/ui/widgets/vacuum_layout.c"
    "${REPO_ROOT}/main/ui/widgets/vacuum_map.c"
    "${REPO_ROOT}/main/ui/widgets/vacuum_position.c"
    "${REPO_ROOT}/main/ui/widgets/vacuum_state.c"
    "${REPO_ROOT}/main/ui/widgets/w_solar_forecast.c"
    "${REPO_ROOT}/main/ui/widgets/w_energy_price_forecast.c"
    "${REPO_ROOT}/main/ui/widgets/w_parqet_portfolio.c"
    "${REPO_ROOT}/main/ui/widgets/w_stock_quotes.c"
    "${REPO_ROOT}/main/ui/quote_history_feed.c"
    "${REPO_ROOT}/main/ha/ha_quote.c"
    "${REPO_ROOT}/main/ha/ha_quote_series.c"
    "${REPO_ROOT}/main/ui/widgets/w_car_widget.c"
    "${REPO_ROOT}/main/ui/widgets/w_todo.c"
    "${REPO_ROOT}/main/ui/widgets/w_bambu_printer.c"
    "${REPO_ROOT}/main/ui/widgets/w_wallbox_evcc.c"
    "${REPO_ROOT}/main/ui/widgets/bambu_printer_illustration.c"
    "${REPO_ROOT}/main/ui/widgets/bambu_printer_policy.c"
    "${REPO_ROOT}/main/ui/widgets/w_weather_tile.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_lottie.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_text.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_icon.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_values.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_forecast.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_layout.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_popup.c"
    "${REPO_ROOT}/main/ui/widgets/weather_tile_render.c"
    "${REPO_ROOT}/main/ui/widgets/weather_value_parse.c"
    "${REPO_ROOT}/main/ui/widgets/weather_condition_icon.c"
    "${REPO_ROOT}/main/ui/widgets/weather_now_view.c"
    "${REPO_ROOT}/main/ui/widgets/weather_hourly.c"
    "${REPO_ROOT}/main/ha/ha_weather_hourly.c"
    "${REPO_ROOT}/main/ui/assets/weather/weather_icons.c"
    "${REPO_ROOT}/main/ui/theme/theme_default.c"
    "${REPO_ROOT}/main/ui/theme/theme_palette.c"
    "${REPO_ROOT}/main/ui/theme/ui_style.c"
    "${REPO_ROOT}/main/ui/theme/ui_style_registry.c"
    "${REPO_ROOT}/main/ui/theme/matte_title.c"
    "${REPO_ROOT}/main/ui/theme/color_contrast.c"
    "${REPO_ROOT}/main/ha/ha_display_precision.c"
    "${REPO_ROOT}/main/ha/ha_light_capabilities.c"
    "${REPO_ROOT}/main/ui/ui_i18n.c"
    "${REPO_ROOT}/main/settings/i18n_store.c"
    "${REPO_ROOT}/main/util/atomic_file.c"
    "${REPO_ROOT}/main/ui/graph_history_store.c"
    "${REPO_ROOT}/main/ui/text_scale.c"
    "${REPO_ROOT}/main/ui/text_font.c"
    "${REPO_ROOT}/main/ui/reply_font_file.c"
    "${REPO_ROOT}/main/xiaozhi/xiaozhi_font_store.c"
    "${REPO_ROOT}/main/util/sha256_soft.c"
    "${REPO_ROOT}/main/ui/notification_text.c"
    "${REPO_ROOT}/main/ui/notification_markup.c"
    "${REPO_ROOT}/main/ui/notification_message.c"
    "${REPO_ROOT}/main/ui/notification_emoji.c"
    "${REPO_ROOT}/main/ui/fonts/notification_emoji_data.c"
    "${REPO_ROOT}/main/ui/fonts/mdi_font_registry.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_poppins_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_poppins_bold_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_mdi_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_cjk_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_emoji_data.c")
target_include_directories(betta-widget-sim PRIVATE
    "${REPO_ROOT}/main"
    "${CMAKE_CURRENT_LIST_DIR}/stubs")
target_compile_definitions(betta-widget-sim PRIVATE
    ${SIM_VARIANT_DEFINE}
    APP_HAVE_SMART86OS_BETTA_IMAGE=1
    APP_HAVE_WEATHER_PNG_ICONS=1
    BETTA_SIMULATOR=1
    XIAOZHI_FONT_TEST=1
    UI_FONTS_TEST_HOOKS=1
    SIM_WEATHER_ICON_DIR="${REPO_ROOT}/main/ui/assets/weather"
    SIM_DEFAULT_FIXTURE="${CMAKE_CURRENT_LIST_DIR}/demo.json")
target_compile_options(betta-widget-sim PRIVATE -Wall -Wextra -Werror -Wno-unused-parameter
    # time() reads BETTA_SIM_NOW when set (stubs/sim_clock.h)
    -include "${CMAKE_CURRENT_LIST_DIR}/stubs/sim_clock.h")
target_link_libraries(betta-widget-sim PRIVATE lvgl SDL2::SDL2 sim_cjson m)

add_executable(betta-remote-test remote_display_regression.c sim_clock.c
    "${REPO_ROOT}/main/ui/ui_remote_display.c")
target_include_directories(betta-remote-test PRIVATE "${CMAKE_CURRENT_LIST_DIR}/remote_stubs"
    "${REPO_ROOT}/main" "${CMAKE_CURRENT_LIST_DIR}/stubs")
target_compile_definitions(betta-remote-test PRIVATE CONFIG_APP_REMOTE_DISPLAY=1 ${SIM_VARIANT_DEFINE})
target_compile_options(betta-remote-test PRIVATE -Wall -Wextra -Werror -Wno-unused-parameter -UNDEBUG)
target_link_libraries(betta-remote-test PRIVATE lvgl SDL2::SDL2 m)
enable_testing()
# Windows execv can exit successfully before the simulator reports a failed check.
set(SIM_FIXED_CLOCK_EXEC
    "import subprocess, sys; sys.path.insert(0, sys.argv[1]); from generate_simulator_gallery import use_fixed_clock; use_fixed_clock(); sys.exit(subprocess.call(sys.argv[2:]))")
if(SIM_VARIANT MATCHES "^panels3(-ws4)?$")
    # The other CI variants run these regressions via simulator.sh.
    add_test(NAME knx-layout-and-controls COMMAND ${Python3_EXECUTABLE} -c "${SIM_FIXED_CLOCK_EXEC}"
        "${REPO_ROOT}/tools" "$<TARGET_FILE:betta-widget-sim>" --regression controls
        WORKING_DIRECTORY "${REPO_ROOT}")
    add_test(NAME energy-480x480 COMMAND ${Python3_EXECUTABLE} -c "${SIM_FIXED_CLOCK_EXEC}"
        "${REPO_ROOT}/tools" "$<TARGET_FILE:betta-widget-sim>" --regression energy
        WORKING_DIRECTORY "${REPO_ROOT}")
    set_tests_properties(knx-layout-and-controls energy-480x480 PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
endif()
add_test(NAME license-warning-lifecycle-and-layout
    COMMAND betta-widget-sim --regression license-warning --fixture "${CMAKE_CURRENT_LIST_DIR}/screen_settings.json")
set_tests_properties(license-warning-lifecycle-and-layout PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;BETTA_SIM_NOW=1792233000")
add_test(NAME weather-legacy-layout-compat
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_LIST_DIR}/weather_legacy_regression.py" $<TARGET_FILE:betta-widget-sim>)
add_test(NAME ota-progress-layout
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_LIST_DIR}/ota_layout_regression.py" $<TARGET_FILE:betta-widget-sim> "${SIM_VARIANT}")
foreach(board 4INCH_720 10INCH_1280 10INCH_JC TAB5_1280 S3_480)
    set(target "betta-geometry-${board}")
    add_executable(${target} orientation_geometry_regression.c
        "${REPO_ROOT}/main/ui/display_geometry.c"
        "${REPO_ROOT}/main/layout/layout_orientation.c"
        "${REPO_ROOT}/main/layout/widget_types.c")
    target_include_directories(${target} PRIVATE "${REPO_ROOT}/main" "${CMAKE_CURRENT_LIST_DIR}/stubs")
    target_compile_definitions(${target} PRIVATE CONFIG_APP_PANEL_VARIANT_${board}=1)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Werror -UNDEBUG)
    target_link_libraries(${target} PRIVATE sim_cjson m)
    add_test(NAME geometry-${board} COMMAND ${target})
endforeach()
add_executable(betta-rotation-test display_rotation_regression.c
    "${REPO_ROOT}/main/drivers/display_rotation.c")
target_include_directories(betta-rotation-test PRIVATE "${REPO_ROOT}/main")
target_compile_options(betta-rotation-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
target_link_libraries(betta-rotation-test PRIVATE lvgl SDL2::SDL2 m)
add_test(NAME display-cpu-rotation COMMAND betta-rotation-test)
add_test(NAME screen-settings-events-and-layout
    COMMAND betta-widget-sim --regression screen-settings --fixture "${CMAKE_CURRENT_LIST_DIR}/screen_settings.json")
set_tests_properties(screen-settings-events-and-layout PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;BETTA_SIM_NOW=real")
# Exercise the same fixed clock as scripts/check.sh, without duplicating its timestamp.
add_test(NAME screen-settings-fixed-clock-events-and-layout
    COMMAND ${Python3_EXECUTABLE} -c "${SIM_FIXED_CLOCK_EXEC}"
        "${REPO_ROOT}/tools" "$<TARGET_FILE:betta-widget-sim>"
        --regression screen-settings --fixture "${CMAKE_CURRENT_LIST_DIR}/screen_settings.json")
set_tests_properties(screen-settings-fixed-clock-events-and-layout PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
add_executable(betta-clock-test clock_protection_regression.c screenshot_regression.c sim_clock.c
    "${REPO_ROOT}/main/ui/ui_license_warning.c"
    "${REPO_ROOT}/main/ui/ui_flip_clock.c"
    "${REPO_ROOT}/main/ui/theme/theme_default.c"
    "${REPO_ROOT}/main/ui/theme/theme_palette.c"
    "${REPO_ROOT}/main/ui/theme/ui_style.c"
    "${REPO_ROOT}/main/ui/theme/ui_style_registry.c"
    "${REPO_ROOT}/main/ui/theme/matte_title.c"
    "${REPO_ROOT}/main/ui/theme/color_contrast.c"
    "${REPO_ROOT}/main/ui/text_font.c" "${REPO_ROOT}/main/ui/text_scale.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_poppins_data.c" "${REPO_ROOT}/main/ui/fonts/ttf_poppins_bold_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_mdi_data.c" "${REPO_ROOT}/main/ui/fonts/ttf_emoji_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_cjk_data.c"
    "${REPO_ROOT}/main/ui/ui_analog_clock.c"
    "${REPO_ROOT}/main/settings/display_clock.c"
    "${REPO_ROOT}/main/util/panel_date.c"
    "${REPO_ROOT}/main/settings/brightness_model.c"
    "${REPO_ROOT}/main/drivers/display_policy.c")
target_include_directories(betta-clock-test PRIVATE "${REPO_ROOT}/main" "${CMAKE_CURRENT_LIST_DIR}/stubs")
target_include_directories(betta-clock-test BEFORE PRIVATE "${CMAKE_CURRENT_LIST_DIR}/screenshot_stubs")
target_compile_definitions(betta-clock-test PRIVATE CONFIG_APP_PANEL_VARIANT_S3_480=1)
if(SIM_VARIANT MATCHES "^panels3(-ws4)?$")
    target_sources(betta-clock-test PRIVATE "${REPO_ROOT}/main/net/wifi_csi.c" "${REPO_ROOT}/main/net/wifi_csi_detector.c")
    target_compile_definitions(betta-clock-test PRIVATE WIFI_CSI_TEST CONFIG_IDF_TARGET_ESP32S3=1 CONFIG_ESP_WIFI_CSI_ENABLED=1
        CONFIG_SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY=1 CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE=4096)
    add_test(NAME wifi-csi-display-wake COMMAND betta-clock-test 480 480 --wifi-csi)
    set_tests_properties(wifi-csi-display-wake PROPERTIES TIMEOUT 30)
endif()
if(MINGW)
    # Clock and saver screenshot fixtures call localtime_r from MinGW's time.h.
    target_compile_definitions(betta-clock-test PRIVATE _POSIX_C_SOURCE=200809L)
endif()
target_compile_options(betta-clock-test PRIVATE -Wall -Wextra -Werror -Wno-unused-parameter -UNDEBUG)
target_link_libraries(betta-clock-test PRIVATE lvgl SDL2::SDL2 sim_cjson m)
add_test(NAME screenshot-bmp-dark COMMAND betta-clock-test 480 480 --bmp-regression flip dark_v2 matte)
add_test(NAME screenshot-bmp-panel10 COMMAND betta-clock-test 1280 800 --bmp-regression flip dark_v2 matte)
add_test(NAME screenshot-bmp-light COMMAND betta-clock-test 480 480 --bmp-regression flip light matte)
set_tests_properties(screenshot-bmp-dark screenshot-bmp-light screenshot-bmp-panel10 PROPERTIES TIMEOUT 30)
if(SIM_VARIANT STREQUAL "panel4" OR SIM_VARIANT STREQUAL "panel10")
    # The production JPEG handler shares a translation unit with PNG.
    find_package(ZLIB QUIET)
    if(ZLIB_FOUND)
        target_compile_definitions(betta-clock-test PRIVATE SIM_JPEG_RETRY)
        # Reuse the host's ESP JPEG driver headers without shadowing real LVGL.
        set_property(SOURCE screenshot_regression.c APPEND PROPERTY COMPILE_OPTIONS
            -idirafter "${REPO_ROOT}/tests/host/screenshot_stubs")
        target_link_libraries(betta-clock-test PRIVATE ZLIB::ZLIB)
        add_test(NAME screenshot-jpeg-retry COMMAND ${Python3_EXECUTABLE}
            "${CMAKE_CURRENT_LIST_DIR}/screenshot_jpeg_retry.py" $<TARGET_FILE:betta-clock-test>)
        set_tests_properties(screenshot-jpeg-retry PROPERTIES TIMEOUT 60)
    elseif(DEFINED ENV{CI})
        message(FATAL_ERROR "The screenshot-jpeg-retry CI regression requires zlib development files")
    else()
        message(STATUS "No zlib development files found, screenshot-jpeg-retry is unavailable")
    endif()
endif()
foreach(geometry "480;480" "720;720" "1280;800" "720;1280" "800;1280" "1280;720")
    list(GET geometry 0 clock_w)
    list(GET geometry 1 clock_h)
    add_test(NAME "clock-${clock_w}x${clock_h}" COMMAND betta-clock-test ${clock_w} ${clock_h})
endforeach()
add_executable(betta-xiaozhi-test xiaozhi_lifecycle_regression.c "${REPO_ROOT}/main/xiaozhi/xiaozhi_ui.c" "${REPO_ROOT}/main/xiaozhi/xiaozhi_dialog.c")
target_sources(betta-xiaozhi-test PRIVATE "${OTTO_SOURCE}" "${REPO_ROOT}/main/ui/ui_transition.c")
target_include_directories(betta-xiaozhi-test PRIVATE "${REPO_ROOT}/main" "${CMAKE_CURRENT_LIST_DIR}/stubs")
target_compile_definitions(betta-xiaozhi-test PRIVATE CONFIG_APP_FEATURE_VOICE_ASSISTANT=1)
target_compile_options(betta-xiaozhi-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
target_link_libraries(betta-xiaozhi-test PRIVATE lvgl SDL2::SDL2 m)
add_test(NAME xiaozhi-view-lifecycle COMMAND betta-xiaozhi-test)
set(PACKED_IMAGES_DIR "${CMAKE_CURRENT_BINARY_DIR}/packed_images")
set(PACKED_IMAGE_INPUTS "ui/assets/Temp.c" "ui/assets/RGB.c" "ui/assets/visiblecolor.c" "ui/fonts/notification_emoji_data.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${REPO_ROOT}/tools/pack_lvgl_images.py")
execute_process(COMMAND ${Python3_EXECUTABLE} "${REPO_ROOT}/tools/pack_lvgl_images.py"
    --output-dir "${PACKED_IMAGES_DIR}" COMMAND_ERROR_IS_FATAL ANY)
add_executable(betta-image-compression-test image_compression_regression.c)
foreach(image_source IN LISTS PACKED_IMAGE_INPUTS)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${REPO_ROOT}/main/${image_source}")
    get_filename_component(image_name "${image_source}" NAME)
    set(raw_wrapper "${PACKED_IMAGES_DIR}/raw_${image_name}")
    file(WRITE "${raw_wrapper}" "#define Temp raw_Temp\n#define Temp_map raw_Temp_map\n#define RGB raw_RGB\n#define RGB_map raw_RGB_map\n#define visiblecolor raw_visiblecolor\n#define visiblecolor_map raw_visiblecolor_map\n#define k_notification_emoji raw_k_notification_emoji\n#define k_notification_emoji_count raw_k_notification_emoji_count\n#include \"${REPO_ROOT}/main/${image_source}\"\n")
    target_sources(betta-image-compression-test PRIVATE "${raw_wrapper}" "${PACKED_IMAGES_DIR}/${image_name}")
endforeach()
target_include_directories(betta-image-compression-test PRIVATE "${REPO_ROOT}/main")
target_compile_options(betta-image-compression-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
target_link_libraries(betta-image-compression-test PRIVATE lvgl SDL2::SDL2 m)
add_test(NAME lossless-image-compression COMMAND betta-image-compression-test)
execute_process(COMMAND ${Python3_EXECUTABLE} "${REPO_ROOT}/tools/prepare_reply_font.py"
    --extract "${CMAKE_CURRENT_BINARY_DIR}/reply-font.ttf" RESULT_VARIABLE reply_font_result)
if(NOT reply_font_result EQUAL 0)
    message(FATAL_ERROR "Cannot extract the verified reply font")
endif()
add_executable(betta-reply-font-test reply_font_regression.c
    "${REPO_ROOT}/main/ui/text_font.c" "${REPO_ROOT}/main/ui/text_scale.c"
    "${REPO_ROOT}/main/ui/reply_font_file.c" "${REPO_ROOT}/main/xiaozhi/xiaozhi_font_store.c"
    "${REPO_ROOT}/main/util/sha256_soft.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_poppins_data.c" "${REPO_ROOT}/main/ui/fonts/ttf_poppins_bold_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_mdi_data.c" "${REPO_ROOT}/main/ui/fonts/ttf_emoji_data.c"
    "${REPO_ROOT}/main/ui/fonts/ttf_cjk_data.c")
target_include_directories(betta-reply-font-test PRIVATE "${REPO_ROOT}/main")
target_compile_definitions(betta-reply-font-test PRIVATE XIAOZHI_FONT_TEST=1)
target_compile_options(betta-reply-font-test PRIVATE -Wall -Wextra -Werror)
target_link_libraries(betta-reply-font-test PRIVATE lvgl SDL2::SDL2 m)
add_test(NAME xiaozhi-reply-font COMMAND betta-reply-font-test "${CMAKE_CURRENT_BINARY_DIR}/reply-font.ttf")
set(guition_logo "${REPO_ROOT}/main/ui/assets/SMART86OS_Betta_s3.rgb565")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${guition_logo}")
file(READ "${guition_logo}" guition_pixels HEX)
string(REGEX REPLACE "(..)" "0x\\1," guition_pixels "${guition_pixels}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/guition_pixels.c"
    CONTENT "const unsigned char _binary_SMART86OS_Betta_s3_rgb565_start[] = {${guition_pixels}};\n")
function(use_guition_logo target)
    target_sources(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/guition_pixels.c"
        "${REPO_ROOT}/main/ui/assets/SMART86OS_Betta_s3.c")
    target_compile_definitions(${target} PRIVATE APP_GUITION_NATIVE_LOGO=1)
endfunction()
if(SIM_VARIANT STREQUAL "panels3")
    use_guition_logo(betta-widget-sim)
else()
    target_sources(betta-widget-sim PRIVATE "${REPO_ROOT}/main/ui/assets/SMART86OS_Betta.c")
endif()
add_executable(betta-splash-test boot_splash_regression.c sim_clock.c
    "${REPO_ROOT}/main/ui/ui_boot_splash.c" "${REPO_ROOT}/main/ui/ui_license_warning.c"
    "${REPO_ROOT}/main/ui/ui_ota_progress.c")
use_guition_logo(betta-splash-test)
target_include_directories(betta-splash-test PRIVATE "${REPO_ROOT}/main" "${CMAKE_CURRENT_LIST_DIR}/stubs")
target_compile_definitions(betta-splash-test PRIVATE CONFIG_APP_PANEL_VARIANT_S3_480=1
    APP_HAVE_SMART86OS_BETTA_IMAGE=1)
target_compile_options(betta-splash-test PRIVATE -Wall -Wextra -Werror -Wno-unused-parameter)
target_link_libraries(betta-splash-test PRIVATE lvgl SDL2::SDL2 m)
add_test(NAME boot-splash-deferred-hide COMMAND betta-splash-test)

set(PANEL10_LOCK_FIXTURE "${CMAKE_CURRENT_BINARY_DIR}/panel10_lock_fixture.h")
add_custom_command(OUTPUT "${PANEL10_LOCK_FIXTURE}"
    COMMAND ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_LIST_DIR}/generate_panel10_lock_fixture.py" "${PANEL10_LOCK_FIXTURE}"
    DEPENDS generate_panel10_lock_fixture.py
        "${REPO_ROOT}/main/ha/ha_client.c" "${REPO_ROOT}/main/ui/ui_runtime.c"
        "${REPO_ROOT}/tools/apply_component_patches.py" "${REPO_ROOT}/tools/patch_websocket_transport.py"
    VERBATIM)
add_executable(betta-panel10-lock-test panel10_lock_regression.c "${PANEL10_LOCK_FIXTURE}"
    "${REPO_ROOT}/main/ui/alert_policy.c")
target_include_directories(betta-panel10-lock-test PRIVATE "${REPO_ROOT}/main"
    "${CMAKE_CURRENT_LIST_DIR}/stubs" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(betta-panel10-lock-test PRIVATE CONFIG_APP_PANEL_VARIANT_10INCH_1280=1)
if(MINGW)
    # The generated top-bar refresh code uses localtime_r from MinGW's time.h.
    target_compile_definitions(betta-panel10-lock-test PRIVATE _POSIX_C_SOURCE=200809L)
endif()
target_compile_options(betta-panel10-lock-test PRIVATE -Wall -Wextra -Werror -UNDEBUG)
target_link_libraries(betta-panel10-lock-test PRIVATE lvgl SDL2::SDL2 sim_cjson m)
add_test(NAME panel10-lock-recovery COMMAND betta-panel10-lock-test)
set_tests_properties(panel10-lock-recovery PROPERTIES TIMEOUT 10)

foreach(geometry "480;480" "720;720" "1280;800" "1280;720")
    list(GET geometry 0 remote_w)
    list(GET geometry 1 remote_h)
    foreach(mode RANGE 0 2)
        foreach(rotation RANGE 0 3)
            add_test(NAME "remote-${remote_w}x${remote_h}-${mode}-${rotation}"
                COMMAND betta-remote-test ${remote_w} ${remote_h} ${mode} ${rotation})
        endforeach()
    endforeach()
endforeach()

# the real top bar/navigation compiles with -Werror here; its wide-screen branch leaves a variable unused
set_source_files_properties("${REPO_ROOT}/main/ui/ui_pages.c" PROPERTIES COMPILE_OPTIONS "-Wno-unused-but-set-variable")

add_test(NAME alert-center-events-and-layout COMMAND betta-widget-sim --fixture "${CMAKE_CURRENT_LIST_DIR}/screen_settings.json" --regression alerts)

add_test(NAME page-transition-lifecycle COMMAND betta-widget-sim --fixture "${CMAKE_CURRENT_LIST_DIR}/screen_settings.json" --regression transitions)
set_tests_properties(page-transition-lifecycle PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
add_test(NAME popup-transition-lifecycle COMMAND betta-widget-sim --fixture "${CMAKE_CURRENT_LIST_DIR}/screen_settings.json" --regression popups)
set_tests_properties(popup-transition-lifecycle PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
