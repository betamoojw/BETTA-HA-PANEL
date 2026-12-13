/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Atomically persist camera settings and publish a new configuration generation.
 *
 * Readers copy the live settings under the mutex. A failed parse or write
 * never publishes the candidate, and startup never overwrites a damaged file.
 */
#include "camera/camera_store.h"
#include "camera/camera_output.h"
#include "drivers/ambient_camera.h"

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "util/atomic_file.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** @brief Local settings file, which can include passwords and is not an export format. */
#define CAMERA_PATH "/littlefs/cameras.json"
/** @brief Live settings, accessed under s_mutex after startup initialization. */
static camera_settings_t s_settings;
/** @brief Serialize snapshots with the complete validate, write, and publish transaction. */
static SemaphoreHandle_t s_mutex;
/** @brief Settings revision available to image workers without taking the settings mutex. */
static _Atomic uint32_t s_generation;

esp_err_t camera_store_init(void)
{
    if (s_mutex)
    {
        return ESP_OK;
    }
    camera_config_defaults(&s_settings);
    s_mutex = xSemaphoreCreateMutex();
    if (!s_mutex)
    {
        return ESP_ERR_NO_MEM;
    }
    FILE *f = fopen(CAMERA_PATH, "rb");
    if (!f)
    {
        return errno == ENOENT ? ESP_OK : ESP_FAIL;
    }
    char *buf = heap_caps_malloc(CAMERA_CONFIG_MAX_JSON + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf)
    {
        fclose(f);
        return ESP_ERR_NO_MEM;
    }
    size_t n = fread(buf, 1, CAMERA_CONFIG_MAX_JSON + 1, f);
    bool valid = !ferror(f) && n <= CAMERA_CONFIG_MAX_JSON;
    fclose(f);
    cJSON *root = NULL;
    if (valid)
    {
        buf[n] = 0;
        root = cJSON_ParseWithLength(buf, n + 1);
    }
    camera_settings_t *candidate = heap_caps_malloc(sizeof(*candidate), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (candidate)
    {
        *candidate = s_settings;
    }
    valid = root && candidate && camera_config_parse(root, candidate);
    if (valid)
    {
        s_settings = *candidate;
    }
    free(candidate);
    cJSON_Delete(root);
    free(buf);
    /* Invalid/read-failed files are retained; defaults never overwrite them. */
    return valid ? ESP_OK : ESP_FAIL;
}

bool camera_store_get(camera_settings_t *out)
{
    if (!out || !s_mutex || xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        return false;
    }
    *out = s_settings;
    xSemaphoreGive(s_mutex);
    return true;
}

bool camera_store_local(camera_config_t *out)
{
    if (!out || !s_mutex || xSemaphoreTake(s_mutex, pdMS_TO_TICKS(20)) != pdTRUE)
    {
        return false;
    }
    *out = s_settings.local;
    xSemaphoreGive(s_mutex);
    /* Keep historical values in the exported/stored document. Runtime consumers see only
     * the active policies, including the mirroring used to align motion zones to local pictures. */
    if (!camera_output_available())
    {
        out->enabled = false;
        out->stream_enabled = false;
        out->hflip = false;
        out->vflip = false;
    }
    if (!ambient_camera_available())
    {
        out->motion.enabled = false;
    }
    return true;
}

bool camera_store_uses_ha(const char *id)
{
    if (id && !strcmp(id, "local"))
    {
        return false;
    }
    if (!id || !s_mutex || xSemaphoreTake(s_mutex, 0) != pdTRUE)
    {
        return true;
    }
    bool ha = true;
    for (int i = 0; i < s_settings.source_count; ++i)
    {
        if (!strcmp(id, s_settings.sources[i].id))
        {
            ha = !strcmp(s_settings.sources[i].source, "ha");
            break;
        }
    }
    xSemaphoreGive(s_mutex);
    return ha;
}

bool camera_store_source(const char *id, camera_source_t *out)
{
    if (!id || !out || !s_mutex || xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdTRUE)
    {
        return false;
    }
    bool found = false;
    for (int i = 0; i < s_settings.source_count; i++)
    {
        if (!strcmp(id, s_settings.sources[i].id))
        {
            *out = s_settings.sources[i];
            found = true;
            break;
        }
    }
    xSemaphoreGive(s_mutex);
    return found;
}

/** @details
 * The candidate is a PSRAM copy of the live settings. Keep the settings mutex
 * across validation and the atomic write so concurrent updates cannot overwrite
 * each other's retained fields. Discard the candidate on error, and clear the
 * candidate and serialized text before freeing their buffers.
 */
esp_err_t camera_store_update(const cJSON *root)
{
    if (!s_mutex || xSemaphoreTake(s_mutex, pdMS_TO_TICKS(300)) != pdTRUE)
    {
        return ESP_ERR_TIMEOUT;
    }
    camera_settings_t *candidate = heap_caps_malloc(sizeof(*candidate), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    esp_err_t err = ESP_ERR_NO_MEM;
    if (!candidate)
    {
        goto done;
    }
    memcpy(candidate, &s_settings, sizeof(*candidate));
    if (!camera_config_parse(root, candidate))
    {
        err = ESP_ERR_INVALID_ARG;
        goto done;
    }
    if (!camera_config_changes_supported(&s_settings.local, &candidate->local, camera_output_available(), ambient_camera_available()))
    {
        err = ESP_ERR_NOT_SUPPORTED;
        goto done;
    }
    cJSON *json = camera_config_json(candidate, true);
    char *text = json ? cJSON_PrintUnformatted(json) : NULL;
    cJSON_Delete(json);
    if (!text)
    {
        goto done;
    }
    size_t n = strlen(text);
    err = n > CAMERA_CONFIG_MAX_JSON ? ESP_ERR_INVALID_SIZE : atomic_file_write(CAMERA_PATH, text, n);
    memset(text, 0, n);
    free(text);
    if (err == ESP_OK)
    {
        s_settings = *candidate;
        atomic_fetch_add(&s_generation, 1);
    }
done:
    if (candidate)
    {
        memset(candidate, 0, sizeof(*candidate));
        free(candidate);
    }
    xSemaphoreGive(s_mutex);
    return err;
}

uint32_t camera_store_generation(void)
{
    return atomic_load(&s_generation);
}

esp_err_t camera_store_output_status(const char *id)
{
    if (!id || !s_mutex)
    {
        return ESP_ERR_INVALID_STATE;
    }
    if (xSemaphoreTake(s_mutex, 0) != pdTRUE)
    {
        return ESP_ERR_TIMEOUT;
    }
    bool enabled = false;
    if (!strcmp(id, "local"))
    {
        enabled = camera_output_available() && s_settings.local.enabled;
    }
    else
    {
        for (int i = 0; i < s_settings.source_count; i++)
        {
            if (!strcmp(id, s_settings.sources[i].id))
            {
                enabled = s_settings.sources[i].enabled;
            }
        }
    }
    xSemaphoreGive(s_mutex);
    return enabled ? ESP_OK : ESP_ERR_INVALID_STATE;
}
