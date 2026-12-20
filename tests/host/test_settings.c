/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "app_config.h"
#include "cJSON.h"
#include "net/setup_passphrase.h"
#include "net/wifi_signal_level.h"
#include "settings/settings_restart.h"
#include "settings/settings_validate.h"
#include "util/atomic_file.h"
#include "util/json_util.h"
#include "util/url_decode.h"

void test_setup_passphrase(void)
{
    char out[SETUP_PASSPHRASE_MAX_LEN];

    /* Shape: word-word-NN, every character lower-case ASCII, a hyphen or a digit. */
    size_t n = setup_passphrase_format(out, sizeof(out), 0U, 1U, 7U);
    CHECK(n == strlen(out));
    CHECK(n >= 8U && n <= 63U);
    CHECK(strcmp(out, "acorn-adobe-07") == 0);
    CHECK(setup_passphrase_format(out, sizeof(out), 1024U, 2048U + 1U, 100U + 42U) > 0U);
    CHECK(strcmp(out, "acorn-adobe-42") == 0);

    /* The list: 1024 distinct words of 4 to 6 lower-case letters, so every output is 12..16 long. */
    for (size_t i = 0; i < SETUP_PASSPHRASE_WORD_COUNT; i++) {
        const char *w = setup_passphrase_word(i);
        size_t len = strlen(w);
        CHECK(len >= 4U && len <= 6U);
        for (size_t k = 0; k < len; k++) {
            CHECK(w[k] >= 'a' && w[k] <= 'z');
        }
        for (size_t j = i + 1U; j < SETUP_PASSPHRASE_WORD_COUNT; j++) {
            CHECK(strcmp(w, setup_passphrase_word(j)) != 0);
        }
    }
    CHECK(setup_passphrase_word(SETUP_PASSPHRASE_WORD_COUNT)[0] == '\0');

    /* The longest combination still fits and a short buffer yields an empty string. */
    size_t longest = 0U;
    for (size_t i = 0; i < SETUP_PASSPHRASE_WORD_COUNT; i++) {
        size_t l = strlen(setup_passphrase_word(i));
        longest = l > longest ? l : longest;
    }
    CHECK(2U * longest + 1U + 1U + 2U < SETUP_PASSPHRASE_MAX_LEN);
    char tiny[8];
    CHECK(setup_passphrase_format(tiny, sizeof(tiny), 0U, 1U, 2U) == 0U);
    CHECK(tiny[0] == '\0');
    CHECK(setup_passphrase_format(NULL, 10U, 0U, 1U, 2U) == 0U);
    CHECK(setup_passphrase_format(out, 0U, 0U, 1U, 2U) == 0U);
}

void test_url_decode(void)
{
    char a[] = "K%C3%BCche";
    url_decode_in_place(a);
    CHECK(strcmp(a, "K\xc3\xbc" "che") == 0);
    char b[] = "Flur+OG%20oben";
    url_decode_in_place(b);
    CHECK(strcmp(b, "Flur OG oben") == 0);
    char c[] = "100%-%zz%4";
    url_decode_in_place(c);
    CHECK(strcmp(c, "100%-%zz%4") == 0);
    char d[] = "a%00b%2fc";
    url_decode_in_place(d);
    CHECK(strcmp(d, "a%00b/c") == 0);
    url_decode_in_place(NULL);
}

void test_wifi_signal_level(void)
{
    CHECK_INT(wifi_signal_level(-45, WIFI_SIGNAL_UNKNOWN), WIFI_SIGNAL_STRONG);
    CHECK_INT(wifi_signal_level(-65, WIFI_SIGNAL_UNKNOWN), WIFI_SIGNAL_MEDIUM);
    CHECK_INT(wifi_signal_level(-80, WIFI_SIGNAL_UNKNOWN), WIFI_SIGNAL_WEAK);
    /* Hysteresis: 3 dB past a threshold before the shown level changes. */
    CHECK_INT(wifi_signal_level(-61, WIFI_SIGNAL_STRONG), WIFI_SIGNAL_STRONG);
    CHECK_INT(wifi_signal_level(-64, WIFI_SIGNAL_STRONG), WIFI_SIGNAL_MEDIUM);
    CHECK_INT(wifi_signal_level(-59, WIFI_SIGNAL_MEDIUM), WIFI_SIGNAL_MEDIUM);
    CHECK_INT(wifi_signal_level(-57, WIFI_SIGNAL_MEDIUM), WIFI_SIGNAL_STRONG);
    CHECK_INT(wifi_signal_level(-72, WIFI_SIGNAL_MEDIUM), WIFI_SIGNAL_MEDIUM);
    CHECK_INT(wifi_signal_level(-74, WIFI_SIGNAL_MEDIUM), WIFI_SIGNAL_WEAK);
    CHECK_INT(wifi_signal_level(-69, WIFI_SIGNAL_WEAK), WIFI_SIGNAL_WEAK);
    CHECK_INT(wifi_signal_level(-67, WIFI_SIGNAL_WEAK), WIFI_SIGNAL_MEDIUM);
    /* A jump over two levels still lands on the new one. */
    CHECK_INT(wifi_signal_level(-40, WIFI_SIGNAL_WEAK), WIFI_SIGNAL_STRONG);
    CHECK_INT(wifi_signal_level(-85, WIFI_SIGNAL_STRONG), WIFI_SIGNAL_WEAK);
}

/* ---- settings that need a restart ------------------------------------------------------------- */

void test_settings_restart(void)
{
    static runtime_settings_t before, after; /* large: keep them off the stack */
    memset(&before, 0, sizeof(before));
    before.wifi_ipv4.enabled = true;
    snprintf(before.wifi_ssid, sizeof(before.wifi_ssid), "home");
    snprintf(before.ha_ws_url, sizeof(before.ha_ws_url), "ws://ha:8123/api/websocket");
    snprintf(before.ui_style, sizeof(before.ui_style), "flat");
    after = before;
    CHECK(!settings_need_restart(&before, &after));

    /* Applied at once by the settings API. */
    snprintf(after.mdns_hostname, sizeof(after.mdns_hostname), "betta-55a9a8");
    CHECK(!settings_need_restart(&before, &after));
    after.ha_enabled = !before.ha_enabled;
    CHECK(!settings_need_restart(&before, &after));
    snprintf(after.ui_style, sizeof(after.ui_style), "glow");
    snprintf(after.ui_language, sizeof(after.ui_language), "de");
    snprintf(after.time_tz, sizeof(after.time_tz), "CET-1CEST");
    after.hardware_active_brightness_percent = 42;
    after.hardware_night_enabled = true;
    snprintf(after.topbar_left_slots[0], sizeof(after.topbar_left_slots[0]), "weather");
    snprintf(after.topbar_left_slots[APP_TOPBAR_LEFT_SLOTS - 1], sizeof(after.topbar_left_slots[0]), "stock"); /* the third item */
    after.ota_update_check = true;
    CHECK(!settings_need_restart(&before, &after));
    CHECK(APP_TOPBAR_LEFT_SLOTS == 3);

    /* Read at boot. */
    runtime_settings_t *changed = &after;
    const runtime_settings_t live = after;
    snprintf(changed->wifi_password, sizeof(changed->wifi_password), "secret");
    CHECK(settings_need_restart(&before, changed));
    *changed = live;
    changed->wifi_ipv4.address = UINT32_C(0xc000020a);
    CHECK(!settings_need_restart(&before, changed)); /* An inactive static value is not a live change. */
    changed->wifi_ipv4.static_ip = true;
    CHECK(settings_need_restart(&before, changed) && !settings_non_network_need_restart(&before, changed));
    *changed = live;
    snprintf(changed->ha_access_token, sizeof(changed->ha_access_token), "new");
    CHECK(settings_need_restart(&before, changed));
    *changed = live;
    changed->ha_rest_enabled = true;
    CHECK(settings_need_restart(&before, changed));
    *changed = live;
    changed->mqtt_broker_port = 8883;
    CHECK(settings_need_restart(&before, changed));
    *changed = live;
    snprintf(changed->device_room, sizeof(changed->device_room), "kitchen");
    CHECK(settings_need_restart(&before, changed));
    *changed = live;
    snprintf(changed->ntp_server, sizeof(changed->ntp_server), "ptbtime1.ptb.de");
    CHECK(settings_need_restart(&before, changed));
    CHECK(settings_need_restart(NULL, changed));
}

static bool read_whole_file(const char *path, char *out, size_t out_len)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return false;
    size_t n = fread(out, 1U, out_len - 1U, f);
    out[n] = '\0';
    fclose(f);
    return true;
}

void test_atomic_file(void)
{
    char dir[] = "/tmp/betta_atomic_XXXXXX";
    CHECK(mkdtemp(dir) != NULL);
    char path[128];
    char tmp[136];
    char text[64];
    snprintf(path, sizeof(path), "%s/settings.json", dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);

    CHECK_INT(atomic_file_write(path, "{\"a\":1}", 7), ESP_OK);
    CHECK(read_whole_file(path, text, sizeof(text)) && strcmp(text, "{\"a\":1}") == 0);
    CHECK(access(tmp, F_OK) != 0); /* the temporary file is gone after the rename */

    /* replacing a longer file by a shorter one leaves no tail of the old content */
    CHECK_INT(atomic_file_write(path, "{\"a\":1,\"b\":2}", 13), ESP_OK);
    CHECK_INT(atomic_file_write(path, "{}", 2), ESP_OK);
    CHECK(read_whole_file(path, text, sizeof(text)) && strcmp(text, "{}") == 0);

    /* an empty payload gives an empty file */
    CHECK_INT(atomic_file_write(path, NULL, 0), ESP_OK);
    CHECK(read_whole_file(path, text, sizeof(text)) && text[0] == '\0');

    /* a stale temporary file from an interrupted write is overwritten */
    FILE *stale = fopen(tmp, "wb");
    CHECK(stale != NULL);
    if (stale) { fputs("garbage that is longer than the next payload", stale); fclose(stale); }
    CHECK_INT(atomic_file_write(path, "ok", 2), ESP_OK);
    CHECK(read_whole_file(path, text, sizeof(text)) && strcmp(text, "ok") == 0);
    CHECK(access(tmp, F_OK) != 0);

    /* a failed write keeps the old file: the directory of the target does not exist */
    char bad[160];
    snprintf(bad, sizeof(bad), "%s/missing/x.json", dir);
    CHECK_INT(atomic_file_write(bad, "x", 1), ESP_FAIL);
    CHECK(read_whole_file(path, text, sizeof(text)) && strcmp(text, "ok") == 0);

    CHECK_INT(atomic_file_write(NULL, "x", 1), ESP_ERR_INVALID_ARG);
    CHECK_INT(atomic_file_write("", "x", 1), ESP_ERR_INVALID_ARG);
    CHECK_INT(atomic_file_write(path, NULL, 3), ESP_ERR_INVALID_ARG);

    remove(path);
    rmdir(dir);
}

void test_settings_validate(void)
{
    CHECK(settings_host_valid("") && settings_host_valid("pool.ntp.org") && settings_host_valid("192.168.1.10") &&
          settings_host_valid("fe80::1") && settings_host_valid("mqtt_host-1.local"));
    CHECK(!settings_host_valid("a b") && !settings_host_valid("host/path") && !settings_host_valid("h\n") &&
          !settings_host_valid("[::1]") && !settings_host_valid("h\xc3\xa4") && !settings_host_valid(NULL));

    CHECK(settings_timezone_valid("") && settings_timezone_valid("CET-1CEST,M3.5.0,M10.5.0/3") &&
          settings_timezone_valid("<+03>-3"));
    CHECK(!settings_timezone_valid("CET\n") && !settings_timezone_valid("Z\xc3\xbcrich") && !settings_timezone_valid(NULL));

    CHECK(settings_topic_prefix_valid("") && settings_topic_prefix_valid("betta_ha_panel") &&
          settings_topic_prefix_valid("home/panels/kitchen"));
    CHECK(!settings_topic_prefix_valid("a+b") && !settings_topic_prefix_valid("a/#") && !settings_topic_prefix_valid("/a") &&
          !settings_topic_prefix_valid("a/") && !settings_topic_prefix_valid("a//b") && !settings_topic_prefix_valid("a b") &&
          !settings_topic_prefix_valid(NULL));

    CHECK(settings_text_valid("") && settings_text_valid("Kitchen Panel") && settings_text_valid("K\xc3\xbc" "che"));
    CHECK(!settings_text_valid("a\tb") && !settings_text_valid("a\x7f") && !settings_text_valid(NULL));
}

void test_json_number_u32(void)
{
    cJSON *obj = cJSON_Parse("{\"a\":7,\"b\":4294967295,\"c\":1e20,\"d\":-5,\"e\":0,\"f\":2.9,\"g\":\"9\",\"h\":4294967294}");
    CHECK(obj != NULL);
    if (obj != NULL) {
        CHECK_INT((int)json_util_number_u32(cJSON_GetObjectItem(obj, "a")), 7);
        CHECK(json_util_number_u32(cJSON_GetObjectItem(obj, "b")) == UINT32_MAX);
        CHECK(json_util_number_u32(cJSON_GetObjectItem(obj, "c")) == UINT32_MAX);
        CHECK_INT((int)json_util_number_u32(cJSON_GetObjectItem(obj, "d")), 0);
        CHECK_INT((int)json_util_number_u32(cJSON_GetObjectItem(obj, "e")), 0);
        CHECK_INT((int)json_util_number_u32(cJSON_GetObjectItem(obj, "f")), 2);
        CHECK_INT((int)json_util_number_u32(cJSON_GetObjectItem(obj, "g")), 0); /* a string is not a number */
        CHECK(json_util_number_u32(cJSON_GetObjectItem(obj, "h")) == 4294967294U);
        CHECK_INT((int)json_util_number_u32(cJSON_GetObjectItem(obj, "missing")), 0);
        cJSON_Delete(obj);
    }
    cJSON *nan = cJSON_CreateNumber(0.0 / 0.0);
    CHECK_INT((int)json_util_number_u32(nan), 0);
    cJSON_Delete(nan);
    CHECK_INT((int)json_util_number_u32(NULL), 0);
}
