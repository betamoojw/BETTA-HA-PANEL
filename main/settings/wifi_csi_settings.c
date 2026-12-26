/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Shared validation and serialization for the public settings file and HTTP API.
 */
#include "settings/wifi_csi_settings.h"
#include "cJSON.h"

/** @brief Require a whole JSON number within the inclusive bounds. */
static bool valid_integer(const cJSON *item, int low, int high)
{
    return cJSON_IsNumber(item) && item->valuedouble == item->valueint && item->valueint >= low && item->valueint <= high;
}

bool wifi_csi_settings_parse(const cJSON *object, wifi_csi_settings_t *settings)
{
    if (object == NULL)
    {
        return true;
    }
    if (!cJSON_IsObject(object))
    {
        return false;
    }
    const cJSON *enabled = cJSON_GetObjectItemCaseSensitive(object, "enabled");
    const cJSON *night = cJSON_GetObjectItemCaseSensitive(object, "night_wake");
    const cJSON *sensitivity = cJSON_GetObjectItemCaseSensitive(object, "sensitivity");
    const cJSON *hold = cJSON_GetObjectItemCaseSensitive(object, "hold_seconds");
    if ((enabled && !cJSON_IsBool(enabled)) || (night && !cJSON_IsBool(night)) || (sensitivity && !valid_integer(sensitivity, 1, 10)) ||
        (hold && !valid_integer(hold, 5, 300)))
    {
        return false;
    }
    if (enabled)
    {
        settings->enabled = cJSON_IsTrue(enabled);
    }
    if (night)
    {
        settings->night_wake = cJSON_IsTrue(night);
    }
    if (sensitivity)
    {
        settings->sensitivity = sensitivity->valueint;
    }
    if (hold)
    {
        settings->hold_seconds = hold->valueint;
    }
    return true;
}

bool wifi_csi_settings_write(cJSON *root, const wifi_csi_settings_t *settings)
{
    cJSON *object = cJSON_AddObjectToObject(root, "wifi_csi");
    return object && cJSON_AddBoolToObject(object, "enabled", settings->enabled) &&
           cJSON_AddBoolToObject(object, "night_wake", settings->night_wake) &&
           cJSON_AddNumberToObject(object, "sensitivity", settings->sensitivity) &&
           cJSON_AddNumberToObject(object, "hold_seconds", settings->hold_seconds);
}
