/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include "device_capabilities.h"
#include "net/network_support.h"
#include "cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Switch the lightweight driver support queries without running any peripheral or HTTP server. */
static bool ambient, output, automatic, sound;
#ifdef EXPECT_WIFI_CSI
static const bool csi = true;
#else
static const bool csi = false;
#endif
bool display_orientation_supported(void) { return true; }
bool display_orientation_auto_supported(void) { return automatic; }
bool ambient_camera_available(void) { return ambient; }
bool camera_output_available(void) { return output; }
bool audio_out_available(void) { return sound; }

static size_t attempts, fail_at, allocations, frees, bytes;
static void *manifest_alloc(size_t n)
{
    if (++attempts == fail_at) return NULL;
    void *p = malloc(n);
    if (p) { ++allocations; bytes += n; }
    return p;
}
static void manifest_free(void *p)
{
    if (p) ++frees;
    free(p);
}

static void manifest_allocation_failures(void)
{
    cJSON_Hooks hooks = {.malloc_fn = manifest_alloc, .free_fn = manifest_free};
    cJSON_InitHooks(&hooks);
    cJSON *root = cJSON_CreateObject();
    size_t root_bytes = bytes;
    assert(root && device_capabilities_add_json(root));
    size_t per_manifest = attempts - 1;
    printf("Manifest allocation: %zu calls, %zu bytes on host\n", per_manifest, bytes - root_bytes);
    assert(per_manifest <= 3);
    cJSON_Delete(root);
    assert(allocations == frees);
    for (size_t i = 1; i <= per_manifest; i++)
    {
        root = cJSON_CreateObject();
        assert(root);
        fail_at = attempts + i;
        assert(!device_capabilities_add_json(root));
        assert(!cJSON_HasObjectItem(root, "capabilities"));
        cJSON_Delete(root);
        assert(allocations == frees);
    }
    cJSON_InitHooks(NULL);
}

static void manifest(void)
{
    cJSON *root = cJSON_CreateObject();
    assert(device_capabilities_add_json(root));
    char *wire = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    assert(wire);
    root = cJSON_Parse(wire);
    const cJSON *manifest = cJSON_GetObjectItemCaseSensitive(root, "capabilities");
    assert(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(manifest, "schema_version")) == 1);
    const cJSON *f = cJSON_GetObjectItemCaseSensitive(manifest, "features");
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "wifi_ipv4")) == APP_NETWORK_WIFI);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "ethernet_ipv4")) == APP_NETWORK_ETHERNET);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "wifi_ap")) == APP_NETWORK_AP);
    assert(cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(f, "wifi_csi")));
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "wifi_csi")) == csi);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "ambient_camera")) == ambient);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "auto_brightness")) == ambient);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "presence_detection")) == ambient);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "local_camera")) == output);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "auto_rotation")) == automatic);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "sound")) == sound);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "rotation")));
    const cJSON *limits = cJSON_GetObjectItemCaseSensitive(manifest, "limits");
#if CONFIG_APP_PANEL_86_ETH_2RO
    assert(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(limits, "relay_count")) == 2);
    assert(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(limits, "rs485_port_count")) == 1);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(f, "local_relay")));
#else
    assert(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(limits, "relay_count")) == 0);
    assert(cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(limits, "rs485_port_count")) == 0);
    assert(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(f, "local_relay")));
#endif
    const cJSON *defaults = cJSON_GetObjectItemCaseSensitive(manifest, "defaults");
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(defaults, "auto_brightness")) == APP_AMBIENT_DEFAULT_ON);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(defaults, "auto_rotation")) == APP_AUTO_ROTATION_DEFAULT_ON);
    printf("Capability response member: %zu bytes\n", strlen(wire) - 2);
    cJSON_Delete(root);
    free(wire);
}

static void layout_bindings(void)
{
    const char *old_text = "{\"pages\":[{\"widgets\":[{\"type\":\"camera_tile\",\"id\":\"a\",\"camera_source\":\"local\"}]}]}";
    const char *external_text = "{\"pages\":[{\"widgets\":[{\"type\":\"camera_tile\",\"id\":\"a\",\"camera_source\":\"door\"},"
                                "{\"type\":\"camera_tile\",\"id\":\"b\",\"entity_id\":\"camera.hall\"}]}]}";
    cJSON *old = cJSON_Parse(old_text), *external = cJSON_Parse(external_text);
    assert(old && external);
    assert(device_layout_adds_local_camera(old, NULL));
    assert(device_layout_adds_local_camera(old, external));
    assert(!device_layout_adds_local_camera(old, old));
    assert(!device_layout_adds_local_camera(external, NULL));
    assert(!device_layout_adds_local_camera(external, old));
    cJSON_Delete(old);
    cJSON_Delete(external);
}

static void csi_settings(void)
{
    runtime_settings_t old = {.wifi_ipv4.enabled = true, .wifi_csi = wifi_csi_settings_defaults()}, edit = old;
    edit.wifi_csi.enabled = true;
    if (!csi)
    {
        assert(device_capabilities_settings_error(&old, &edit));
        edit = old;
        assert(!device_capabilities_settings_error(&old, &edit));
        return;
    }
    /* A CSI-capable build can retain preferences without a live radio lease. */
    assert(!device_capabilities_settings_error(&old, &edit));
    old = edit;
    edit.wifi_ipv4.enabled = false;
    assert(!device_capabilities_settings_error(&old, &edit)); /* Dormant settings are retained. */
    old = edit;
    edit.wifi_csi.night_wake = true;
    assert(device_capabilities_settings_error(&old, &edit));
    edit.wifi_ipv4.enabled = true;
    assert(!device_capabilities_settings_error(&old, &edit));
}

int main(void)
{
    manifest();
    manifest_allocation_failures();
    csi_settings();
    runtime_settings_t old = {.hardware_presence_sensitivity = 5, .sound_volume = 60}, edit = old;
    edit.hardware_active_brightness_percent = 70;
    assert(!device_capabilities_settings_error(&old, &edit));
    edit.hardware_presence_wake = true;
    assert(device_capabilities_settings_error(&old, &edit));
    edit.hardware_presence_wake = false;
    edit.hardware_auto_rotation = true;
    assert(device_capabilities_settings_error(&old, &edit));
    edit.hardware_auto_rotation = false;
    edit.sound_volume = 80;
    assert(device_capabilities_settings_error(&old, &edit));
    sound = true;
    assert(!device_capabilities_settings_error(&old, &edit));
    old.hardware_presence_wake = true;
    edit.hardware_presence_wake = true;
    assert(!device_capabilities_settings_error(&old, &edit)); /* Historical dormant setting echoed by a cached editor. */
    ambient = automatic = true;
    manifest(); /* Sensing and IMU without JPEG output. */
    edit.hardware_presence_wake = false;
    edit.hardware_auto_rotation = true;
    assert(!device_capabilities_settings_error(&old, &edit));
    output = true;
    manifest();
    layout_bindings();
    if (getenv("BETTA_MEASURE_CAPABILITIES"))
    {
        const int iterations = 10000;
        clock_t started = clock();
        for (int i = 0; i < iterations; ++i)
        {
            cJSON *r = cJSON_CreateObject();
            assert(r && device_capabilities_add_json(r));
            cJSON_Delete(r);
        }
        printf("Host manifest format, attach and free: %.2f us/call (%d calls)\n",
               1e6 * (clock() - started) / CLOCKS_PER_SEC / iterations, iterations);
    }
    puts("Capability discovery, settings compatibility and layout bindings passed.");
}
