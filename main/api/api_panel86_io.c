/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
/** @file
 * @brief Administrator access to the ETH-2RO relay outputs and raw RS485 bytes.
 */
#include "api/api_panel86_io.h"
#include "api/http_guard.h"
#include "cJSON.h"
#include "drivers/panel86_io.h"
#include <stdio.h>
#include <string.h>

/** Send a JSON response with fresh output state on every request. */
static esp_err_t reply(httpd_req_t *req, const char *status, const char *json)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, json);
}

/** Read last commanded levels and the active baud rate without draining RX. */
static esp_err_t io_status(httpd_req_t *req)
{
    unsigned mask = 0;
    char json[80];
    if (panel86_relays_state(&mask) == ESP_OK)
    {
        snprintf(json, sizeof(json), "{\"relays\":[%s,%s],\"baud\":%u}", mask & 1 ? "true" : "false", mask & 2 ? "true" : "false",
                 panel86_rs485_baud());
    }
    else
    {
        snprintf(json, sizeof(json), "{\"relays\":null,\"baud\":%u}", panel86_rs485_baud());
    }
    return reply(req, "200 OK", json);
}

/** Accept only exact integers within the inclusive hardware command range. */
static bool integer_in_range(const cJSON *item, int min, int max)
{
    return cJSON_IsNumber(item) && item->valuedouble == item->valueint && item->valueint >= min && item->valueint <= max;
}

/** Apply one configuration, transmit or receive operation. */
static esp_err_t rs485_command(httpd_req_t *req, const cJSON *root)
{
    uint8_t bytes[PANEL86_RS485_MAX_BYTES];
    size_t count = 0;
    const cJSON *baud = cJSON_GetObjectItemCaseSensitive(root, "baud");
    const cJSON *tx = cJSON_GetObjectItemCaseSensitive(root, "tx");
    esp_err_t err;
    if (integer_in_range(baud, 1200, 115200))
    {
        err = panel86_rs485_set_baud(baud->valueint);
        if (err == ESP_OK)
        {
            return io_status(req);
        }
    }
    else if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "read")))
    {
        err = panel86_rs485_read(bytes, sizeof(bytes), &count);
        if (err == ESP_OK)
        {
            static const char hex[] = "0123456789ABCDEF";
            char value[sizeof(bytes) * 2 + 1], json[sizeof(value) + 12];
            for (size_t i = 0; i < count; i++)
            {
                value[2 * i] = hex[bytes[i] >> 4];
                value[2 * i + 1] = hex[bytes[i] & 15];
            }
            value[2 * count] = 0;
            snprintf(json, sizeof(json), "{\"rx\":\"%s\"}", value);
            return reply(req, "200 OK", json);
        }
    }
    else if (cJSON_IsArray(tx) && tx->child)
    {
        const cJSON *item;
        cJSON_ArrayForEach(item, tx)
        {
            if (count == sizeof(bytes) || !integer_in_range(item, 0, 255))
            {
                return reply(req, "400 Bad Request", "{\"error\":\"Expected 1 to 64 byte values\"}");
            }
            bytes[count++] = (uint8_t) item->valueint;
        }
        size_t accepted = 0;
        err = panel86_rs485_write(bytes, count, &accepted);
        char json[96];
        snprintf(json, sizeof(json), err == ESP_OK ? "{\"sent\":%u}" : "{\"error\":\"Transmission incomplete\",\"accepted\":%u}",
                 (unsigned) accepted);
        return reply(req, err == ESP_OK ? "200 OK" : "503 Service Unavailable", json);
    }
    else
    {
        return reply(req, "400 Bad Request", "{\"error\":\"Expected baud, read or tx\"}");
    }
    return reply(req, "503 Service Unavailable", "{\"error\":\"RS485 unavailable or busy\"}");
}

/** Parse the complete bounded request before changing any output. */
static esp_err_t io_command(httpd_req_t *req)
{
    char text[384];
    size_t length = req->content_len;
    if (length == 0 || length >= sizeof(text))
    {
        return reply(req, "400 Bad Request", "{\"error\":\"Invalid command size\"}");
    }
    size_t received = 0;
    while (received < length)
    {
        int n = httpd_req_recv(req, text + received, length - received);
        if (n <= 0)
        {
            return ESP_FAIL;
        }
        received += n;
    }
    text[length] = 0;
    cJSON *root = memchr(text, 0, length) ? NULL : cJSON_ParseWithLengthOpts(text, length + 1, NULL, true);
    esp_err_t result;
    if (req->method == HTTP_PUT && cJSON_IsObject(root) && cJSON_GetArraySize(root) == 2 &&
        integer_in_range(cJSON_GetObjectItemCaseSensitive(root, "channel"), 1, PANEL86_RELAY_COUNT) &&
        cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(root, "on")))
    {
        int channel = cJSON_GetObjectItemCaseSensitive(root, "channel")->valueint;
        bool on = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "on"));
        result = panel86_relay_set(channel, on) == ESP_OK ? io_status(req)
                                                          : reply(req, "503 Service Unavailable", "{\"error\":\"Relay unavailable\"}");
    }
    else if (req->method == HTTP_POST && cJSON_IsObject(root) && cJSON_GetArraySize(root) == 1)
    {
        result = rs485_command(req, root);
    }
    else
    {
        result = reply(req, "400 Bad Request", "{\"error\":\"Invalid board command\"}");
    }
    cJSON_Delete(root);
    return result;
}

/** Apply the editor's normal access checks to all three routes. */
static esp_err_t guarded(httpd_req_t *req)
{
    return http_guard_handle(req, req->method == HTTP_GET ? io_status : io_command);
}

esp_err_t api_panel86_io_register(httpd_handle_t server)
{
    const httpd_uri_t routes[] = {{.uri = "/api/board/io", .method = HTTP_GET, .handler = guarded},
                                  {.uri = "/api/board/relay", .method = HTTP_PUT, .handler = guarded},
                                  {.uri = "/api/board/rs485", .method = HTTP_POST, .handler = guarded}};
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++)
    {
        esp_err_t err = httpd_register_uri_handler(server, &routes[i]);
        if (err != ESP_OK)
        {
            return err;
        }
    }
    return ESP_OK;
}
