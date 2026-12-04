/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 BetaMoojw
 */
/** @file
 * @brief Guarded storage, installation and removal of the assistant transcript font.
 */
#include "api/http_guard.h"
#include "drivers/display_init.h"
#include "esp_heap_caps.h"
#include "esp_littlefs.h"
#include "esp_timer.h"
#include "ui/fonts/cjk_reply_resource.h"
#include "ui/text_font.h"
#include "util/flash_gate.h"
#include "xiaozhi.h"
#include "xiaozhi_font_store.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static esp_err_t status(httpd_req_t *r)
{
    xiaozhi_font_files_t files;
    if (!xiaozhi_font_inspect(&files))
    {
        return httpd_resp_send_500(r);
    }
    char json[320], remaining[16] = "null";
    size_t total = 0, used = 0;
    if (esp_littlefs_info("storage", &total, &used) == ESP_OK && total >= used)
    {
        snprintf(remaining, sizeof(remaining), "%u", (unsigned) (total - used));
    }
    snprintf(json, sizeof(json),
             "{\"ready\":%s,\"bytes\":%u,\"sha256\":\"%s\",\"received\":%u,\"free_bytes\":%s,"
             "\"can_remove\":true,\"present\":%s,\"stored_bytes\":%u,\"partial\":%s,\"pending_bytes\":%u}",
             xiaozhi_font_available() ? "true" : "false", CJK_REPLY_BYTES, CJK_REPLY_SHA256, (unsigned) xiaozhi_font_received(), remaining,
             files.present ? "true" : "false", (unsigned) files.stored_bytes, files.partial ? "true" : "false",
             (unsigned) files.pending_bytes);
    httpd_resp_set_type(r, "application/json");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    return httpd_resp_sendstr(r, json);
}

/** @brief Receive one bounded font chunk into PSRAM before acquiring the flash gate.
 *
 * The initial chunk checks the free-space reserve. The store verifies the complete font before publication.
 */
static esp_err_t upload(httpd_req_t *r)
{
    char value[24];
    if (r->content_len < 1 || r->content_len > 32768 || httpd_req_get_hdr_value_str(r, "X-Font-Offset", value, sizeof(value)) != ESP_OK ||
        !value[0] || strspn(value, "0123456789") != strlen(value))
    {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Invalid font chunk");
    }
    char *end;
    unsigned long offset = strtoul(value, &end, 10);
    if (*end || offset > CJK_REPLY_BYTES || (size_t) r->content_len > CJK_REPLY_BYTES - offset)
    {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Invalid font offset");
    }
    if (xiaozhi_font_available())
    {
        httpd_resp_set_status(r, "409 Conflict");
        return httpd_resp_sendstr(r, "Resource already installed");
    }
    if (!offset)
    {
        xiaozhi_font_files_t files;
        if (!xiaozhi_font_inspect(&files))
        {
            return httpd_resp_send_500(r);
        }
        if (files.present)
        {
            httpd_resp_set_status(r, "409 Conflict");
            return httpd_resp_sendstr(r, "Remove the unverified font before installing");
        }
        size_t total, used;
        if (esp_littlefs_info("storage", &total, &used) != ESP_OK || total < used ||
            total - used + xiaozhi_font_pending_bytes() < CJK_REPLY_BYTES + 1048576U)
        {
            httpd_resp_set_status(r, "507 Insufficient Storage");
            return httpd_resp_sendstr(r, "Keep at least 1 MiB free after the font installation");
        }
    }
    unsigned char *buf = heap_caps_malloc(r->content_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf)
    {
        return httpd_resp_send_500(r);
    }
    int done = 0;
    int64_t deadline = esp_timer_get_time() + 10000000;
    while (done < r->content_len)
    {
        if (esp_timer_get_time() >= deadline)
        {
            free(buf);
            return httpd_resp_send_err(r, HTTPD_408_REQ_TIMEOUT, "Font chunk deadline");
        }
        int n = httpd_req_recv(r, (char *) buf + done, r->content_len - done);
        if (n <= 0)
        {
            free(buf);
            return httpd_resp_send_err(r, HTTPD_408_REQ_TIMEOUT, "Font chunk interrupted");
        }
        done += n;
    }
    if (!flash_gate_enter(2000))
    {
        free(buf);
        httpd_resp_set_status(r, "503 Service Unavailable");
        return httpd_resp_sendstr(r, "Storage busy");
    }
    bool ok = xiaozhi_font_append(offset, buf, done);
    flash_gate_leave();
    free(buf);
    if (!ok)
    {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Font offset, write or checksum failed");
    }
    return status(r);
}

/** @brief Remove only the pinned resource after closing LVGL's file-backed faces. */
static esp_err_t uninstall(httpd_req_t *r)
{
    char sha[65], expected[16];
    if (r->content_len || httpd_req_get_hdr_value_str(r, "X-Font-SHA256", sha, sizeof(sha)) != ESP_OK || strcmp(sha, CJK_REPLY_SHA256) ||
        httpd_req_get_hdr_value_str(r, "X-Font-State", expected, sizeof(expected)) != ESP_OK)
    {
        return httpd_resp_send_err(r, HTTPD_400_BAD_REQUEST, "Font identity and state required");
    }
    xiaozhi_font_files_t files;
    if (!xiaozhi_font_inspect(&files))
    {
        return httpd_resp_send_500(r);
    }
    const char *current = xiaozhi_font_available() ? "installed" : files.present ? "invalid" : files.partial ? "partial" : "absent";
    if (strcmp(expected, current))
    {
        httpd_resp_set_status(r, "409 Conflict");
        return httpd_resp_sendstr(r, "Font state changed");
    }
    if (!flash_gate_enter(2000))
    {
        httpd_resp_set_status(r, "503 Service Unavailable");
        return httpd_resp_sendstr(r, "Storage busy");
    }
    if (!display_lock(100))
    {
        flash_gate_leave();
        httpd_resp_set_status(r, "503 Service Unavailable");
        return httpd_resp_sendstr(r, "Display busy");
    }
    bool was_ready = xiaozhi_font_deactivate();
    ui_font_reply_detach();
    display_unlock();
    /* The HTTP task is the only writer. No UI reader can reopen the file
     * while unavailable. Keep unlink and filesystem accounting outside LVGL. */
    bool ok = xiaozhi_font_remove(was_ready);
    flash_gate_leave();
    return ok ? status(r) : httpd_resp_send_500(r);
}

static esp_err_t guarded_status(httpd_req_t *r)
{
    return http_guard_handle(r, status);
}

static esp_err_t guarded_upload(httpd_req_t *r)
{
    return http_guard_handle(r, upload);
}

static esp_err_t guarded_uninstall(httpd_req_t *r)
{
    return http_guard_handle(r, uninstall);
}

esp_err_t xiaozhi_font_api_register(httpd_handle_t server)
{
    httpd_uri_t get = {.uri = "/api/xiaozhi/font", .method = HTTP_GET, .handler = guarded_status};
    httpd_uri_t put = {.uri = "/api/xiaozhi/font", .method = HTTP_PUT, .handler = guarded_upload};
    httpd_uri_t del = {.uri = "/api/xiaozhi/font", .method = HTTP_DELETE, .handler = guarded_uninstall};
    esp_err_t err = httpd_register_uri_handler(server, &get);
    if (err == ESP_OK)
    {
        err = httpd_register_uri_handler(server, &put);
    }
    return err == ESP_OK ? httpd_register_uri_handler(server, &del) : err;
}
