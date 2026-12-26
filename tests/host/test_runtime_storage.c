/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings/runtime_settings.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "layout/layout_validate.h"

static char public_file[8192], layout_file[8192];
static unsigned writes, nvs_call, fail_nvs, fail_alloc;
static int file_error;
static bool fail_public_write, namespace_missing;
static unsigned json_alloc, fail_json;
static void *json_malloc(size_t n) { if (++json_alloc == fail_json) return NULL; return malloc(n); }
static bool gate_available = true, validation_ok = true;
static unsigned mac_reads;
static bool fail_mac;
static unsigned char blobs[4][2048];
static size_t blob_lengths[4];
static char legacy_values[3][512];
static bool legacy_present[3];
static FILE *storage_fopen(const char *, const char *);
static void *storage_calloc(size_t, size_t);
#ifdef _WIN32
static size_t storage_strlcpy(char *out, const char *text, size_t capacity)
{
    size_t length = strlen(text);
    if (capacity)
    {
        size_t n = length < capacity ? length : capacity - 1;
        memcpy(out, text, n);
        out[n] = '\0';
    }
    return length;
}
#define strlcpy storage_strlcpy
#endif
#define fopen storage_fopen
#define calloc storage_calloc
#include "../../main/settings/runtime_settings.c"
#include "../../main/settings/runtime_secrets.c"
#include "../../main/layout/layout_store.c"
#include "ui/ui_conn_endpoint.h"
#undef fopen
#undef calloc

esp_err_t esp_efuse_mac_get_default(uint8_t *mac)
{
    ++mac_reads;
    if (fail_mac) return ESP_FAIL;
    memcpy(mac, (uint8_t[]){0x02, 0xab, 0xcd, 0x00, 0x01, 0xaf}, 6);
    return ESP_OK;
}

static FILE *storage_fopen(const char *path, const char *mode)
{
    assert(strcmp(mode, "rb") == 0);
    if (file_error) { errno = file_error; file_error = 0; return NULL; }
    const char *text = strcmp(path, APP_SETTINGS_PATH) == 0 ? public_file : layout_file;
    if (text[0] == '\0') { errno = ENOENT; return NULL; }
    FILE *f = tmpfile(); assert(f); fwrite(text, 1, strlen(text), f); rewind(f); return f;
}
static void *storage_calloc(size_t n, size_t size)
{
    if (fail_alloc && --fail_alloc == 0) return NULL;
    return calloc(n, size);
}
bool flash_gate_enter(uint32_t ms) { (void)ms; return gate_available; }
void flash_gate_leave(void) {}
esp_err_t atomic_file_write_locked(const char *path, const void *data, size_t len)
{
    ++writes;
    if (fail_public_write) return ESP_FAIL;
    if (file_error) { file_error = 0; return ESP_FAIL; }
    char *dst = strcmp(path, APP_SETTINGS_PATH) == 0 ? public_file : layout_file;
    assert(len < 8192); memcpy(dst, data, len); dst[len] = '\0'; return ESP_OK;
}
esp_err_t atomic_file_write(const char *path, const void *data, size_t len) { return atomic_file_write_locked(path, data, len); }
bool layout_validate_json(const char *json, layout_validation_result_t *out) { (void)json; (void)out; return validation_ok; }
bool i18n_store_normalize_language_code(const char *in, char *out, size_t n) { strlcpy(out, in, n); return true; }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return calloc(1, sizeof(int)); }
void vSemaphoreDelete(SemaphoreHandle_t m) { free(m); }
static unsigned settings_takes;
static TickType_t settings_wait;
BaseType_t xSemaphoreTake(SemaphoreHandle_t m, TickType_t t)
{
    if (m == s_settings_lock) { ++settings_takes; settings_wait = t; }
    if (*m) return pdFALSE;
    *m = 1;
    return pdTRUE;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t m) { *m = 0; return pdTRUE; }
static bool nvs_fault(void) { return ++nvs_call == fail_nvs; }
esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *out) { (void)name; if (nvs_fault()) return ESP_FAIL; if (namespace_missing && mode == NVS_READONLY) return ESP_ERR_NVS_NOT_FOUND; *out = 1; return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }
static int slot(const char *key)
{
    assert(strlen(key) > 0);
    return (strncmp(key, "ap_sec_", 7) == 0 ? 2 : 0) + (key[strlen(key) - 1] == '1');
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *n)
{
    (void)h; if (nvs_fault()) return ESP_FAIL; int i = slot(key);
    if (!blob_lengths[i]) return ESP_ERR_NVS_NOT_FOUND;
    if (*n < blob_lengths[i]) return ESP_ERR_NVS_INVALID_LENGTH;
    *n = blob_lengths[i]; memcpy(out, blobs[i], *n); return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *data, size_t n)
{
    (void)h; if (nvs_fault()) return ESP_FAIL; int i = slot(key); assert(n <= sizeof(blobs[i]));
    /* Worst case: set persisted even if the following commit fails. */
    memcpy(blobs[i], data, n); blob_lengths[i] = n; return ESP_OK;
}
static int legacy_slot(const char *key) { return strcmp(key,"wifi_pwd") == 0 ? 0 : strcmp(key,"ha_token") == 0 ? 1 : 2; }
esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *out, size_t *n)
{
    (void)h; if (nvs_fault()) return ESP_FAIL;
    if (!legacy_present[legacy_slot(key)]) return ESP_ERR_NVS_NOT_FOUND;
    const char *s = legacy_values[legacy_slot(key)];
    if (*n < strlen(s) + 1) return ESP_ERR_NVS_INVALID_LENGTH;
    strlcpy(out, s, *n); *n = strlen(s) + 1; return ESP_OK;
}
esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *s) { (void)h; if(nvs_fault()) return ESP_FAIL; strlcpy(legacy_values[legacy_slot(key)], s, 512); legacy_present[legacy_slot(key)] = true; return ESP_OK; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return nvs_fault() ? ESP_FAIL : ESP_OK; }
esp_err_t nvs_erase_key(nvs_handle_t h, const char *key)
{
    (void) h;
    if (nvs_fault()) return ESP_FAIL;
    blob_lengths[slot(key)] = 0;
    return ESP_OK;
}
static void baseline(void)
{
    strcpy(public_file, "{\"version\":1,\"ha\":{\"ws_url\":\"ws://old/api\"},\"wifi\":{\"ssid\":\"old\"}}");
    strcpy(layout_file, "{\"version\":1,\"pages\":[]}");
    memset(blobs, 0, sizeof(blobs)); memset(blob_lengths, 0, sizeof(blob_lengths));
    strcpy(legacy_values[0], "old-wifi"); strcpy(legacy_values[1], "old-token"); strcpy(legacy_values[2], "old-mqtt");
    for (int i = 0; i < 3; ++i) legacy_present[i] = true;
    writes = nvs_call = fail_nvs = fail_alloc = 0; file_error = 0; fail_public_write = namespace_missing = false; gate_available = validation_ok = true;
}
static runtime_settings_t changed(void)
{
    runtime_settings_t s; runtime_settings_set_defaults(&s); strcpy(s.ha_ws_url,"ws://new/api");
    strcpy(s.wifi_password,"new-wifi"); strcpy(s.ha_access_token,"new-token"); strcpy(s.mqtt_password,"new-mqtt"); return s;
}
static void expect_old(void)
{
    runtime_settings_t s; fail_nvs = 0;
    assert(runtime_settings_load(&s) == ESP_OK);
    assert(strcmp(s.ha_ws_url,"ws://old/api") == 0); assert(strcmp(s.ha_access_token,"old-token") == 0);
    assert(strcmp(s.wifi_password,"old-wifi") == 0); assert(strcmp(s.mqtt_password,"old-mqtt") == 0);
}

static void check_clock_persistence(void)
{
    runtime_settings_t settings, loaded;
    for (int analog = 0; analog < 2; analog++) {
        baseline();
        snprintf(public_file, sizeof(public_file),
            "{\"hardware\":{\"saver_mode\":\"clock\",\"clock\":{\"analog\":%s,"
            "\"format_24h\":false,\"show_date\":false,\"show_seconds\":false,\"brightness\":17}}}",
            analog ? "true" : "false");
        assert(runtime_settings_load(&settings) == ESP_OK);
        assert(settings.display_clock.style == (analog ? DISPLAY_CLOCK_ANALOG : DISPLAY_CLOCK_DIGITAL));
        assert(runtime_settings_save(&settings) == ESP_OK);
        assert(runtime_settings_load(&loaded) == ESP_OK);
        assert(display_clock_equal(&settings.display_clock, &loaded.display_clock));
        for (int style = DISPLAY_CLOCK_DIGITAL; style <= DISPLAY_CLOCK_FLIP; style++) {
            settings.display_clock.style = (display_clock_style_t)style;
            for (int enabled = 0; enabled < 2; enabled++) {
                strcpy(settings.hardware_saver_mode, enabled ? "clock" : "disabled");
                assert(runtime_settings_save(&settings) == ESP_OK);
                assert(runtime_settings_load(&loaded) == ESP_OK);
                assert(display_clock_equal(&settings.display_clock, &loaded.display_clock));
                assert(strcmp(loaded.hardware_saver_mode, settings.hardware_saver_mode) == 0);
                assert(!loaded.display_clock.format_24h && !loaded.display_clock.show_date && !loaded.display_clock.show_seconds);
                assert(loaded.display_clock.brightness == 17);
                assert(strcmp(layout_file, "{\"version\":1,\"pages\":[]}") == 0);
                assert(strcmp(loaded.ha_access_token, "old-token") == 0);
            }
        }
    }
    puts("clock storage: legacy migration and 12 style/disable/re-enable persistence round trips passed");
}

static network_field_error_t merge_network(runtime_settings_t *settings, const char *json)
{
    cJSON *root = cJSON_Parse(json);
    assert(root);
    network_field_error_t error = network_settings_read(root, settings, false, NULL);
    if (!error.code)
    {
        error = network_settings_validate(settings, true, true, true);
    }
    cJSON_Delete(root);
    return error;
}

static void check_mdns_persistence(void)
{
    baseline();
    runtime_settings_t settings, saved;
    fail_mac = true;
    assert(runtime_settings_init() == ESP_OK && writes == 0);
    assert(runtime_settings_load(&settings) == ESP_OK && !settings.mdns_hostname[0]);
    fail_mac = false;
    baseline();
    public_file[0] = '\0';
    assert(runtime_settings_init() == ESP_OK && strstr(public_file, "\"mdns_hostname\":\"betta-0001af\""));
    assert(runtime_settings_load(&settings) == ESP_OK && !strcmp(settings.mdns_hostname, "betta-0001af"));

    baseline();
    mac_reads = 0;
    assert(runtime_settings_init() == ESP_OK && writes == 0);
    assert(runtime_settings_load(&settings) == ESP_OK && !strcmp(settings.mdns_hostname, "betta-0001af"));
    assert(runtime_settings_load(&saved) == ESP_OK && !strcmp(saved.mdns_hostname, settings.mdns_hostname));
    assert(mac_reads == 1);
    assert(!merge_network(&settings, "{\"mdns_hostname\":\"Betta-55A9A8\"}").code);
    assert(!strcmp(settings.mdns_hostname, "betta-55a9a8"));
    assert(!network_settings_changes(&saved, &settings));
    assert(runtime_settings_save(&settings) == ESP_OK);
    assert(runtime_settings_init() == ESP_OK);
    assert(runtime_settings_load(&saved) == ESP_OK && !strcmp(saved.mdns_hostname, "betta-55a9a8"));
    assert(!merge_network(&saved, "{\"wifi\":{\"ap\":{\"policy\":\"always\"}}}").code);
    assert(!strcmp(saved.mdns_hostname, "betta-55a9a8"));

    static const struct { const char *input, *error; } invalid[] = {
        {"{\"mdns_hostname\":true}", "invalid_type"},
        {"{\"mdns_hostname\":null}", "invalid_type"},
        {"{\"mdns_hostname\":\"a\",\"mdns_hostname\":\"b\"}", "duplicate_field"},
        {"{\"mdns_hostname\":\"-panel\"}", "invalid_hostname"},
        {"{\"mdns_hostname\":\"panel-\"}", "invalid_hostname"},
        {"{\"mdns_hostname\":\"panel.local\"}", "invalid_hostname"},
        {"{\"mdns_hostname\":\"http://panel\"}", "invalid_hostname"},
        {"{\"mdns_hostname\":\"panel name\"}", "invalid_hostname"},
        {"{\"mdns_hostname\":\"a_b\"}", "invalid_hostname"},
        {"{\"mdns_hostname\":\"\\u00e9\"}", "invalid_hostname"},
        {"{\"mdns_hostname\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}", "invalid_hostname"},
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        network_field_error_t error = merge_network(&saved, invalid[i].input);
        assert(error.code && !strcmp(error.field, "mdns_hostname") && !strcmp(error.code, invalid[i].error));
        assert(!strcmp(saved.mdns_hostname, "betta-55a9a8"));
    }
    const char embedded[] = "{\"mdns_hostname\":\"panel\\u0000junk\"}";
    assert(!network_settings_json_text(embedded, sizeof(embedded) - 1));
    assert(!merge_network(&saved, "{\"mdns_hostname\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcde\"}").code);
    assert(strlen(saved.mdns_hostname) == 63);
    assert(runtime_settings_save(&saved) == ESP_OK && runtime_settings_load(&settings) == ESP_OK);
    assert(!strcmp(settings.mdns_hostname, saved.mdns_hostname));
    assert(!merge_network(&settings, "{\"mdns_hostname\":\"\"}").code && !network_settings_changes(&saved, &settings));
    assert(runtime_settings_save(&settings) == ESP_OK && runtime_settings_init() == ESP_OK);
    assert(runtime_settings_load(&saved) == ESP_OK);
    assert(!saved.mdns_hostname[0] && !strcmp(saved.wifi_password, "old-wifi") && !strcmp(saved.ha_access_token, "old-token"));
    puts("mDNS settings: factory MAC defaults, migration, validation, rename, disable and preserved credentials passed");
}

static void check_network_persistence(void)
{
    baseline();
    runtime_settings_t original, loaded;
    uint32_t rev;
    assert(runtime_settings_load_revision(&original, &rev) == ESP_OK && rev == 0);
    assert(original.wifi_ipv4.enabled && !original.wifi_ipv4.static_ip && original.ethernet_ipv4.enabled &&
           !original.ethernet_ipv4.static_ip && !original.wifi_ap_always && !original.wifi_ap_password[0]);
    runtime_settings_t candidate = original;
    assert(!merge_network(&candidate, "{\"wifi\":{\"ipv4\":{\"mode\":\"static\",\"address\":\"192.168.4.10\","
                                    "\"netmask\":\"255.255.255.0\",\"dns2\":\"1.1.1.1\"},"
                                    "\"ap\":{\"policy\":\"always\",\"password\":\"fixture-passphrase\"}},"
                                    "\"ethernet\":{\"ipv4\":{\"enabled\":false,\"address\":\"10.0.0.4\"}}}").code);
    assert(network_settings_changes(&original, &candidate) == (NETWORK_CHANGE_STA | NETWORK_CHANGE_ETH | NETWORK_CHANGE_AP));
    assert(network_ap_address(candidate.wifi_ipv4.address, candidate.wifi_ipv4.netmask, 0, 0) == 0xac1fff01);
    assert(runtime_settings_load(&loaded) == ESP_OK && !loaded.wifi_ipv4.static_ip);
    assert(!loaded.wifi_ap_password[0] && !writes); /* An unconfirmed candidate never touches flash. */

    fail_public_write = true;
    assert(runtime_settings_save_revision(&candidate, rev) != ESP_OK);
    expect_old();
    assert(runtime_settings_load(&loaded) == ESP_OK && !loaded.wifi_ap_password[0]);
    fail_public_write = false;
    assert(runtime_settings_save_revision(&candidate, rev) == ESP_OK);
    assert(runtime_settings_save_revision(&original, rev) == ESP_ERR_INVALID_STATE);
    assert(!strstr(public_file, "fixture-passphrase"));
    assert(runtime_settings_load(&loaded) == ESP_OK && !network_settings_changes(&candidate, &loaded));
    assert(loaded.wifi_ipv4.gateway == 0 && loaded.wifi_ipv4.dns2 == 0x01010101);
    assert(strcmp(loaded.wifi_ap_password, "fixture-passphrase") == 0);
    assert(strcmp(loaded.wifi_password, "old-wifi") == 0 && strcmp(loaded.ha_access_token, "old-token") == 0);
    assert(!merge_network(&loaded, "{\"wifi\":{\"ipv4\":{\"mode\":\"dhcp\"}},\"ethernet\":{\"ipv4\":{\"enabled\":true}}}").code);
    assert(runtime_settings_save(&loaded) == ESP_OK && runtime_settings_load(&loaded) == ESP_OK);
    assert(loaded.ethernet_ipv4.enabled && loaded.ethernet_ipv4.address == 0x0a000004 && !loaded.wifi_ipv4.static_ip &&
           loaded.wifi_ipv4.address == 0xc0a8040a);
    assert(!merge_network(&loaded, "{\"wifi\":{\"ap\":{\"clear_password\":true}}}").code);
    assert(runtime_settings_save(&loaded) == ESP_OK && runtime_settings_load(&loaded) == ESP_OK && !loaded.wifi_ap_password[0]);

    static const struct { const char *input, *error; } invalid[] = {
        {"{\"wifi\":{\"ipv4\":{\"address\":\"010.0.0.4\"}}}", "invalid_ipv4"},
        {"{\"wifi\":{\"ipv4\":{\"address\":\"127.1.1.4\"}}}", "invalid_ipv4"},
        {"{\"wifi\":{\"ipv4\":{\"address\":\"224.0.0.4\"}}}", "invalid_ipv4"},
        {"{\"wifi\":{\"ipv4\":{\"netmask\":\"255.0.255.0\"}}}", "invalid_netmask"},
        {"{\"wifi\":{\"ipv4\":{\"mode\":\"static\",\"address\":\"192.168.4.255\"}}}", "invalid_host"},
        {"{\"wifi\":{\"ipv4\":{\"mode\":\"static\",\"gateway\":\"192.168.4.10\"}}}", "invalid_gateway"},
        {"{\"wifi\":{\"ipv4\":{\"mode\":\"static\",\"gateway\":\"1.1.1.1\"}}}", "invalid_gateway"},
        {"{\"wifi\":{\"ipv4\":{\"dns1\":42}}}", "invalid_ipv4"},
        {"{\"wifi\":{\"ipv4\":{\"mode\":\"static\",\"dns1\":\"192.168.4.255\"}}}", "invalid_host"},
        {"{\"wifi\":{\"ipv4\":{\"mode\":\"static\",\"dns2\":\"192.168.4.0\"}}}", "invalid_host"},
        {"{\"ethernet\":{\"ipv4\":{\"mode\":\"static\",\"netmask\":\"255.255.255.0\",\"dns2\":\"10.0.0.255\"}}}", "invalid_host"},
        {"{\"wifi\":{\"ap\":{\"password\":\"short\"}}}", "invalid_password"},
        {"{\"wifi\":{\"ipv4\":{\"mode\":\"static\"}},\"ethernet\":{\"ipv4\":{\"mode\":\"static\","
         "\"address\":\"192.168.4.10\",\"netmask\":\"255.255.255.0\"}}}", "duplicate_address"},
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i)
    {
        candidate = loaded;
        network_field_error_t error = merge_network(&candidate, invalid[i].input);
        assert(error.field && error.code && !strcmp(error.code, invalid[i].error));
    }
    candidate = loaded;
    assert(!merge_network(&candidate, "{\"wifi\":{\"ipv4\":{\"mode\":\"static\",\"dns1\":\"10.0.0.255\"}}}").code);
    candidate.wifi_ipv4.dns1 = 0xc0a804ff; /* Previously accepted on disk. */
    assert(runtime_settings_save(&candidate) == ESP_OK && runtime_settings_load(&candidate) == ESP_OK);
    assert(candidate.wifi_ipv4.dns1 == 0xc0a804ff);
    assert(!merge_network(&loaded, "{\"wifi\":{\"ipv4\":{\"mode\":\"static\"}},\"ethernet\":{\"ipv4\":{\"mode\":\"static\","
                                   "\"address\":\"192.168.4.11\",\"netmask\":\"255.255.255.0\"}}}").code);
    strcpy(public_file, "{\"version\":42}");
    assert(runtime_settings_load(&loaded) == ESP_ERR_INVALID_RESPONSE);
    const char embedded[] = "{\"wifi\":{\"ipv4\":{\"address\":\"192.0.2.1\\u0000junk\"}}}";
    const char escaped[] = "{\"wifi\":{\"ap\":{\"password\":\"test\\\\u0000\"}}}";
    assert(!network_settings_json_text(embedded, sizeof(embedded) - 1));
    assert(network_settings_json_text(escaped, sizeof(escaped) - 1));
    puts("Network settings: DHCP migration, validation, isolated profiles, generation protection and secret clearing passed");
}

static void check_wifi_csi_settings(void)
{
    baseline();
    runtime_settings_t settings, loaded;
    assert(runtime_settings_load(&settings) == ESP_OK);
    assert(!settings.wifi_csi.enabled && !settings.wifi_csi.night_wake);
    assert(settings.wifi_csi.sensitivity == 5 && settings.wifi_csi.hold_seconds == 30);
    assert(runtime_settings_save(&settings) == ESP_OK && !strstr(public_file, "\"wifi_csi\""));

    cJSON *patch = cJSON_Parse("{\"enabled\":true,\"night_wake\":true,\"sensitivity\":10,\"hold_seconds\":300}");
    assert(patch && wifi_csi_settings_parse(patch, &settings.wifi_csi));
    cJSON_Delete(patch);
    assert(settings.wifi_csi.enabled && settings.wifi_csi.night_wake);
    assert(settings.wifi_csi.sensitivity == 10 && settings.wifi_csi.hold_seconds == 300);
    for (int step = 0; step < 3; ++step)
    {
        settings.wifi_ipv4.enabled = step != 1;
        assert(runtime_settings_save(&settings) == ESP_OK && strstr(public_file, "\"wifi_csi\""));
        assert(!strstr(public_file, "\"wifi_csi_status\""));
        memset(&loaded, 0, sizeof(loaded));
        assert(runtime_settings_load(&loaded) == ESP_OK);
        assert(loaded.wifi_ipv4.enabled == settings.wifi_ipv4.enabled);
        assert(wifi_csi_settings_equal(&settings.wifi_csi, &loaded.wifi_csi));
    }
    patch = cJSON_Parse("{\"enabled\":false}");
    assert(patch && wifi_csi_settings_parse(patch, &settings.wifi_csi));
    cJSON_Delete(patch);
    assert(runtime_settings_save(&settings) == ESP_OK && runtime_settings_load(&loaded) == ESP_OK);
    assert(!loaded.wifi_csi.enabled && loaded.wifi_csi.night_wake);
    assert(loaded.wifi_csi.sensitivity == 10 && loaded.wifi_csi.hold_seconds == 300);

    const char *invalid[] = {"null", "[]", "{\"enabled\":1}", "{\"night_wake\":\"true\"}", "{\"sensitivity\":0}",
                             "{\"sensitivity\":11}", "{\"sensitivity\":2.5}", "{\"hold_seconds\":4}", "{\"hold_seconds\":301}",
                             "{\"enabled\":true,\"hold_seconds\":5.5}", "{\"hold_seconds\":null}"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i)
    {
        patch = cJSON_Parse(invalid[i]);
        assert(patch && !wifi_csi_settings_parse(patch, &loaded.wifi_csi));
        assert(wifi_csi_settings_equal(&settings.wifi_csi, &loaded.wifi_csi));
        cJSON_Delete(patch);
    }
    patch = cJSON_Parse("{\"sensitivity\":1,\"hold_seconds\":5}");
    assert(patch && wifi_csi_settings_parse(patch, &loaded.wifi_csi));
    cJSON_Delete(patch);
    assert(!loaded.wifi_csi.enabled && loaded.wifi_csi.night_wake);
    assert(loaded.wifi_csi.sensitivity == 1 && loaded.wifi_csi.hold_seconds == 5);
    baseline();
    puts("Wi-Fi CSI: opt-in migration, partial updates, range checks and retained station/detector preferences passed");
}

static void check_network_size(void)
{
    runtime_settings_t settings;
    runtime_settings_set_defaults(&settings);
#define FILL(field, byte) memset(settings.field, byte, sizeof(settings.field) - 1)
    FILL(wifi_ssid, '"');
    FILL(wifi_password, 'f');
    FILL(wifi_bssid, 'A');
    FILL(wifi_ap_password, '"');
    FILL(mdns_hostname, 'a');
    FILL(ha_ws_url, '"');
    memcpy(settings.ha_ws_url, "wss://", 6);
    FILL(ha_access_token, '"');
    FILL(mqtt_broker_host, 'a');
    FILL(mqtt_username, '"');
    FILL(mqtt_password, '"');
    FILL(mqtt_topic_prefix, '"');
    FILL(mqtt_device_name, '"');
    FILL(device_room, '"');
    FILL(ntp_server, 'n');
    FILL(time_tz, 't');
    FILL(topbar_weather_entity_id, 'a');
    FILL(topbar_stock_entity_id, 'a');
    FILL(topbar_sonos_alarm_entity, 'a');
    FILL(topbar_sonos_alarm_player, 'a');
    memcpy(settings.topbar_sonos_alarm_entity, "switch.", 7);
    memcpy(settings.topbar_sonos_alarm_player, "media_player.", 13);
    FILL(hardware_saver_weather_entity_id, 'a');
#undef FILL
    settings.wifi_ipv4 = (ipv4_profile_t) {0xdfdfe9fa, 0xffff0000, 0xdfdfe9fb, 0xdfdfe9fc, 0xdfdfe9fd, true, true};
    settings.ethernet_ipv4 = settings.wifi_ipv4;
    settings.ethernet_ipv4.address -= 1;
    settings.wifi_ap_always = true;
    settings.wifi_csi.sensitivity = 10;
    settings.wifi_csi.hold_seconds = 300;
    assert(runtime_settings_check_size(&settings) == ESP_OK);
    char *public_text = NULL;
    assert(serialize_public_settings(&settings, UINT32_MAX, &public_text) == ESP_OK);
    size_t public_size = strlen(public_text);
    cJSON *request = cJSON_Parse(public_text);
    assert(request && public_size < APP_SETTINGS_MAX_JSON_LEN);
    cJSON_free(public_text);
    cJSON *wifi = cJSON_GetObjectItemCaseSensitive(request, "wifi");
    assert(cJSON_AddStringToObject(wifi, "password", settings.wifi_password));
    cJSON *ap = cJSON_GetObjectItemCaseSensitive(wifi, "ap");
    cJSON_DeleteItemFromObjectCaseSensitive(ap, "password_set");
    assert(cJSON_AddStringToObject(ap, "password", settings.wifi_ap_password));
    assert(cJSON_AddStringToObject(cJSON_GetObjectItemCaseSensitive(request, "ha"), "access_token", settings.ha_access_token));
    assert(cJSON_AddStringToObject(cJSON_GetObjectItemCaseSensitive(request, "mqtt"), "password", settings.mqtt_password));
    char *wire = cJSON_PrintUnformatted(request);
    assert(wire && strlen(wire) < APP_SETTINGS_MAX_REQUEST_LEN);
    printf("Settings size: %zu B public, %zu B request; snapshot %zu B; AP secret record %zu B\n",
           public_size, strlen(wire), sizeof(settings), sizeof(ap_secret_record_t));
    cJSON_free(wire);
    cJSON_Delete(request);
    memset(settings.ha_ws_url + 6, 1, sizeof(settings.ha_ws_url) - 7);
    assert(runtime_settings_check_size(&settings) == ESP_ERR_INVALID_SIZE);
}

static void check_ha_setup(void)
{
    runtime_settings_t settings;
    baseline();
    legacy_present[1] = false; /* A saved URL with no token is still unconfigured. */
    assert(runtime_settings_load(&settings) == ESP_OK);
    assert(!settings.ha_setup_complete && !settings.ha_enabled && !runtime_settings_has_ha(&settings));

    fail_public_write = true;
    assert(runtime_settings_skip_ha_setup() != ESP_OK);
    fail_public_write = false;
    assert(runtime_settings_load(&settings) == ESP_OK && !settings.ha_setup_complete);

    assert(runtime_settings_skip_ha_setup() == ESP_OK);
    assert(runtime_settings_load(&settings) == ESP_OK);
    assert(settings.ha_setup_complete && !settings.ha_enabled && !runtime_settings_has_ha(&settings));
    assert(strcmp(settings.ha_ws_url, "ws://old/api") == 0);
    assert(strcmp(settings.wifi_ssid, "old") == 0 && strcmp(settings.wifi_password, "old-wifi") == 0);
    assert(strcmp(settings.mqtt_password, "old-mqtt") == 0);
    assert(strcmp(layout_file, "{\"version\":1,\"pages\":[]}") == 0);

    strcpy(settings.ha_access_token, "new-token");
    assert(runtime_settings_save(&settings) == ESP_OK);
    assert(runtime_settings_load(&settings) == ESP_OK && settings.ha_setup_complete && runtime_settings_has_ha(&settings));
    assert(strstr(public_file, "new-token") == NULL);
    assert(!settings.ha_enabled); /* Adding credentials alone preserves explicit off. */

    baseline(); /* Previously configured installations do not re-enter setup. */
    assert(runtime_settings_load(&settings) == ESP_OK && settings.ha_setup_complete && settings.ha_enabled);
    settings.ha_enabled = false;
    settings.ha_rest_enabled = true;
    fail_public_write = true;
    assert(runtime_settings_save(&settings) != ESP_OK);
    fail_public_write = false;
    assert(runtime_settings_load(&settings) == ESP_OK && settings.ha_enabled);
    settings.ha_enabled = false;
    settings.ha_rest_enabled = true;
    assert(runtime_settings_save(&settings) == ESP_OK);
    /* Simulate a new boot. Derive the choice from persistent storage alone. */
    memset(&settings, 0, sizeof(settings));
    assert(runtime_settings_load(&settings) == ESP_OK && !settings.ha_enabled && settings.ha_rest_enabled);
    assert(settings.ha_setup_complete);
    assert(runtime_settings_has_ha(&settings) && !strcmp(settings.ha_access_token, "old-token"));
    assert(!strstr(public_file, "old-token"));
    settings.ha_enabled = true;
    settings.ha_access_token[0] = '\0';
    assert(runtime_settings_save(&settings) == ESP_OK);
    assert(runtime_settings_load(&settings) == ESP_OK && settings.ha_setup_complete && !runtime_settings_has_ha(&settings));
    assert(settings.ha_enabled); /* Setup needed, but keep the chosen header indicator. */
    strcpy(public_file, "{\"ha\":{\"enabled\":\"false\"}}");
    assert(runtime_settings_load(&settings) == ESP_ERR_INVALID_RESPONSE);
    puts("HA switch: migration, failed save and disabled boot with stored credentials passed");
    baseline();
}

static void check_popup_endpoints(void)
{
    baseline();
    runtime_settings_t settings = changed();
    settings.ha_enabled = settings.mqtt_enabled = true;
    strcpy(settings.ha_ws_url, "wss://user:p@ss@[::1]:8123/api/websocket?email=a@b");
    strcpy(settings.mqtt_broker_host, "broker.invalid");
    settings.mqtt_broker_port = 8883;
    assert(runtime_settings_save(&settings) == ESP_OK);

    ui_conn_endpoint_t ha = {0}, mqtt = {0};
    ui_conn_endpoint_refresh(&ha, true);
    ui_conn_endpoint_refresh(&mqtt, false);
    assert(!ha.needs_ha_setup && !strcmp(ha.address, "[::1]:8123"));
    assert(!strcmp(mqtt.address, "broker.invalid:8883"));

    *s_settings_lock = 1;
    for (int i = 0; i < 2; ++i) {
        settings_takes = 0;
        ui_conn_endpoint_refresh(&ha, true);
        assert(settings_takes == 1 && settings_wait == 0);
        ui_conn_endpoint_refresh(&mqtt, false);
        assert(settings_takes == 2 && settings_wait == 0 && *s_settings_lock);
        assert(!ha.needs_ha_setup && !strcmp(ha.address, "[::1]:8123"));
        assert(!strcmp(mqtt.address, "broker.invalid:8883"));
    }
    *s_settings_lock = 0;
    strcpy(settings.ha_ws_url, "ws://replacement.invalid#fragment");
    settings.ha_access_token[0] = '\0';
    settings.mqtt_broker_port = 1883;
    assert(runtime_settings_save(&settings) == ESP_OK);
    fail_alloc = 1;
    ui_conn_endpoint_refresh(&ha, true);
    assert(!ha.needs_ha_setup && !strcmp(ha.address, "[::1]:8123"));
    ui_conn_endpoint_refresh(&ha, true);
    ui_conn_endpoint_refresh(&mqtt, false);
    assert(ha.needs_ha_setup && !strcmp(ha.address, "replacement.invalid"));
    assert(!strcmp(mqtt.address, "broker.invalid:1883"));

    *s_settings_lock = 1;
    ui_conn_endpoint_refresh(&ha, true);
    assert(ha.needs_ha_setup && !strcmp(ha.address, "replacement.invalid"));
    *s_settings_lock = 0;
    settings.ha_ws_url[0] = '\0';
    settings.mqtt_enabled = false;
    assert(runtime_settings_save(&settings) == ESP_OK);
    ui_conn_endpoint_refresh(&ha, true);
    ui_conn_endpoint_refresh(&mqtt, false);
    assert(!ha.address[0] && ha.needs_ha_setup && !mqtt.address[0]);
    puts("popup endpoints: single zero-wait reads, retention, recovery and clearing passed");
}

static void check_sonos_alarm_persistence(void)
{
    baseline();
    runtime_settings_t settings;
    assert(runtime_settings_load(&settings) == ESP_OK);
    assert(!settings.topbar_sonos_alarm_visible && settings.topbar_sonos_alarm_wake);
    assert(!settings.topbar_sonos_alarm_entity[0] && !settings.topbar_sonos_alarm_player[0]);
    strcpy(settings.topbar_sonos_alarm_entity, "switch.kitchen_alarm");
    strcpy(settings.topbar_sonos_alarm_player, "media_player.kitchen");
    settings.topbar_sonos_alarm_wake = false;
    for (int step = 0; step < 3; ++step) {
        settings.topbar_sonos_alarm_visible = step != 1;
        assert(runtime_settings_save(&settings) == ESP_OK);
        memset(&settings, 0, sizeof(settings));
        assert(runtime_settings_load(&settings) == ESP_OK);
        assert(settings.topbar_sonos_alarm_visible == (step != 1) && !settings.topbar_sonos_alarm_wake);
        assert(!strcmp(settings.topbar_sonos_alarm_entity, "switch.kitchen_alarm"));
        assert(!strcmp(settings.topbar_sonos_alarm_player, "media_player.kitchen"));
        assert(!strcmp(settings.wifi_password, "old-wifi"));
    }
    puts("Sonos alarm: defaults, enable, disable, re-enable and retained configuration passed");
}

int main(void)
{
    check_network_size();
    check_mdns_persistence();
    check_network_persistence();
    check_wifi_csi_settings();
    check_clock_persistence();
    check_ha_setup();
    check_popup_endpoints();
    check_sonos_alarm_persistence();
    runtime_settings_t next = changed(), loaded;
    unsigned cases = 0;
    assert(next.ui_page_animations); /* new installations and legacy settings */
    baseline(); assert(runtime_settings_load(&loaded) == ESP_OK && loaded.ui_page_animations);
    for (int enabled = 0; enabled < 2; enabled++) {
        baseline(); next.ui_page_animations = enabled;
        assert(runtime_settings_save(&next) == ESP_OK);
        assert(runtime_settings_load(&loaded) == ESP_OK && loaded.ui_page_animations == enabled);
        ++cases;
    }

    for (unsigned fault = 1; fault <= 17; ++fault) {
        baseline(); fail_nvs = fault;
        esp_err_t err = runtime_settings_save(&next);
        if (err != ESP_OK) { assert(writes == 0); expect_old(); }
        else { fail_nvs = 0; assert(runtime_settings_load(&loaded) == ESP_OK); assert(strcmp(loaded.ha_access_token,"new-token") == 0); }
        ++cases;
    }
    baseline(); assert(runtime_settings_save(&next) == ESP_OK); assert(!strstr(public_file,"new-token"));
    assert(legacy_values[0][0] == 0 && legacy_values[1][0] == 0 && legacy_values[2][0] == 0);
    assert(runtime_settings_load(&loaded) == ESP_OK); assert(strcmp(loaded.ha_ws_url,next.ha_ws_url) == 0);
    char saved[8192]; strcpy(saved,public_file);
    for (unsigned fault = 1; fault <= 8; ++fault) {
        nvs_call = 0; fail_nvs = fault; writes = 0; next.ha_access_token[0] = 'X';
        assert(runtime_settings_save(&next) != ESP_OK); assert(strcmp(saved, public_file) == 0);
        fail_nvs = 0; assert(runtime_settings_load(&loaded) == ESP_OK); assert(strcmp(loaded.ha_access_token,"new-token") == 0); ++cases;
    }
    /* Readers never pair a generation mismatch with an older legacy token. */
    blob_lengths[1] = 0; strcpy(legacy_values[1],"unsafe-old-token");
    assert(runtime_settings_load(&loaded) != ESP_OK); assert(loaded.ha_access_token[0] == 0);
    baseline(); fail_nvs = 1; assert(runtime_settings_init() != ESP_OK); assert(writes == 0); expect_old();
    for (unsigned fault = 1; fault <= 3; ++fault) {
        baseline(); fail_alloc = fault; assert(runtime_settings_init() != ESP_OK); assert(writes == 0); expect_old(); ++cases;
    }
    baseline(); file_error = EIO; assert(runtime_settings_init() != ESP_OK); assert(writes == 0); expect_old();
    baseline(); gate_available = false; assert(runtime_settings_save(&next) == ESP_ERR_TIMEOUT); assert(writes == 0); gate_available = true; expect_old();
    baseline(); *s_settings_lock = 1; assert(runtime_settings_save(&next) == ESP_ERR_TIMEOUT); assert(runtime_settings_load(&loaded) == ESP_ERR_TIMEOUT); *s_settings_lock = 0; expect_old();
    baseline(); fail_alloc = 1; assert(layout_store_init() == ESP_ERR_NO_MEM); assert(writes == 0);
    baseline(); file_error = EIO; assert(layout_store_init() == ESP_FAIL); assert(writes == 0);
    baseline(); validation_ok = false; assert(layout_store_init() == ESP_OK); assert(writes == 0);
    baseline(); fail_alloc = 2; assert(layout_store_init() == ESP_OK); assert(writes == 0);
    baseline(); layout_file[0] = 0; assert(layout_store_init() == ESP_OK); assert(writes == 1);
    cJSON *default_layout = cJSON_Parse(layout_file);
    assert(default_layout && cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(default_layout, "pages")) == 0);
    cJSON_Delete(default_layout);
    writes = 0; assert(layout_store_init() == ESP_OK && writes == 0); /* empty is a saved layout */
    baseline(); namespace_missing = true; loaded = changed();
    assert(runtime_secrets_load(0, &loaded, false) == ESP_OK);
    assert(!loaded.wifi_password[0] && !loaded.ha_access_token[0] && !loaded.mqtt_password[0]);
    baseline(); fail_public_write = true; assert(runtime_settings_save(&next) != ESP_OK); expect_old();
    baseline(); json_alloc = 0; fail_json = 0;
    next.wifi_csi.enabled = true; /* Include the optional object in the allocation fault sweep. */
    cJSON_Hooks count_hooks = {json_malloc, free}; cJSON_InitHooks(&count_hooks);
    assert(runtime_settings_save(&next) == ESP_OK);
    unsigned allocation_count = json_alloc; cJSON_InitHooks(NULL);
    for (unsigned fault = 1; fault <= allocation_count; ++fault) {
        baseline(); json_alloc = 0; fail_json = fault;
        cJSON_Hooks hooks = {json_malloc, free}; cJSON_InitHooks(&hooks);
        esp_err_t saved = runtime_settings_save(&next);
        cJSON_InitHooks(NULL);
        if (saved != ESP_OK) { assert(writes == 0); expect_old(); }
        ++cases;
    }
    /* Supported legacy writers after rollback must not reactivate the retired snapshot. */
    baseline(); assert(runtime_settings_save(&next) == ESP_OK);
    strcpy(public_file, "{\"ha\":{\"ws_url\":\"ws://after-rollback/api\"},\"wifi\":{\"ssid\":\"after-rollback\"}}");
    strcpy(legacy_values[0], "rollback-wifi"); strcpy(legacy_values[1], "rollback-token"); strcpy(legacy_values[2], "rollback-mqtt");
    assert(runtime_settings_load(&loaded) == ESP_OK);
    assert(strcmp(loaded.ha_access_token,"rollback-token") == 0 && strcmp(loaded.ha_ws_url,"ws://after-rollback/api") == 0);
    baseline(); assert(runtime_settings_load(&loaded) == ESP_OK);
    assert(runtime_settings_save(&loaded) == ESP_OK);
    assert(strcmp(legacy_values[1], "old-token") == 0); /* unchanged credentials remain usable by older firmware */
    strcpy(public_file, "{\"ha\":{\"ws_url\":\"ws://old/api\"},\"wifi\":{\"ssid\":\"old\"}}");
    strcpy(legacy_values[1], "replacement-token");
    assert(runtime_settings_load(&loaded) == ESP_OK && strcmp(loaded.ha_access_token,"replacement-token") == 0);
    assert(runtime_settings_save(&loaded) == ESP_OK); /* slot zero reused by generation two */
    strcpy(public_file, "{\"ha\":{\"ws_url\":\"ws://old/api\"},\"wifi\":{\"ssid\":\"old\"}}");
    assert(runtime_settings_load(&loaded) == ESP_OK && strcmp(loaded.ha_access_token,"replacement-token") == 0);
    legacy_present[1] = false; /* older writer explicitly cleared the token */
    assert(runtime_settings_load(&loaded) == ESP_OK && loaded.ha_access_token[0] == 0);
    baseline(); assert(runtime_settings_save(&next) == ESP_OK);
    strcpy(public_file, "{\"secret_generation\":1,\"ha\":{\"ws_url\":\"ws://unrelated/api\"}}");
    assert(runtime_settings_load(&loaded) == ESP_ERR_INVALID_RESPONSE && loaded.ha_access_token[0] == 0);
    baseline(); assert(runtime_secrets_stage(UINT32_MAX, &next) == ESP_OK);
    strcpy(public_file, "{\"secret_generation\":4294967295,\"ha\":{\"ws_url\":\"ws://new/api\"}}");
    assert(runtime_settings_save(&next) == ESP_OK);
    assert(strstr(public_file,"\"secret_generation\":2") != NULL);
    assert(runtime_settings_load(&loaded) == ESP_OK);
    printf("runtime storage: %u injected NVS/allocation faults plus initialization, mismatch and lock checks passed\n", cases);
    return 0;
}
