/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
/** @file
 * @brief Parse bounded multipart JPEG frames incrementally into caller-owned storage.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MJPEG_HEADER_MAX   2048
#define MJPEG_BOUNDARY_MAX 72
#define MJPEG_FRAME_MAX    (1024U * 1024U)

/** @brief Receive one completed frame on the parser's worker.
 * @param user Borrowed callback context.
 * @param jpeg Borrowed frame bytes, valid only during the callback.
 * @param length Frame size in bytes.
 * @return True to continue parsing; false marks the parser failed.
 */
typedef bool (*mjpeg_frame_cb_t)(void *user, const uint8_t *jpeg, size_t length);

typedef struct
{
    char boundary[MJPEG_BOUNDARY_MAX + 3];
    char line[MJPEG_HEADER_MAX + 1];
    size_t line_length, header_bytes, length, received;
    uint8_t *frame;
    size_t capacity;
    unsigned state;
    bool jpeg, have_length, failed, ended;
} mjpeg_parser_t;

/** @brief Parse the multipart boundary and initialize a reader over caller-owned frame storage.
 * @return False for an invalid content type or missing storage. Keep the buffer alive while feeding.
 */
bool mjpeg_parser_init(mjpeg_parser_t *parser, const char *content_type, uint8_t *frame, size_t capacity);
/** @brief Consume the next chunk on the owning worker, preserving state across calls.
 *
 * JPEG parts require Content-Length. Framing errors and callback rejection
 * return false and leave the parser failed until reinitialized.
 */
bool mjpeg_parser_feed(mjpeg_parser_t *parser, const uint8_t *data, size_t length, mjpeg_frame_cb_t completed, void *user);
/** @brief Build a proxy path from a validated camera entity ID.
 * @return True only when the complete path fits the destination, including its terminator.
 */
bool mjpeg_camera_path(const char *entity_id, char *out, size_t capacity);
