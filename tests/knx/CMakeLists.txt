cmake_minimum_required(VERSION 3.16)
project(betta_knx_tests LANGUAGES C CXX)
enable_testing()
add_compile_options(-UNDEBUG -Wall -Wextra)
set(CMAKE_CXX_STANDARD 17)
set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../..")
set(KNX "${ROOT}/main/knx")
if(NOT ESP_KNX_IP_DIR)
  set(ESP_KNX_IP_DIR "${ROOT}/managed_components/esp_knx_ip")
endif()
if(NOT CJSON_DIR)
  set(CJSON_DIR "${ROOT}/managed_components/espressif__cjson/cJSON")
endif()
# The Host runner supplies immutable revisions for a checkout without managed
# components. Populate sources only, never configure an ESP-IDF project.
include(FetchContent)
if(KNX_HOST_REVISION AND NOT EXISTS "${ESP_KNX_IP_DIR}/src/knx_dpt.cpp")
  FetchContent_Declare(host_knx_ip GIT_REPOSITORY https://github.com/betamoojw/esp32_knx_ip.git
    GIT_TAG "${KNX_HOST_REVISION}" GIT_SUBMODULES "" SOURCE_SUBDIR unused)
  FetchContent_MakeAvailable(host_knx_ip)
  set(ESP_KNX_IP_DIR "${host_knx_ip_SOURCE_DIR}/components/esp_knx_ip")
endif()
if(CJSON_HOST_REVISION AND NOT EXISTS "${CJSON_DIR}/cJSON.c")
  FetchContent_Declare(host_cjson GIT_REPOSITORY https://github.com/DaveGamble/cJSON.git
    GIT_TAG "${CJSON_HOST_REVISION}" GIT_SUBMODULES "" SOURCE_SUBDIR unused)
  FetchContent_MakeAvailable(host_cjson)
  set(CJSON_DIR "${host_cjson_SOURCE_DIR}")
endif()
add_library(knx_codec STATIC "${KNX}/knx_object.cc" "${KNX}/knx_validation.cc"
  "${KNX}/knx_config.cc" "${KNX}/knx_json.cc" "${KNX}/knx_widget_model.cc"
  "${ESP_KNX_IP_DIR}/src/knx_dpt.cpp" "${CJSON_DIR}/cJSON.c")
target_include_directories(knx_codec PUBLIC "${KNX}" "${ESP_KNX_IP_DIR}/include" "${CJSON_DIR}")
target_include_directories(knx_codec PRIVATE "${ROOT}/main" "${ROOT}/tests/host/stubs")
add_executable(knx_codec_test test_knx_object.cc test_knx_validation.cc)
target_link_libraries(knx_codec_test PRIVATE knx_codec)
add_test(NAME knx_codec COMMAND knx_codec_test)
add_executable(knx_config_test test_config.cc)
target_link_libraries(knx_config_test PRIVATE knx_codec)
add_test(NAME knx_config COMMAND knx_config_test)
add_test(NAME knx_saved_fixture COMMAND knx_config_test "${CMAKE_CURRENT_SOURCE_DIR}/knxConfig.json")
add_executable(knx_widget_model_test test_widget_model.cc)
target_include_directories(knx_widget_model_test PRIVATE "${ROOT}/main" "${ROOT}/tests/host/stubs")
target_link_libraries(knx_widget_model_test PRIVATE knx_codec)
add_test(NAME knx_widget_model COMMAND knx_widget_model_test)
add_executable(knx_mcp_test test_mcp.c "${KNX}/knx_mcp.c" "${CJSON_DIR}/cJSON.c")
target_include_directories(knx_mcp_test PRIVATE "${ROOT}/main" "${ROOT}/tests/host/stubs" "${CJSON_DIR}" stubs)
add_test(NAME knx_mcp COMMAND knx_mcp_test)
add_executable(xiaozhi_mcp_network_test test_mcp_network.c
  "${ROOT}/main/xiaozhi/xiaozhi_mcp_network.c" "${CJSON_DIR}/cJSON.c")
target_include_directories(xiaozhi_mcp_network_test PRIVATE stubs/network stubs "${ROOT}/tests/host/stubs" "${ROOT}/main" "${CJSON_DIR}")
add_test(NAME xiaozhi_mcp_network COMMAND xiaozhi_mcp_network_test)
add_executable(net_mgr_test test_net_mgr.c "${ROOT}/main/net/net_mgr.c" "${ROOT}/main/net/network_info.c" "${ROOT}/main/util/auto_update.c" "${CJSON_DIR}/cJSON.c")
target_include_directories(net_mgr_test PRIVATE stubs/network stubs "${ROOT}/tests/host/stubs" "${ROOT}/main" "${CJSON_DIR}")
target_compile_definitions(net_mgr_test PRIVATE CONFIG_APP_ETHERNET_IP101=1)
add_test(NAME net_mgr COMMAND net_mgr_test)
add_executable(xiaozhi_mcp_ha_test test_mcp_ha.c
  "${ROOT}/main/xiaozhi/xiaozhi_mcp_ha.c" "${ROOT}/main/ha/ha_model.c"
  "${ROOT}/main/ha/ha_layout_entities.c" "${CJSON_DIR}/cJSON.c")
target_sources(xiaozhi_mcp_ha_test PRIVATE "${ROOT}/main/layout/bambu_printer_slots.c" "${ROOT}/main/layout/evcc_slots.c"
  "${ROOT}/main/layout/room_air_slots.c" "${ROOT}/main/ui/widgets/room_air_model.c"
  "${ROOT}/main/xiaozhi/xiaozhi_ha_control.c" "${ROOT}/main/ha/ha_light_capabilities.c")
target_sources(xiaozhi_mcp_ha_test PRIVATE "${ROOT}/main/ha/ha_service_request.c")
if(UNIX)
  target_link_libraries(xiaozhi_mcp_ha_test PRIVATE m)
endif()
target_include_directories(xiaozhi_mcp_ha_test PRIVATE stubs/ha "${ROOT}/tests/host/stubs" "${ROOT}/main" "${CJSON_DIR}")
add_test(NAME xiaozhi_mcp_ha COMMAND xiaozhi_mcp_ha_test)
# ESP-IDF archives main's source objects. A weak fallback in the dispatcher can
# satisfy its own references and prevent extraction of the real device adapter.
add_library(knx_mcp_link_archive STATIC "${KNX}/knx_mcp.c" mcp_link_adapter.c)
target_include_directories(knx_mcp_link_archive PRIVATE "${ROOT}/main" "${ROOT}/tests/host/stubs" "${CJSON_DIR}" stubs)
add_executable(knx_mcp_link_test test_mcp_link.c "${CJSON_DIR}/cJSON.c")
target_include_directories(knx_mcp_link_test PRIVATE "${ROOT}/main" "${ROOT}/tests/host/stubs" "${CJSON_DIR}" stubs)
target_link_libraries(knx_mcp_link_test PRIVATE knx_mcp_link_archive)
add_test(NAME knx_mcp_link COMMAND knx_mcp_link_test)
add_executable(knx_protocol_test "${ESP_KNX_IP_DIR}/test/host/test_protocol.cpp"
  "${ESP_KNX_IP_DIR}/src/knx_ip_protocol.cpp" "${ESP_KNX_IP_DIR}/src/knx_dpt.cpp")
target_include_directories(knx_protocol_test PRIVATE "${ESP_KNX_IP_DIR}/include" "${ESP_KNX_IP_DIR}/private_include")
add_test(NAME knx_protocol COMMAND knx_protocol_test)
add_executable(knx_service_test test_service.cc "${KNX}/knx_service.cc" "${ROOT}/main/ui/ui_knx_sync.c")
target_include_directories(knx_service_test BEFORE PRIVATE stubs "${ROOT}/tests/host/stubs" "${ROOT}/main")
find_package(Threads REQUIRED)
target_link_libraries(knx_service_test PRIVATE knx_codec Threads::Threads)
add_test(NAME knx_service COMMAND knx_service_test)
add_test(NAME knx_status_card COMMAND ${CMAKE_COMMAND}
  "-DSERVICE=$<TARGET_FILE:knx_service_test>" -P "${CMAKE_CURRENT_SOURCE_DIR}/status_card_test.cmake")
foreach(cause IN ITEMS frame revoked transport)
  add_test(NAME knx_status_rejected_${cause} COMMAND knx_service_test --status-rejected-${cause})
endforeach()
add_test(NAME knx_initial_sync COMMAND knx_service_test --initial-sync)
add_test(NAME knx_initial_sync_fixture COMMAND knx_service_test --initial-sync-fixture
  "${CMAKE_CURRENT_SOURCE_DIR}/knxConfig.json")
add_test(NAME knx_registry_capacity COMMAND knx_service_test --registry-capacity)
find_program(KNX_NODE node)
if(KNX_NODE)
  add_test(NAME knx_editor_preview COMMAND ${CMAKE_COMMAND} -E env
    "BETTA_KNX_SERVICE_TEST=$<TARGET_FILE:knx_service_test>" ${KNX_NODE}
    "${ROOT}/tests/knx/preview_benchmark.mjs")
  add_test(NAME knx_editor_worker COMMAND ${CMAKE_COMMAND} -E env
    "BETTA_KNX_SERVICE_TEST=$<TARGET_FILE:knx_service_test>" ${KNX_NODE}
    --test --test-reporter=tap "--test-name-pattern=agree with the KNX worker" "${ROOT}/tests/webui/knx_widget_picker.test.mjs")
  add_test(NAME knx_editor_registry_import COMMAND ${CMAKE_COMMAND} -E env
    "BETTA_KNX_SERVICE_TEST=$<TARGET_FILE:knx_service_test>" ${KNX_NODE}
    --test --test-reporter=tap "--test-name-pattern=shipped registry" "${ROOT}/tests/webui/knx.test.mjs")
endif()
add_executable(knx_api_test test_api.c "${KNX}/knx_api.c" "${CJSON_DIR}/cJSON.c")
target_include_directories(knx_api_test PRIVATE "${ROOT}/main" "${ROOT}/tests/host/stubs" "${CJSON_DIR}" stubs)
add_test(NAME knx_api COMMAND knx_api_test)
