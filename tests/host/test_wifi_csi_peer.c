/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise discovery and expiry without a hosted radio. */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_err.h"
#include "net/wifi_csi_peer.h"
#include "../../tools/wifi_csi_c6/main/csi_filter.h"

static int64_t clock_us;
static unsigned sends, frames, allocations, locks;
static bool busy, locked, timeout, fail_alloc;
static bool running = true, tx_ready = true;
static wifi_csi_command_t request;
static void (*reply)(uint32_t, const uint8_t *, size_t, void *);

static int64_t esp_timer_get_time(void) { return clock_us; }
static bool wifi_mgr_csi_lock(void)
{
    ++locks;
    assert(!locked);
    locked = !busy;
    return locked;
}
static void wifi_mgr_csi_unlock(void)
{
    assert(locked);
    locked = false;
}
static void wifi_csi_receive(const uint8_t mac[6], const int8_t *iq, size_t length)
{
    assert(mac[0] == 42 && iq[2] == -20 && length == 128);
    ++frames;
}
static esp_err_t eh_host_peer_data_register(uint32_t id, void (*cb)(uint32_t, const uint8_t *, size_t, void *), void *ctx)
{
    assert(locked && id == WIFI_CSI_REPLY_ID && !ctx);
    reply = cb;
    return ESP_OK;
}
/* Only model the public v2 fields the sender owns. Transport success is
 * independent of the peer's versioned application ACK. */
/** @cond TEST_DOUBLES */
enum { RPC_ID__Req_CustomRpc = 1 };
typedef struct
{
    uint32_t rsp_timeout_ms;
    struct
    {
        struct
        {
            uint32_t custom_msg_id;
            uint8_t *data;
            size_t len;
        } peer_data;
    } u;
} eh_rpc_ctrl_cmd_t;
/** @endcond */
static bool eh_host_feat_rpc_is_running(void) { return running; }
static int eh_host_mcu_transport_state_is_tx_ready(void) { return tx_ready; }
static eh_rpc_ctrl_cmd_t *eh_rpc_ctrl_cmd_alloc(void)
{
    assert(locked);
    if (fail_alloc)
    {
        return NULL;
    }
    ++allocations;
    return calloc(1, sizeof(eh_rpc_ctrl_cmd_t));
}
static void eh_rpc_ctrl_cmd_free(eh_rpc_ctrl_cmd_t *cmd)
{
    if (cmd)
    {
        assert(locked && allocations);
        --allocations;
        free(cmd->u.peer_data.data);
        free(cmd);
    }
}
static int eh_host_feat_rpc_request_sync(int32_t id, void *input, void **output)
{
    eh_rpc_ctrl_cmd_t *req = input;
    assert(locked && running && tx_ready && id == RPC_ID__Req_CustomRpc);
    assert(req->rsp_timeout_ms > 0 && req->rsp_timeout_ms <= 250);
    assert(req->u.peer_data.custom_msg_id == WIFI_CSI_COMMAND_ID && req->u.peer_data.len == sizeof(request));
    memcpy(&request, req->u.peer_data.data, sizeof(request));
    ++sends;
    eh_rpc_ctrl_cmd_free(req);
    *output = timeout ? NULL : eh_rpc_ctrl_cmd_alloc();
    return timeout ? -1 : 0;
}
#include "../../main/net/wifi_csi_peer.c"

static void service(void)
{
    wifi_csi_peer_service();
    assert(!locked && !allocations);
}

static void test_apsta_filter(void)
{
    csi_filter_t filter = {.session = 1, .bssid = {42}};
    const uint8_t client[6] = {43};
    const uint8_t ap[6] = {42};
    assert(!csi_filter_accept(&filter, client, 256, 100000));
    assert(csi_filter_accept(&filter, ap, 128, 100001));
    assert(!csi_filter_accept(&filter, ap, 128, 110000));
    assert(!csi_filter_accept(&filter, ap, 256, 200000));
    assert(!csi_filter_accept(&filter, client, 128, 200001));
    assert(csi_filter_accept(&filter, ap, 128, 200002));
    assert(csi_filter_accept(&filter, ap, 256, 5200002));
    filter.session = 0;
    assert(!csi_filter_accept(&filter, ap, 256, 5300002));
}

int main(void)
{
    test_apsta_filter();
    wifi_csi_peer_tick(false, true);
    service();
    busy = true;
    wifi_csi_peer_tick(true, true);
    assert(!locks && !sends);
    service();
    assert(!sends && !wifi_csi_peer_available());
    busy = false;
    running = false;
    service();
    running = true;
    tx_ready = false;
    service();
    tx_ready = true;
    assert(!sends);
    wifi_csi_peer_tick(true, true);
    service();
    assert(sends == 1 && !request.enabled && !wifi_csi_peer_available());
    wifi_csi_command_t bad = request;
    bad.version++;
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &bad, sizeof(bad), NULL);
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, 1, NULL);
    assert(!wifi_csi_peer_available());
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    assert(wifi_csi_peer_available());
    wifi_csi_peer_tick(true, true);
    assert(sends == 1);
    service();
    assert(sends == 2 && request.enabled);
    wifi_csi_frame_t frame = {.command = request, .mac = {42}, .iq = {0, 0, -20}};
    /* A probe ACK confirms compatibility but does not authorize gateway
     * probes or motion events until the C6 actually starts capture. */
    assert(wifi_csi_peer_available() && !wifi_csi_peer_sampling());
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame, sizeof(frame), NULL);
    assert(!frames);
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    assert(wifi_csi_peer_sampling());
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame, sizeof(frame), NULL);
    assert(frames == 1);
    /* Two dropped transport responses cannot extend the application lease. */
    timeout = true;
    for (unsigned i = 0; i < 2; ++i)
    {
        clock_us += 3000000;
        wifi_csi_peer_tick(true, true);
        assert(sends == 2 + i);
        service();
        service();
        assert(sends == 3 + i && request.session == frame.command.session && wifi_csi_peer_sampling());
    }
    clock_us += 3000000;
    assert(!wifi_csi_peer_available() && !wifi_csi_peer_sampling());
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame, sizeof(frame), NULL);
    assert(frames == 1);
    wifi_csi_peer_tick(true, true);
    timeout = false;
    service();
    assert(sends == 5 && !request.enabled);
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    assert(wifi_csi_peer_available());
    wifi_csi_peer_tick(true, true);
    wifi_csi_peer_reset();
    service();
    assert(sends == 5); /* Roaming cancels the pending start. */
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    assert(!wifi_csi_peer_available());
    wifi_csi_peer_tick(true, true);
    service();
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame, sizeof(frame), NULL);
    assert(frames == 1 && sends == 6 && !wifi_csi_peer_available());
    /* No application reply on a stock radio. Retry with backoff, even if
     * request allocation failed. Never queue more than one pending request. */
    clock_us += 14999000;
    wifi_csi_peer_tick(true, true);
    service();
    assert(sends == 6);
    clock_us += 1000;
    fail_alloc = true;
    wifi_csi_peer_tick(true, true);
    service();
    assert(sends == 6 && !wifi_csi_peer_available());
    fail_alloc = false;
    clock_us += 15000000;
    wifi_csi_peer_tick(true, true);
    service();
    assert(sends == 7 && !request.enabled);
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    wifi_csi_peer_tick(true, true);
    wifi_csi_peer_tick(true, false);
    service();
    assert(sends == 8 && !request.enabled && !wifi_csi_peer_sampling());
    /* A station drop must invalidate even an acknowledged live session.
     * The replacement radio must acknowledge discovery and sampling separately. */
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    wifi_csi_peer_tick(true, true);
    service();
    frame.command = request;
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    assert(wifi_csi_peer_sampling());
    wifi_csi_peer_tick(false, true);
    assert(!wifi_csi_peer_available() && !wifi_csi_peer_sampling());
    wifi_csi_peer_tick(true, true);
    service();
    assert(!request.enabled && request.session != frame.command.session);
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame.command, sizeof(frame.command), NULL);
    assert(!wifi_csi_peer_available());
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    wifi_csi_peer_tick(true, true);
    service();
    assert(request.enabled && !wifi_csi_peer_sampling());
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &request, sizeof(request), NULL);
    assert(wifi_csi_peer_sampling());
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame, sizeof(frame), NULL);
    assert(frames == 1);
    frame.command = request;
    reply(WIFI_CSI_REPLY_ID, (const uint8_t *) &frame, sizeof(frame), NULL);
    assert(frames == 2);
    puts("Hosted CSI discovery, session filtering and lease expiry passed");
    return 0;
}
