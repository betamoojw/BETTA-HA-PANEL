/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
/** @file
 * @brief Register ETH-2RO hardware controls on the panel HTTP server.
 */
#pragma once
#include "esp_http_server.h"

/** Register the administrator-only status, relay and half-duplex serial routes. */
esp_err_t api_panel86_io_register(httpd_handle_t server);
