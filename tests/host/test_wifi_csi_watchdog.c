/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Run the actual watchdog receive loop with a virtual clock and raw ICMP socket. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define WIFI_CSI_WATCHDOG_TEST 1
#define AF_INET 2
#define SOCK_RAW 3
#define IPPROTO_ICMP 1
#define ICMP_ECHO 8
#define ICMP_ER 0
#define MSG_DONTWAIT 8
#define POLLIN 1

/** @cond TEST_DOUBLES */
struct sockaddr;
struct sockaddr_in {
    int sin_family;
    struct { uint32_t s_addr; } sin_addr;
};
struct icmp_echo_hdr {
    uint8_t type, code;
    uint16_t chksum, id, seqno;
};
struct pollfd { int fd, events, revents; };
/** @endcond */
typedef unsigned socklen_t;
typedef uint32_t TickType_t;
static uint32_t now_ms;
static int64_t esp_timer_get_time(void) { return (int64_t)now_ms * 1000; }
static TickType_t xTaskGetTickCount(void) { return now_ms; }
#define pdMS_TO_TICKS(ms) (ms)
static void vTaskDelayUntil(TickType_t *last, TickType_t interval)
{
    *last += interval;
    if (*last > now_ms) now_ms = *last;
}

static const uint32_t gateway = 123;
static uint8_t request[24];
static unsigned sends, received, reply_mask;
static bool opened, no_socket, quiet;
static int lwip_socket(int family, int type, int protocol)
{
    assert(!opened && family == AF_INET && type == SOCK_RAW && protocol == IPPROTO_ICMP);
    if (no_socket) return -1;
    opened = true;
    sends = 0;
    return 7;
}
static void lwip_close(int fd)
{
    assert(fd == 7 && opened && sends == 2);
    opened = false;
}
static uint16_t inet_chksum(const void *data, size_t size)
{
    assert(size == sizeof(request) && ((const uint8_t *)data)[0] == ICMP_ECHO);
    return 1234;
}
static int lwip_sendto(int fd, const void *data, size_t len, int flags, const struct sockaddr *address, socklen_t size)
{
    const struct sockaddr_in *target = (const struct sockaddr_in *)address;
    assert(opened && fd == 7 && len == sizeof(request) && flags == MSG_DONTWAIT);
    assert(size == sizeof(*target) && target->sin_addr.s_addr == gateway && target->sin_family == AF_INET);
    memcpy(request, data, len);
    sends++;
    received = 0;
    return (int)len;
}
static int lwip_poll(struct pollfd *socket, unsigned count, int timeout)
{
    assert(opened && count == 1 && socket->fd == 7 && socket->events == POLLIN);
    /* A fresh two-second timeout per unrelated packet would fail this check. */
    assert(received < 16 && timeout == 2000 - (int)received * 125);
    if (quiet) {
        now_ms += timeout;
        return 0;
    }
    now_ms += 125;
    socket->revents = POLLIN;
    return 1;
}
static int lwip_recvfrom(int fd, void *data, size_t size, int flags, struct sockaddr *source, socklen_t *addr_len)
{
    struct sockaddr_in *from = (struct sockaddr_in *)source;
    assert(opened && fd == 7 && flags == MSG_DONTWAIT && *addr_len == sizeof(*from));
    uint8_t *packet = data;
    assert(size >= 24 + sizeof(request));
    packet[0] = 0x46; /* IPv4 with four bytes of options */
    from->sin_addr.s_addr = gateway;
    memcpy(packet + 24, request, sizeof(request));
    packet[24] = ICMP_ER;
    ++received;
    if (received == 1) from->sin_addr.s_addr++;          /* other gateway */
    else if (received == 2) packet[0] = 0x4f;           /* truncated header */
    else if (received == 3) packet[24 + 4] ^= 1;        /* different ID */
    else if (received == 4) packet[24 + 6] ^= 1;        /* earlier sequence */
    else if (!(reply_mask & (1U << (sends - 1)))) {
        packet[24 + 12] ^= 1;                          /* same ID, CSI payload */
    }
    return 24 + (int)sizeof(request);
}

#include "util/net_watchdog_probe.h"
#include "util/net_watchdog.c"

int main(void)
{
    bool ever_ok = false;
    /* Replies at 8 Hz must neither satisfy the watchdog nor strand its socket. */
    for (int i = 0; i < 3; i++) {
        uint32_t start = now_ms;
        assert(net_watchdog_probe(gateway, &ever_ok) == 0);
        assert(!opened && !ever_ok && now_ms - start == 4000);
    }
    /* Each attempt is independent. A later timeout must never erase the
     * first valid reply, even across a full 600 s transport recovery window. */
    for (reply_mask = 1; reply_mask <= 3; ++reply_mask) {
        ever_ok = false;
        net_wd_state_t state;
        net_wd_init(&state);
        net_wd_input_t input = {.wifi_expected = true, .link_up = true, .http = 1};
        for (unsigned sec = 0; sec <= NET_WD_PING_DEAD_S; sec += 60) {
            input.ping = net_watchdog_probe(gateway, &ever_ok);
            input.ping_ever_ok = ever_ok;
            assert(input.ping == 1 && ever_ok && !opened);
            assert(net_wd_step(&state, &input, sec) == NET_WD_OK && state.ping_fail_since == -1);
        }
    }
    quiet = true;
    uint32_t start = now_ms;
    assert(net_watchdog_probe(gateway, &ever_ok) == 0 && ever_ok && !opened && now_ms - start == 4000);
    no_socket = true;
    assert(net_watchdog_probe(gateway, &ever_ok) == -1 && ever_ok && !opened);
    puts("Wi-Fi CSI gateway watchdog deadline, echo matching and socket cleanup passed");
    return 0;
}
