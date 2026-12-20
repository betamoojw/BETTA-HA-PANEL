/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Run the boot policy and the real wait loop on a virtual TCP/IP thread. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

typedef uint32_t ip_addr_t;
typedef void (*callback_t)(void *);
static char s_ntp_server[] = "clock.test";
static const char *name;
static ip_addr_t address, answers[2];
static unsigned now_ms, reply_at, due, sent_at, switches, warnings;
static callback_t pending;
static void *context;
static bool running, queue_full, pending_dns;
static bool s_sntp_lock;

static int try_lock(bool *lock)
{
    assert(lock == &s_sntp_lock);
    if (*lock) return 1;
    *lock = true;
    return 0;
}

static void sys_timeout(unsigned delay, callback_t fn, void *arg)
{
    assert(!pending);
    pending = fn;
    context = arg;
    due = now_ms + delay;
}

static void advance(unsigned ms)
{
    const unsigned end = now_ms + ms;
    while (pending && due <= end) {
        now_ms = due;
        callback_t fn = pending;
        pending = NULL;
        fn(context);
    }
    now_ms = end;
}

static int tcpip_try_callback(callback_t fn, void *arg)
{
    if (queue_full) return -1;
    fn(arg);
    return 0;
}

static int lookup(const char *server, ip_addr_t *result, unsigned count)
{
    assert(server == s_ntp_server && count == 2);
    if (pending_dns) return -1;
    memcpy(result, answers, sizeof(answers));
    return 0;
}

static void change_server(const ip_addr_t *addr)
{
    assert(s_sntp_lock && !running && *addr && *addr != address && *addr == answers[1]);
    name = NULL;
    address = *addr;
    ++switches;
}

#define ERR_OK 0
#define pthread_mutex_t bool
#define pthread_mutex_trylock(lock) try_lock(lock)
#define pthread_mutex_unlock(lock) (*(lock) = false)
#define sys_now() now_ms
#define sntp_enabled() running
#define sntp_getservername(i) name
#define sntp_getserver(i) (&address)
#define sntp_getreachability(i) (now_ms >= reply_at)
#define sntp_stop() (assert(s_sntp_lock), running = false)
#define sntp_setserver(i, addr) change_server(addr)
#define sntp_init() (assert(s_sntp_lock && !name), running = true, sent_at = now_ms + CONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY - 1)
#define sntp_setservername(i, n) (name = (n))
#define ip_addr_isany(p) (!*(p))
#define ip_addr_isany_val(v) (!(v))
#define ip_addr_eq(a, b) (*(a) == *(b))
#define dns_gethostbyname_addrtype_n(n, out, count, ...) lookup(n, out, count)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) (++warnings)
#define pdMS_TO_TICKS(ms) (ms)
#define vTaskDelay(ms) advance(ms)
#define time(ptr) (*(ptr) = (time_t)now_ms)
#define localtime_r(now, info) ((info)->tm_year = *(now) >= reply_at ? 126 : 70)
#include "net/panel86_sntp.c"
#include "firmware.inc"

static void primary(unsigned response)
{
    assert(!pending && !s_sntp_lock);
    now_ms = switches = warnings = sent_at = 0;
    reply_at = response;
    name = s_ntp_server;
    address = answers[0] = 1;
    answers[1] = 2;
    running = true;
    queue_full = pending_dns = false;
}

int main(void)
{
    /* A primary reply before either check must keep the original socket. */
    for (unsigned when = 500; when < 5000; when += 500) {
        primary(when);
        assert(time_sync_wait_for_sync(8000) && now_ms == when);
        advance(8000);
        assert(!switches && !warnings);
    }
    primary(6199);
    assert(time_sync_wait_for_sync(8000) && now_ms == 6500);
    assert(switches == 1 && address == 2 && sent_at == 5999 && name == s_ntp_server);
    primary(36000);
    assert(!time_sync_wait_for_sync(8000) && now_ms == 8000 && warnings == 1);
    assert(running && switches == 1 && name == s_ntp_server);
    advance(28000);
    assert(time_sync_wait_for_sync(8000) && switches == 1);

    for (unsigned scenario = 0; scenario < 6; ++scenario) {
        primary(31000);
        switch (scenario) {
        case 0: address = 0; break;    /* DNS failed or still resolving */
        case 1: answers[1] = 0; break; /* single address or literal IP */
        case 2: answers[1] = 1; break;
        case 3: answers[0] = 3; break;
        case 4: pending_dns = true; break;
        case 5: queue_full = true; break;
        }
        assert(!time_sync_wait_for_sync(8000) && now_ms == 8000 && warnings == 1);
        assert(!switches && running && name == s_ntp_server);
    }
    primary(31000);
    panel86_sntp_schedule_boot_check(s_ntp_server, &s_sntp_lock);
    advance(4999);
    s_sntp_lock = true; /* A route refresh may be waiting for this TCP/IP thread. */
    advance(1);
    assert(s_sntp_lock && running && !switches && address == 1);
    s_sntp_lock = false;
    advance(3000);
    assert(!switches && name == s_ntp_server);
    primary(31000);
    panel86_sntp_schedule_boot_check(s_ntp_server, &s_sntp_lock);
    advance(2200);
    panel86_sntp_cancel_boot_check(); /* Active route or DNS changed. */
    advance(5800);
    assert(!switches);
    primary(31000);
    panel86_sntp_schedule_boot_check(s_ntp_server, &s_sntp_lock);
    due += 1100; /* A busy TCP/IP thread must not extend the attempt window. */
    advance(8000);
    assert(!switches);
    primary(31000);
    panel86_sntp_schedule_boot_check(s_ntp_server, &s_sntp_lock);
    advance(5999);
    assert(switches == 1 && !name);
    name = "new.test";
    advance(1);
    assert(!strcmp(name, "new.test"));
}
