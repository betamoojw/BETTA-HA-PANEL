/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Fixed-width diagnostic evidence passed from a deliberate abort to archive import.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/** @brief Archived cause IDs; append new causes without changing existing values. */
enum
{
    COREDUMP_CAUSE_NONE,         /**< No extra diagnostic evidence. */
    COREDUMP_CAUSE_PPA_TIMEOUT,  /**< The display's PPA operation did not complete in time. */
    COREDUMP_CAUSE_LVGL_STALL,   /**< The LVGL timer heartbeat stalled. */
    COREDUMP_CAUSE_RUNTIME_STALL /**< The UI runtime heartbeat stalled. */
};

/** @brief Captured operation parameters, not a snapshot of peripheral registers.
 *
 * Geometry is in pixels. Buffer addresses are numeric evidence, not live
 * pointers, and output_capacity is in bytes. These fields describe a PPA
 * time-out; a heartbeat stall records only the cause.
 */
typedef struct
{
    uint32_t cause; /**< One of the archived COREDUMP_CAUSE values. */
    uint32_t width, height;
    uint32_t input_x, input_y;
    uint32_t rotation; /**< Rotation angle in degrees. */
    uint32_t input_buffer, output_buffer, output_capacity;
    uint32_t wait_ms; /**< Configured wait limit in milliseconds for the PPA operation. */
} coredump_diagnostic_t;

/** @var coredump_diagnostic_t::width
 * @brief Width of the input block in pixels before rotation.
 */
/** @var coredump_diagnostic_t::height
 * @brief Height of the input block in pixels before rotation.
 */
/** @var coredump_diagnostic_t::input_x
 * @brief Left edge of the input block in logical display pixels.
 */
/** @var coredump_diagnostic_t::input_y
 * @brief Top edge of the input block in logical display pixels.
 */
/** @var coredump_diagnostic_t::input_buffer
 * @brief Address of the input pixels captured at the timeout.
 */
/** @var coredump_diagnostic_t::output_buffer
 * @brief Address of the rotation scratch buffer captured at the timeout.
 */
/** @var coredump_diagnostic_t::output_capacity
 * @brief Allocated output buffer size in bytes, not a count of pixels written.
 */

/** @brief RTC marker with magic and checksum for validating the saved evidence. */
typedef struct
{
    uint32_t magic;             /**< Recognizes the retained marker layout. */
    coredump_diagnostic_t data; /**< Evidence usable only after the marker passes validation. */
    uint32_t checksum;          /**< Integrity check over the preceding bytes of the marker. */
} coredump_diagnostic_marker_t;

/** @brief Copy evidence into the marker and seal it with a checksum. */
void coredump_diagnostic_seal(coredump_diagnostic_marker_t *marker, const coredump_diagnostic_t *data);
/** @brief Clear the marker and copy its evidence only after a panic reset.
 * @param[in,out] marker Retained marker, cleared even when invalid.
 * @param panic_reset Whether this boot followed a panic.
 * @param[out] out Evidence cleared on entry and populated on success.
 * @return True for an intact marker with a recognized cause.
 */
bool coredump_diagnostic_take(coredump_diagnostic_marker_t *marker, bool panic_reset, coredump_diagnostic_t *out);
/** @brief Save evidence to RTC memory without allocating or writing to flash. */
void coredump_diagnostics_mark(const coredump_diagnostic_t *data);
/** @brief Consume the retained device marker using the actual reset reason. */
bool coredump_diagnostics_take(coredump_diagnostic_t *out);
