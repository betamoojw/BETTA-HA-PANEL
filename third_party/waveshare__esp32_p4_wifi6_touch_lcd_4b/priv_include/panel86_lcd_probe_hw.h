/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "panel86_lcd_probe.h"

/* The caller owns a fresh, exclusively-held DSI host (bus 0, VC 0). Destroy
 * it after each attempt, including failures, before issuing more commands. */
esp_err_t panel86_lcd_probe_once(panel86_lcd_sample_t *sample);

/* Board reset and bounded zero/one-parameter DCS write on the same host. */
esp_err_t panel86_lcd_reset(bool *owned);
esp_err_t panel86_lcd_release_reset(bool *owned);
esp_err_t panel86_lcd_write_dcs(uint8_t command, const uint8_t *value);

/* ST7703 reads 04 once more on the final host and sends long DCS writes.
 * Keep ownership/deletion with IDF and bound its board-specific DCS transfers. */
struct esp_lcd_panel_io_t;
void panel86_lcd_bound_st7703_io(struct esp_lcd_panel_io_t *io);
