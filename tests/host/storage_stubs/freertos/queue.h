/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#pragma once
#include "FreeRTOS.h"
typedef void *QueueHandle_t;
#if CONFIG_APP_PANEL_VARIANT_S3_480
typedef struct { unsigned length, size, used; uint8_t *storage; } StaticQueue_t;
static inline QueueHandle_t xQueueCreateStatic(unsigned n, unsigned size, uint8_t *storage, StaticQueue_t *queue)
{
    *queue = (StaticQueue_t){n, size, 0, storage};
    return queue;
}
#endif
QueueHandle_t xQueueCreate(unsigned, unsigned);
BaseType_t xQueueSend(QueueHandle_t, const void *, TickType_t);
BaseType_t xQueueReceive(QueueHandle_t, void *, TickType_t);
