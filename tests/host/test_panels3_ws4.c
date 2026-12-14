/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the production control driver with a fake I2C bus, one boot per process. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "drivers/display_backlight.h"
#include "drivers/panels3_ws4.h"

static const char *mode;
static int buses[2], *attached, probes, writes, gpio_mode, gpio_count;
static unsigned transactions[10], elapsed;

static bool scenario(const char *name) { return strcmp(mode, name) == 0; }
void vTaskDelay(unsigned ms) { elapsed += ms; }

esp_err_t i2c_new_master_bus(const i2c_master_bus_config_t *cfg, i2c_master_bus_handle_t *out)
{
    int port = cfg->i2c_port;
    assert(port == 0 || port == 1);
    assert(cfg->sda_io_num == (port ? 8 : 15) && cfg->scl_io_num == (port ? 9 : 7));
    assert(buses[port] == 0);
    buses[port] = 1;
    *out = &buses[port];
    return ESP_OK;
}

esp_err_t i2c_master_probe(int *bus, int address, int timeout)
{
    assert(*bus && timeout > 0 && timeout <= 50);
    ++probes;
    assert(address == (probes == 1 ? 0x24 : 0x20));
    assert(bus == &buses[probes == 3]);
    if (scenario("conflict")) return ESP_OK;
    if (scenario("timeout-second")) return probes == 1 ? ESP_OK : ESP_ERR_TIMEOUT;
    if (scenario("timeout-v1")) return probes == 3 ? ESP_ERR_TIMEOUT : ESP_ERR_NOT_FOUND;
    if (scenario("timeout")) return ESP_ERR_TIMEOUT;
    if (scenario("absent")) return ESP_ERR_NOT_FOUND;
    if (scenario("v4")) return address == 0x24 && bus == buses ? ESP_OK : ESP_ERR_NOT_FOUND;
    return address == 0x20 && bus == &buses[scenario("v1")] ? ESP_OK : ESP_ERR_NOT_FOUND;
}

esp_err_t i2c_master_bus_add_device(int *bus, const i2c_device_config_t *cfg, int **dev)
{
    assert(*bus && !attached && cfg->device_address == (scenario("v4") ? 0x24 : 0x20));
    *dev = attached = bus;
    return ESP_OK;
}

esp_err_t i2c_master_transmit(int *dev, const uint8_t *bytes, size_t size, int timeout)
{
    assert(dev && dev == attached && *dev && size == 2 && timeout > 0 && timeout <= 50);
    assert(writes < 10);
    transactions[writes++] = (unsigned)bytes[0] << 8 | bytes[1];
    return scenario("reset-error") && writes == 2 ? ESP_FAIL : ESP_OK;
}

esp_err_t i2c_master_bus_rm_device(int *dev)
{
    assert(dev && dev == attached);
    attached = NULL;
    return ESP_OK;
}

esp_err_t i2c_del_master_bus(int *bus)
{
    assert(*bus && bus != attached);
    *bus = 0;
    return ESP_OK;
}

esp_err_t gpio_set_level(int pin, int value)
{
    assert(pin == 16 && value == 0);
    ++gpio_count;
    return ESP_OK;
}

esp_err_t gpio_set_direction(int pin, int direction)
{
    assert(pin == 16);
    gpio_mode = direction;
    ++gpio_count;
    return ESP_OK;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    mode = argv[1];
    assert(ws4_board_revision() == NULL);
    esp_err_t err = ws4_control_init();
    assert(!buses[1]);
    if (scenario("timeout") || scenario("timeout-second") || scenario("timeout-v1") ||
        scenario("conflict") || scenario("absent") || scenario("reset-error")) {
        assert(ws4_board_revision() == NULL);
        assert(!buses[0] && !attached);
        if (scenario("reset-error")) {
            assert(err == ESP_FAIL && writes == 2 && gpio_mode == GPIO_MODE_INPUT);
        } else {
            const esp_err_t expected = scenario("conflict") ? ESP_ERR_INVALID_RESPONSE :
                                       scenario("absent") ? ESP_ERR_NOT_FOUND : ESP_ERR_TIMEOUT;
            assert(err == expected && !writes && !gpio_count);
            assert(probes == (scenario("timeout") ? 1 : (scenario("timeout-second") || scenario("conflict")) ? 2 : 3));
        }
    } else {
        assert(err == ESP_OK && buses[0] && elapsed >= 260);
        const char *expected = scenario("v1") ? "V1" : scenario("v4") ? "V4" : "V2/V3";
        assert(ws4_board_revision() && !strcmp(ws4_board_revision(), expected));
        /* Re-reading the identity and re-entering init must not touch the RGB pins or reset the display. */
        assert(ws4_control_init() == ESP_OK);
        /* The initial settings pass and splash activity both request light.
         * Neither may switch on the output while LVGL still renders the first frame. */
        const int before_refresh = writes;
        assert(ws4_defer_backlight(35));
        assert(ws4_pixel_percent() == (scenario("v4") ? 100 : 35));
        assert(ws4_defer_backlight(100));
        assert(ws4_pixel_percent() == 100 && writes == before_refresh);
        int level = ws4_release_backlight();
        assert(level == 100 && !ws4_defer_backlight(level));
        assert(ws4_pixel_percent() == level);
        assert(display_backlight_write(level) == ESP_OK);
        assert(!ws4_defer_backlight(50));
        assert(display_backlight_write(50) == ESP_OK);
        assert(ws4_pixel_percent() == (scenario("v4") ? 100 : 50));
        assert(display_backlight_write(0) == ESP_OK);
        if (scenario("v4")) {
            const unsigned pwm[] = {0x05ff, 0x0330, 0x027a, 0x033a, 0x0500, 0x057f, 0x05ff};
            assert(!gpio_count && probes == 2 && writes == 7 && !memcmp(transactions, pwm, sizeof(pwm)));
        } else {
            assert(gpio_mode == GPIO_MODE_INPUT && transactions[0] == 0x0108 && transactions[1] == 0x03f0);
            if (scenario("v1")) {
                assert(!attached && probes == 3 && writes == 3 && transactions[2] == 0x010f);
            } else {
                assert(scenario("v23") && probes == 2 && writes == 5);
                assert(transactions[2] == 0x010d && transactions[3] == 0x010f && transactions[4] == 0x010d);
            }
        }
        assert(!strcmp(ws4_board_revision(), expected));
    }
    const uint16_t colors[] = {0xffff, 0xf800, 0x07e0, 0x001f};
    uint16_t dst[4];
    ws4_dim_rgb565(dst, colors, 4, 100);
    assert(!memcmp(dst, colors, sizeof(dst)));
    ws4_dim_rgb565(dst, dst, 4, 50);
    assert(dst[0] == 0x8410 && dst[1] == 0x8000 && dst[2] == 0x0400 && dst[3] == 0x0010);
    ws4_dim_rgb565(dst, dst, 4, 0);
    assert(!(dst[0] | dst[1] | dst[2] | dst[3]));
    printf("PASS: panels3-ws4 %s\n", mode);
    return 0;
}
