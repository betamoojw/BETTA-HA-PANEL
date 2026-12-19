/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the ESP-Hosted register-error and writer gates with a fake scheduler. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_TIMEOUT 0x107
#define EH_HOST_TRANSPORT_RESTART_ON_FAILURE 1
#define ESP_LOGE(...) ((void) 0)
#define ESP_LOGW(...) ((void) 0)
#define WIFI_HOSTED_HARD_RECOVER_COOLDOWN_MS 20000
#define HOSTED_TRANSPORT_UP_BIT 1
#define HOSTED_TRANSPORT_FAIL_BIT 2

static bool s_running, sdio_start_write_thread, ready, locked, parked, writer_waiting;
static unsigned sdio_rx_byte_count, failures, resets, inits, deinits, bits;
static int result;
static int64_t now_ms;

#define sdio_read_regs(buf) result
#define is_transport_tx_ready() ready
#define SDIO_DRV_UNLOCK() do { assert(locked); locked = false; } while (0)
#define esp_event_post(...) do { assert(!locked); failures++; bits |= HOSTED_TRANSPORT_FAIL_BIT; } while (0)
#define eh_host_port_restart_host() do { assert(!locked); resets++; } while (0)

/* Run one reader dispatch up to the next scheduler yield. The owner later cancels
 * the blocked reader and joins the writer without sending another interrupt. */
static void dispatch_read(void)
{
    int res = 0;
    (void) res;
    locked = true;
    parked = false;
#define eh_host_port_task_delay_ms(ms) do { assert(!locked && (ms) > 0); parked = true; return; } while (0)
    do {
#include "read.inc"
        assert(result == ESP_OK);
        SDIO_DRV_UNLOCK();
        sdio_start_write_thread = ready = true;
    } while (0);
#undef eh_host_port_task_delay_ms
}

static void dispatch_writer(void)
{
    writer_waiting = false;
#define eh_host_port_task_delay_ms(ms) do { writer_waiting = true; return; } while (0)
#include "write.inc"
#undef eh_host_port_task_delay_ms
}

#define esp_timer_get_time() (now_ms * 1000)
#define xEventGroupClearBits(group, mask) (bits &= ~(mask))
static int esp_hosted_init(void)
{
    inits++;
    s_running = true;
    return ESP_OK;
}

static int esp_hosted_connect_to_slave(void)
{
    assert(!bits);
    dispatch_read();
    if (!ready) {
        assert(parked && !locked);
        now_ms += CONFIG_ESP_HOSTED_HOST_CP_BRINGUP_TIMEOUT_MS;
        return -5;
    }
    return ESP_OK;
}

static void esp_hosted_deinit(void)
{
    assert(!locked && parked);
    deinits++;
    s_running = parked = false;
    dispatch_writer();
    assert(!writer_waiting);
}

#include "firmware.inc"

int main(void)
{
    s_running = true;
    result = ESP_ERR_TIMEOUT;
    dispatch_read();
    assert(!locked && failures == 1 && parked == EXPECT_RECOVERY && resets == !EXPECT_RECOVERY);
    dispatch_writer();
    assert(writer_waiting);
    s_running = false;
    dispatch_read();
    assert(!locked && !parked && failures == 1);
    dispatch_writer();
    assert(writer_waiting == !EXPECT_WRITER_EXIT);

    s_running = true;
    resets = 0;
    sdio_rx_byte_count = 20; /* an INIT packet might already be in flight */
    dispatch_read();
    sdio_rx_byte_count = 0;
    sdio_start_write_thread = true;
    dispatch_read();
    sdio_start_write_thread = false;
    ready = true;
    dispatch_read();
    ready = false;
    result = -1;
    dispatch_read();
    assert(!locked && !parked && resets == 4 && failures == 5);

    if (EXPECT_RECOVERY) {
        result = ESP_ERR_TIMEOUT;
        assert(wifi_mgr_connect_hosted() != ESP_OK);
        assert(now_ms == 5000 && deinits == 1 && failures == 6 && resets == 4);
        assert(wifi_mgr_connect_hosted() == ESP_ERR_TIMEOUT); /* AP fallback */
        now_ms += 500;
        assert(wifi_mgr_connect_hosted() == ESP_ERR_TIMEOUT); /* first network tick */
        assert(inits == 1 && deinits == 1);
        now_ms += 60000;
    }
    result = ESP_OK;
    assert(wifi_mgr_connect_hosted() == ESP_OK);
    assert(inits == 1 + EXPECT_RECOVERY && ready && !locked && !parked);
    dispatch_writer();
    assert(!writer_waiting);
    return 0;
}
