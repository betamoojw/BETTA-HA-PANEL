/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <string.h>

#include "net/update_check_parse.h"
#include "util/auto_update.h"
#include "util/auto_update_state.h"
#include "util/ota_capabilities.h"
#include "util/ota_chip_rev.h"
#include "util/ota_health.h"
#include "util/reboot_log.h"
#include "util/sha256_soft.h"
#include "util/user_activity.h"

void test_update_check(void)
{
    CHECK(strcmp(update_check_variant_for_project("betta-ha-panel"), "panel4") == 0);
    CHECK(strcmp(update_check_variant_for_project("betta-ha-panel-86-v1"), "panel86-v1") == 0);
    CHECK(strcmp(update_check_variant_for_project("betta-ha-panel-86-v3"), "panel86-v3") == 0);
    CHECK(strcmp(update_check_variant_for_project("betta-ha-panel-jc"), "paneljc") == 0);
    CHECK(strcmp(update_check_variant_for_project("betta-ha-panel-jc-v2"), "paneljc-v2") == 0);
    CHECK(update_check_variant_for_project("other") == NULL);

    CHECK(update_check_compare_versions("v0.9.0-rc2", "v0.9.0", false) < 0);
    CHECK(update_check_compare_versions("v0.9.0-rc10", "v0.9.0-rc2", false) > 0);
    CHECK(update_check_compare_versions("v0.9.0-beta", "v0.9.0-rc1", false) < 0);
    CHECK(update_check_compare_versions("v0.10.0", "v0.9.9", false) > 0);
    CHECK(update_check_compare_versions("0.9.0", "v0.9.0", false) == 0);
    CHECK(update_check_compare_versions("v0.9.0-rc2", "v0.9.0", true) == 0);

    int64_t t = 0;
    CHECK(update_check_parse_iso8601_utc("2026-09-26T16:46:25Z", &t));
    CHECK(t == 1790441185LL);
    CHECK(!update_check_parse_iso8601_utc("2026-09-26 16:46:25", &t));

    static const char releases[] =
        "[{\"tag_name\":\"v0.9.1-rc1\",\"draft\":true,\"prerelease\":true,\"assets\":["
        "{\"name\":\"betta86-ha-panel-v0.9.1-rc1-paneljc.ota.bin\",\"updated_at\":\"2026-10-02T10:00:00Z\","
        "\"browser_download_url\":\"https://github.com/o/r/releases/download/v0.9.1-rc1/draft.ota.bin\"}]},"
        "{\"tag_name\":\"v0.9.0-rc2\",\"prerelease\":true,\"assets\":["
        "{\"name\":\"betta86-ha-panel-v0.9.0-rc2-paneljc-v2.ota.bin\",\"updated_at\":\"2026-09-26T16:46:26Z\","
        "\"browser_download_url\":\"https://github.com/o/r/releases/download/v0.9.0-rc2/v2.ota.bin\"},"
        "{\"name\":\"betta86-ha-panel-v0.9.0-rc2-paneljc.ota.bin\",\"updated_at\":\"2026-09-26T16:46:26Z\","
        "\"browser_download_url\":\"https://github.com/o/r/releases/download/v0.9.0-rc2/jc.ota.bin\"}]},"
        "{\"tag_name\":\"v0.8.2\",\"prerelease\":false,\"assets\":["
        "{\"name\":\"betta86-ha-panel-v0.8.2-paneljc.ota.bin\",\"updated_at\":\"2026-08-01T10:00:00Z\","
        "\"browser_download_url\":\"https://github.com/o/r/releases/download/v0.8.2/jc.ota.bin\"}]}]";
    update_check_release_t r;
    int64_t built = 0;
    CHECK(update_check_parse_iso8601_utc("2026-09-25T20:00:00Z", &built));
    /* Pre-releases included: the draft is skipped, rc2 wins over v0.8.2 and was uploaded a day after
     * the running v0.9.0 build (every build reports the plain version core). */
    CHECK(update_check_parse_releases(releases, strlen(releases), "paneljc", true, "v0.9.0", built, &r));
    CHECK(r.found && r.newer && r.prerelease);
    CHECK(strcmp(r.tag, "v0.9.0-rc2") == 0);
    CHECK(strcmp(r.asset_url, "https://github.com/o/r/releases/download/v0.9.0-rc2/jc.ota.bin") == 0);
    /* The same release, built minutes before its upload: not newer. */
    CHECK(update_check_parse_iso8601_utc("2026-09-26T16:30:00Z", &built));
    CHECK(update_check_parse_releases(releases, strlen(releases), "paneljc", true, "v0.9.0", built, &r));
    CHECK(r.found && !r.newer);
    /* Unknown build time: a same-version release is never offered. */
    CHECK(update_check_parse_releases(releases, strlen(releases), "paneljc", true, "v0.9.0", 0, &r));
    CHECK(r.found && !r.newer);
    /* Stable only: v0.8.2 is found but older. */
    CHECK(update_check_parse_releases(releases, strlen(releases), "paneljc", false, "v0.9.0", built, &r));
    CHECK(r.found && !r.newer && strcmp(r.tag, "v0.8.2") == 0);
    CHECK(update_check_parse_releases(releases, strlen(releases), "paneljc-v2", true, "v0.8.2", built, &r));
    CHECK(r.found && r.newer && strcmp(r.asset_url, "https://github.com/o/r/releases/download/v0.9.0-rc2/v2.ota.bin") == 0);
    CHECK(update_check_parse_releases(releases, strlen(releases), "panel4", true, "v0.9.0", built, &r));
    CHECK(!r.found && !r.newer);
    /* A running release candidate is compared as a whole: rc3 is newer than rc2 at once (no upload-time margin), the
     * final release is newer than any rc, an older rc is not, and the same rc needs the margin (a re-upload). */
    static const char rc_list[] =
        "[{\"tag_name\":\"v0.9.0-rc3\",\"prerelease\":true,\"assets\":[{\"name\":\"betta86-ha-panel-v0.9.0-rc3-panel4.ota.bin\","
        "\"updated_at\":\"2026-10-02T10:00:00Z\",\"browser_download_url\":\"https://github.com/o/r/rc3.ota.bin\"}]}]";
    int64_t built_rc = 0;
    CHECK(update_check_parse_iso8601_utc("2026-10-02T09:59:00Z", &built_rc)); /* built a minute before the upload */
    CHECK(update_check_parse_releases(rc_list, strlen(rc_list), "panel4", true, "v0.9.0-rc2", built_rc, &r));
    CHECK(r.found && r.newer);
    CHECK(update_check_parse_releases(rc_list, strlen(rc_list), "panel4", true, "v0.9.0-rc3", built_rc, &r));
    CHECK(r.found && !r.newer);
    CHECK(update_check_parse_releases(rc_list, strlen(rc_list), "panel4", true, "v0.9.0-rc4", built_rc, &r));
    CHECK(r.found && !r.newer);
    CHECK(update_check_parse_releases(rc_list, strlen(rc_list), "panel4", true, "v0.9.0", built_rc, &r));
    CHECK(r.found && !r.newer); /* a plain v0.9.0 only has the time margin */
    static const char final_list[] =
        "[{\"tag_name\":\"v0.9.0\",\"prerelease\":false,\"assets\":[{\"name\":\"betta86-ha-panel-v0.9.0-panel4.ota.bin\","
        "\"updated_at\":\"2026-10-02T10:00:00Z\",\"browser_download_url\":\"https://github.com/o/r/final.ota.bin\"}]}]";
    CHECK(update_check_parse_releases(final_list, strlen(final_list), "panel4", false, "v0.9.0-rc3", built_rc, &r));
    CHECK(r.found && r.newer);
    /* /releases/latest answers with one object. */
    static const char latest[] =
        "{\"tag_name\":\"v0.9.1\",\"prerelease\":false,\"assets\":[{\"name\":\"betta86-ha-panel-v0.9.1-panel4.ota.bin\","
        "\"updated_at\":\"2026-10-01T10:00:00Z\",\"browser_download_url\":\"https://github.com/o/r/a.ota.bin\"}]}";
    CHECK(update_check_parse_releases(latest, strlen(latest), "panel4", false, "v0.9.0", built, &r));
    CHECK(r.found && r.newer && !r.prerelease);
    CHECK(!update_check_parse_releases("{\"message\":", 11, "panel4", false, "v0.9.0", built, &r));

    /* GitHub's asset digest: "sha256:<64 hex>" is kept lowercase, anything else means no digest. */
    static const char with_digest[] =
        "{\"tag_name\":\"v0.9.1\",\"prerelease\":false,\"assets\":[{\"name\":\"betta86-ha-panel-v0.9.1-panel4.ota.bin\","
        "\"updated_at\":\"2026-10-01T10:00:00Z\",\"browser_download_url\":\"https://github.com/o/r/a.ota.bin\","
        "\"digest\":\"sha256:00112233445566778899AABBCCDDEEFF00112233445566778899aabbccddeeff\"}]}";
    CHECK(update_check_parse_releases(with_digest, strlen(with_digest), "panel4", false, "v0.9.0", built, &r));
    CHECK(strcmp(r.asset_sha256, "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff") == 0);
    CHECK(r.asset_sha256[0] == '\0' || strlen(r.asset_sha256) == 64);
    CHECK(update_check_parse_releases(latest, strlen(latest), "panel4", false, "v0.9.0", built, &r));
    CHECK(r.asset_sha256[0] == '\0');
    static const char bad_digest[] =
        "{\"tag_name\":\"v0.9.1\",\"prerelease\":false,\"assets\":[{\"name\":\"betta86-ha-panel-v0.9.1-panel4.ota.bin\","
        "\"browser_download_url\":\"https://github.com/o/r/a.ota.bin\",\"digest\":\"sha256:zz112233\"}]}";
    CHECK(update_check_parse_releases(bad_digest, strlen(bad_digest), "panel4", false, "v0.9.0", built, &r));
    CHECK(r.asset_sha256[0] == '\0');
    uint8_t bytes[32];
    for (int i = 0; i < 32; i++) bytes[i] = (uint8_t)((i % 16) * 17);
    CHECK(update_check_sha256_matches("00112233445566778899AABBCCDDEEFF00112233445566778899aabbccddeeff", bytes));
    bytes[31] ^= 1;
    CHECK(!update_check_sha256_matches("00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff", bytes));
    CHECK(!update_check_sha256_matches("0011", bytes));
    CHECK(!update_check_sha256_matches(NULL, bytes));

    static const char legacy_profiles[] =
        "{\"tag_name\":\"v0.9.2\",\"assets\":["
        "{\"name\":\"betta86-ha-panel-v0.9.2-panel10-ethernet.ota.bin\","
        "\"browser_download_url\":\"https://example.invalid/ethernet.ota.bin\"},"
        "{\"name\":\"betta86-ha-panel-v0.9.2-panel10.ota.bin\","
        "\"browser_download_url\":\"https://example.invalid/panel10.ota.bin\","
        "\"digest\":\"sha256:67040140cfd4f10abe4179bd7034e0b82e454111ddd0faeef3dac373d10a6bb3\"}]}";
    CHECK(update_check_parse_releases(legacy_profiles, strlen(legacy_profiles), "panel10", false, "v0.9.1", 0, &r));
    CHECK(r.found && r.newer && strcmp(r.asset_url, "https://example.invalid/panel10.ota.bin") == 0);
    CHECK(ota_legacy_profile("betta-ha-panel-10.1", r.tag, r.asset_sha256) == (OTA_CAP_FORMAT_V1 | OTA_CAP_SENSING));
    CHECK(ota_legacy_profile("betta-ha-panel-10.1", "v0.9.2-rc2", r.asset_sha256) == 0);
    CHECK(ota_legacy_profile("betta-ha-panel", r.tag, r.asset_sha256) == 0);
    r.asset_sha256[0] = '0';
    CHECK(ota_legacy_profile("betta-ha-panel-10.1", r.tag, r.asset_sha256) == 0);
}

static auto_update_input_t auto_update_ready(void)
{
    /* Everything fine, 03:30 with a start offset of 10, a release v0.9.0-rc4 that was not tried before. */
    auto_update_input_t in = {
        .enabled = true, .update_available = true, .sha256_known = true, .bootloader_rollback = true,
        .time_valid = true, .local_minute_of_day = 3 * 60 + 30, .start_offset_min = 10, .idle_s = 3600,
        .wifi_connected = true, .rssi_dbm = -60, .free_internal = 300 * 1024, .largest_internal = 150 * 1024,
        .free_psram = 12U * 1024 * 1024, .release_tag = "v0.9.0-rc4", .blocked_tag = "",
    };
    return in;
}

void test_auto_update(void)
{
    auto_update_input_t in = auto_update_ready();
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_GO);
    CHECK(strcmp(auto_update_decision_name(AUTO_UPDATE_GO), "go") == 0);
    CHECK_INT(auto_update_decide(NULL), AUTO_UPDATE_WAIT_DISABLED);

    in = auto_update_ready(); in.enabled = false;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_DISABLED);
    in = auto_update_ready(); in.busy = true;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_BUSY);
    in = auto_update_ready(); in.safe_mode = true;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_SAFE_MODE);
    in = auto_update_ready(); in.update_available = false;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_NO_UPDATE);
    /* A version that rolled back is not tried again, but a newer one is. */
    in = auto_update_ready(); in.blocked_tag = "v0.9.0-rc4";
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_BLOCKED_VERSION);
    in = auto_update_ready(); in.blocked_tag = "v0.9.0-rc3";
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_GO);
    in = auto_update_ready(); in.tried_today = true;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_TRIED_TODAY);
    in = auto_update_ready(); in.sha256_known = false;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_NO_SHA256);
    /* Without a rollback-capable bootloader a bad image would leave the panel stuck. */
    in = auto_update_ready(); in.bootloader_rollback = false;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_NO_ROLLBACK);
    in = auto_update_ready(); in.time_valid = false;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_TIME_UNKNOWN);

    /* The window is 03:00 to 04:00, and the panel starts at its own minute. */
    in = auto_update_ready(); in.local_minute_of_day = 2 * 60 + 59;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_OUTSIDE_WINDOW);
    in = auto_update_ready(); in.local_minute_of_day = 3 * 60 + 9;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_START_MINUTE);
    in = auto_update_ready(); in.local_minute_of_day = 3 * 60 + 10;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_GO);
    in = auto_update_ready(); in.local_minute_of_day = 3 * 60 + 59;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_GO);
    in = auto_update_ready(); in.local_minute_of_day = 4 * 60;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_OUTSIDE_WINDOW);
    in = auto_update_ready(); in.local_minute_of_day = 15 * 60;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_OUTSIDE_WINDOW);

    in = auto_update_ready(); in.idle_s = AUTO_UPDATE_IDLE_MIN_S - 1;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_ACTIVITY);
    in = auto_update_ready(); in.idle_s = AUTO_UPDATE_IDLE_MIN_S;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_GO);
    in = auto_update_ready(); in.wifi_connected = false;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_WIFI);
    in = auto_update_ready(); in.rssi_dbm = AUTO_UPDATE_MIN_RSSI_DBM - 1;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_WIFI);
    in = auto_update_ready(); in.rssi_dbm = AUTO_UPDATE_MIN_RSSI_DBM;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_GO);
    in = auto_update_ready(); in.free_internal = AUTO_UPDATE_MIN_FREE_INTERNAL - 1;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_MEMORY);
    in = auto_update_ready(); in.largest_internal = AUTO_UPDATE_MIN_LARGEST_INTERNAL - 1;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_MEMORY);
    in = auto_update_ready(); in.free_psram = AUTO_UPDATE_MIN_FREE_PSRAM - 1;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_MEMORY);

    /* Several reasons at once: the first in the list names it (disabled before everything, memory last). */
    in = auto_update_ready(); in.enabled = false; in.bootloader_rollback = false; in.free_psram = 0;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_DISABLED);
    in = auto_update_ready(); in.bootloader_rollback = false; in.idle_s = 0; in.free_psram = 0;
    CHECK_INT(auto_update_decide(&in), AUTO_UPDATE_WAIT_NO_ROLLBACK);

    /* The start minute is within the window's first hour, differs by day and by panel, and is stable for one input. */
    int seen[60] = {0};
    for (int day = 20000; day < 20400; day++) {
        const int m = auto_update_start_offset_min(0xA1B2C3D4U, day);
        CHECK(m >= 0 && m < 60);
        CHECK_INT(m, auto_update_start_offset_min(0xA1B2C3D4U, day));
        seen[m]++;
    }
    int distinct = 0;
    for (int m = 0; m < 60; m++) distinct += seen[m] > 0;
    CHECK(distinct >= 50);
    int differing = 0;
    for (int day = 20000; day < 20100; day++) {
        differing += auto_update_start_offset_min(0x11111111U, day) != auto_update_start_offset_min(0x22222222U, day);
    }
    CHECK(differing >= 80);
    for (int d = AUTO_UPDATE_GO; d <= AUTO_UPDATE_WAIT_MEMORY; d++) {
        CHECK(strncmp(auto_update_decision_name((auto_update_decision_t)d), "wait_", 5) == 0 || d == AUTO_UPDATE_GO);
    }

    /* Activity: without any since boot the idle time is the time since boot; after one it counts from there. */
    CHECK(user_activity_idle_s(100) == 100);
    user_activity_note(150);
    CHECK(user_activity_idle_s(150) == 0);
    CHECK(user_activity_idle_s(750) == 600);
    user_activity_note(800);
    CHECK(user_activity_idle_s(1000) == 200);
}

static void sha256_hex(const char *msg, size_t repeat, size_t chunk, char out[65])
{
    sha256_soft_t ctx;
    sha256_soft_init(&ctx);
    const size_t len = strlen(msg);
    uint8_t buf[1000];
    size_t filled = 0;
    for (size_t r = 0; r < repeat; r++) {
        for (size_t i = 0; i < len; i++) {
            buf[filled++] = (uint8_t)msg[i];
            if (filled == chunk) { sha256_soft_update(&ctx, buf, filled); filled = 0; }
        }
    }
    if (filled) sha256_soft_update(&ctx, buf, filled);
    uint8_t d[32];
    sha256_soft_final(&ctx, d);
    for (int i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", d[i]);
}

void test_sha256_soft(void)
{
    char h[65];
    /* FIPS 180-4 / NIST vectors, also split into odd chunk sizes so the block buffering is exercised. */
    sha256_hex("", 1, 7, h);
    CHECK(strcmp(h, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0);
    sha256_hex("abc", 1, 1, h);
    CHECK(strcmp(h, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0);
    sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 1, 13, h);
    CHECK(strcmp(h, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0);
    sha256_hex("a", 1000000, 997, h);
    CHECK(strcmp(h, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0);
    sha256_hex("a", 1000000, 64, h);
    CHECK(strcmp(h, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") == 0);
}

void test_auto_update_state(void)
{
    auto_update_state_t st;
    auto_update_state_init(&st);
    CHECK_INT(st.version, AUTO_UPDATE_STATE_VERSION);
    /* No attempt: a restart changes nothing. */
    CHECK(!auto_update_state_resolve_boot(&st, "v0.9.0-rc3", false, 100));
    CHECK_INT(st.result, AUTO_UPDATE_RESULT_NONE);

    /* The panel came up on the version it installed. */
    auto_update_state_begin(&st, "v0.9.0-rc4", 1000, 20500);
    CHECK(strcmp(st.attempt_tag, "v0.9.0-rc4") == 0);
    CHECK_INT(st.last_attempt_day, 20500);
    CHECK(auto_update_state_resolve_boot(&st, "v0.9.0-rc4", false, 1100));
    CHECK_INT(st.result, AUTO_UPDATE_RESULT_INSTALLED);
    CHECK(strcmp(st.result_tag, "v0.9.0-rc4") == 0 && st.attempt_tag[0] == '\0' && st.blocked_tag[0] == '\0' && !st.notice_pending);
    CHECK(!auto_update_state_resolve_boot(&st, "v0.9.0-rc4", false, 1200)); /* only once */

    /* A crashing image: the bootloader returned to the old firmware after a failure. The version is blocked and the panel says so. */
    auto_update_state_begin(&st, "v0.9.0-rc5", 2000, 20501);
    CHECK(auto_update_state_resolve_boot(&st, "v0.9.0-rc4", true, 2100));
    CHECK_INT(st.result, AUTO_UPDATE_RESULT_ROLLED_BACK);
    CHECK(strcmp(st.blocked_tag, "v0.9.0-rc5") == 0 && st.notice_pending == 1);
    auto_update_state_ack_notice(&st);
    CHECK(st.notice_pending == 0 && strcmp(st.blocked_tag, "v0.9.0-rc5") == 0);

    /* A different version without a failure (a power cut during the install): failed, not blocked. */
    auto_update_state_begin(&st, "v0.9.0-rc6", 3000, 20502);
    CHECK(auto_update_state_resolve_boot(&st, "v0.9.0-rc4", false, 3100));
    CHECK_INT(st.result, AUTO_UPDATE_RESULT_FAILED);
    CHECK(strcmp(st.blocked_tag, "v0.9.0-rc5") == 0 && !st.notice_pending); /* the earlier block stays, rc6 is not added */

    /* The install failed before the restart. */
    auto_update_state_begin(&st, "v0.9.0-rc6", 4000, 20503);
    auto_update_state_failed(&st, 4050);
    CHECK_INT(st.result, AUTO_UPDATE_RESULT_FAILED);
    CHECK(st.attempt_tag[0] == '\0' && strcmp(st.result_tag, "v0.9.0-rc6") == 0 && st.result_epoch == 4050);
    CHECK(strcmp(auto_update_result_name(AUTO_UPDATE_RESULT_ROLLED_BACK), "rolled_back") == 0);
    CHECK(strcmp(auto_update_result_name(AUTO_UPDATE_RESULT_NONE), "") == 0);

    /* What counts as a failed run. */
    reboot_entry_t e;
    memset(&e, 0, sizeof(e));
    e.reset_reason = 4; CHECK(reboot_entry_is_failure(&e));       /* panic */
    e.reset_reason = 6; CHECK(reboot_entry_is_failure(&e));       /* task watchdog */
    e.reset_reason = 1; CHECK(!reboot_entry_is_failure(&e));      /* power on */
    e.reset_reason = 2; CHECK(!reboot_entry_is_failure(&e));      /* reset button */
    e.reset_reason = 3; e.cause = REBOOT_CAUSE_OTA; CHECK(!reboot_entry_is_failure(&e));
    e.cause = REBOOT_CAUSE_SETTINGS; CHECK(!reboot_entry_is_failure(&e));
    e.cause = REBOOT_CAUSE_MANUAL; CHECK(!reboot_entry_is_failure(&e) && strcmp(reboot_entry_label(&e), "manual restart") == 0);
    e.cause = REBOOT_CAUSE_HTTP_WATCHDOG; CHECK(reboot_entry_is_failure(&e));
    e.cause = REBOOT_CAUSE_NET_WATCHDOG; CHECK(reboot_entry_is_failure(&e));
    e.reset_reason = 4; e.cause = REBOOT_CAUSE_UI_WATCHDOG; CHECK(reboot_entry_is_failure(&e)); /* abort() after the mark */
    CHECK(strcmp(reboot_entry_label(&e), "UI watchdog") == 0);
    CHECK(strcmp(reboot_cause_name(REBOOT_CAUSE_UI_WATCHDOG), "ui_watchdog") == 0);
    CHECK(strcmp(reboot_cause_name(REBOOT_CAUSE_MANUAL), "manual") == 0); e.reset_reason = 3; e.cause = REBOOT_CAUSE_WIFI_RECOVERED; CHECK(!reboot_entry_is_failure(&e) && strcmp(reboot_entry_label(&e), "Wi-Fi returned") == 0 && strcmp(reboot_cause_name(REBOOT_CAUSE_WIFI_RECOVERED), "wifi_recovered") == 0);
}

void test_ota_chip_rev(void)
{
    /* esp_image_header_t of an ESP32-P4 image: magic, 3 bytes, entry, wp_pin, 3 drive bytes, chip id 0x12, min rev 0,
     * min_full 100 (v1.0), max_full 199 (v1.99). */
    uint8_t head[24] = {0xE9, 4, 2, 0x2F, 0, 0, 0, 0x4F, 0xEE, 0, 0, 0, 0x12, 0, 0, 100, 0, 199, 0};
    ota_image_revs_t revs;
    CHECK(ota_image_revs_parse(head, sizeof(head), &revs));
    CHECK_INT(revs.min_rev, 100);
    CHECK_INT(revs.max_rev, 199);
    CHECK(ota_image_revs_check(&revs, 103) == OTA_REV_OK);     /* v1.3, the standard image's chip */
    CHECK(ota_image_revs_check(&revs, 100) == OTA_REV_OK);
    CHECK(ota_image_revs_check(&revs, 199) == OTA_REV_OK);
    CHECK(ota_image_revs_check(&revs, 301) == OTA_REV_ABOVE_MAX); /* v3.1 chip, v1.x image */
    CHECK(ota_image_revs_check(&revs, 99) == OTA_REV_BELOW_MIN);

    /* A v3 image: min 300, max 399 (the bytes are little endian: 300 = 0x012C, 399 = 0x018F). */
    head[15] = 0x2C; head[16] = 0x01; head[17] = 0x8F; head[18] = 0x01;
    CHECK(ota_image_revs_parse(head, sizeof(head), &revs));
    CHECK_INT(revs.min_rev, 300);
    CHECK_INT(revs.max_rev, 399);
    CHECK(ota_image_revs_check(&revs, 103) == OTA_REV_BELOW_MIN);
    CHECK(ota_image_revs_check(&revs, 301) == OTA_REV_OK);

    /* No upper limit. */
    head[17] = 0xFF; head[18] = 0xFF;
    CHECK(ota_image_revs_parse(head, sizeof(head), &revs));
    CHECK(ota_image_revs_check(&revs, 399) == OTA_REV_OK);

    /* Not an image, or too short. */
    head[0] = 0x00;
    CHECK(!ota_image_revs_parse(head, sizeof(head), &revs));
    head[0] = 0xE9;
    CHECK(!ota_image_revs_parse(head, 18, &revs));
    CHECK(!ota_image_revs_parse(NULL, 24, &revs));

    char text[128];
    CHECK_INT(ota_rev_format(103, text, sizeof(text)), 4); CHECK(strcmp(text, "v1.3") == 0);
    ota_rev_format(301, text, sizeof(text)); CHECK(strcmp(text, "v3.1") == 0);
    ota_image_revs_t v1 = {100, 199};
    ota_rev_mismatch_text(&v1, 301, text, sizeof(text));
    CHECK(strstr(text, "v1.0 to v1.99") != NULL);
    CHECK(strstr(text, "this chip is v3.1") != NULL);
    CHECK(strstr(text, "a v3 image is needed") != NULL);
    char tiny[8];
    ota_rev_mismatch_text(&v1, 301, tiny, sizeof(tiny));
    CHECK(strlen(tiny) < sizeof(tiny));
}

void test_ota_health(void)
{
    ota_health_t h = {.uptime_s = OTA_HEALTH_MIN_UPTIME_S, .boot_completed = true, .http_answers = true, .network_ok = true};
    CHECK(ota_health_ok(&h));
    CHECK(!ota_bootloader_has_rollback(1)); /* every bootloader from before the version bump */
    CHECK(ota_bootloader_has_rollback(OTA_BOOTLOADER_ROLLBACK_VERSION) && ota_bootloader_has_rollback(7));
    h.uptime_s = OTA_HEALTH_MIN_UPTIME_S - 1;
    CHECK(!ota_health_ok(&h)); /* a reset shortly after boot must still roll back */
    h.uptime_s = 600;
    h.http_answers = false;
    CHECK(!ota_health_ok(&h));
    h.http_answers = true;
    h.network_ok = false;
    CHECK(!ota_health_ok(&h)); /* configured Wi-Fi that never connects is not healthy */
    h.network_ok = true;
    h.boot_completed = false;
    CHECK(!ota_health_ok(&h));
    CHECK(!ota_health_ok(NULL));
}
