/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once
#include <stdbool.h>
#include <sys/types.h>
#include "esp_err.h"

typedef void *httpd_handle_t;

typedef struct
{
    void *user_ctx;
    const char *uri;
    int method;
    int fd, content_len, status;
    const char *type, *cache;
    bool guarded, gzip, vary, csp, retry, owned, setup_location;
} httpd_req_t;

typedef struct
{
    const char *uri;
    int method;
    esp_err_t (*handler)(httpd_req_t *);
    void *user_ctx;
} httpd_uri_t;

typedef struct
{
    int server_port, stack_size, task_priority, max_uri_handlers, max_open_sockets;
    int lru_purge_enable, recv_wait_timeout, send_wait_timeout, backlog_conn, core_id;
} httpd_config_t;

#define HTTPD_DEFAULT_CONFIG() ((httpd_config_t) {0})
#define HTTP_GET               1
#define HTTPD_400_BAD_REQUEST  400
#define HTTPD_404_NOT_FOUND    404
typedef int httpd_err_code_t;
typedef esp_err_t (*httpd_err_handler_func_t)(httpd_req_t *, httpd_err_code_t);
esp_err_t httpd_register_err_handler(httpd_handle_t, httpd_err_code_t, httpd_err_handler_func_t);
esp_err_t httpd_start(httpd_handle_t *, const httpd_config_t *);
esp_err_t httpd_stop(httpd_handle_t);
esp_err_t httpd_register_uri_handler(httpd_handle_t, const httpd_uri_t *);
esp_err_t httpd_req_async_handler_begin(httpd_req_t *, httpd_req_t **);
esp_err_t httpd_req_async_handler_complete(httpd_req_t *);
int httpd_req_to_sockfd(httpd_req_t *);
esp_err_t httpd_resp_set_type(httpd_req_t *, const char *);
esp_err_t httpd_resp_set_status(httpd_req_t *, const char *);
esp_err_t httpd_resp_set_hdr(httpd_req_t *, const char *, const char *);
esp_err_t httpd_resp_send(httpd_req_t *, const char *, ssize_t);
esp_err_t httpd_resp_sendstr(httpd_req_t *, const char *);
esp_err_t httpd_resp_send_err(httpd_req_t *, int, const char *);
esp_err_t httpd_resp_send_404(httpd_req_t *);
