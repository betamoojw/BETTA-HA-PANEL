/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
/** @file
 * @brief Waveshare ETH-2RO bottom board. Initialize at boot; the HTTP server
 * task is the sole owner of subsequent relay and UART operations.
 */
#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Maximum number of bytes in one HTTP read or write. */
#define PANEL86_RS485_MAX_BYTES 64
#define PANEL86_RELAY_COUNT      2 /**< Number of physical relay outputs on the bottom board. */
#define PANEL86_RS485_PORT_COUNT 1 /**< Number of raw RS485 ports. */

/** Preload both outputs off, then enable them. Later calls preserve the levels. */
esp_err_t panel86_relays_init(void);
/** Last commanded output levels, bit zero = channel 1. No contact feedback. */
esp_err_t panel86_relays_state(unsigned *mask);
/** Set physical channel 1 or 2. A failed GPIO write preserves the previous command. */
esp_err_t panel86_relay_set(unsigned channel, bool on);
/** Start UART1 at 115200 8N1 after the display BSP enables the I/O rail. */
esp_err_t panel86_rs485_init(void);
/** Zero means the UART is unavailable. */
unsigned panel86_rs485_baud(void);
/** Change the wire speed while TX is idle. The new speed lasts until reboot. */
esp_err_t panel86_rs485_set_baud(unsigned baud);
/** Enqueue at most one FIFO load, then wait a bounded time for the last stop bit.
 * accepted records bytes put into the FIFO even if completion times out.
 */
esp_err_t panel86_rs485_write(const uint8_t *bytes, size_t size, size_t *accepted);
/** Consume currently buffered bytes without waiting for a reply. */
esp_err_t panel86_rs485_read(uint8_t *bytes, size_t capacity, size_t *received);
