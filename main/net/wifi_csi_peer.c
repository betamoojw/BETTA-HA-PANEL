/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Optional ESP-Hosted CSI transport. The stock C6 never acknowledges CSI requests.
 */
#include "net/wifi_csi_peer.h"
#include "sdkconfig.h"

#if CONFIG_ESP_HOSTED_HOST_FEAT_PEER_DATA && CONFIG_APP_PANEL_VARIANT_4INCH_720
#  include <stdatomic.h>
#  include <stdlib.h>
#  include <string.h>
#  if !defined(WIFI_CSI_PEER_TEST)
#    include "eh_host_feat_peer_data.h"
#    include "eh_host_feat_rpc_ext_v2.h"
#    include "eh_host_mcu_transport_state.h"
#    include "esp_timer.h"
#    include "net/wifi_csi.h"
#    include "net/wifi_mgr.h"
#  endif

/* The network task posts only the latest command. The existing C6 worker
 * performs the RPC, and Hosted delivers application replies on the event loop. */
static _Atomic unsigned s_pending;
static _Atomic unsigned s_expected;
static _Atomic uint32_t s_seen_ms;
static _Atomic unsigned s_acknowledged;

static uint32_t now_ms(void)
{
    return (uint32_t) (esp_timer_get_time() / 1000);
}

static unsigned command_key(wifi_csi_command_t cmd)
{
    return ((unsigned) cmd.session << 8) | cmd.enabled;
}

static void receive_reply(uint32_t id, const uint8_t *data, size_t len, void *ctx)
{
    (void) ctx;
    if (id != WIFI_CSI_REPLY_ID || !data || (len != sizeof(wifi_csi_command_t) && len != sizeof(wifi_csi_frame_t)))
    {
        return;
    }
    wifi_csi_command_t cmd;
    memcpy(&cmd, data, sizeof(cmd));
    if (cmd.version != WIFI_CSI_PROTOCOL || !cmd.session || cmd.enabled > 1 || command_key(cmd) != s_expected)
    {
        return;
    }
    if (len == sizeof(cmd))
    {
        s_seen_ms = now_ms();
        s_acknowledged = command_key(cmd);
    }
    else if (cmd.enabled && wifi_csi_peer_sampling())
    {
        const wifi_csi_frame_t *frame = (const wifi_csi_frame_t *) data;
        wifi_csi_receive(frame->mac, frame->iq, sizeof(frame->iq));
    }
}

bool wifi_csi_peer_available(void)
{
    return s_expected && s_acknowledged && now_ms() - s_seen_ms < WIFI_CSI_LEASE_MS;
}

bool wifi_csi_peer_sampling(void)
{
    const unsigned expected = s_expected;
    return (expected & 1U) && s_acknowledged == expected && wifi_csi_peer_available();
}

void wifi_csi_peer_reset(void)
{
    s_expected = 0;
    s_pending = 0;
    s_acknowledged = 0;
}

void wifi_csi_peer_tick(bool connected, bool enable)
{
    static wifi_csi_command_t command = {.version = WIFI_CSI_PROTOCOL};
    static uint32_t queued_ms;
    if (!connected)
    {
        wifi_csi_peer_reset();
        return;
    }
    const uint32_t now = now_ms();
    const bool ready = wifi_csi_peer_available();
    const bool start = enable && ready;
    if (s_expected && command.enabled == start && now - queued_ms < (ready ? 3000U : 15000U))
    {
        return;
    }
    /* Probe with sampling off until we have an application-level ACK.
     * Changing the desired state invalidates any unsent command or late ACK. */
    if (!ready || command.enabled != start)
    {
        command.session = (uint8_t) (command.session % 255U + 1U);
        command.enabled = start;
        s_expected = command_key(command);
    }
    queued_ms = now;
    s_pending = command_key(command);
}

static void send_command(unsigned key)
{
    /* esp_hosted 3.1.0's peer convenience API uses the global 5 s timeout.
     * Use its public v2 request API to bound this optional response wait.
     * The sync call owns the request and its payload, not the response. */
    const wifi_csi_command_t command = {WIFI_CSI_PROTOCOL, (uint8_t) (key >> 8), (uint8_t) (key & 1U)};
    eh_rpc_ctrl_cmd_t *req = eh_rpc_ctrl_cmd_alloc();
    if (!req)
    {
        return;
    }
    req->u.peer_data.data = malloc(sizeof(command));
    if (!req->u.peer_data.data)
    {
        eh_rpc_ctrl_cmd_free(req);
        return;
    }
    memcpy(req->u.peer_data.data, &command, sizeof(command));
    req->u.peer_data.len = sizeof(command);
    req->u.peer_data.custom_msg_id = WIFI_CSI_COMMAND_ID;
    req->rsp_timeout_ms = 250;
    void *response = NULL;
    (void) eh_host_feat_rpc_request_sync(RPC_ID__Req_CustomRpc, req, &response);
    eh_rpc_ctrl_cmd_free(response);
}

void wifi_csi_peer_service(void)
{
    static bool registered;
    if (!s_pending || !wifi_mgr_csi_lock())
    {
        return;
    }
    /* Hosted has a separate link-ready wait. Skip offline transports before
     * allocating a request, while serialized against recovery and scans. */
    if (eh_host_feat_rpc_is_running() && eh_host_mcu_transport_state_is_tx_ready())
    {
        if (!registered)
        {
            registered = eh_host_peer_data_register(WIFI_CSI_REPLY_ID, receive_reply, NULL) == ESP_OK;
        }
        if (registered)
        {
            const unsigned key = atomic_exchange(&s_pending, 0);
            if (key && key == s_expected)
            {
                send_command(key);
            }
        }
    }
    wifi_mgr_csi_unlock();
}
#endif
