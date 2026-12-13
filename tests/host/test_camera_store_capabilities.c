/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "camera_test_platform.h"
#include "camera/camera_config.h"

/* Feed the store an old camera-enabled file on each boot; count every attempted persistence operation. */
static char disk[CAMERA_CONFIG_MAX_JSON + 1];
static unsigned writes;
static bool output, motion, locked;
static int lock;
static FILE *storage_open(const char *path, const char *mode)
{
    assert(!strcmp(path, "/littlefs/cameras.json") && !strcmp(mode, "rb"));
    FILE *f = tmpfile();
    assert(f && fwrite(disk, 1, strlen(disk), f) == strlen(disk));
    rewind(f);
    return f;
}
#define fopen storage_open
#include "../../main/camera/camera_store.c"
#undef fopen

esp_err_t atomic_file_write(const char *path, const void *data, size_t size)
{
    assert(!strcmp(path, "/littlefs/cameras.json") && locked && size < sizeof(disk));
    memcpy(disk, data, size);
    disk[size] = 0;
    ++writes;
    return ESP_OK;
}
void *heap_caps_malloc(size_t size, unsigned caps)
{
    assert(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return malloc(size);
}
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return &lock; }
BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t wait)
{
    if (locked) {
        assert(wait == 0);
        return 0;
    }
    assert(mutex == &lock && !locked);
    locked = true;
    return pdTRUE;
}
void xSemaphoreGive(SemaphoreHandle_t mutex)
{
    assert(mutex == &lock && locked);
    locked = false;
}
bool camera_output_available(void) { return output; }
bool ambient_camera_available(void) { return motion; }
static esp_err_t update(const char *text)
{
    cJSON *root = cJSON_Parse(text);
    assert(root);
    esp_err_t err = camera_store_update(root);
    cJSON_Delete(root);
    return err;
}
int main(void)
{
    strcpy(disk, "{\"local\":{\"enabled\":true,\"stream_enabled\":true,\"hflip\":true,\"motion\":{\"enabled\":true}},"
                 "\"sources\":[{\"id\":\"door\",\"source\":\"ha\",\"entity_id\":\"camera.front\",\"enabled\":true}]}");
    assert(camera_store_init() == ESP_OK && !writes);
    camera_config_t local;
    assert(camera_store_local(&local) && !local.enabled && !local.stream_enabled && !local.hflip && !local.motion.enabled);
    assert(!camera_store_output_allowed("local") && camera_store_output_allowed("door"));
    assert(update("{\"local\":{\"jpeg_quality\":70},\"sources\":[]}") == ESP_ERR_NOT_SUPPORTED);
    assert(update("{\"local\":{\"motion\":{\"enabled\":false}},\"sources\":[]}") == ESP_ERR_NOT_SUPPORTED);
    assert(!writes && !camera_store_generation() && camera_store_output_allowed("door"));
    camera_settings_t config;
    assert(camera_store_get(&config) && config.local.enabled && config.local.hflip && config.local.motion.enabled);
    cJSON *full = camera_config_json(&config, false);
    assert(full && camera_store_update(full) == ESP_OK);
    cJSON_Delete(full);
    assert(update("{\"sources\":[{\"id\":\"door\",\"name\":\"Door cam\"}]}") == ESP_OK && writes == 2);
    s_mutex = NULL; /* Simulate a reboot, reloading the persisted file. */
    assert(camera_store_init() == ESP_OK && camera_store_get(&config));
    assert(config.local.enabled && config.local.hflip && config.source_count == 1);
    assert(!strcmp(config.sources[0].name, "Door cam") && !strcmp(config.sources[0].entity_id, "camera.front"));
    motion = true;
    assert(camera_store_local(&local) && !local.hflip && local.motion.enabled);
    assert(update("{\"local\":{\"motion\":{\"enabled\":false}}}") == ESP_OK);
    output = true;
    assert(camera_store_local(&local) && local.enabled && local.hflip && !local.motion.enabled);
    locked = true;
    uint32_t generation = camera_store_generation();
    assert(camera_store_output_status("local") == ESP_ERR_TIMEOUT && !camera_store_output_allowed("local"));
    assert(locked && camera_store_generation() == generation);
    locked = false;
    assert(camera_store_output_status("local") == ESP_OK);
    assert(update("{\"local\":{\"enabled\":false}}") == ESP_OK && !camera_store_output_allowed("local"));
    assert(camera_store_output_status("local") == ESP_ERR_INVALID_STATE && camera_store_generation() != generation);
    puts("Camera store: dormant settings, atomic rejection, external binding and reboot passed.");
}
