# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 Cpt_Kirk
# Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
# Modified 2026 by BetaMoojw
cmake_minimum_required(VERSION 3.16)

set(BETTAOS_RELEASE_VERSION "v0.9.3")
# A test build can report another version without editing this file: BETTA_VERSION=v0.9.1 scripts/build.sh <variant> reconfigure build
if(DEFINED ENV{BETTA_VERSION} AND NOT "$ENV{BETTA_VERSION}" STREQUAL "")
    set(BETTAOS_RELEASE_VERSION "$ENV{BETTA_VERSION}")
endif()

# sdkconfig.h is not yet generated here (top-level CMake runs before the
# application's kconfig). We infer the panel variant from the SDKCONFIG_DEFAULTS
# list so PROJECT_VER / project name reflect the target hardware.
set(_PV_SUFFIX "")
set(_PROJECT_NAME "betta-ha-panel")
set(_PANEL_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.panel4.yml")
foreach(_sdk ${SDKCONFIG_DEFAULTS})
    if(_sdk MATCHES "sdkconfig[.]defaults[.]panel86[.]v([13])$")
        set(_PV_SUFFIX "-86-v${CMAKE_MATCH_1}")
        if(CMAKE_MATCH_1 STREQUAL "1")
            set(_PROJECT_NAME "betta-ha-panel-86-v1")
        else()
            set(_PROJECT_NAME "betta-ha-panel-86-v3")
        endif()
        set(_PANEL_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.panel86.yml")
    elseif(_sdk MATCHES "sdkconfig[.]defaults[.]panels3(-ws4)?$")
        if(CMAKE_MATCH_1 STREQUAL "-ws4")
            set(_PV_SUFFIX "-s3-ws4")
            set(_PROJECT_NAME "betta-ha-panel-s3-ws4")
        else()
            set(_PV_SUFFIX "-s3")
            set(_PROJECT_NAME "betta-ha-panel-s3")
        endif()
        set(_PANEL_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.panels3.yml")
    elseif(_sdk MATCHES "panel10")
        set(_PV_SUFFIX "-10.1")
        set(_PROJECT_NAME "betta-ha-panel-10.1")
        set(_PANEL_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.panel10.yml")
    elseif(_sdk MATCHES "tab5")
        set(_PV_SUFFIX "-tab5")
        set(_PROJECT_NAME "betta-ha-panel-tab5")
        set(_PANEL_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.tab5.yml")
    elseif(_sdk MATCHES "paneljc\\.v2")
        # Must be checked before the plain "paneljc" branch below: both
        # sdkconfig.defaults.paneljc and sdkconfig.defaults.paneljc.v2 are
        # listed in SDKCONFIG_DEFAULTS for a V2 build (the .v2 overlay is
        # layered on top of the base paneljc one), and ".v2" also matches "paneljc" as a
        # substring, so this branch must win on that later iteration.
        set(_PV_SUFFIX "-jc-v2")
        set(_PROJECT_NAME "betta-ha-panel-jc-v2")
        set(_PANEL_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.paneljc.yml")
    elseif(_sdk MATCHES "paneljc")
        set(_PV_SUFFIX "-jc")
        set(_PROJECT_NAME "betta-ha-panel-jc")
        set(_PANEL_MANIFEST "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.paneljc.yml")
    endif()
endforeach()
# Every variant reports the same version; the variant is in the project name
# (and the board name), which is also what the OTA check compares.
set(PROJECT_VER "${BETTAOS_RELEASE_VERSION}")

# The IDF component manager does not support Kconfig-based rules in
# idf_component.yml, so we materialise the variant-specific manifest here,
# BEFORE project() runs. The generated main/idf_component.yml is a build
# artifact and is listed in .gitignore.
configure_file("${_PANEL_MANIFEST}"
               "${CMAKE_CURRENT_LIST_DIR}/main/idf_component.yml"
               COPYONLY)
message(STATUS "betta-ha-panel variant manifest: ${_PANEL_MANIFEST}")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# LVGL's compile-time default font is the small built-in unscii 8 (CONFIG_LV_USE_CUSTOM_FONT_DEFAULT): every text of the panel
# is an lv_tiny_ttf font made at run time (ui/text_font.c), which cannot be named in a constant expression. The UI sets the
# manager's meta font as the inherited text font of the screen, so a label without a font of its own is still readable.
# Kconfig cannot carry these C expressions, and LVGL itself needs them, so they are build-wide definitions.
set(_DEFAULT_FONT lv_font_unscii_8)
idf_build_set_property(COMPILE_DEFINITIONS "LV_FONT_DEFAULT=&${_DEFAULT_FONT}" APPEND)
idf_build_set_property(COMPILE_DEFINITIONS "LV_FONT_CUSTOM_DECLARE=LV_FONT_DECLARE(${_DEFAULT_FONT})" APPEND)
if(_PV_SUFFIX MATCHES "^-86-v[13]$")
    idf_build_set_property(DEPENDENCIES_LOCK dependencies.lock.panel86)
elseif(_PV_SUFFIX STREQUAL "-jc" OR _PV_SUFFIX STREQUAL "-jc-v2")
    # V1 and V2 share the same manifest/dependency set - only the display
    # driver's init table differs, gated at compile time via Kconfig.
    idf_build_set_property(DEPENDENCIES_LOCK dependencies.lock.paneljc)
elseif(_PV_SUFFIX MATCHES "^-s3(-ws4)?$")
    idf_build_set_property(DEPENDENCIES_LOCK dependencies.lock.panels3)
elseif(_PV_SUFFIX STREQUAL "-10.1")
    idf_build_set_property(DEPENDENCIES_LOCK dependencies.lock.panel10)
elseif(_PV_SUFFIX STREQUAL "-tab5")
    idf_build_set_property(DEPENDENCIES_LOCK dependencies.lock.tab5)
else()
    idf_build_set_property(DEPENDENCIES_LOCK dependencies.lock)
endif()

# Optional dependencies can make IDF solve again even with a matching manifest.
# Apply the selected lock before project() on every configure, including Ninja reruns.
idf_build_get_property(_panel_lock DEPENDENCIES_LOCK)
set(_lock_reader "${CMAKE_CURRENT_LIST_DIR}/tools/check_component_updates.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/${_panel_lock}" "${_lock_reader}")
execute_process(
    COMMAND "${PYTHON}" "${_lock_reader}" --constraints-from "${CMAKE_CURRENT_LIST_DIR}/${_panel_lock}"
    RESULT_VARIABLE _lock_result OUTPUT_VARIABLE _constraints OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT _lock_result EQUAL 0 OR NOT _constraints)
    message(FATAL_ERROR "Cannot pin components from ${_panel_lock}")
endif()
set(ENV{IDF_COMPONENT_CONSTRAINTS} "${_constraints}")
list(LENGTH _constraints _pin_count)
message(STATUS "Pinned ${_pin_count} registry components from ${_panel_lock}")
project(${_PROJECT_NAME})

# A cached sdkconfig overrides defaults. Never label an image for a different
# board or silicon family: the project name is also the OTA discriminator.
if(_PV_SUFFIX STREQUAL "-s3-ws4")
    if(NOT CONFIG_APP_PANEL_S3_WS4 OR NOT CONFIG_APP_PANEL_VARIANT_S3_480 OR
       NOT CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG OR NOT CONFIG_ESPTOOLPY_FLASHSIZE_16MB OR
       NOT CONFIG_SPIRAM_MODE_OCT OR NOT CONFIG_PARTITION_TABLE_CUSTOM_FILENAME STREQUAL "config/partitions.panels3.csv")
        message(FATAL_ERROR "Waveshare S3 config mismatch. Use a fresh panels3-ws4 build directory.")
    endif()
elseif(CONFIG_APP_PANEL_S3_WS4)
    message(FATAL_ERROR "ESP32-S3-Touch-LCD-4 requires the panels3-ws4 preset")
endif()
if(_PV_SUFFIX MATCHES "^-86-v[13]$")
    # A cached "no hook" choice overrides the default selected by the IP101 profile.
    if(NOT CONFIG_LWIP_HOOK_DNS_EXT_RESOLVE_CUSTOM)
        message(FATAL_ERROR "ETH-2RO requires the custom lwIP DNS hook. Use a fresh Panel86 build directory.")
    endif()
    if(NOT CONFIG_LWIP_SNTP_STARTUP_DELAY OR NOT CONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY EQUAL 1000 OR
       NOT CONFIG_LWIP_DNS_MAX_HOST_IP EQUAL 2 OR NOT CONFIG_LWIP_SNTP_MAX_SERVERS EQUAL 1)
        message(FATAL_ERROR "ETH-2RO boot SNTP settings are stale. Use a fresh Panel86 build directory.")
    endif()
    if(NOT CONFIG_APP_PANEL_86_ETH_2RO OR NOT CONFIG_APP_PANEL_VARIANT_4INCH_720 OR
       NOT CONFIG_APP_ETHERNET_IP101 OR NOT CONFIG_SPIRAM_MODE_HEX OR NOT CONFIG_ESPTOOLPY_FLASHSIZE_32MB OR
       (_PV_SUFFIX STREQUAL "-86-v1" AND NOT (CONFIG_ESP_REV_MIN_FULL EQUAL 100 AND
           CONFIG_ESP_REV_MAX_FULL EQUAL 199 AND CONFIG_SPIRAM_SPEED_200M)) OR
       (_PV_SUFFIX STREQUAL "-86-v3" AND NOT (CONFIG_ESP_REV_MIN_FULL EQUAL 300 AND
           CONFIG_ESP_REV_MAX_FULL EQUAL 399 AND CONFIG_SPIRAM_SPEED_250M)))
        message(FATAL_ERROR "ETH-2RO sdkconfig does not match ${_PROJECT_NAME}; use a fresh build directory")
    endif()
elseif(CONFIG_APP_PANEL_86_ETH_2RO)
    message(FATAL_ERROR "ETH-2RO requires the panel86-v1 or panel86-v3 preset")
endif()

# tools/apply_component_patches.py re-applies the small edits this project needs in components fetched
# into managed_components/ (a manifest change, or a build at a commit whose manifest differs from the
# lock, refetches and wipes them). This used to be a "run it by hand after a refetch" step; it now runs
# on every configure instead, right after project() has resolved this variant's manifest and the
# component manager has fetched accordingly. Idempotent (an edit already in place is left alone) and
# safe on a component this variant never fetches (skipped, not an error) -- see the script's own doc
# comment. A PATCHES entry whose place cannot be found any more (a component version moved it) is a
# real problem worth stopping the build for, not a warning to scroll past.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_LIST_DIR}/tools/apply_component_patches.py"
    "${CMAKE_CURRENT_LIST_DIR}/tools/patch_panel86_st7703.py")
execute_process(
    COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/tools/apply_component_patches.py"
    WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
    RESULT_VARIABLE _patch_result
)
if(NOT _patch_result EQUAL 0)
    message(FATAL_ERROR "tools/apply_component_patches.py reported a problem (see output above): "
                         "a component version likely moved the place of an edit -- adjust the script.")
endif()

# The component manager fetches BSPs inside project(). Their CMake requirements have already been
# expanded by the time source patches run above. Add the IDF 6 split drivers to the actual targets as
# well, so a first build from a clean checkout gets their include paths without a second configure.
if(TARGET __idf_waveshare__esp32_p4_wifi6_touch_lcd_4b)
    target_link_libraries(__idf_waveshare__esp32_p4_wifi6_touch_lcd_4b PUBLIC
        idf::esp_driver_i2s idf::esp_driver_sdmmc)
    target_link_libraries(__idf_waveshare__esp32_p4_wifi6_touch_lcd_4b PRIVATE idf::esp_driver_ledc)
endif()
