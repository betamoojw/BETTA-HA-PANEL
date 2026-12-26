/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Build the editor capability manifest from the same selectors and drivers used at startup.
 */
#include "device_capabilities.h"
#include "app_config.h"
#include "cJSON.h"
#include "camera/camera_output.h"
#include "drivers/ambient_camera.h"
#include "drivers/audio_out.h"
#include "drivers/display_orientation.h"
#include "net/network_support.h"
#include "net/wifi_csi.h"
#if CONFIG_APP_PANEL_86_ETH_2RO
#  include "drivers/panel86_io.h"
#endif
#include <stdio.h>
#include <string.h>

device_capabilities_t device_capabilities_get(void)
{
    return (device_capabilities_t) {
#if APP_NETWORK_WIFI
        .wifi = true,
#endif
#if APP_NETWORK_AP
        .wifi_ap = true,
#endif
#if APP_NETWORK_HOSTED_WIFI
        .hosted_c6 = true,
#endif
#if CONFIG_APP_ETHERNET_IP101
        .ethernet = true,
#endif
#if CONFIG_APP_PANEL_86_ETH_2RO
        .relay_count = PANEL86_RELAY_COUNT,
        .rs485_port_count = PANEL86_RS485_PORT_COUNT,
#endif
#if CONFIG_APP_FEATURE_VOICE_ASSISTANT
        .voice_assistant = true,
#endif
#if CONFIG_APP_REMOTE_DISPLAY
        .remote_display = true,
#endif
        .rotation = display_orientation_supported(),
        .auto_rotation = display_orientation_auto_supported(),
        .ambient_camera = ambient_camera_available(),
        .local_camera = camera_output_available(),
        .wifi_csi = APP_WIFI_CSI,
        .sound = audio_out_available(),
    };
}

/** @return JSON boolean token for the bounded manifest formatter. */
static const char *json_bool(bool value)
{
    return value ? "true" : "false";
}

/** @return The borrowed widget ID when the tile explicitly binds the built-in camera. */
static const char *local_camera_widget_id(const cJSON *widget)
{
    const char *type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(widget, "type"));
    const char *source = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(widget, "camera_source"));
    return type && !strcmp(type, "camera_tile") && source && !strcmp(source, "local")
               ? cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(widget, "id"))
               : NULL;
}

/** @brief Match an existing local binding by the layout's globally unique widget ID. */
static bool retained_local_camera(const cJSON *layout, const char *id)
{
    const cJSON *page, *widget;
    cJSON_ArrayForEach(page, cJSON_GetObjectItemCaseSensitive(layout, "pages"))
    {
        cJSON_ArrayForEach(widget, cJSON_GetObjectItemCaseSensitive(page, "widgets"))
        {
            const char *old = local_camera_widget_id(widget);
            if (old && !strcmp(old, id))
            {
                return true;
            }
        }
    }
    return false;
}

bool device_layout_adds_local_camera(const cJSON *proposed, const cJSON *previous)
{
    const cJSON *page, *widget;
    cJSON_ArrayForEach(page, cJSON_GetObjectItemCaseSensitive(proposed, "pages"))
    {
        cJSON_ArrayForEach(widget, cJSON_GetObjectItemCaseSensitive(page, "widgets"))
        {
            const char *id = local_camera_widget_id(widget);
            if (id && !retained_local_camera(previous, id))
            {
                return true;
            }
        }
    }
    return false;
}

const char *device_capabilities_settings_error(const runtime_settings_t *previous, const runtime_settings_t *next)
{
    device_capabilities_t c = device_capabilities_get();
    if (!wifi_csi_settings_equal(&previous->wifi_csi, &next->wifi_csi))
    {
        if (!c.wifi_csi)
        {
            return "Wi-Fi CSI is unsupported on this device";
        }
        if (!next->wifi_ipv4.enabled)
        {
            return "Enable the Wi-Fi station before changing Wi-Fi CSI settings";
        }
    }
    if (!c.sound && (previous->sound_enabled != next->sound_enabled || previous->sound_volume != next->sound_volume ||
                     previous->sound_night_mute != next->sound_night_mute))
    {
        return "Sound is unsupported on this device";
    }
    if (!c.ambient_camera && (previous->hardware_auto_brightness != next->hardware_auto_brightness ||
                              previous->hardware_presence_wake != next->hardware_presence_wake ||
                              previous->hardware_presence_sensitivity != next->hardware_presence_sensitivity ||
                              previous->hardware_night_presence_wake != next->hardware_night_presence_wake))
    {
        return "Ambient brightness and presence sensing are unsupported on this device";
    }
    if (!c.auto_rotation && previous->hardware_auto_rotation != next->hardware_auto_rotation)
    {
        return "Automatic rotation is unsupported on this device";
    }
    if (!c.rotation && previous->hardware_rotation != next->hardware_rotation)
    {
        return "Display rotation is unsupported on this device";
    }
    return NULL;
}

bool device_capabilities_add_json(cJSON *root)
{
    const device_capabilities_t c = device_capabilities_get();
    /* One bounded raw member avoids allocating separate nodes and keys for each boolean on the S3. */
    char manifest[640];
    int length = snprintf(manifest, sizeof(manifest),
                          "{\"schema_version\":1,\"features\":{\"wifi\":%s,\"wifi_csi\":%s,\"ethernet\":%s,\"hosted_c6\":%s,"
                          "\"wifi_ipv4\":%s,\"ethernet_ipv4\":%s,\"wifi_ap\":%s,"
                          "\"rotation\":%s,\"auto_rotation\":%s,\"sound\":%s,\"voice_assistant\":%s,\"wake_word\":%s,\"microphone\":%s,"
                          "\"local_camera\":%s,\"ambient_camera\":%s,\"auto_brightness\":%s,\"presence_detection\":%s,"
                          "\"local_relay\":%s,\"rs485\":%s,\"remote_display\":%s,\"remote_touch\":%s},"
                          "\"limits\":{\"relay_count\":%u,\"rs485_port_count\":%u},"
                          "\"defaults\":{\"auto_brightness\":%s,\"presence_wake\":%s,\"auto_rotation\":%s}}",
                          json_bool(c.wifi), json_bool(c.wifi_csi), json_bool(c.ethernet), json_bool(c.hosted_c6), json_bool(c.wifi),
                          json_bool(c.ethernet), json_bool(c.wifi_ap), json_bool(c.rotation), json_bool(c.auto_rotation),
                          json_bool(c.sound), json_bool(c.voice_assistant), json_bool(c.voice_assistant), json_bool(c.voice_assistant),
                          json_bool(c.local_camera), json_bool(c.ambient_camera), json_bool(c.ambient_camera), json_bool(c.ambient_camera),
                          json_bool(c.relay_count != 0), json_bool(c.rs485_port_count != 0), json_bool(c.remote_display),
                          json_bool(c.remote_display), c.relay_count, c.rs485_port_count, json_bool(APP_AMBIENT_DEFAULT_ON),
                          json_bool(APP_AMBIENT_DEFAULT_ON), json_bool(APP_AUTO_ROTATION_DEFAULT_ON));
    return length > 0 && (size_t) length < sizeof(manifest) && cJSON_AddRawToObject(root, "capabilities", manifest) != NULL;
}
