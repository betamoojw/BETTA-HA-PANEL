/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Drive the production HTTPD handlers with a paused asset sender. No board or radio needed. */
#include <assert.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_http_server.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/queue.h"
#include "esp_heap_caps.h"
#include "lwip/sockets.h"

#define CONFIG_LWIP_MAX_SOCKETS             32
#define CONFIG_LWIP_TCP_SND_BUF_DEFAULT     8192
#define ESP_ERROR_CHECK_WITHOUT_ABORT(expr) ((void) (expr))
#undef ESP_LOGW
#define ESP_LOGW(tag, ...) ((void) snprintf(warning, sizeof(warning), __VA_ARGS__))
static char warning[160];
#define SHUT_RDWR 2
int shutdown(int fd, int how);
void vQueueDelete(QueueHandle_t);
BaseType_t xTaskCreateWithCaps(void (*fn)(void *), const char *, unsigned, void *, unsigned, void *, unsigned);

/* The HTTP server shares its 404 handler between the station and setup AP. */
#define INET_ADDRSTRLEN 16
enum { STA_FD = 20, AP_FD = 21 };
static bool provisioning;
static httpd_err_handler_func_t not_found;

bool network_service_provisioning_required(void)
{
    return provisioning;
}

esp_err_t wifi_mgr_get_ap_ip(char *out, size_t len)
{
    snprintf(out, len, "192.168.4.1");
    return ESP_OK;
}

static int inet_pton(int family, const char *ip, void *out)
{
    assert(family == AF_INET && !strcmp(ip, "192.168.4.1"));
    ((struct in_addr *) out)->s_addr = AP_FD;
    return 1;
}

static int getsockname(int fd, struct sockaddr *addr, socklen_t *len)
{
    assert((fd == STA_FD || fd == AP_FD) && *len >= sizeof(struct sockaddr_in));
    struct sockaddr_in local = {.sin_family = AF_INET, .sin_addr.s_addr = fd};
    memcpy(addr, &local, sizeof(local));
    *len = sizeof(local);
    return 0;
}

#include "api/http_server.c"

static uint8_t script[548442], html[28744], css[49309], icon[32];
const webui_asset_t webui_assets[] = {
    {"/js/app.test.js", "application/javascript", script, script + sizeof(script)},
    {"/index.html", "text/html", html, html + sizeof(html)},
    {"/styles.test.css", "text/css", css, css + sizeof(css)},
    {"/img/tiny", "image/png", icon, icon + sizeof(icon)},
};
const size_t webui_asset_count = sizeof(webui_assets) / sizeof(webui_assets[0]);
static int started, completed, sent, probes, closed, deleted, workers, routes;
static int64_t now_us;
static httpd_req_t *jobs[4], *current;
static unsigned queued;
static void (*worker)(void *);
static jmp_buf idle;
static bool denied, no_queue, no_task, no_memory, fail_enqueue, fail_send, fail_notify;
static bool stalled, fail_stop;

static void drain(void)
{
    if (!setjmp(idle))
    {
        worker(jobs);
    }
}

int64_t esp_timer_get_time(void)
{
    return now_us;
}

void vTaskDelay(unsigned ms)
{
    now_us += ms * 1000;
    if (!stalled)
    {
        drain();
    }
}

QueueHandle_t xQueueCreate(unsigned n, unsigned size)
{
    assert(n == 4 && size == sizeof(httpd_req_t *));
    return no_queue ? NULL : jobs;
}

void vQueueDelete(QueueHandle_t q)
{
    assert(q == jobs && !queued);
    ++deleted;
}

BaseType_t xTaskCreateWithCaps(void (*fn)(void *), const char *name, unsigned stack, void *arg, unsigned priority, void *out, unsigned caps)
{
    (void) name;
    (void) priority;
    (void) out;
    assert(stack == 5120 && caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) && arg == jobs);
    if (no_task)
    {
        return pdFALSE;
    }
    ++workers;
    worker = fn;
    return pdPASS;
}

BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait)
{
    assert(q == jobs && queued < 4 && !wait);
    if (fail_enqueue)
    {
        return pdFALSE;
    }
    jobs[queued++] = *(httpd_req_t *const *) item;
    return pdTRUE;
}

BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait)
{
    assert(q == jobs && wait == portMAX_DELAY);
    if (!queued)
    {
        longjmp(idle, 1);
    }
    *(httpd_req_t **) item = jobs[0];
    memmove(jobs, jobs + 1, --queued * sizeof(jobs[0]));
    return pdTRUE;
}

esp_err_t httpd_req_async_handler_begin(httpd_req_t *r, httpd_req_t **copy)
{
    assert(r->guarded && !r->owned && !r->content_len);
    if (no_memory)
    {
        return ESP_ERR_NO_MEM;
    }
    *copy = malloc(sizeof(*r));
    assert(*copy);
    **copy = *r;
    (*copy)->owned = true;
    ++started;
    return ESP_OK;
}

esp_err_t httpd_req_async_handler_complete(httpd_req_t *r)
{
    assert(r->owned && (!current || r == current));
    ++completed;
    current = NULL;
    free(r);
    return fail_notify ? ESP_FAIL : ESP_OK;
}

int httpd_req_to_sockfd(httpd_req_t *r)
{
    if (r->fd == STA_FD || r->fd == AP_FD)
    {
        return r->fd;
    }
    assert(r->owned);
    current = r;
    return r->fd;
}

int shutdown(int fd, int how)
{
    assert(current && current->fd == fd && how == SHUT_RDWR);
    ++closed;
    return 0;
}

esp_err_t http_guard_init(void)
{
    return ESP_OK;
}

esp_err_t http_guard_handle(httpd_req_t *r, http_guard_handler_t next)
{
    if (denied)
    {
        return ESP_FAIL;
    }
    r->guarded = true;
    return next(r);
}

esp_err_t httpd_resp_set_type(httpd_req_t *r, const char *s)
{
    r->type = s;
    return ESP_OK;
}

esp_err_t httpd_resp_set_status(httpd_req_t *r, const char *s)
{
    r->status = atoi(s);
    return ESP_OK;
}

esp_err_t httpd_resp_set_hdr(httpd_req_t *r, const char *k, const char *v)
{
    if (!strcmp(k, "Cache-Control"))
    {
        r->cache = v;
    }
    if (!strcmp(k, "Content-Encoding"))
    {
        r->gzip = !strcmp(v, "gzip");
    }
    if (!strcmp(k, "Vary"))
    {
        r->vary = !strcmp(v, "Accept-Encoding");
    }
    if (!strcmp(k, "Content-Security-Policy"))
    {
        r->csp = strstr(v, "frame-ancestors 'none'") != NULL;
    }
    if (!strcmp(k, "Retry-After"))
    {
        r->retry = !strcmp(v, "1");
    }
    if (!strcmp(k, "Location"))
    {
        r->setup_location = !strcmp(v, "http://192.168.4.1/");
    }
    return ESP_OK;
}

esp_err_t httpd_resp_send_err(httpd_req_t *r, int code, const char *s)
{
    (void) s;
    r->status = code;
    return ESP_OK;
}

esp_err_t httpd_resp_send_404(httpd_req_t *r)
{
    r->status = 404;
    return ESP_OK;
}

esp_err_t httpd_resp_sendstr(httpd_req_t *r, const char *s)
{
    if (r->status == 303)
    {
        assert(r->fd == AP_FD && r->setup_location && *s && !strcmp(r->cache, "no-store"));
        return ESP_OK;
    }
    assert(*s && r->status == 503 && r->retry && !strcmp(r->cache, "no-store"));
    return ESP_OK;
}

esp_err_t httpd_resp_send(httpd_req_t *r, const char *body, ssize_t n)
{
    assert(r->guarded);
    if (!body)
    {
        assert(!n && r->status == 204);
        ++probes;
        return ESP_OK;
    }
    const webui_asset_t *a = r->user_ctx;
    assert(body == (const char *) a->start && n == a->end - a->start && !strcmp(r->type, a->content_type));
    assert(r->gzip && r->vary);
    if (a->start == html)
    {
        assert(r->csp && !strcmp(r->cache, "no-store"));
    }
    else
    {
        assert(!r->csp && strstr(r->cache, "immutable"));
    }
    if (r->owned)
    {
        current = r;
    }
    if (a->start == script)
    {
        now_us += 8501000; /* COM29 duration, simulated clock */
    }
    ++sent;
    if (fail_send)
    {
        fail_send = false;
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t httpd_start(httpd_handle_t *h, const httpd_config_t *cfg)
{
    assert(cfg->stack_size == 14336 && cfg->send_wait_timeout == 10);
    *h = jobs;
    return ESP_OK;
}

esp_err_t httpd_stop(httpd_handle_t h)
{
    assert(h == jobs && started == completed);
    return fail_stop ? ESP_FAIL : ESP_OK;
}

esp_err_t httpd_register_uri_handler(httpd_handle_t h, const httpd_uri_t *u)
{
    assert(h == jobs && u->handler);
    ++routes;
    return ESP_OK;
}

esp_err_t httpd_register_err_handler(httpd_handle_t h, httpd_err_code_t code, httpd_err_handler_func_t handler)
{
    assert(h == jobs && code == HTTPD_404_NOT_FOUND && handler);
    not_found = handler;
    return ESP_OK;
}

esp_err_t api_routes_register(httpd_handle_t h)
{
    assert(h == jobs);
    return ESP_OK;
}

esp_err_t api_remote_display_register(httpd_handle_t h)
{
    assert(h == jobs);
    return ESP_OK;
}

static int fetch(int i)
{
    httpd_req_t r = {.fd = i + 3, .user_ctx = (void *) &webui_assets[i], .status = 200};
    assert(guarded_asset_get_handler(&r) == ESP_OK);
    return r.status;
}

static void check_probe(int fd, bool setup, int status)
{
    provisioning = setup;
    httpd_req_t request = {.method = HTTP_GET, .uri = "/generate_204", .fd = fd};
    assert(not_found(&request, HTTPD_404_NOT_FOUND) == (status == 303 ? ESP_OK : ESP_FAIL));
    assert(request.status == status && request.setup_location == (status == 303));
}

int main(void)
{
    assert(http_server_start() == ESP_OK && routes == 6 && not_found);
    check_probe(STA_FD, true, 404);
    check_probe(AP_FD, true, 303);
    check_probe(AP_FD, false, 404);
    httpd_req_t r = {.user_ctx = (void *) webui_assets};
    denied = true;
    assert(guarded_asset_get_handler(&r) == ESP_FAIL && !started && !sent);
    denied = false;
    assert(fetch(3) == 200 && sent == 1 && !started);
#if CONFIG_APP_PANEL_S3_WS4
    no_queue = true;
    assert(fetch(0) == 503);
    no_queue = false;
    no_task = true;
    assert(fetch(0) == 503 && deleted == 1);
    no_task = false;
    assert(!started && !s_asset_pending);
#endif
    assert(fetch(0) == 200);
    httpd_req_t probe = {0};
    assert(guarded_favicon_get_handler(&probe) == ESP_OK && probes == 1);
    printf("Probe dispatch after script submission: %lld ms (simulated)\n", (long long) (now_us / 1000));
#if CONFIG_APP_PANEL_S3_WS4
    assert(!now_us && queued == 1 && sent == 1);
    assert(fetch(2) == 200 && fetch(0) == 200 && fetch(2) == 200 && fetch(0) == 503);
    drain();
    assert(sent == 5 && started == 4 && completed == 4 && !closed && now_us == 17002000);
    r.content_len = 1;
    assert(guarded_asset_get_handler(&r) == ESP_FAIL && r.status == 400 && !queued);
    no_memory = true;
    assert(fetch(0) == 503);
    no_memory = false;
    fail_enqueue = true;
    assert(fetch(0) == 503 && started == completed);
    fail_enqueue = false;
    fail_notify = fail_send = true;
    assert(fetch(0) == 200);
    drain();
    assert(closed == 1 && strstr(warning, "/js/app.test.js") && started == completed);
    fail_notify = fail_send = false;
    assert(fetch(1) == 200);
    drain();
    assert(closed == 1 && sent == 7 && workers == 1);
    /* One client resets while the second window's stylesheet is already queued. */
    fail_send = true;
    assert(fetch(0) == 200 && fetch(2) == 200 && s_asset_pending == 2);
    assert(guarded_favicon_get_handler(&probe) == ESP_OK && probes == 2);
    drain();
    assert(closed == 2 && sent == 9 && started == completed && !s_asset_pending);
    stalled = true;
    assert(fetch(0) == 200);
    http_server_stop();
    assert(http_server_get_handle() && queued == 1 && !s_asset_stopping);
    stalled = false;
    drain();
    fail_stop = true;
    http_server_stop();
    assert(http_server_get_handle() && !s_asset_stopping);
    fail_stop = false;
    assert(fetch(0) == 200 && fetch(2) == 200);
    http_server_stop();
    assert(closed == 4 && started == completed && !queued && !s_asset_pending);
    assert(http_server_start() == ESP_OK && fetch(2) == 200);
    drain();
    assert(workers == 1 && started == completed && !s_asset_pending);
#else
    assert(now_us == 8501000 && !queued && !started && sent == 2);
    (void) warning;
#endif
    http_server_stop();
    puts("Embedded editor delivery passed");
    return 0;
}
