/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise route changes and the boot wait with a simulated clock, without a network. */
#include <assert.h>
#include <string.h>
#include <time.h>
typedef struct cJSON cJSON;
#include "net/net_mgr.h"

static esp_netif_t eth, sta, *active;
static esp_netif_dns_info_t dns[2], s_time_dns[2];
static net_mgr_snapshot_t s_time_route;
static char s_ntp_server[] = "clock.test";
static unsigned starts, stops, elapsed_ms, valid_at, warnings;
#if CONFIG_APP_PANEL_86_ETH_2RO
static unsigned schedules, cancellations;
#define panel86_sntp_schedule_boot_check(name, lock) (++schedules)
#define panel86_sntp_cancel_boot_check() (++cancellations)
#endif

esp_netif_t *net_mgr_active_netif(void) { return active; }
esp_err_t esp_netif_get_ip_info(esp_netif_t *netif, esp_netif_ip_info_t *info)
{
    info->ip.addr = netif == &eth ? 1 : 2;
    return ESP_OK;
}
esp_err_t esp_netif_get_dns_info(esp_netif_t *netif, esp_netif_dns_type_t slot, esp_netif_dns_info_t *info)
{
    assert(netif == active);
    *info = dns[slot];
    return ESP_OK;
}

#define pthread_mutex_lock(lock) ((void)0)
#define pthread_mutex_unlock(lock) ((void)0)
#define esp_sntp_enabled() (starts != stops)
#define esp_sntp_stop() (++stops)
#define esp_sntp_setoperatingmode(mode) ((void)0)
#define esp_sntp_setservername(slot, name) assert((slot) == 0 && !strcmp(name, "clock.test"))
#define esp_sntp_init() (++starts)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) (++warnings)
#define pdMS_TO_TICKS(ms) (ms)
#define vTaskDelay(ticks) (elapsed_ms += (ticks))
#define time(ptr) (*(ptr) = (time_t)elapsed_ms)
#define localtime_r(now, info) ((info)->tm_year = *(now) >= valid_at ? 126 : 70)
#include "firmware.inc"

int main(void)
{
    time_sync_refresh_route();
    assert(starts == 0);
    active = &eth;
    dns[0].ip.u_addr.ip4.addr = 0xc0000235;
    time_sync_refresh_route();
    time_sync_refresh_route(); /* Late STA lease, Ethernet still preferred. */
    assert(starts == 1 && stops == 0);

    valid_at = 31000;
    assert(!time_sync_wait_for_sync(8000));
    assert(elapsed_ms == 8000 && warnings == 1 && esp_sntp_enabled());
    elapsed_ms = valid_at;
    assert(time_sync_wait_for_sync(8000) && elapsed_ms == valid_at);
    assert(starts == 1 && stops == 0);

    active = &sta;
    time_sync_refresh_route();
    assert(starts == 2 && stops == 1);
    dns[1].ip.u_addr.ip4.addr++;
    time_sync_refresh_route();
    assert(starts == 3 && stops == 2);
    active = NULL;
    time_sync_refresh_route();
    assert(!esp_sntp_enabled());
    active = &eth;
    time_sync_refresh_route();
    assert(starts == 4 && stops == 3);

    valid_at = 7800;
    elapsed_ms = 0;
    assert(time_sync_wait_for_sync(8000));
    assert(elapsed_ms == 8000 && warnings == 1);
    elapsed_ms = 0;
    assert(!time_sync_wait_for_sync(750));
    assert(elapsed_ms == 750 && warnings == 2 && esp_sntp_enabled());
#if CONFIG_APP_PANEL_86_ETH_2RO
    /* Two invalid 8 s starts, no scheduling on a valid clock or a shorter wait.
     * The unchanged standby lease does not cancel a pending check. */
    assert(schedules == 2 && cancellations == 5);
#endif
}
