/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * Waveshare ESP32-S3-Touch-LCD-4 control wiring. See docs/hardware/panels3-ws4.md
 * for the schematic revisions and Waveshare CH32V003 register reference.
 */
#include "drivers/panels3_ws4.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "drivers/display_backlight.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "util/log_tags.h"
#include <stdatomic.h>

enum
{
    TCA9554 = 0x20,
    CH32V003 = 0x24,
    IO_TIMEOUT_MS = 30,
    V1_SDA = 8,
    V1_SCL = 9,
    TCA_OUT = 1,
    TCA_DIR = 3,
    TCA_RESETS = (1 << 0) | (1 << 2),
    TCA_BL = 1 << 1,
    TCA_SD_CS = 1 << 3,
    CH_DIR = 2,
    CH_OUT = 3,
    CH_PWM = 5,
    CH_RESETS = (1 << 1) | (1 << 3),
    CH_SD_CS = 1 << 4,
    CH_SYS_EN = 1 << 5,
    CH_BUZZER = 1 << 6,
};

typedef enum
{
    WS4_UNKNOWN,
    WS4_V1,
    WS4_V2_V3,
    WS4_V4,
} ws4_revision_t;

static i2c_master_dev_handle_t s_io;
static ws4_revision_t s_revision;
static atomic_int s_pixels = 100;
static bool s_tca_lit;                /**< V2/V3 output latch, independent of the RGB pixel scale. */
static atomic_int s_boot_level = 100; /**< Pending startup brightness, or -1 after the first refresh. */

const char *ws4_board_revision(void)
{
    static const char *const labels[] = {[WS4_V1] = "V1", [WS4_V2_V3] = "V2/V3", [WS4_V4] = "V4"};
    return labels[s_revision];
}

static esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    const uint8_t pair[] = {reg, value};
    return i2c_master_transmit(s_io, pair, sizeof(pair), IO_TIMEOUT_MS);
}

static esp_err_t reset_ch32(void)
{
    /* V4 uses active-low PWM and direction bit 1 for outputs. Keep power
     * latched, the buzzer low and the SD card deselected during LCD setup. */
    const uint8_t hold = CH_SYS_EN | CH_SD_CS;
    ESP_RETURN_ON_ERROR(write_reg(CH_PWM, 255), TAG_DISPLAY, "Backlight off");
    ESP_RETURN_ON_ERROR(write_reg(CH_OUT, hold), TAG_DISPLAY, "Assert reset");
    ESP_RETURN_ON_ERROR(write_reg(CH_DIR, hold | CH_BUZZER | CH_RESETS), TAG_DISPLAY, "CH32 direction");
    vTaskDelay(pdMS_TO_TICKS(200));
    ESP_RETURN_ON_ERROR(write_reg(CH_OUT, hold | CH_RESETS), TAG_DISPLAY, "Release reset");
    vTaskDelay(pdMS_TO_TICKS(200));
    return ESP_OK;
}

static esp_err_t reset_tca(bool shared_rgb)
{
    /* V1-V3 use GPIO16 to select the GT911 address. On V4 this is SYS_OUT. */
    ESP_RETURN_ON_ERROR(gpio_set_level(GPIO_NUM_16, 0), TAG_DISPLAY, "GT911 INT");
    ESP_RETURN_ON_ERROR(gpio_set_direction(GPIO_NUM_16, GPIO_MODE_OUTPUT), TAG_DISPLAY, "GT911 address");
    esp_err_t err = write_reg(TCA_OUT, TCA_SD_CS);
    if (err == ESP_OK)
    {
        err = write_reg(TCA_DIR, (uint8_t) ~(TCA_SD_CS | TCA_BL | TCA_RESETS));
    }
    if (err == ESP_OK)
    {
        vTaskDelay(pdMS_TO_TICKS(200));
        err = write_reg(TCA_OUT, TCA_SD_CS | TCA_RESETS | (shared_rgb ? TCA_BL : 0));
        vTaskDelay(pdMS_TO_TICKS(60));
    }
    esp_err_t release = gpio_set_direction(GPIO_NUM_16, GPIO_MODE_INPUT);
    return err == ESP_OK ? release : err;
}

static esp_err_t create_bus(int port, int sda, int scl, i2c_master_bus_handle_t *bus)
{
    const i2c_master_bus_config_t config = {
        .i2c_port = port,
        .sda_io_num = sda,
        .scl_io_num = scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    return i2c_new_master_bus(&config, bus);
}

static esp_err_t detect_revision(i2c_master_bus_handle_t bus, i2c_master_bus_handle_t *legacy, ws4_revision_t *revision)
{
    /* Check both addresses before driving reset. An external device on this
     * bus can otherwise make a TCA9554 board look like a CH32V003 board. */
    const esp_err_t ch32 = i2c_master_probe(bus, CH32V003, IO_TIMEOUT_MS);
    if (ch32 != ESP_OK && ch32 != ESP_ERR_NOT_FOUND)
    {
        return ch32;
    }
    const esp_err_t tca = i2c_master_probe(bus, TCA9554, IO_TIMEOUT_MS);
    if (tca != ESP_OK && tca != ESP_ERR_NOT_FOUND)
    {
        return tca;
    }
    if (ch32 == ESP_OK && tca == ESP_OK)
    {
        ESP_LOGE(TAG_DISPLAY, "Ambiguous Waveshare revision: both 0x24 and 0x20 responded on the touch bus");
        return ESP_ERR_INVALID_RESPONSE;
    }
    if (ch32 == ESP_OK || tca == ESP_OK)
    {
        *revision = ch32 == ESP_OK ? WS4_V4 : WS4_V2_V3;
        return ESP_OK;
    }

    /* Only V1 connects the expander to RGB D13/D10. Release the bus before scanout. */
    ESP_RETURN_ON_ERROR(create_bus(I2C_NUM_1, V1_SDA, V1_SCL, legacy), TAG_DISPLAY, "V1 control bus");
    ESP_RETURN_ON_ERROR(i2c_master_probe(*legacy, TCA9554, IO_TIMEOUT_MS), TAG_DISPLAY, "No Waveshare control device");
    *revision = WS4_V1;
    return ESP_OK;
}

esp_err_t ws4_control_init(void)
{
    if (s_revision != WS4_UNKNOWN)
    {
        return ESP_OK;
    }
    i2c_master_bus_handle_t bus = NULL, legacy = NULL;
    ESP_RETURN_ON_ERROR(create_bus(I2C_NUM_0, WS4_SDA, WS4_SCL, &bus), TAG_DISPLAY, "Touch bus");
    ws4_revision_t revision = WS4_UNKNOWN;
    esp_err_t err = detect_revision(bus, &legacy, &revision);
    const bool pwm = revision == WS4_V4;
    if (err == ESP_OK)
    {
        const i2c_device_config_t device = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = pwm ? CH32V003 : TCA9554,
            .scl_speed_hz = 100000,
        };
        err = i2c_master_bus_add_device(legacy ? legacy : bus, &device, &s_io);
        if (err == ESP_OK)
        {
            err = pwm ? reset_ch32() : reset_tca(revision == WS4_V1);
        }
    }
    if (s_io && (legacy || err != ESP_OK))
    {
        ESP_RETURN_ON_ERROR(i2c_master_bus_rm_device(s_io), TAG_DISPLAY, "Release control device");
        s_io = NULL;
    }
    if (legacy)
    {
        ESP_RETURN_ON_ERROR(i2c_del_master_bus(legacy), TAG_DISPLAY, "Release RGB pins");
    }
    if (err != ESP_OK)
    {
        i2c_del_master_bus(bus);
        return err;
    }
    s_revision = revision;
    ESP_LOGI(TAG_DISPLAY, "Waveshare S3 LCD-4 %s, %s on SDA/SCL %d/%d", ws4_board_revision(), pwm ? "CH32V003" : "TCA9554",
             revision == WS4_V1 ? V1_SDA : WS4_SDA, revision == WS4_V1 ? V1_SCL : WS4_SCL);
    return ESP_OK;
}

esp_err_t display_backlight_write(int percent)
{
    if (s_revision == WS4_V4)
    {
        ESP_RETURN_ON_ERROR(write_reg(CH_PWM, (100 - percent) * 255 / 100), TAG_DISPLAY, "Backlight PWM");
    }
    else
    {
        if (s_revision == WS4_V2_V3 && (percent > 0) != s_tca_lit)
        {
            ESP_RETURN_ON_ERROR(write_reg(TCA_OUT, TCA_SD_CS | TCA_RESETS | (percent ? TCA_BL : 0)), TAG_DISPLAY, "Backlight");
            s_tca_lit = percent > 0;
        }
        s_pixels = percent;
    }
    return ESP_OK;
}

bool ws4_defer_backlight(int percent)
{
    int level = s_boot_level;
    while (level >= 0)
    {
        if (atomic_compare_exchange_weak(&s_boot_level, &level, percent))
        {
            return true;
        }
    }
    return false;
}

int ws4_release_backlight(void)
{
    return atomic_exchange(&s_boot_level, -1);
}

int ws4_pixel_percent(void)
{
    const int pending = s_boot_level;
    if (pending >= 0 && s_revision != WS4_V4)
    {
        return pending;
    }
    return s_pixels;
}

void ws4_dim_rgb565(uint16_t *dst, const uint16_t *src, size_t count, unsigned percent)
{
    const unsigned scale = (percent * 256 + 50) / 100;
    for (size_t i = 0; i < count; ++i)
    {
        unsigned p = src[i];
        unsigned r = ((p >> 11) * scale + 128) >> 8;
        unsigned g = (((p >> 5) & 63) * scale + 128) >> 8;
        unsigned b = ((p & 31) * scale + 128) >> 8;
        dst[i] = (r << 11) | (g << 5) | b;
    }
}
