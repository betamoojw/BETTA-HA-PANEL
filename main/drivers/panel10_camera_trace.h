/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Time camera and LCD events without retaining image data.
 */
#pragma once

#include <stdint.h>

/** @brief Queue a constant event name and two scalar measurements without waiting for UART. */
void panel10_trace(const char *name, uint32_t a, uint32_t b);
/** @brief Record only abnormal frame-complete spacing from the DPI ISR. */
void panel10_trace_dma(void);
/** @brief Emit a bounded batch outside the display lock. */
void panel10_trace_drain(void);
#if !defined(BETTA_PANEL10_CAMERA_TRACE)
/** @cond */
#  define panel10_trace(...)    ((void) 0)
#  define panel10_trace_dma()   ((void) 0)
#  define panel10_trace_drain() ((void) 0)
/** @endcond */
#endif
