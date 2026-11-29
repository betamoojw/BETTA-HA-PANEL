/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 *
 * Layout-driven Home Assistant subscriptions, independent of storage and transport.
 */
/** @file
 * @brief Collect the Home Assistant entities and data subscriptions required by a dashboard layout.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cJSON.h"
#include "app_config.h"

/* Transport and registry must cover the model, including valid multi-page layouts with eight quotes per tile.
 * An average per-widget budget silently truncated layouts that still fit the 32 KiB file limit. */
#define HA_LAYOUT_ENTITY_CAPACITY APP_HA_MAX_ENTITIES

typedef void (*ha_layout_entity_overflow_fn)(size_t capacity, const char *entity_id);

typedef struct
{
    char *ids; /**< Caller-owned, zero-initialized buffer of capacity times APP_MAX_ENTITY_ID_LEN bytes. */
    size_t capacity;
    size_t count;
    bool need_weather_forecast;
    ha_layout_entity_overflow_fn on_overflow;
} ha_layout_entity_set_t;

/** @brief Reset the set's count and forecast flag, then collect alert, page, and widget entities. */
void ha_layout_entities_collect(cJSON *root, ha_layout_entity_set_t *set);
/** @brief Add a unique entity, such as a settings-derived top-bar entity, to the bounded set. */
void ha_layout_entities_add(ha_layout_entity_set_t *set, const char *entity_id);
bool ha_layout_entities_contains(const char *entity_ids, size_t count, const char *entity_id);
bool ha_layout_needs_ha_energy(cJSON *root);
/** @brief Sort fixed-width ID entries in place before hashing the subscription set. */
uint32_t ha_layout_entities_signature(char *entity_ids, size_t entity_count);
