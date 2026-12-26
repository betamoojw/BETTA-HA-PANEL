/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Station-bound gateway echoes without a ping task or synchronous socket calls.
 */
#include "net/wifi_csi.h"
#if APP_WIFI_CSI
#  include "net/wifi_csi_probe.h"
#  include <string.h>
#  if !defined(WIFI_CSI_TEST)
#    include "esp_netif.h"
#    include "esp_timer.h"
#    include "freertos/FreeRTOS.h"
#    include "freertos/task.h"
#    include "lwip/inet_chksum.h"
#    include "lwip/prot/icmp.h"
#    include "lwip/raw.h"
#    include "lwip/tcpip.h"
#    include "net/wifi_mgr.h"
#  endif

#  define PROBE_PERIOD_US 125000
#  define PROBE_WINDOW    16
#  define PROBE_ID        0x4353

typedef struct
{
    struct icmp_echo_hdr header;
    uint32_t stamp;
} echo_tag_t;

typedef struct
{
    echo_tag_t tag;
    uint8_t payload[252];
} probe_packet_t;

/* Only the TCP/IP thread owns the PCB, pbufs and reply window. */
static struct
{
    struct raw_pcb *pcb;
    uint32_t target, epoch;
    int index;
    uint16_t sequence;
    unsigned failed_sends;
    int64_t sent_us[PROBE_WINDOW];
    int64_t route_us, next_us;
    wifi_csi_probe_stats_t stats;
} s_icmp;

/* One coalescing request, no worker-stack pointers in the TCP/IP mailbox.
 * A pending reconfiguration cancels the send and invalidates its results. */
static portMUX_TYPE s_probe_lock = portMUX_INITIALIZER_UNLOCKED;

static struct
{
    uint32_t epoch, rejected;
    bool capture, changed, queued, active;
    int64_t send_before, route_us, next_us;
    wifi_csi_probe_stats_t stats;
} s_probe;

static void close_probe(void)
{
    if (s_icmp.pcb)
    {
        raw_remove(s_icmp.pcb);
        s_icmp.pcb = NULL;
    }
    memset(s_icmp.sent_us, 0, sizeof(s_icmp.sent_us));
    s_icmp.failed_sends = 0;
}

static void retry_later(void)
{
    close_probe();
    s_icmp.stats.failures++;
    s_icmp.route_us = esp_timer_get_time() + 10000000;
}

/* Raw callbacks run before ICMP validation. Start a shallow view at the
 * echo header so lwIP checks the entire chain without changing the packet. */
static bool valid_echo_checksum(struct pbuf *p, uint16_t offset)
{
    uint16_t skip;
    const struct pbuf *first = pbuf_skip(p, offset, &skip);
    if (!first)
    {
        return false;
    }
    struct pbuf echo = *first;
    echo.payload = (uint8_t *) first->payload + skip;
    echo.len -= skip;
    echo.tot_len -= skip;
    return inet_chksum_pbuf(&echo) == 0;
}

/* Observe only. Never consume a packet needed by the gateway watchdog or
 * ICMP stack. Copy just the tag, including across chained receive pbufs. */
static uint8_t receive_probe(void *arg, struct raw_pcb *pcb, struct pbuf *p, const ip_addr_t *from)
{
    (void) arg;
    const uint8_t first = pbuf_get_at(p, 0);
    const unsigned offset = 4 * (first & 15);
    echo_tag_t tag;
    if (pcb != s_icmp.pcb || ip_addr_get_ip4_u32(from) != s_icmp.target || (first >> 4) != 4 || offset < 20 ||
        p->tot_len != offset + sizeof(probe_packet_t) || pbuf_copy_partial(p, &tag, sizeof(tag), offset) != sizeof(tag) ||
        tag.header.type != ICMP_ER || tag.header.code || tag.header.id != PROBE_ID ||
        (uint16_t) (s_icmp.sequence - tag.header.seqno) >= PROBE_WINDOW)
    {
        return 0;
    }
    int64_t *sent = &s_icmp.sent_us[tag.header.seqno % PROBE_WINDOW];
    if (*sent && (uint32_t) *sent == tag.stamp && esp_timer_get_time() - *sent < PROBE_WINDOW * PROBE_PERIOD_US &&
        valid_echo_checksum(p, offset))
    {
        *sent = 0;
        s_icmp.stats.replies++;
        portENTER_CRITICAL(&s_probe_lock);
        if (!s_probe.changed && s_probe.active)
        {
            s_probe.stats.replies = s_icmp.stats.replies;
        }
        portEXIT_CRITICAL(&s_probe_lock);
    }
    return 0;
}

static void send_probe(int64_t deadline)
{
    /* PBUF_RAM is contiguous and owns the payload. Avoid a 264-byte packet
     * on the TCP/IP task's stack. raw_send retains no caller reference. */
    struct pbuf *packet = pbuf_alloc(PBUF_IP, sizeof(probe_packet_t), PBUF_RAM);
    bool sent = false;
    if (packet)
    {
        probe_packet_t *request = packet->payload;
        memset(request, 0, sizeof(*request));
        const int64_t now = esp_timer_get_time();
        const int64_t stamp = now ? now : 1; /* Zero denotes an empty slot. */
        const uint16_t sequence = (uint16_t) (s_icmp.sequence + 1);
        request->tag.header.type = ICMP_ECHO;
        request->tag.header.id = PROBE_ID;
        request->tag.header.seqno = sequence;
        request->tag.stamp = (uint32_t) stamp;
        request->tag.header.chksum = inet_chksum(request, sizeof(*request));
        if (esp_timer_get_time() >= deadline || !wifi_csi_epoch_current(s_icmp.epoch))
        {
            pbuf_free(packet);
            return;
        }
        sent = raw_send(s_icmp.pcb, packet) == ERR_OK;
        if (sent)
        {
            s_icmp.sequence = sequence;
            s_icmp.sent_us[sequence % PROBE_WINDOW] = stamp;
        }
        pbuf_free(packet);
    }
    s_icmp.next_us = esp_timer_get_time() + PROBE_PERIOD_US;
    if (sent)
    {
        s_icmp.stats.sent++;
        s_icmp.failed_sends = 0;
    }
    else if (++s_icmp.failed_sends >= 24)
    {
        retry_later();
    }
}

static void update_route(int64_t now)
{
    uint32_t addr = 0;
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    const int index = sta ? esp_netif_get_netif_impl_index(sta) : -1;
    s_icmp.route_us = now + 500000;
    if (index <= 0 || !wifi_mgr_get_sta_gateway(&addr) || !addr)
    {
        close_probe();
        return;
    }
    if (s_icmp.pcb && s_icmp.target == addr && s_icmp.index == index)
    {
        return;
    }
    close_probe();
    struct netif *netif = netif_get_by_index(index);
    ip_addr_t target;
    ip_addr_set_ip4_u32_val(target, addr);
    s_icmp.pcb = netif ? raw_new(IP_PROTO_ICMP) : NULL;
    if (!s_icmp.pcb || raw_connect(s_icmp.pcb, &target) != ERR_OK)
    {
        retry_later();
        return;
    }
    raw_bind_netif(s_icmp.pcb, netif);
    raw_recv(s_icmp.pcb, receive_probe, NULL);
    s_icmp.stats.sessions++;
    s_icmp.target = addr;
    s_icmp.index = index;
    s_icmp.next_us = now;
}

static void probe_callback(void *arg)
{
    (void) arg;
    portENTER_CRITICAL(&s_probe_lock);
    const bool changed = s_probe.changed;
    const bool capture = s_probe.capture;
    const uint32_t epoch = s_probe.epoch;
    const int64_t deadline = s_probe.send_before;
    s_probe.changed = false;
    portEXIT_CRITICAL(&s_probe_lock);

    if (changed)
    {
        close_probe();
        s_icmp.route_us = 0;
        if (s_icmp.epoch != epoch)
        {
            s_icmp.stats = (wifi_csi_probe_stats_t) {0};
            s_icmp.epoch = epoch;
        }
    }
    const int64_t now = esp_timer_get_time();
    if (capture && now >= s_icmp.route_us)
    {
        update_route(now);
    }
    if (capture && s_icmp.pcb && now >= s_icmp.next_us && now < deadline)
    {
        send_probe(deadline);
    }

    portENTER_CRITICAL(&s_probe_lock);
    if (!s_probe.changed)
    {
        s_probe.active = s_icmp.pcb != NULL;
        s_probe.route_us = s_icmp.route_us;
        s_probe.next_us = s_icmp.next_us;
        s_probe.stats = s_icmp.stats;
    }
    s_probe.queued = false;
    portEXIT_CRITICAL(&s_probe_lock);
}

/* The socket API can wait indefinitely for lwIP even with MSG_DONTWAIT.
 * Keep setup, send and teardown on the core and drop work under pressure. */
static void submit_probe(int64_t deadline)
{
    portENTER_CRITICAL(&s_probe_lock);
    if (s_probe.queued)
    {
        portEXIT_CRITICAL(&s_probe_lock);
        return;
    }
    s_probe.queued = true;
    s_probe.send_before = deadline;
    portEXIT_CRITICAL(&s_probe_lock);
    if (tcpip_try_callback(probe_callback, NULL) != ERR_OK)
    {
        portENTER_CRITICAL(&s_probe_lock);
        s_probe.queued = false;
        s_probe.rejected++;
        portEXIT_CRITICAL(&s_probe_lock);
    }
}

void wifi_csi_probe_update(bool capture, uint32_t epoch, wifi_csi_probe_stats_t *stats)
{
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_probe_lock);
    if (s_probe.capture != capture || s_probe.epoch != epoch)
    {
        if (s_probe.epoch != epoch)
        {
            s_probe.stats = (wifi_csi_probe_stats_t) {0};
            s_probe.rejected = 0;
            s_probe.epoch = epoch;
        }
        s_probe.capture = capture;
        s_probe.changed = true;
        s_probe.active = false;
        s_probe.send_before = 0;
    }
    const bool refresh = s_probe.changed || (capture && now >= s_probe.route_us);
    portEXIT_CRITICAL(&s_probe_lock);
    if (refresh)
    {
        submit_probe(0);
    }
    portENTER_CRITICAL(&s_probe_lock);
    *stats = s_probe.stats;
    stats->failures += s_probe.rejected;
    portEXIT_CRITICAL(&s_probe_lock);
}

void wifi_csi_probe_wait(void)
{
    const int64_t deadline = esp_timer_get_time() + 500000;
    for (;;)
    {
        const int64_t now = esp_timer_get_time();
        if (ulTaskNotifyTake(pdTRUE, 0) || now >= deadline)
        {
            return;
        }
        int64_t wake = deadline;
        portENTER_CRITICAL(&s_probe_lock);
        const uint32_t epoch = s_probe.epoch;
        const bool capture = s_probe.capture;
        const bool active = s_probe.active;
        const int64_t next = s_probe.next_us;
        portEXIT_CRITICAL(&s_probe_lock);
        if (capture && !wifi_csi_epoch_current(epoch))
        {
            wifi_csi_probe_stats_t ignored;
            wifi_csi_probe_update(false, epoch, &ignored);
        }
        else if (active)
        {
            if (now >= next)
            {
                wake = now + PROBE_PERIOD_US;
                if (wake > deadline)
                {
                    wake = deadline;
                }
                submit_probe(wake);
            }
            else if (next < wake)
            {
                wake = next;
            }
        }
        const int64_t remaining = wake - esp_timer_get_time();
        if (remaining > 0)
        {
            const TickType_t ticks = pdMS_TO_TICKS((remaining + 999) / 1000);
            if (ulTaskNotifyTake(pdTRUE, ticks ? ticks : 1))
            {
                return;
            }
        }
    }
}
#endif
