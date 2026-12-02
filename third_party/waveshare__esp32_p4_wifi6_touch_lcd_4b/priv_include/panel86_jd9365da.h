/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include "esp_lcd_mipi_dsi.h"

/* Create the two-lane 8904ANT profile. The caller owns the DBI IO and bus
 * until after panel deletion. Use this only after a confirmed JD9365DA ID. */
esp_err_t panel86_new_jd9365da(esp_lcd_dsi_bus_handle_t bus, esp_lcd_panel_io_handle_t io,
                              lcd_color_format_t format, uint8_t num_fbs, esp_lcd_panel_handle_t *ret_panel);
