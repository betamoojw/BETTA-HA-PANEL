/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- see docs/release-notes.md
 */
#include "ha/ha_camera_stream.h"
#include "ha/ha_client.h"
#include "camera/camera_store.h"
#include "host_adapters.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

struct ha_camera_stream { unsigned sequence; bool independent; };
static unsigned active, starts;
static bool sleeping, output_allowed=true, store_busy, portrait;
void sim_camera_portrait(bool value) { portrait = value; }
void sim_camera_store_busy(bool value) { store_busy = value; }
static uint32_t output_generation;
void sim_camera_output_enabled(bool value){output_allowed=value;output_generation++;}
uint32_t camera_store_generation(void){return output_generation;}
esp_err_t camera_store_output_status(const char *id)
{
    if (store_busy) return ESP_ERR_TIMEOUT;
    return id && output_allowed ? ESP_OK : ESP_ERR_INVALID_STATE;
}
bool camera_store_uses_ha(const char *id) { return id && !strcmp(id, "proxy"); }
int camera_source_refresh_ms(const char *id){(void)id;return 10000;}
static ha_camera_stream_status_t state = HA_CAMERA_LIVE;
unsigned sim_camera_active(void) { return active; }
unsigned sim_camera_starts(void) { return starts; }
void sim_camera_status(ha_camera_stream_status_t value) { state = value; }
void sim_camera_sleep(bool value) { sleeping = value; }
bool ui_display_protection_is_active(void) { return sleeping; }

ha_camera_stream_t *ha_camera_stream_start(const char *entity, int w, int h)
{
    (void)w; (void)h;
    if (!entity || active >= 2) return NULL;
    ha_camera_stream_t *s = calloc(1, sizeof(*s));
    if (s) {
        s->independent = !strncmp(entity, "betta-camera:", 13) && !camera_store_uses_ha(entity + 13);
        active++; starts++; fprintf(stderr, "Simulator camera: synthetic frames, no network\n");
    }
    return s;
}
void ha_camera_stream_stop(ha_camera_stream_t *s)
{
    if (s) { active--; free(s); }
}
bool ha_camera_stream_take(ha_camera_stream_t *s, ha_cover_result_t *out, ha_camera_stream_status_t *status)
{
    *status = s->independent || ha_client_is_connected() ? state : HA_CAMERA_FAILED;
    if (*status != HA_CAMERA_LIVE) return false;
    const unsigned width = portrait ? 640 : 64, height = portrait ? 800 : 36;
    uint16_t *data = malloc(width * height * sizeof(*data));
    if (!data) return false;
    for (unsigned y = 0; y < height; y++) for (unsigned x = 0; x < width; x++) {
        data[y * width + x] = (uint16_t)((((x + s->sequence) % 32) << 11) | ((y % 32) << 5));
    }
    s->sequence++;
    *out = (ha_cover_result_t){
        .valid = true, .source_w = width, .source_h = height,
        .image = {.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
                            .w = width, .h = height, .stride = width * 2},
                  .data = (const uint8_t *)data, .data_size = width * height * 2},
    };
    return true;
}
