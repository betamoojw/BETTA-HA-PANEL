/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 */
/** @file
 * @brief HTTP server lifecycle and embedded editor asset delivery.
 */
#include "api/http_server.h"
#include "api/api_remote_display.h"
#include "api/http_guard.h"
#include "api/http_socket_budget.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"

#include "api/api_routes.h"
#include "app_config.h"
#include "net/network_service.h"
#include "net/setup_portal_protocol.h"
#include "net/wifi_mgr.h"
#include "util/log_tags.h"
#include "webui_assets.h"

#if CONFIG_APP_PANEL_S3_WS4
#  include "esp_heap_caps.h"
#  include "esp_timer.h"
#  include "freertos/FreeRTOS.h"
#  include "freertos/queue.h"
#  include "freertos/task.h"
#  include <stdatomic.h>
#endif

static httpd_handle_t s_server = NULL;

/** @brief Send the embedded gzip bytes verbatim, including the binary trailer.
 *
 * Fingerprinted bundles can be cached; entry HTML must be fetched again so
 * an updated firmware can point the browser at its new bundle URLs.
 */
static esp_err_t send_embedded(httpd_req_t *req, const uint8_t *start, const uint8_t *end, const char *content_type, bool cache_assets)
{
    httpd_resp_set_type(req, content_type);
    if (strcmp(content_type, "text/html") == 0)
    {
        /* The editor loads only its own scripts (no inline script, no eval); styles are set inline by the code;
         * the only outside request is the GitHub API lookup of the latest release. The layout preview's
         * Poppins font is a data: URI inside the stylesheet (font-src data:), not a fourth request. */
        httpd_resp_set_hdr(
            req, "Content-Security-Policy",
            "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; font-src 'self' data:; "
            "connect-src 'self' https://api.github.com; object-src 'none'; base-uri 'none'; form-action 'self'; "
            "frame-ancestors 'none'");
    }
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "Vary", "Accept-Encoding");
    /* Fingerprinted JS/CSS URLs change with their contents. The entry HTML must
     * always be fetched again so an OTA update points at the new asset URLs. */
    httpd_resp_set_hdr(req, "Cache-Control", cache_assets ? "private, max-age=31536000, immutable" : "no-store");
    return httpd_resp_send(req, (const char *) start, (ssize_t) (end - start));
}

static esp_err_t send_asset(httpd_req_t *req)
{
    const webui_asset_t *asset = (const webui_asset_t *) req->user_ctx;
    bool cache = strcmp(asset->content_type, "text/html") != 0;
#if CONFIG_APP_PANEL_86_ETH_2RO
    /* The optional hardware controls module has a stable URL across upgrades. */
    if (strcmp(asset->uri, "/board/panel86.js") == 0)
    {
        cache = false;
    }
#endif
    return send_embedded(req, asset->start, asset->end, asset->content_type, cache);
}

#if CONFIG_APP_PANEL_S3_WS4
/* One slow script transfer can outlast the HTTP watchdog probe. Keep one sender
 * with room for two cold clients fetching a stylesheet and script each.
 * Only HTTPD enqueues. The sender never accesses session credentials or writes flash. */
#  define ASSET_LIMIT 4
static QueueHandle_t s_assets;
static atomic_uint s_asset_pending;
static atomic_bool s_asset_stopping;

static void asset_sender(void *arg)
{
    QueueHandle_t queue = arg;
    httpd_req_t *req;
    for (;;)
    {
        if (xQueueReceive(queue, &req, portMAX_DELAY) != pdTRUE)
        {
            continue;
        }
        const webui_asset_t *asset = req->user_ctx;
        int64_t started = esp_timer_get_time();
        esp_err_t err = atomic_load(&s_asset_stopping) ? ESP_ERR_INVALID_STATE : send_asset(req);
        if (err != ESP_OK)
        {
            ESP_LOGW(TAG_HTTP, "Editor send failed for %s (%u bytes, %u ms): %s", asset->uri, (unsigned) (asset->end - asset->start),
                     (unsigned) ((esp_timer_get_time() - started) / 1000), esp_err_to_name(err));
            /* An incomplete Content-Length response must not be reused. HTTPD
             * owns close(), and may reuse the descriptor as soon as we complete. */
            shutdown(httpd_req_to_sockfd(req), SHUT_RDWR);
        }
        ESP_ERROR_CHECK_WITHOUT_ABORT(httpd_req_async_handler_complete(req));
        atomic_fetch_sub(&s_asset_pending, 1);
    }
}

static bool asset_sender_ready(void)
{
    if (s_assets)
    {
        return true;
    }
    QueueHandle_t queue = xQueueCreate(ASSET_LIMIT, sizeof(httpd_req_t *));
    if (!queue)
    {
        return false;
    }
    if (xTaskCreateWithCaps(asset_sender, "web_assets", 5120, queue, 2, NULL, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS)
    {
        vQueueDelete(queue);
        return false;
    }
    s_assets = queue;
    return true;
}

static esp_err_t queue_asset(httpd_req_t *req)
{
    httpd_req_t *copy;
    if (atomic_fetch_add(&s_asset_pending, 1) < ASSET_LIMIT && !atomic_load(&s_asset_stopping) && asset_sender_ready() &&
        httpd_req_async_handler_begin(req, &copy) == ESP_OK)
    {
        /* The pending count reserves a slot before IDF transfers socket ownership. */
        if (xQueueSend(s_assets, &copy, 0) == pdTRUE)
        {
            return ESP_OK;
        }
        ESP_ERROR_CHECK_WITHOUT_ABORT(httpd_req_async_handler_complete(copy));
    }
    atomic_fetch_sub(&s_asset_pending, 1);
    httpd_resp_set_status(req, "503 Service Unavailable");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "Retry-After", "1");
    return httpd_resp_sendstr(req, "Editor busy");
}
#endif

/* The guard has already checked access and set the security headers. */
static esp_err_t asset_get_handler_impl(httpd_req_t *req)
{
    const webui_asset_t *asset = req->user_ctx;
    if (!asset || asset->end <= asset->start)
    {
        return httpd_resp_send_404(req);
    }
#if CONFIG_APP_PANEL_S3_WS4
    /* Async begin transfers ownership of any unread request body as well. */
    if (req->content_len != 0)
    {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Editor GET does not accept a body");
        return ESP_FAIL;
    }
    if (asset->end - asset->start > CONFIG_LWIP_TCP_SND_BUF_DEFAULT)
    {
        return queue_asset(req);
    }
#endif
    return send_asset(req);
}

static esp_err_t favicon_get_handler_impl(httpd_req_t *req)
{
    httpd_resp_set_type(req, "image/x-icon");
    httpd_resp_set_hdr(req, "Cache-Control", "public, max-age=86400");
    httpd_resp_set_status(req, "204 No Content");
    return httpd_resp_send(req, NULL, 0);
}

static esp_err_t guarded_asset_get_handler(httpd_req_t *req)
{
    return http_guard_handle(req, asset_get_handler_impl);
}

static esp_err_t guarded_favicon_get_handler(httpd_req_t *req)
{
    return http_guard_handle(req, favicon_get_handler_impl);
}

static bool is_setup_ap_request(httpd_req_t *req, char ap_ip[INET_ADDRSTRLEN])
{
    if (!network_service_provisioning_required() || wifi_mgr_get_ap_ip(ap_ip, INET_ADDRSTRLEN) != ESP_OK)
    {
        return false;
    }

    /* The HTTP listener is shared with STA. Match the destination address, never the Host header. */
    struct sockaddr_storage local = {0};
    socklen_t len = sizeof(local);
    if (getsockname(httpd_req_to_sockfd(req), (struct sockaddr *) &local, &len) != 0)
    {
        return false;
    }
    struct in_addr ap_addr;
    if (inet_pton(AF_INET, ap_ip, &ap_addr) != 1)
    {
        return false;
    }
    if (local.ss_family == AF_INET)
    {
        return ((const struct sockaddr_in *) &local)->sin_addr.s_addr == ap_addr.s_addr;
    }
#if CONFIG_LWIP_IPV6
    if (local.ss_family == AF_INET6)
    {
        const struct in6_addr *addr = &((const struct sockaddr_in6 *) &local)->sin6_addr;
        return IN6_IS_ADDR_V4MAPPED(addr) && memcmp(&addr->s6_addr[12], &ap_addr, sizeof(ap_addr)) == 0;
    }
#endif
    return false;
}

static esp_err_t captive_probe_or_404(httpd_req_t *req, httpd_err_code_t error)
{
    char ap_ip[INET_ADDRSTRLEN];
    if (req->method != HTTP_GET || !setup_portal_is_probe(req->uri) || !is_setup_ap_request(req, ap_ip))
    {
        httpd_resp_send_err(req, error, NULL);
        return ESP_FAIL; /* Preserve the default 404 handler's connection close. */
    }

    char url[sizeof("http://255.255.255.255:65535/")];
    if (APP_HTTP_PORT == 80)
    {
        snprintf(url, sizeof(url), "http://%s/", ap_ip);
    }
    else
    {
        snprintf(url, sizeof(url), "http://%s:%u/", ap_ip, (unsigned) APP_HTTP_PORT);
    }
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", url);
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_type(req, "text/plain");
    /* iOS captive detection expects a response body along with the redirect. */
    return httpd_resp_sendstr(req, "Open BETTA Wi-Fi setup");
}

esp_err_t http_server_start(void)
{
    if (s_server != NULL)
    {
        return ESP_OK;
    }
    ESP_RETURN_ON_ERROR(http_guard_init(), TAG_HTTP, "init http guard");

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = APP_HTTP_PORT;
    cfg.stack_size = APP_HTTP_TASK_STACK;
    int http_task_prio = APP_UI_TASK_PRIO + 1;
    if (http_task_prio >= APP_HA_TASK_PRIO)
    {
        http_task_prio = APP_HA_TASK_PRIO - 1;
    }
    if (http_task_prio < 1)
    {
        http_task_prio = 1;
    }
    cfg.task_priority = http_task_prio;
    cfg.max_uri_handlers = 92;
#if CONFIG_APP_FEATURE_VOICE_ASSISTANT
    cfg.max_uri_handlers += 1; /* Transcript font removal. */
#endif
#if CONFIG_APP_PANEL_86_ETH_2RO
    cfg.max_uri_handlers += 4; /* Controls module, status, relay output and RS485. */
#endif
    cfg.max_open_sockets = http_socket_client_budget(CONFIG_LWIP_MAX_SOCKETS);
    if (cfg.max_open_sockets < 4)
        return ESP_ERR_INVALID_STATE;
    cfg.lru_purge_enable = true;
    cfg.recv_wait_timeout = 10;
    cfg.send_wait_timeout = 10;
    cfg.backlog_conn = 8;
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    cfg.core_id = 1;
#endif

    esp_err_t err = httpd_start(&s_server, &cfg);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG_HTTP, "Failed to start HTTP server");
        return err;
    }

    httpd_uri_t favicon_uri = {
        .uri = "/favicon.ico",
        .method = HTTP_GET,
        .handler = guarded_favicon_get_handler,
        .user_ctx = NULL,
    };

    for (size_t i = 0; i < webui_asset_count; i++)
    {
        httpd_uri_t asset_uri = {
            .uri = webui_assets[i].uri,
            .method = HTTP_GET,
            .handler = guarded_asset_get_handler,
            .user_ctx = (void *) &webui_assets[i],
        };
        ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_server, &asset_uri), TAG_HTTP, "register editor file");
        if (strcmp(webui_assets[i].uri, "/index.html") == 0)
        {
            asset_uri.uri = "/"; /* the editor is also served at the root */
            ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_server, &asset_uri), TAG_HTTP, "register /");
        }
    }
    ESP_RETURN_ON_ERROR(httpd_register_uri_handler(s_server, &favicon_uri), TAG_HTTP, "register /favicon.ico");
    ESP_RETURN_ON_ERROR(api_routes_register(s_server), TAG_HTTP, "register api routes");
    ESP_RETURN_ON_ERROR(httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, captive_probe_or_404), TAG_HTTP,
                        "register setup probe handler");

    ESP_RETURN_ON_ERROR(api_remote_display_register(s_server), TAG_HTTP, "register live display");

    ESP_LOGI(TAG_HTTP, "HTTP server listening on port %d (clients=%u, global sockets=%d)", APP_HTTP_PORT, (unsigned) cfg.max_open_sockets,
             CONFIG_LWIP_MAX_SOCKETS);
    return ESP_OK;
}

void http_server_stop(void)
{
    if (s_server == NULL)
    {
        return;
    }
#if CONFIG_APP_PANEL_S3_WS4
    /* Async completion needs the HTTPD control socket. Keep HTTPD alive while
     * draining, and reuse the idle sender across server restarts. */
    atomic_store(&s_asset_stopping, true);
    const int64_t deadline = esp_timer_get_time() + 12000000;
    while (atomic_load(&s_asset_pending))
    {
        if (esp_timer_get_time() >= deadline)
        {
            ESP_LOGE(TAG_HTTP, "Timed out draining editor transfers, keeping HTTP server running");
            atomic_store(&s_asset_stopping, false);
            return;
        }
        vTaskDelay(1);
    }
    esp_err_t err = httpd_stop(s_server);
    atomic_store(&s_asset_stopping, false);
    if (err != ESP_OK)
    {
        ESP_LOGE(TAG_HTTP, "HTTP stop failed: %s", esp_err_to_name(err));
        return;
    }
#else
    httpd_stop(s_server);
#endif
    s_server = NULL;
}

httpd_handle_t http_server_get_handle(void)
{
    return s_server;
}
