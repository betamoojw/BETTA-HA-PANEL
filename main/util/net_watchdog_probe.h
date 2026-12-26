/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Default-route gateway checks for builds with concurrent Wi-Fi CSI traffic.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#if !defined(WIFI_CSI_WATCHDOG_TEST)
#  include "esp_timer.h"
#  include "freertos/FreeRTOS.h"
#  include "freertos/task.h"
#  include "lwip/inet_chksum.h"
#  include "lwip/prot/icmp.h"
#  include "lwip/sockets.h"
#endif

/** @brief Match the echoed payload too, since another ping session may use the same 16-bit identifier. */
typedef struct
{
    struct icmp_echo_hdr header; /**< Echo request identifier and sequence. */
    uint32_t stamp;              /**< Low bits of the transmission time in microseconds. */
    uint8_t marker[12];          /**< Fixed payload identifying the watchdog. */
} watchdog_echo_t;

/** @brief Send one echo and ignore unrelated ICMP without extending the two-second deadline. */
static inline bool watchdog_echo(int fd, const struct sockaddr_in *target, uint16_t sequence)
{
    const int64_t start = esp_timer_get_time();
    watchdog_echo_t request = {.header = {.type = ICMP_ECHO, .id = (uint16_t) start, .seqno = sequence},
                               .stamp = (uint32_t) start,
                               .marker = "BETTA probe"};
    request.header.chksum = inet_chksum(&request, sizeof(request));
    if (lwip_sendto(fd, &request, sizeof(request), MSG_DONTWAIT, (const struct sockaddr *) target, sizeof(*target)) !=
        (int) sizeof(request))
    {
        return false;
    }
    for (;;)
    {
        const int64_t remaining = start + 2000000 - esp_timer_get_time();
        struct pollfd socket = {.fd = fd, .events = POLLIN};
        if (remaining <= 0 || lwip_poll(&socket, 1, (int) ((remaining + 999) / 1000)) <= 0 || !(socket.revents & POLLIN))
        {
            return false;
        }
        /* Raw IPv4 packets include a variable-length IP header of at most 60 bytes. */
        uint8_t packet[60 + sizeof(request)];
        struct sockaddr_in from = {0};
        socklen_t size = sizeof(from);
        int len = lwip_recvfrom(fd, packet, sizeof(packet), MSG_DONTWAIT, (struct sockaddr *) &from, &size);
        if (len < 0)
        {
            return false;
        }
        if (len < 20 || from.sin_addr.s_addr != target->sin_addr.s_addr || (packet[0] >> 4) != 4)
        {
            continue;
        }
        const int offset = (packet[0] & 15) * 4;
        if (offset < 20 || len != offset + (int) sizeof(request))
        {
            continue;
        }
        watchdog_echo_t reply;
        memcpy(&reply, packet + offset, sizeof(reply));
        if (reply.header.type == ICMP_ER && reply.header.code == 0 && reply.header.id == request.header.id &&
            reply.header.seqno == sequence && reply.stamp == request.stamp && !memcmp(reply.marker, request.marker, sizeof(reply.marker)))
        {
            return true;
        }
    }
}

/** @brief Run the original two attempts on the watchdog task, avoiding a separate ping task.
 *
 * The ESP-IDF ping helper waits for a socket timeout after each unrelated packet.
 * Frequent CSI echoes can keep that receive loop running even after stop/delete.
 * @return 1 if either attempt received a matching reply, 0 if neither did, or -1 if no socket was available.
 */
static inline int net_watchdog_probe(uint32_t gateway, bool *ever_ok)
{
    int fd = lwip_socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (fd < 0)
    {
        return -1;
    }
    const struct sockaddr_in target = {.sin_family = AF_INET, .sin_addr.s_addr = gateway};
    TickType_t last_wake = xTaskGetTickCount();
    bool answered = false;
    for (uint16_t sequence = 1; sequence <= 2; sequence++)
    {
        answered |= watchdog_echo(fd, &target, sequence);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(500));
    }
    lwip_close(fd);
    *ever_ok |= answered;
    return answered;
}
