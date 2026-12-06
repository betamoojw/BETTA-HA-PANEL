/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Track cancellation by request identity through asynchronous cover image delivery.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

/** @brief One outstanding request, retained through async dispatch even if the consumer address is reused.
 * @note The caller owns the node and serializes all access to the list.
 */
typedef struct cover_request_lifetime
{
    struct cover_request_lifetime *next;
    void *user;
    uint32_t ha_epoch; /**< Zero for cameras independent of Home Assistant. */
    bool cancelled;
    bool camera;
} cover_request_lifetime_t;

void cover_request_lifetime_add(cover_request_lifetime_t **head, cover_request_lifetime_t *node, void *user);
/** @brief Mark matching nodes without unlinking or freeing them. */
void cover_request_lifetime_cancel(cover_request_lifetime_t *head, void *user);
void cover_request_lifetime_cancel_cameras(cover_request_lifetime_t *head);
/** @brief Unlink the exact request node; storage remains owned by the caller. */
void cover_request_lifetime_remove(cover_request_lifetime_t **head, cover_request_lifetime_t *node);
