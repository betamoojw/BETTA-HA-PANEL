/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
/** @file
 * @brief Fixed relay outputs and the automatically directed RS485 transceiver.
 */
#include "drivers/panel86_io.h"
#include "driver/gpio.h"
#include "driver/uart.h"

static const gpio_num_t relay_pins[] = {GPIO_NUM_32, GPIO_NUM_46}; /**< Channels in connector order. */
_Static_assert(sizeof(relay_pins) / sizeof(relay_pins[0]) == PANEL86_RELAY_COUNT, "Relay pin map must cover every channel");
static bool relays_ready;                                          /**< Both outputs have been initialized safely. */
static unsigned relay_mask;                                        /**< Last successfully commanded GPIO levels. */
static unsigned rs485_baud;                                        /**< Zero until UART1 setup completes. */

esp_err_t panel86_relays_init(void)
{
    if (relays_ready)
    {
        return ESP_OK;
    }
    /* Preload both output latches low before either output driver is enabled. */
    for (size_t i = 0; i < PANEL86_RELAY_COUNT; i++)
    {
        esp_err_t err = gpio_set_level(relay_pins[i], 0);
        if (err != ESP_OK)
        {
            return err;
        }
    }
    const gpio_config_t pins = {.pin_bit_mask = (1ULL << GPIO_NUM_32) | (1ULL << GPIO_NUM_46), .mode = GPIO_MODE_OUTPUT};
    esp_err_t err = gpio_config(&pins);
    relays_ready = err == ESP_OK;
    return err;
}

esp_err_t panel86_relays_state(unsigned *mask)
{
    if (!mask)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (!relays_ready)
    {
        return ESP_ERR_INVALID_STATE;
    }
    *mask = relay_mask;
    return ESP_OK;
}

esp_err_t panel86_relay_set(unsigned channel, bool on)
{
    if (channel < 1 || channel > PANEL86_RELAY_COUNT)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (!relays_ready)
    {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = gpio_set_level(relay_pins[channel - 1], on);
    if (err == ESP_OK)
    {
        unsigned bit = 1U << (channel - 1);
        relay_mask = on ? relay_mask | bit : relay_mask & ~bit;
    }
    return err;
}

esp_err_t panel86_rs485_init(void)
{
    if (rs485_baud)
    {
        return ESP_OK;
    }
    const uart_config_t config = {.baud_rate = 115200,
                                  .data_bits = UART_DATA_8_BITS,
                                  .parity = UART_PARITY_DISABLE,
                                  .stop_bits = UART_STOP_BITS_1,
                                  .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
                                  .source_clk = UART_SCLK_DEFAULT};
    esp_err_t err = uart_driver_install(UART_NUM_1, 1024, 0, 0, NULL, 0);
    if (err != ESP_OK)
    {
        return err;
    }
    err = uart_param_config(UART_NUM_1, &config);
    if (err == ESP_OK)
    {
        err = uart_set_pin(UART_NUM_1, GPIO_NUM_47, GPIO_NUM_48, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    }
    if (err != ESP_OK)
    {
        uart_driver_delete(UART_NUM_1);
        return err;
    }
    /* The transceiver drives DE itself. Leave UART1 in normal UART mode. */
    rs485_baud = config.baud_rate;
    return ESP_OK;
}

unsigned panel86_rs485_baud(void)
{
    return rs485_baud;
}

esp_err_t panel86_rs485_set_baud(unsigned baud)
{
    if (baud < 1200 || baud > 115200)
    {
        return ESP_ERR_INVALID_ARG;
    }
    if (!rs485_baud)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (baud == rs485_baud)
    {
        return ESP_OK;
    }
    esp_err_t err = uart_wait_tx_done(UART_NUM_1, 0);
    if (err == ESP_OK)
    {
        err = uart_set_baudrate(UART_NUM_1, baud);
    }
    if (err == ESP_OK)
    {
        rs485_baud = baud;
    }
    return err;
}

esp_err_t panel86_rs485_write(const uint8_t *bytes, size_t size, size_t *accepted)
{
    if (!accepted || !bytes || size == 0 || size > PANEL86_RS485_MAX_BYTES)
    {
        return ESP_ERR_INVALID_ARG;
    }
    *accepted = 0;
    if (!rs485_baud)
    {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = uart_wait_tx_done(UART_NUM_1, 0);
    if (err != ESP_OK)
    {
        return err;
    }
    int n = uart_tx_chars(UART_NUM_1, (const char *) bytes, size);
    if (n > 0)
    {
        *accepted = (size_t) n;
    }
    if (*accepted != size)
    {
        return ESP_FAIL;
    }
    /* 8N1 has ten bits per byte. Allow two ticks plus wire time. */
    unsigned wire_ms = (size * 10000U + rs485_baud - 1) / rs485_baud;
    return uart_wait_tx_done(UART_NUM_1, pdMS_TO_TICKS(wire_ms) + 2);
}

esp_err_t panel86_rs485_read(uint8_t *bytes, size_t capacity, size_t *received)
{
    if (!received || !bytes || !capacity || capacity > PANEL86_RS485_MAX_BYTES)
    {
        return ESP_ERR_INVALID_ARG;
    }
    *received = 0;
    if (!rs485_baud)
    {
        return ESP_ERR_INVALID_STATE;
    }
    int n = uart_read_bytes(UART_NUM_1, bytes, capacity, 0);
    if (n < 0)
    {
        return ESP_FAIL;
    }
    *received = (size_t) n;
    return ESP_OK;
}
