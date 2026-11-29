/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
#pragma once
#include "esp_err.h"
#include <stdint.h>
enum { UART_NUM_1 = 1, UART_PIN_NO_CHANGE = -1, UART_DATA_8_BITS = 3, UART_PARITY_DISABLE = 0,
       UART_STOP_BITS_1 = 1, UART_HW_FLOWCTRL_DISABLE = 0, UART_SCLK_DEFAULT = 1 };
#define pdMS_TO_TICKS(ms) ((ms) / 10)
/** UART parameters recorded by the host driver fixture. */
typedef struct {
    int baud_rate;  /**< Bits per second. */
    int data_bits;  /**< Payload bits per character. */
    int parity;     /**< Parity selection. */
    int stop_bits;  /**< Stop interval. */
    int flow_ctrl;  /**< Hardware flow control mode. */
    int source_clk; /**< UART clock source. */
} uart_config_t;
esp_err_t uart_driver_install(int port, int rx, int tx, int queue_size, void *queue, int flags);
esp_err_t uart_driver_delete(int port);
esp_err_t uart_param_config(int port, const uart_config_t *config);
esp_err_t uart_set_pin(int port, int tx, int rx, int rts, int cts);
esp_err_t uart_wait_tx_done(int port, unsigned ticks);
esp_err_t uart_set_baudrate(int port, unsigned baud);
int uart_tx_chars(int port, const char *buf, uint32_t length);
int uart_read_bytes(int port, void *buf, uint32_t length, uint32_t ticks);
