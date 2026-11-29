/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
/** Exercise real guarded handlers and real driver code with simulated pins, FIFO and UART timing. */
#include "api/api_panel86_io.h"
#include "api/http_guard.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "drivers/panel86_io.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned low_writes, pin_writes, pin_configs, accepted_limit = 64, tx_size, rx_size, guard_calls;
static gpio_num_t failed_preload;
static gpio_num_t last_pin;
static uint8_t tx_bytes[64], rx_bytes[64];
static bool pin_error, config_error, uart_pin_error, installed, tx_busy, tx_timeout, denied;
static httpd_uri_t routes[3];
static unsigned route_count;
static char response[256];
static int status;

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level)
{
    assert(pin == GPIO_NUM_32 || pin == GPIO_NUM_46);
    last_pin = pin;
    ++pin_writes;
    if (pin_error || pin == failed_preload) return ESP_FAIL;
    if (!level) low_writes |= pin == GPIO_NUM_32 ? 1 : 2;
    return ESP_OK;
}
esp_err_t gpio_config(const gpio_config_t *cfg)
{
    assert(low_writes == 3 && cfg->mode == GPIO_MODE_OUTPUT);
    assert(cfg->pin_bit_mask == ((1ULL << 32) | (1ULL << 46)));
    ++pin_configs;
    return config_error ? ESP_FAIL : ESP_OK;
}
esp_err_t uart_driver_install(int port, int rx, int tx, int queue_size, void *queue, int flags)
{
    assert(!installed && port == 1 && rx >= 128 && tx == 0 && !queue_size && !queue && !flags);
    installed = true;
    return ESP_OK;
}
esp_err_t uart_driver_delete(int port) { assert(port == 1 && installed); installed = false; return ESP_OK; }
esp_err_t uart_param_config(int port, const uart_config_t *cfg)
{
    assert(installed && port == 1 && cfg->baud_rate == 115200 && cfg->data_bits == UART_DATA_8_BITS);
    assert(cfg->parity == UART_PARITY_DISABLE && cfg->stop_bits == UART_STOP_BITS_1 && cfg->flow_ctrl == UART_HW_FLOWCTRL_DISABLE);
    return ESP_OK;
}
esp_err_t uart_set_pin(int port, int tx, int rx, int rts, int cts)
{
    assert(port == 1 && tx == 47 && rx == 48 && rts == -1 && cts == -1);
    return uart_pin_error ? ESP_FAIL : ESP_OK;
}
esp_err_t uart_wait_tx_done(int port, unsigned ticks)
{
    assert(port == 1 && ticks <= pdMS_TO_TICKS(534) + 2);
    return (ticks ? tx_timeout : tx_busy) ? ESP_ERR_TIMEOUT : ESP_OK;
}
esp_err_t uart_set_baudrate(int port, unsigned baud) { assert(port == 1 && baud == 1200); return ESP_OK; }
int uart_tx_chars(int port, const char *bytes, uint32_t size)
{
    assert(installed && port == 1 && size <= 64);
    tx_size = size < accepted_limit ? size : accepted_limit;
    memcpy(tx_bytes, bytes, tx_size);
    return (int)tx_size;
}
int uart_read_bytes(int port, void *bytes, uint32_t cap, uint32_t ticks)
{
    assert(installed && port == 1 && cap >= rx_size && ticks == 0);
    unsigned n = rx_size;
    memcpy(bytes, rx_bytes, n);
    rx_size = 0;
    return (int)n;
}

esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route)
{ (void)server; assert(route_count < 3); routes[route_count++] = *route; return ESP_OK; }
esp_err_t http_guard_handle(httpd_req_t *req, http_guard_handler_t next)
{ guard_calls++; if (denied) { status = 403; return ESP_OK; } return next(req); }
esp_err_t httpd_resp_set_status(httpd_req_t *req, const char *s) { (void)req; status = atoi(s); return ESP_OK; }
esp_err_t httpd_resp_set_hdr(httpd_req_t *req, const char *k, const char *v)
{ (void)req; assert(!strcmp(k,"Cache-Control") && !strcmp(v,"no-store")); return ESP_OK; }
esp_err_t httpd_resp_set_type(httpd_req_t *req, const char *type) { (void)req; assert(!strcmp(type,"application/json")); return ESP_OK; }
esp_err_t httpd_resp_sendstr(httpd_req_t *req, const char *s)
{ (void)req; assert(strlen(s) < sizeof(response)); strcpy(response, s); return ESP_OK; }
int httpd_req_recv(httpd_req_t *req, char *buf, size_t len)
{
    if (len > 5) len = 5;
    memcpy(buf, req->body + req->offset, len);
    req->offset += len;
    return (int)len;
}
static void request(unsigned route, const char *body, int expected, const char *contains)
{
    httpd_req_t req = {.body = body, .content_len = strlen(body), .method = routes[route].method};
    unsigned before = guard_calls;
    status = 0; response[0] = 0;
    assert(routes[route].handler(&req) == ESP_OK && guard_calls == before + 1);
    assert(status == expected && strstr(response, contains));
}
int main(void)
{
    assert(api_panel86_io_register(NULL) == ESP_OK && route_count == 3);
    assert(!strcmp(routes[0].uri, "/api/board/io") && routes[0].method == HTTP_GET);
    assert(!strcmp(routes[1].uri, "/api/board/relay") && routes[1].method == HTTP_PUT);
    assert(!strcmp(routes[2].uri, "/api/board/rs485") && routes[2].method == HTTP_POST);
    request(0, "", 200, "\"relays\":null");
    request(1, "{\"channel\":1,\"on\":true}", 503, "unavailable");
    request(2, "{\"read\":true}", 503, "unavailable");
    failed_preload = GPIO_NUM_32;
    assert(panel86_relays_init() == ESP_FAIL && !pin_configs && !low_writes);
    failed_preload = GPIO_NUM_46;
    assert(panel86_relays_init() == ESP_FAIL && !pin_configs && low_writes == 1);
    failed_preload = 0; config_error = true;
    assert(panel86_relays_init() == ESP_FAIL && pin_configs == 1);
    request(0, "", 200, "\"relays\":null");
    low_writes = pin_writes = 0; config_error = false;
    assert(panel86_relays_init() == ESP_OK && pin_writes == 2 && pin_configs == 2);
    request(0, "", 200, "[false,false]");
    denied = true;
    request(1, "{\"channel\":1,\"on\":true}", 403, "");
    denied = false;
    request(1, "{\"channel\":3,\"on\":true}", 400, "Invalid");
    request(1, "{\"channel\":1.5,\"on\":true}", 400, "Invalid");
    request(1, "{\"channel\":1,\"on\":1}", 400, "Invalid");
    assert(pin_writes == 2);
    request(1, "{\"channel\":2,\"on\":true}", 200, "[false,true]");
    assert(last_pin == GPIO_NUM_46);
    request(1, "{\"channel\":1,\"on\":true}", 200, "[true,true]");
    assert(last_pin == GPIO_NUM_32);
    pin_error = true;
    request(1, "{\"channel\":2,\"on\":false}", 503, "unavailable");
    pin_error = false;
    request(0, "", 200, "[true,true]");
    request(1, "{\"channel\":1,\"on\":false}", 200, "[false,true]");
    assert(panel86_relays_init() == ESP_OK);
    request(0, "", 200, "[false,true]");

    uart_pin_error = true;
    assert(panel86_rs485_init() == ESP_FAIL && !installed && !panel86_rs485_baud());
    request(0, "", 200, "[false,true]");
    uart_pin_error = false;
    assert(panel86_rs485_init() == ESP_OK && panel86_rs485_init() == ESP_OK);
    request(0, "", 200, "\"baud\":115200");
    tx_busy = true;
    request(2, "{\"baud\":1200}", 503, "busy");
    request(2, "{\"tx\":[255]}", 503, "\"accepted\":0");
    assert(!tx_size && panel86_rs485_baud() == 115200);
    tx_busy = false;
    request(2, "{\"baud\":0}", 400, "Expected");
    request(2, "{\"baud\":1200}", 200, "\"baud\":1200");
    request(2, "{\"tx\":[1,256]}", 400, "byte");
    request(2, "{\"tx\":[1,1.5]}", 400, "byte");
    request(2, "{\"read\":true,\"tx\":[1]}", 400, "Invalid");
    request(2, "{\"tx\":[1]}trailing", 400, "Invalid");
    assert(!tx_size);
    char packet[160] = "{\"tx\":[0";
    for (int i = 1; i < 64; i++) strcat(packet, ",0");
    strcat(packet, "]}");
    request(2, packet, 200, "\"sent\":64");
    strcpy(packet + strlen(packet) - 2, ",0]}");
    request(2, packet, 400, "byte");
    accepted_limit = 1;
    request(2, "{\"tx\":[0,255]}", 503, "\"accepted\":1");
    accepted_limit = 64; tx_timeout = true;
    request(2, "{\"tx\":[0,255]}", 503, "\"accepted\":2");
    tx_timeout = false;
    request(2, "{\"tx\":[0,255]}", 200, "\"sent\":2");
    assert(tx_size == 2 && tx_bytes[0] == 0 && tx_bytes[1] == 255);
    rx_size = 2; rx_bytes[1] = 255;
    request(0, "", 200, "\"baud\":1200");
    assert(rx_size == 2);
    request(2, "{\"read\":true}", 200, "\"rx\":\"00FF\"");
    request(2, "{\"read\":true}", 200, "\"rx\":\"\"");
    puts("ETH-2RO driver and guarded API checks passed");
    return 0;
}
