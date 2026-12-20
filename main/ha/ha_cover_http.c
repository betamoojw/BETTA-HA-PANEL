/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Fetch one bounded image using the camera proxy or HA HTTP context.
 */

#include "camera/camera_source_fetch.h"
#include "ha/ha_auth_state.h"
#include "ha/ha_client.h"
#include "ha/ha_request_epoch.h"
#include "ha_cover_internal.h"
#include "util/cover_guard.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"

#define TAG "ha_cover"

#define COVER_MAX_DOWNLOAD        1024 * 1024 /* 1 MiB upper bound per cover image */
#define COVER_HTTP_BUFFER_SIZE    1024
#define COVER_HTTP_TX_BUFFER_SIZE 1024
#define COVER_HTTP_READ_CHUNK     1024
#define COVER_SINK_INITIAL_CAP    (32U * 1024U)

typedef struct
{
    ha_client_http_ctx_t ctx;
    char full_url[640];
    char auth[600];
} cover_http_work_t;

static esp_err_t cover_sink_append(cover_http_sink_t *sink, const uint8_t *data, size_t len)
{
    if (sink == NULL || data == NULL || len == 0 || sink->truncated)
    {
        return ESP_OK;
    }

    size_t needed = sink->len + len;
    if (needed > COVER_MAX_DOWNLOAD)
    {
        sink->truncated = true;
        return ESP_ERR_INVALID_SIZE;
    }
    if (needed > sink->cap)
    {
        size_t new_cap = sink->cap ? sink->cap * 2 : COVER_SINK_INITIAL_CAP;
        while (new_cap < needed)
        {
            new_cap *= 2;
        }
        if (new_cap > COVER_MAX_DOWNLOAD)
        {
            new_cap = COVER_MAX_DOWNLOAD;
        }
        uint8_t *resized = heap_caps_realloc(sink->buf, new_cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (resized == NULL)
        {
            sink->truncated = true;
            return ESP_ERR_NO_MEM;
        }
        sink->buf = resized;
        sink->cap = new_cap;
    }
    memcpy(sink->buf + sink->len, data, len);
    sink->len += len;
    return ESP_OK;
}

const char *cover_url_kind(const char *url)
{
    if (url == NULL)
    {
        return "unknown";
    }
    if (strstr(url, "media_player_proxy") != NULL)
    {
        return "media";
    }
    if (strstr(url, "image_proxy") != NULL)
    {
        return "image";
    }
    if (strstr(url, "camera_proxy") != NULL)
    {
        return "camera";
    }
    return "cover";
}

static const char *cover_header_or_dash(esp_http_client_handle_t cli, const char *key)
{
    char *value = NULL;
    if (esp_http_client_get_header(cli, key, &value) == ESP_OK && value != NULL && value[0] != '\0')
    {
        return value;
    }
    return "-";
}

esp_err_t cover_download(const char *url, cover_http_sink_t *sink, uint32_t epoch)
{
    if (!strncmp(url, "betta-camera:", 13))
    {
        return camera_source_fetch(url + 13, &sink->buf, &sink->len);
    }
    cover_http_work_t *work = (cover_http_work_t *) cover_heap_calloc(1, sizeof(*work));
    if (work == NULL)
    {
        ESP_LOGW(TAG, "cover http work alloc failed");
        return ESP_ERR_NO_MEM;
    }

    esp_err_t ret = ESP_FAIL;
    uint8_t *read_buf = NULL;
    if (!ha_client_get_http_context(&work->ctx))
    {
        ESP_LOGW(TAG, "no HA http context yet");
        ret = ESP_ERR_INVALID_STATE;
        goto cleanup;
    }

    if (strncmp(url, "http://", 7) == 0 || strncmp(url, "https://", 8) == 0)
    {
        snprintf(work->full_url, sizeof(work->full_url), "%s", url);
    }
    else if (url[0] == '/')
    {
        snprintf(work->full_url, sizeof(work->full_url), "%s%s", work->ctx.base_url, url);
    }
    else
    {
        snprintf(work->full_url, sizeof(work->full_url), "%s/%s", work->ctx.base_url, url);
    }
    const char *url_kind = cover_url_kind(work->full_url);

    esp_http_client_config_t cfg = {
        .url = work->full_url,
        .method = HTTP_METHOD_GET,
        .timeout_ms = 15000,
        .buffer_size = COVER_HTTP_BUFFER_SIZE,
        .buffer_size_tx = COVER_HTTP_TX_BUFFER_SIZE,
        .keep_alive_enable = false,
#if CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
        .crt_bundle_attach = esp_crt_bundle_attach,
#endif
    };
    /* entity_picture may be an absolute URL on any server (Home Assistant exposes the media source's own URL when it
     * is publicly reachable). The access token, the Host override and the pinned TLS name belong to the Home
     * Assistant origin only; a foreign host gets a plain anonymous request. */
    const bool ha_origin = cover_url_on_origin(work->full_url, work->ctx.base_url);
    if (ha_origin && work->ctx.cert_common_name[0] != '\0')
    {
        cfg.common_name = work->ctx.cert_common_name;
    }
    const bool send_bearer = cover_prepare_image_auth(work->full_url, work->ctx.base_url) == COVER_HTTP_BEARER;
    if (send_bearer && work->ctx.bearer_token[0] == '\0')
    {
        ret = ESP_ERR_INVALID_STATE;
        goto cleanup;
    }
    /* A redirect would carry the Authorization header along to wherever it points. */
    cfg.disable_auto_redirect = send_bearer;

    esp_http_client_handle_t cli = esp_http_client_init(&cfg);
    if (cli == NULL)
    {
        ret = ESP_ERR_NO_MEM;
        goto cleanup;
    }

    if (ha_origin && work->ctx.host_header[0] != '\0')
    {
        esp_http_client_set_header(cli, "Host", work->ctx.host_header);
    }
    esp_http_client_set_header(cli, "Connection", "close");
    esp_http_client_set_header(cli, "Accept", "image/*");
    /* HA camera proxies use the panel credential, independent of rotating image URL tokens.
     * Other signed media URLs retain their own authentication. Foreign origins get no credential. */
    if (send_bearer)
    {
        snprintf(work->auth, sizeof(work->auth), "Bearer %s", work->ctx.bearer_token);
        esp_http_client_set_header(cli, "Authorization", work->auth);
    }

    if (!ha_request_current(epoch))
    {
        goto client_cleanup;
    }
    esp_err_t err = esp_http_client_open(cli, 0);
    if (err != ESP_OK)
    {
        ESP_LOGW(TAG, "http open failed: %s errno=%d free_internal=%u largest=%u", esp_err_to_name(err), esp_http_client_get_errno(cli),
                 (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
        ret = err;
        goto client_cleanup;
    }

    int64_t content_length = esp_http_client_fetch_headers(cli);
    int status = esp_http_client_get_status_code(cli);
    if (content_length < 0)
    {
        ESP_LOGW(TAG, "http fetch headers failed: %" PRId64, content_length);
        ret = ESP_ERR_HTTP_FETCH_HEADER;
        goto client_close;
    }
    if (ha_auth_state_report_image_fetch(status, send_bearer))
    {
        ESP_LOGE(TAG, "HA rejected the panel (HTTP %d, %s): image fetches stop until a manual reconnect or restart", status,
                 ha_auth_state_name());
    }
    if (status != 200)
    {
        ESP_LOGW(TAG, "http status=%d for cover fetch", status);
        ret = ESP_ERR_HTTP_BASE + status;
        goto client_close;
    }
    if (content_length > COVER_MAX_DOWNLOAD)
    {
        ESP_LOGW(TAG, "cover content-length too large: %" PRId64, content_length);
        ret = ESP_ERR_INVALID_SIZE;
        goto client_close;
    }

    ESP_LOGI(TAG,
             "Cover HTTP headers kind=%s status=%d len=%" PRId64 " type=%s transfer=%s encoding=%s conn=%s",
             url_kind,
             status,
             content_length,
             cover_header_or_dash(cli, "Content-Type"),
             cover_header_or_dash(cli, "Transfer-Encoding"),
             cover_header_or_dash(cli, "Content-Encoding"),
             cover_header_or_dash(cli, "Connection"));

    read_buf = (uint8_t *) heap_caps_malloc(COVER_HTTP_READ_CHUNK, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (read_buf == NULL)
    {
        read_buf = (uint8_t *) heap_caps_malloc(COVER_HTTP_READ_CHUNK, MALLOC_CAP_8BIT);
    }
    if (read_buf == NULL)
    {
        ESP_LOGW(TAG, "cover read buffer alloc failed (%u bytes)", (unsigned) COVER_HTTP_READ_CHUNK);
        ret = ESP_ERR_NO_MEM;
        goto client_close;
    }

    uint8_t zero_read_count = 0;
    const bool known_length = (content_length > 0);
    while (true)
    {
        if (!ha_request_current(epoch))
        {
            ret = ESP_ERR_INVALID_STATE;
            break;
        }
        int read_len = esp_http_client_read(cli, (char *) read_buf, COVER_HTTP_READ_CHUNK);
        if (read_len < 0)
        {
            int tls_code = 0;
            int tls_flags = 0;
            esp_err_t tls_err = esp_http_client_get_and_clear_last_tls_error(cli, &tls_code, &tls_flags);
            ESP_LOGW(TAG,
                     "http read failed: %d kind=%s status=%d got=%u/%" PRId64
                     " errno=%d tls_err=%s tls_code=0x%x tls_flags=0x%x complete=%d free_internal=%u largest=%u",
                     read_len,
                     url_kind,
                     status,
                     (unsigned) sink->len,
                     content_length,
                     esp_http_client_get_errno(cli),
                     esp_err_to_name(tls_err),
                     (unsigned) tls_code,
                     (unsigned) tls_flags,
                     esp_http_client_is_complete_data_received(cli) ? 1 : 0,
                     (unsigned) heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                     (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
            ret = (read_len == -ESP_ERR_HTTP_EAGAIN) ? ESP_ERR_HTTP_EAGAIN : ESP_FAIL;
            goto client_close;
        }
        if (read_len == 0)
        {
            if (esp_http_client_is_complete_data_received(cli) || (known_length && sink->len >= (size_t) content_length))
            {
                break;
            }
            zero_read_count++;
            if (zero_read_count < 3)
            {
                vTaskDelay(pdMS_TO_TICKS(20));
                continue;
            }
            ESP_LOGW(TAG, "http incomplete data received, %u/%" PRId64 " bytes", (unsigned) sink->len, content_length);
            ret = ESP_ERR_HTTP_INCOMPLETE_DATA;
            goto client_close;
        }
        zero_read_count = 0;
        ret = cover_sink_append(sink, read_buf, (size_t) read_len);
        if (ret != ESP_OK)
        {
            goto client_close;
        }
    }

    if (sink->truncated)
    {
        ESP_LOGW(TAG, "cover exceeds %d bytes, truncated", COVER_MAX_DOWNLOAD);
        ret = ESP_ERR_INVALID_SIZE;
        goto client_close;
    }
    ret = (sink->len >= 64) ? ESP_OK : ESP_ERR_INVALID_RESPONSE;

client_close:
    if (read_buf != NULL)
    {
        heap_caps_free(read_buf);
    }
    esp_http_client_close(cli);
client_cleanup:
    esp_http_client_cleanup(cli);
cleanup:
    heap_caps_free(work);
    return ret;
}

bool cover_download_error_is_retryable(esp_err_t err)
{
    return err == ESP_ERR_HTTP_CONNECT || err == ESP_ERR_HTTP_FETCH_HEADER || err == ESP_ERR_HTTP_EAGAIN ||
           err == ESP_ERR_HTTP_CONNECTION_CLOSED || err == ESP_ERR_HTTP_INCOMPLETE_DATA || err == ESP_ERR_TIMEOUT ||
           err == ESP_ERR_NO_MEM || err == ESP_FAIL;
}
