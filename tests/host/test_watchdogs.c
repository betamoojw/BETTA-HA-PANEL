/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
#include "test_runner.h"

#include <string.h>

#include "util/boot_guard.h"
#include "util/net_watchdog.h"
#include "util/reboot_log.h"
#include "util/ui_watchdog.h"

/* ---- crash-loop guard ------------------------------------------------------------------------ */

void test_boot_guard(void)
{
    boot_guard_state_t st = {0}; /* power-up: the RTC memory holds nothing valid */
    boot_guard_next(&st, true, false);
    CHECK(!boot_guard_safe(&st));

    /* Three crashes in a row without a stable boot in between: the fourth boot is the safe one. */
    boot_guard_next(&st, false, true);
    CHECK_INT((int)st.crashes, 1);
    boot_guard_next(&st, false, true);
    CHECK_INT((int)st.crashes, 2);
    CHECK(!boot_guard_safe(&st));
    boot_guard_next(&st, false, true);
    CHECK(boot_guard_safe(&st));

    /* A boot that ran long enough clears the count: a later crash is not a loop. */
    st.stable = 1;
    boot_guard_next(&st, false, true);
    CHECK_INT((int)st.crashes, 0);
    CHECK(!boot_guard_safe(&st));

    /* A planned restart (not a crash) ends the streak, a power cycle starts from scratch. */
    boot_guard_next(&st, false, true);
    boot_guard_next(&st, false, true);
    boot_guard_next(&st, false, false);
    CHECK_INT((int)st.crashes, 0);
    boot_guard_next(&st, false, true);
    boot_guard_next(&st, false, true);
    boot_guard_next(&st, true, true);
    CHECK_INT((int)st.crashes, 0);

    /* Garbage in RTC memory (wrong magic) is not trusted. */
    boot_guard_state_t junk = {0x12345678u, 99, 0};
    boot_guard_next(&junk, false, true);
    CHECK(!boot_guard_safe(&junk));
    CHECK(!boot_guard_safe(NULL));
}

void test_net_watchdog(void)
{
    net_wd_state_t st;
    net_wd_init(&st);
    net_wd_input_t up = {.wifi_expected = true, .link_up = true, .ha_connected = true, .ping = 1, .ping_ever_ok = true, .http = 1};
    CHECK_INT(net_wd_step(&st, &up, 100), NET_WD_OK);
    CHECK(!net_wd_may_clear_restarts(&st, 100 + NET_WD_CLEAR_AFTER_S - 1));
    CHECK(net_wd_may_clear_restarts(&st, 100 + NET_WD_CLEAR_AFTER_S));

    /* the link drops: nothing before the window, a restart at its end */
    net_wd_input_t down = up;
    down.link_up = false;
    down.ping = -1;
    CHECK_INT(net_wd_step(&st, &down, 1000), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &down, 1000 + NET_WD_LINK_DOWN_S - 1), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &down, 1000 + NET_WD_LINK_DOWN_S), NET_WD_RESTART_LINK);
    down.restarts_in_a_row = NET_WD_MAX_RESTARTS; /* bounded: a router outage cannot reboot the panel forever */
    CHECK_INT(net_wd_step(&st, &down, 1000 + NET_WD_LINK_DOWN_S + 30), NET_WD_SUPPRESSED);
    CHECK_INT(net_wd_step(&st, &up, 2000), NET_WD_OK); /* the link returns: the timers start over */
    CHECK(st.link_down_since < 0);
    CHECK_INT(net_wd_step(&st, &down, 2010), NET_WD_OK);
    CHECK(st.link_down_since == 2010);

    /* never inside the boot grace period, even when the timers ran out */
    net_wd_init(&st);
    down.restarts_in_a_row = 0;
    CHECK_INT(net_wd_step(&st, &down, 0), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &down, NET_WD_BOOT_GRACE_S - 1), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &down, NET_WD_LINK_DOWN_S), NET_WD_RESTART_LINK);

    /* a link that looks up but a gateway that stopped answering, with no Home Assistant traffic */
    net_wd_init(&st);
    net_wd_input_t silent = up;
    silent.ping = 0;
    silent.ha_connected = false;
    CHECK_INT(net_wd_step(&st, &silent, 1000), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &silent, 1000 + NET_WD_PING_DEAD_S - 1), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &silent, 1000 + NET_WD_PING_DEAD_S), NET_WD_RESTART_TRANSPORT);
    CHECK(st.alive_since < 0);
    silent.ha_connected = true; /* Home Assistant traffic proves the transport works */
    CHECK_INT(net_wd_step(&st, &silent, 1000 + NET_WD_PING_DEAD_S + 30), NET_WD_OK);
    silent.ha_connected = false;
    silent.ping_ever_ok = false; /* a router that never answers pings must not cause restarts */
    net_wd_init(&st);
    CHECK_INT(net_wd_step(&st, &silent, 1000), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &silent, 1000 + 5 * NET_WD_PING_DEAD_S), NET_WD_OK);
    silent.ping_ever_ok = true;
    silent.ping = 1; /* one answer clears the gateway timer */
    CHECK_INT(net_wd_step(&st, &silent, 9000), NET_WD_OK);
    CHECK(st.ping_fail_since < 0);

    /* the panel's own web server stops answering while everything else looks fine */
    net_wd_init(&st);
    net_wd_input_t hung = up;
    hung.http = 0;
    CHECK_INT(net_wd_step(&st, &hung, 1000), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &hung, 1000 + NET_WD_HTTP_DEAD_S - 1), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &hung, 1000 + NET_WD_HTTP_DEAD_S), NET_WD_RESTART_HTTP);
    hung.http = 1; /* an answer clears it */
    CHECK_INT(net_wd_step(&st, &hung, 1000 + NET_WD_HTTP_DEAD_S + 5), NET_WD_OK);
    CHECK(st.http_fail_since < 0);
    hung.http = -1; /* no probe yet never counts */
    CHECK_INT(net_wd_step(&st, &hung, 5000), NET_WD_OK);
    CHECK(st.http_fail_since < 0);
    net_wd_input_t hung_ap = hung; /* also in setup AP mode, where there is no network to expect */
    hung_ap.wifi_expected = false;
    hung_ap.http = 0;
    net_wd_init(&st);
    CHECK_INT(net_wd_step(&st, &hung_ap, 1000), NET_WD_OK);
    CHECK_INT(net_wd_step(&st, &hung_ap, 1000 + NET_WD_HTTP_DEAD_S), NET_WD_RESTART_HTTP);
    hung_ap.restarts_in_a_row = NET_WD_MAX_RESTARTS;
    CHECK_INT(net_wd_step(&st, &hung_ap, 1000 + NET_WD_HTTP_DEAD_S + 30), NET_WD_SUPPRESSED);

    /* no network configured, or setup AP mode: nothing to watch */
    net_wd_init(&st);
    net_wd_input_t none = down;
    none.wifi_expected = false;
    CHECK_INT(net_wd_step(&st, &none, 100000), NET_WD_OK);
}

void test_reboot_log(void)
{
    reboot_crumb_t crumb = {.uptime_s = 1234, .min_free_internal = 70000, .largest_internal = 34816, .wall_epoch = 1790800000,
                            .cause = REBOOT_CAUSE_SETTINGS};
    CHECK(!reboot_crumb_valid(&crumb)); /* not sealed yet */
    reboot_crumb_seal(&crumb);
    CHECK(reboot_crumb_valid(&crumb));
    crumb.uptime_s++;
    CHECK(!reboot_crumb_valid(&crumb)); /* any change breaks the checksum until it is sealed again */
    reboot_crumb_seal(&crumb);
    CHECK(reboot_crumb_valid(&crumb));
    CHECK(!reboot_crumb_valid(NULL));

    reboot_entry_t e;
    reboot_entry_build(&e, 0, 3 /* software */, &crumb);
    CHECK(e.had_crumb == 1 && e.cause == REBOOT_CAUSE_SETTINGS && e.prev_uptime_s == 1235 && e.largest_internal == 34816);
    CHECK(strcmp(reboot_entry_label(&e), "settings restart") == 0);
    reboot_entry_build(&e, 0, 4 /* panic */, &crumb); /* a stale tag does not explain a crash */
    CHECK(e.had_crumb == 1 && e.cause == REBOOT_CAUSE_NONE && strcmp(reboot_entry_label(&e), "panic") == 0);
    reboot_entry_build(&e, 0, 6, &crumb);
    CHECK(strcmp(reboot_entry_label(&e), "task watchdog") == 0 && e.prev_uptime_s == 1235);
    reboot_entry_build(&e, 0, 1 /* power on */, &crumb); /* RTC memory is garbage after a power cycle */
    CHECK(e.had_crumb == 0 && e.prev_uptime_s == 0 && strcmp(reboot_entry_label(&e), "power-on") == 0);
    reboot_entry_build(&e, 0, 9 /* brownout */, &crumb);
    CHECK(e.had_crumb == 0 && strcmp(reboot_entry_label(&e), "brownout") == 0);
    reboot_entry_build(&e, 0, 3, NULL);
    CHECK(e.had_crumb == 0 && strcmp(reboot_entry_label(&e), "software restart") == 0);
    crumb.cause = REBOOT_CAUSE_NONE; reboot_crumb_seal(&crumb);
    reboot_entry_build(&e, 0, 3, &crumb);
    CHECK(strcmp(reboot_entry_label(&e), "software restart (untagged)") == 0);
    crumb.cause = 200; reboot_crumb_seal(&crumb); /* an unknown cause is treated as a damaged breadcrumb */
    reboot_entry_build(&e, 0, 3, &crumb);
    CHECK(e.had_crumb == 0);

    reboot_ring_t ring;
    memset(&ring, 0xAB, sizeof(ring)); /* garbage starts over */
    reboot_ring_init_if_invalid(&ring);
    CHECK(ring.count == 0 && ring.next_seq == 0);
    CHECK(!reboot_ring_get(&ring, 0, &e));
    for (int i = 1; i <= 11; i++) {
        reboot_entry_t item = {.reset_reason = (uint8_t)(i % 10), .prev_uptime_s = (uint32_t)i};
        reboot_ring_push(&ring, &item);
        CHECK(item.seq == (uint32_t)i);
    }
    CHECK(ring.count == REBOOT_LOG_SLOTS);
    for (int i = 0; i < REBOOT_LOG_SLOTS; i++) { /* newest first, the three oldest were overwritten */
        CHECK(reboot_ring_get(&ring, i, &e) && e.seq == (uint32_t)(11 - i) && e.prev_uptime_s == (uint32_t)(11 - i));
    }
    CHECK(!reboot_ring_get(&ring, REBOOT_LOG_SLOTS, &e) && !reboot_ring_get(&ring, -1, &e));
    ring.head = 200; /* a damaged ring starts over rather than indexing out of range */
    reboot_ring_init_if_invalid(&ring);
    CHECK(ring.count == 0 && ring.head == 0);
    CHECK(strcmp(reboot_cause_name(REBOOT_CAUSE_OTA), "ota") == 0 && strcmp(reboot_reason_name(200), "other") == 0);
}

void test_ui_watchdog(void)
{
    /* The beat stamp is never 0 ("no beat yet"), also where the millisecond count wraps after 49.7 days. */
    CHECK_INT((int)ui_wd_stamp_ms(0), 1);
    CHECK_INT((int)ui_wd_stamp_ms(1000 * 1000LL), 1001);
    CHECK(ui_wd_stamp_ms(0xFFFFFFFELL * 1000) == 0xFFFFFFFFU);
    CHECK(ui_wd_stamp_ms(0xFFFFFFFFLL * 1000) != 0U); /* the millisecond that used to give 0 */
    CHECK(ui_wd_stamp_ms(0x100000000LL * 1000) != 0U);
    CHECK((uint32_t)(ui_wd_stamp_ms(0x100000005LL * 1000) - ui_wd_stamp_ms(0xFFFFFFFELL * 1000)) == 7U); /* ages stay right across the wrap */

    ui_wd_state_t st;
    ui_wd_init(&st);
    ui_wd_input_t in = {.lvgl_age_s = 1, .runtime_age_s = 1, .restarts_in_a_row = 0};

    /* Nothing happens during the boot grace, even with silent heartbeats. */
    in.lvgl_age_s = 500;
    CHECK(ui_wd_step(&st, &in, UI_WD_BOOT_GRACE_S - 1) == UI_WD_OK);
    /* A healthy UI is alive and may clear the restart counter after UI_WD_CLEAR_AFTER_S. */
    in.lvgl_age_s = 1;
    CHECK(ui_wd_step(&st, &in, 200) == UI_WD_OK);
    CHECK(!ui_wd_may_clear_restarts(&st, 200 + UI_WD_CLEAR_AFTER_S - 1));
    CHECK(ui_wd_may_clear_restarts(&st, 200 + UI_WD_CLEAR_AFTER_S));
    /* No beat yet (-1) is not a stall. */
    in.lvgl_age_s = -1; in.runtime_age_s = -1;
    CHECK(ui_wd_step(&st, &in, 400) == UI_WD_OK);
    /* Either heartbeat silent for UI_WD_STALL_S asks for a restart and says which. */
    in.lvgl_age_s = 2; in.runtime_age_s = UI_WD_STALL_S - 1;
    CHECK(ui_wd_step(&st, &in, 500) == UI_WD_OK);
    in.runtime_age_s = UI_WD_STALL_S;
    CHECK(ui_wd_step(&st, &in, 510) == UI_WD_RESTART_RUNTIME);
    in.lvgl_age_s = UI_WD_STALL_S; in.runtime_age_s = 3;
    CHECK(ui_wd_step(&st, &in, 520) == UI_WD_RESTART_LVGL);
    CHECK(!ui_wd_may_clear_restarts(&st, 100000)); /* a stall resets the "alive" clock */
    /* The restarts in a row are bounded. */
    in.restarts_in_a_row = UI_WD_MAX_RESTARTS - 1U;
    CHECK(ui_wd_step(&st, &in, 530) == UI_WD_RESTART_LVGL);
    in.restarts_in_a_row = UI_WD_MAX_RESTARTS;
    CHECK(ui_wd_step(&st, &in, 540) == UI_WD_SUPPRESSED);
}
