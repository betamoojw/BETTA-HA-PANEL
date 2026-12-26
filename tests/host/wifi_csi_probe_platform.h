/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Single-slot TCP/IP mailbox, one interface and a deterministic clock. */
#pragma once
/** @cond TEST_DOUBLES */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(lock) assert(++*(lock) == 1)
#define portEXIT_CRITICAL(lock) assert(--*(lock) == 0)
typedef int esp_netif_t;
static int probes, stops, gateway_reads, sessions;
static uint32_t gateway = 123, probe_target;
static bool fail_ping, stall_ping, block_reply, bad_bind, busy_socket, notify;
static int64_t clock_us;
static int64_t esp_timer_get_time(void) { return clock_us; }
static bool wifi_mgr_get_sta_gateway(uint32_t *out)
{
    assert(online);
    ++gateway_reads;
    *out = gateway;
    return gateway != 0;
}
static esp_netif_t *esp_netif_get_handle_from_ifkey(const char *name)
{
    static int sta = 7;
    assert(!strcmp(name, "WIFI_STA_DEF"));
    return &sta;
}
static int esp_netif_get_netif_impl_index(esp_netif_t *netif) { return *netif; }
#define ERR_OK 0
#define IP_PROTO_ICMP 1
#define ICMP_ECHO 8
#define ICMP_ER 0
#define PBUF_IP 1
#define PBUF_RAM 2
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
typedef uint32_t TickType_t;
typedef uint32_t ip_addr_t;
#define ip_addr_set_ip4_u32_val(addr, value) ((addr) = (value))
#define ip_addr_get_ip4_u32(addr) (*(addr))
struct netif { int index; };
struct pbuf { struct pbuf *next; void *payload; uint16_t tot_len, len; };
struct raw_pcb { int index; };
struct icmp_echo_hdr { uint8_t type, code; uint16_t chksum, id, seqno; };
static uint8_t echo[264];
static bool opened, reply_ready;
static unsigned unrelated;
static bool paused, reject_post, fail_pbuf, in_core, packet_live;
static unsigned posts, send_count;
static int64_t alloc_cost, send_cost;
static bool notify_on_send;
static void (*pending_callback)(void *);
static void (*on_send)(void);
static void (*on_wait)(int64_t);
static struct raw_pcb pcb;
static uint8_t (*rx)(void *, struct raw_pcb *, struct pbuf *, const ip_addr_t *);
static int ulTaskNotifyTake(int clear, TickType_t ticks)
{
    assert(clear && ticks <= 500 && !in_core);
    if (notify) { notify = false; return 1; }
    int64_t end = clock_us + ticks * 1000;
    if (on_wait) on_wait(end);
    clock_us = end;
    return 0;
}
static struct netif *netif_get_by_index(int index)
{
    static struct netif station = {7};
    assert(in_core && index == station.index);
    return &station;
}
static struct raw_pcb *raw_new(int protocol)
{
    assert(in_core && !opened && protocol == IP_PROTO_ICMP);
    ++sessions;
    if (fail_ping) return NULL;
    opened = true;
    ++probes;
    return &pcb;
}
static int raw_connect(struct raw_pcb *conn, const ip_addr_t *addr)
{
    assert(in_core && opened && conn == &pcb && *addr == gateway);
    if (bad_bind) return -1;
    probe_target = *addr;
    return ERR_OK;
}
static void raw_bind_netif(struct raw_pcb *conn, struct netif *netif)
{
    assert(in_core && opened && conn == &pcb && netif->index == 7);
    conn->index = netif->index;
}
static void raw_recv(struct raw_pcb *conn,
    uint8_t (*cb)(void *, struct raw_pcb *, struct pbuf *, const ip_addr_t *), void *ctx)
{
    assert(in_core && opened && conn == &pcb && !ctx);
    rx = cb;
}
static void raw_remove(struct raw_pcb *conn)
{
    assert(in_core && opened && conn == &pcb && !packet_live);
    opened = reply_ready = false;
    rx = NULL;
    conn->index = 0;
    ++stops;
    probe_target = 0;
}
static uint16_t inet_chksum_pbuf(struct pbuf *packet)
{
    uint32_t sum = 0;
    unsigned count = 0;
    for (struct pbuf *q = packet; q; q = q->next) {
        const uint8_t *data = q->payload;
        for (unsigned i = 0; i < q->len; ++i) {
            sum += (uint32_t)data[i] << (count++ % 2 ? 0 : 8);
        }
    }
    assert(count == packet->tot_len);
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    const uint8_t bytes[] = {(uint8_t)(~sum >> 8), (uint8_t)~sum};
    uint16_t checksum;
    memcpy(&checksum, bytes, sizeof(checksum));
    return checksum;
}
static uint16_t inet_chksum(const void *data, uint16_t size)
{
    struct pbuf packet = {.payload = (void *)data, .tot_len = size, .len = size};
    return inet_chksum_pbuf(&packet);
}
static struct pbuf *pbuf_alloc(int layer, unsigned size, int type)
{
    static uint32_t payload[sizeof(echo) / 4];
    static struct pbuf packet = {.payload = payload, .tot_len = sizeof(payload), .len = sizeof(payload)};
    assert(in_core && !packet_live && layer == PBUF_IP && size == sizeof(payload) && type == PBUF_RAM);
    if (fail_pbuf) return NULL;
    clock_us += alloc_cost;
    packet_live = true;
    return &packet;
}
static void pbuf_free(struct pbuf *packet)
{
    assert(in_core && packet_live && packet->tot_len == sizeof(echo));
    packet_live = false;
}
static struct pbuf *pbuf_skip(struct pbuf *p, uint16_t offset, uint16_t *remaining)
{
    while (p && offset >= p->len) {
        offset -= p->len;
        p = p->next;
    }
    *remaining = offset;
    return p;
}
static uint8_t pbuf_get_at(struct pbuf *packet, uint16_t offset)
{
    struct pbuf *p = pbuf_skip(packet, offset, &offset);
    return p ? ((uint8_t *)p->payload)[offset] : 0;
}
static unsigned pbuf_copy_partial(struct pbuf *packet, void *dst, unsigned size, unsigned offset)
{
    assert(offset + size <= packet->tot_len);
    for (unsigned i = 0; i < size; ++i) ((uint8_t *)dst)[i] = pbuf_get_at(packet, offset + i);
    return size;
}
static int raw_send(struct raw_pcb *conn, struct pbuf *packet)
{
    assert(in_core && opened && conn == &pcb && conn->index == 7 && packet_live && rx);
    assert(((uint8_t *)packet->payload)[0] == ICMP_ECHO && !inet_chksum_pbuf(packet));
    if (stall_ping) return -1;
    ++send_count;
    memcpy(echo, packet->payload, sizeof(echo));
    reply_ready = !block_reply;
    clock_us += send_cost;
    if (notify_on_send) notify = true;
    if (on_send) on_send();
    return ERR_OK;
}
static void make_reply(uint8_t *reply, const uint8_t *request)
{
    memcpy(reply, request, sizeof(echo));
    reply[0] = ICMP_ER;
    reply[2] = reply[3] = 0;
    uint16_t checksum = inet_chksum(reply, sizeof(echo));
    memcpy(reply + 2, &checksum, sizeof(checksum));
}
static void deliver_echo(const uint8_t *bytes, uint32_t addr)
{
    uint8_t frame[24 + sizeof(echo)] = {0x46};
    make_reply(frame + 24, bytes);
    struct pbuf packet = {.payload = frame, .tot_len = sizeof(frame), .len = sizeof(frame)};
    assert(rx && !rx(NULL, &pcb, &packet, &addr));
}
static void dispatch(void)
{
    assert(!in_core && pending_callback);
    in_core = true;
    pending_callback(NULL);
    pending_callback = NULL;
    assert(!packet_live);
    if (reply_ready) deliver_echo(echo, probe_target);
    reply_ready = false;
    if (busy_socket && rx) {
        uint8_t other[sizeof(echo)];
        memcpy(other, echo, sizeof(other));
        other[8] ^= 1; /* Wrong stamp. */
        deliver_echo(other, probe_target);
        ++unrelated;
    }
    in_core = false;
}
static int tcpip_try_callback(void (*callback)(void *), void *arg)
{
    assert(!pending_callback && !arg && !in_core);
    if (reject_post) return -1;
    ++posts;
    pending_callback = callback;
    if (!paused) dispatch();
    return ERR_OK;
}
/** @endcond */
