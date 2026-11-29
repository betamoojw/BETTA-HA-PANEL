/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Select ordered future weather samples from the requested entity's hourly forecast.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cJSON.h"

#define HA_WEATHER_HOURS_MAX 24

typedef struct
{
    int64_t at; /**< Forecast time as UTC epoch seconds. */
    float temperature;
    char condition[32];
} ha_weather_hour_t;

typedef struct
{
    unsigned count;
    ha_weather_hour_t hour[HA_WEATHER_HOURS_MAX];
} ha_weather_hourly_t;

/** @brief Read the next ordered hourly samples for the exact forecast entity.
 * @param result Borrowed service result; no daily fallback is used.
 * @param entity Exact entity ID in the response.
 * @param now Current UTC epoch seconds; past samples are discarded.
 * @param[out] out Snapshot cleared before parsing.
 * @return True if at least one valid sample was retained.
 */
bool ha_weather_hourly_parse(const cJSON *result, const char *entity, int64_t now, ha_weather_hourly_t *out);
