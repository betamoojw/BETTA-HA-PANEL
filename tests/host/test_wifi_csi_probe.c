/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the production probe scheduler, callback and reply filter. */
#include <stdbool.h>
#include <stdio.h>
static bool online = true;
#include "wifi_csi_probe_platform.h"
#include "../../main/net/wifi_csi_probe.c"

static uint32_t epoch;
static wifi_csi_probe_stats_t stats;
bool wifi_csi_epoch_current(uint32_t value) { return value == epoch; }

static void start(void)
{
    wifi_csi_probe_update(true, ++epoch, &stats);
    assert(opened && stats.sessions == 1 && !stats.sent && !stats.replies && !stats.failures);
}
static void stop(void)
{
    wifi_csi_probe_update(false, epoch, &stats);
    assert(!opened && !pending_callback && probes == stops && !packet_live);
}

static struct {
    int64_t due;
    uint8_t request[sizeof(echo)];
} delayed[40];
static int64_t rtt;
static unsigned issued, delivered;
static void queue_reply(void)
{
    assert(issued < 40);
    delayed[issued].due = clock_us + rtt;
    memcpy(delayed[issued++].request, echo, sizeof(echo));
}
static void deliver_until(int64_t end)
{
    while (delivered < issued && delayed[delivered].due <= end) {
        clock_us = delayed[delivered].due;
        uint8_t *request = delayed[delivered++].request;
        uint32_t before = s_icmp.stats.replies;
        deliver_echo(request, gateway + 1); /* different source */
        request[4] ^= 1;
        deliver_echo(request, gateway); /* wrong ID */
        request[4] ^= 1;
        request[8] ^= 1;
        deliver_echo(request, gateway); /* wrong timestamp */
        request[8] ^= 1;
        assert(s_icmp.stats.replies == before);
        deliver_echo(request, gateway);
        deliver_echo(request, gateway); /* duplicate */
        assert(s_icmp.stats.replies == before + 1);
    }
}
static void delayed_echoes(int64_t delay)
{
    start();
    rtt = delay;
    issued = delivered = 0;
    block_reply = true;
    on_send = queue_reply;
    on_wait = deliver_until;
    /* Include both sequence wrap and low 32-bit timestamp wrap. */
    s_icmp.sequence = 65520;
    for (int i = 0; i < 10; ++i) {
        wifi_csi_probe_wait();
        wifi_csi_probe_update(true, epoch, &stats);
    }
    deliver_until(clock_us + rtt);
    wifi_csi_probe_update(true, epoch, &stats);
    assert(issued == 40 && delivered == issued && stats.sent == 40 && stats.replies == 40);
    block_reply = false;
    on_wait = NULL;
    on_send = NULL;
    stop();
}

static void cancelled_probe_keeps_window(void)
{
    start();
    block_reply = true;
    const int64_t begin = clock_us;
    s_icmp.sequence = UINT16_MAX - 15;
    uint8_t first[sizeof(echo)];
    for (int i = 0; i < 15; ++i) {
        submit_probe(clock_us + PROBE_PERIOD_US);
        if (!i) memcpy(first, echo, sizeof(first));
        clock_us += PROBE_PERIOD_US;
    }
    /* The allocation uses up the last microsecond of this worker slot.
     * The next slot can still fit a sixteenth send before the first reply. */
    alloc_cost = 1;
    submit_probe(clock_us + 1);
    alloc_cost = 0;
    assert(!packet_live && s_icmp.stats.sent == 15);
    submit_probe(clock_us + PROBE_PERIOD_US);
    clock_us = begin + 1900000;
    deliver_echo(first, gateway);
    wifi_csi_probe_update(true, epoch, &stats);
    assert(stats.sent == 16 && stats.replies == 1 && s_icmp.sequence == 0);

    stall_ping = true;
    clock_us = s_icmp.next_us;
    submit_probe(clock_us + PROBE_PERIOD_US);
    stall_ping = false;
    assert(!packet_live && s_icmp.sequence == 0 && s_icmp.stats.sent == 16);
    block_reply = false;
    stop();
}

static void chained_reply_checksum(void)
{
    start();
    block_reply = true;
    submit_probe(clock_us + PROBE_PERIOD_US);
    /* IPv4 options, then an odd split inside the ICMP tag. */
    uint8_t frame[24 + sizeof(echo)] = {0x46};
    make_reply(frame + 24, echo);
    const uint16_t split = 24 + 5;
    struct pbuf tail = {.payload = frame + split, .tot_len = sizeof(frame) - split, .len = sizeof(frame) - split};
    struct pbuf head = {.next = &tail, .payload = frame, .tot_len = sizeof(frame), .len = split};
    frame[sizeof(frame) - 1] ^= 1;
    assert(!rx(NULL, &pcb, &head, &gateway) && !s_icmp.stats.replies);
    frame[sizeof(frame) - 1] ^= 1;
    frame[24 + 2] ^= 1;
    assert(!rx(NULL, &pcb, &head, &gateway) && !s_icmp.stats.replies);
    frame[24 + 2] ^= 1;
    assert(!rx(NULL, &pcb, &head, &gateway) && s_icmp.stats.replies == 1);
    assert(head.payload == frame && head.len == split && head.tot_len == sizeof(frame) && head.next == &tail);
    wifi_csi_probe_update(true, epoch, &stats);
    assert(stats.sent == 1 && stats.replies == 1);
    block_reply = false;
    stop();
}

static void worker_deadline(void)
{
    start();
    const int64_t begin = clock_us;
    unsigned prior = posts;
    notify = true;
    wifi_csi_probe_wait();
    assert(!notify && clock_us == begin && posts == prior);
    /* One 300 ms send wakes the worker. Do not send a second time inline. */
    send_cost = 300000;
    notify_on_send = true;
    unsigned initial = send_count;
    wifi_csi_probe_wait();
    assert(send_count == initial + 1 && clock_us == begin + send_cost && !notify);
    assert(s_probe.next_us == clock_us + PROBE_PERIOD_US);
    notify_on_send = false;
    send_cost = 0;
    /* A stalled TCP/IP thread cannot hold up the worker or queue a burst.
     * A stale job must not send when the mailbox finally drains. */
    paused = true;
    prior = posts;
    int64_t now = clock_us;
    wifi_csi_probe_wait();
    assert(clock_us == now + 500000 && posts == prior + 1 && pending_callback);
    wifi_csi_probe_update(true, epoch, &stats);
    wifi_csi_probe_wait();
    assert(clock_us == now + 1000000 && posts == prior + 1 && stats.sent == 1);
    dispatch();
    assert(send_count == initial + 1 && !packet_live);
    /* A configuration change replaces a pending send with a close. */
    wifi_csi_probe_wait();
    assert(pending_callback);
    wifi_csi_probe_update(false, ++epoch, &stats);
    assert(!stats.sent && !stats.replies);
    dispatch();
    paused = false;
    assert(!opened && probes == stops && send_count == initial + 1);
}

/* Simulate a worker reconfiguration on the other core while the old raw
 * send still borrows its pbuf. Only the TCP/IP callback may remove the PCB. */
static void change_during_send(void)
{
    wifi_csi_probe_update(false, ++epoch, &stats);
    assert(opened && packet_live && !stats.sent && !stats.replies && !stats.sessions);
    notify = true;
}
static void replace_in_flight(void)
{
    start();
    on_send = change_during_send;
    wifi_csi_probe_wait();
    on_send = NULL;
    assert(!packet_live && !pending_callback && opened && !notify);
    wifi_csi_probe_update(true, epoch, &stats);
    assert(opened && stats.sessions == 1 && !stats.sent && !stats.replies);
    deliver_echo(echo, gateway);
    wifi_csi_probe_update(true, epoch, &stats);
    assert(!stats.replies);
    wifi_csi_probe_wait();
    wifi_csi_probe_update(true, epoch, &stats);
    assert(stats.sent == 4 && stats.replies == 4);
    stop();
}

static void expire_and_recover(void)
{
    start();
    block_reply = true;
    wifi_csi_probe_wait();
    clock_us += 2000000;
    deliver_echo(echo, gateway); /* last known echo is too old */
    reject_post = true;
    wifi_csi_probe_update(true, epoch, &stats);
    assert(!stats.replies && stats.sent == 4 && stats.failures == 1);
    /* Teardown rejected by a full mailbox is retried on the next tick. */
    wifi_csi_probe_update(false, epoch, &stats);
    assert(stats.failures == 2 && opened);
    reject_post = false;
    stop();
    start();
    fail_pbuf = true;
    wifi_csi_probe_wait();
    wifi_csi_probe_update(true, epoch, &stats);
    assert(!stats.sent && !packet_live);
    fail_pbuf = false;
    block_reply = false;
    wifi_csi_probe_wait();
    wifi_csi_probe_update(true, epoch, &stats);
    assert(stats.sent == 4 && stats.replies == 4);
    stop();
}

int main(void)
{
    clock_us = (int64_t)UINT32_MAX - 1000000;
    delayed_echoes(150000);
    delayed_echoes(1900000);
    cancelled_probe_keeps_window();
    chained_reply_checksum();
    worker_deadline();
    replace_in_flight();
    expire_and_recover();
    puts("Wi-Fi CSI bounded probe scheduling, cancellation and delayed echo matching passed");
    return 0;
}
