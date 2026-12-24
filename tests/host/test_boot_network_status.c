/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "esp_err.h"
#include "net/wifi_qr.h"

static bool ap_ready, cable, custom_password;
static char qr[WIFI_QR_PAYLOAD_MAX_LEN];
static char lines[8][80], title[40];
static unsigned count;
static const char *ui_i18n_get(const char *key, const char *fallback) { (void)key; return fallback; }
static esp_err_t wifi_mgr_get_ap_ip(char *out, size_t size)
{
    if (!ap_ready) return ESP_FAIL;
    snprintf(out, size, "172.31.255.1");
    return ESP_OK;
}
static const char *wifi_mgr_get_setup_ap_ssid(void) { assert(ap_ready); return "FixtureAP"; }
static bool wifi_mgr_is_setup_ap_active(void) { return ap_ready; }
static const char *wifi_mgr_get_setup_ap_password(void) { assert(ap_ready); return custom_password ? "" : "fixture-password"; }
static void ui_boot_splash_set_wifi_qr(const char *payload, const char *hint)
{
    assert(payload && hint && *hint);
    snprintf(qr, sizeof(qr), "%s", payload);
}
static inline bool eth_mgr_link_up(void) { return cable; }
static void ui_boot_splash_set_title(const char *text) { snprintf(title, sizeof(title), "%s", text); }
static void ui_boot_splash_set_status(const char *text)
{
    assert(count < sizeof(lines) / sizeof(*lines));
    snprintf(lines[count++], sizeof(*lines), "%s", text);
}
#define ui_boot_splash_set_setup() ((void) 0)
#define ui_boot_splash_set_status_layout(...) ((void) 0)
#define ui_boot_splash_clear_status() (count = 0, qr[0] = 0)
#define ui_boot_splash_set_progress(n) assert((n) == 100)
#include "firmware.inc"

int main(void)
{
    assert(strstr(ui_boot_splash_network_init_text(true), "Ethernet"));
    assert(strstr(ui_boot_splash_network_init_text(false), "Wi-Fi"));
    ui_boot_splash_set_network_connected(true);
    ui_boot_splash_set_network_connected(false);
    assert(count == 2 && !strcmp(lines[0], "Ethernet connected") && !strcmp(lines[1], "Wi-Fi connected"));
    app_show_wifi_setup_screen(NULL);
    assert(!strcmp(title, "Offline mode"));
    if (APP_NETWORK_ETHERNET)
    {
        assert(count == 2 && !strcmp(lines[0], "Ethernet") && !strcmp(lines[1], "Not connected"));
        cable = true;
        app_show_wifi_setup_screen("Missing");
        assert(!strcmp(lines[1], "Link up, waiting for IP"));
    }
    else
    {
        assert(count == 1 && !strcmp(lines[0], "Wi-Fi connect failed"));
    }
    ap_ready = true;
    app_show_wifi_setup_screen(NULL);
    assert(!strcmp(title, "Wi-Fi Setup") && count == 5);
    assert(strstr(lines[1], "FixtureAP") && strstr(lines[2], "fixture-password"));
    assert(!strcmp(lines[4], "http://172.31.255.1"));
    assert(!strcmp(qr, "WIFI:T:WPA;S:FixtureAP;P:fixture-password;;"));
    app_show_wifi_setup_screen("Missing");
    assert(strstr(lines[0], "Missing") && !strcmp(lines[4], "http://172.31.255.1"));
    assert(!strcmp(qr, "WIFI:T:WPA;S:FixtureAP;P:fixture-password;;"));
    /* Private credentials must not appear in a QR code or be mistaken for an open network. */
    custom_password = true;
    app_show_wifi_setup_screen(NULL);
    assert(!qr[0] && count == 4 && strstr(lines[1], "FixtureAP"));
    assert(!strcmp(lines[3], "http://172.31.255.1"));
    app_show_wifi_setup_screen("Missing");
    assert(!qr[0] && count == 4 && strstr(lines[0], "Missing"));
    assert(!strcmp(lines[3], "http://172.31.255.1"));
}
