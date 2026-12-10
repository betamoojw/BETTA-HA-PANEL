/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#pragma once
#include <stdint.h>
#define ESP_IMAGE_HEADER_MAGIC 0xe9
typedef struct { uint8_t magic, before_chip[11]; uint16_t chip_id; uint8_t remaining[10]; } esp_image_header_t;
typedef struct { uint32_t load_addr, data_len; } esp_image_segment_header_t;
