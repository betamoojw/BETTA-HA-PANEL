
if("${IDF_VERSION_MAJOR}.${IDF_VERSION_MINOR}" VERSION_GREATER_EQUAL "5.5")
    set(REQ esp_driver_gpio esp_driver_i2s esp_driver_sdmmc esp_driver_sdspi esp_driver_i2c)
    set(PRIV_REQ esp_driver_spi esp_driver_ledc)
else()
    set(REQ driver)
    set(PRIV_REQ "")
endif()

if(${IDF_VERSION_MAJOR} LESS 6)
    list(APPEND PRIV_REQ usb)
endif()

idf_component_register(
    SRCS "esp32_p4_wifi6_touch_lcd_4b.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "priv_include"
    REQUIRES ${REQ} fatfs
    PRIV_REQUIRES ${PRIV_REQ} esp_lcd spiffs esp_psram
)

if(CONFIG_APP_PANEL_86_ETH_2RO AND CONFIG_ESP32P4_SELECTS_REV_LESS_V3)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PANEL86_LCD_AUTODETECT=1)
    target_sources(${COMPONENT_LIB} PRIVATE "panel86_lcd_probe_hw.c" "panel86_jd9365da.c")
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::esp_hal_lcd idf::esp_timer)
endif()
