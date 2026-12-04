/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 BetaMoojw
 */
/** @file
 * @brief Reply font availability and sequential upload interface.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>

/** @brief Check the stored font after mounting LittleFS and before HTTP/UI start.
 * Only the pinned, verified resource is exposed to the font parser. No user file is replaced.
 */
void xiaozhi_font_store_init(void);
bool xiaozhi_font_available(void);
/** @return Borrowed versioned path; check availability before loading the font. */
const char *xiaozhi_font_path(void);

/** @return Sequential bytes accepted by the current upload, not a persisted resume position. */
size_t xiaozhi_font_received(void);

/** @return Existing temporary-file size for storage accounting, or zero if unusable. */
size_t xiaozhi_font_pending_bytes(void);

typedef struct
{
    size_t stored_bytes, pending_bytes;
    bool present, partial;
} xiaozhi_font_files_t;

/** @brief Inspect just the versioned resource and its temporary upload, including invalid or empty files. */
bool xiaozhi_font_inspect(xiaozhi_font_files_t *out);
/** @brief Stop new file opens under the display lock. Returns the prior verified state. */
bool xiaozhi_font_deactivate(void);
/** @brief Remove only the two owned files. Restore prior readiness on failure.
 * @pre Single HTTP writer holding the flash gate, after deactivation and closing cached fonts.
 */
bool xiaozhi_font_remove(bool was_ready);
/** @brief Append a bounded sequential upload chunk from the HTTP task only.
 * Offset zero abandons only this module's incomplete temporary resource.
 *
 * @param offset Byte position expected by the single active upload.
 * @param data Borrowed bytes, not retained after return.
 * @param len Chunk length in bytes, at most 32768.
 * @return True after accepting the chunk. The final chunk also verifies and publishes the font.
 */
bool xiaozhi_font_append(size_t offset, const void *data, size_t len);

#ifdef XIAOZHI_FONT_TEST
void xiaozhi_font_test_paths(const char *path, size_t size, const char *sha256);
#endif
