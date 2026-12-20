/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief One bounded Panel86 boot attempt on a different address of the same NTP pool.
 */
#include "net/panel86_sntp.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "lwip/apps/sntp.h"
#include "lwip/dns.h"
#include "lwip/sys.h"
#include "lwip/tcpip.h"
#include "lwip/timeouts.h"
#include "util/log_tags.h"

static _Atomic bool s_boot_check;     /**< Shared by route changes and the lwIP timer. */
static uint32_t s_boot_start;         /**< Monotonic wait start, including any callback queue delay. */
static pthread_mutex_t *s_route_lock; /**< Serializes the stop/start pair with route refresh. */

void panel86_sntp_cancel_boot_check(void)
{
    s_boot_check = false;
}

/** @brief Restore the pool name for later polls without stopping the pending receive or replacing a new route's server. */
static void restore_pool(void *server)
{
    if (sntp_enabled() && !sntp_getservername(0))
    {
        sntp_setservername(0, server);
    }
}

/** @brief Leave time for startup jitter and a reply before the boot budget expires. */
static void try_alternate_locked(void *server)
{
    if (!atomic_exchange(&s_boot_check, false) || sys_now() - s_boot_start >= 6000 || !sntp_enabled() || sntp_getservername(0) != server ||
        sntp_getreachability(0))
    {
        return;
    }
    const ip_addr_t *first = sntp_getserver(0);
    if (ip_addr_isany(first))
    {
        /* An outstanding DNS callback survives sntp_stop(). Leave it alone. */
        return;
    }
    ip_addr_t pool[2] = {0};
    if (dns_gethostbyname_addrtype_n(server, pool, 2, NULL, NULL, LWIP_DNS_ADDRTYPE_DEFAULT) != ERR_OK || !ip_addr_eq(first, &pool[0]) ||
        ip_addr_isany_val(pool[1]) || ip_addr_eq(first, &pool[1]))
    {
        return;
    }

    /* A normal single-server receive timeout plus backoff takes 30 s. Never poll
     * the same address early or introduce a server outside the configured pool. */
    sntp_stop();
    sntp_setserver(0, &pool[1]);
    sntp_init();
    sys_timeout(CONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY, restore_pool, server);
    ESP_LOGI(TAG_TIME, "Trying alternate SNTP pool address at boot");
}

/** @brief A route refresh must not see a stopped client, but may itself be waiting on lwIP. */
static void try_alternate(void *server)
{
    if (pthread_mutex_trylock(s_route_lock) == 0)
    {
        try_alternate_locked(server);
        pthread_mutex_unlock(s_route_lock);
    }
}

/** @brief Give a resolved primary at least three seconds before switching. */
static void check_primary(void *server)
{
    if (s_boot_check && sntp_enabled() && !sntp_getreachability(0) && !ip_addr_isany(sntp_getserver(0)))
    {
        sys_timeout(3000, try_alternate, server);
    }
}

/** @brief Arm the first timer on the TCP/IP thread that owns the SNTP client. */
static void schedule_check(void *server)
{
    sys_timeout(2000, check_primary, server);
}

void panel86_sntp_schedule_boot_check(char *server, pthread_mutex_t *route_lock)
{
    s_route_lock = route_lock;
    s_boot_start = sys_now();
    s_boot_check = true;
    if (tcpip_try_callback(schedule_check, server) != ERR_OK)
    {
        s_boot_check = false;
    }
}
