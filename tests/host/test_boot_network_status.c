/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the production boot decisions with deterministic leases and a recorded splash. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "net/wifi_mgr.h"
static struct {
    const char *wifi_ssid, *wifi_password, *wifi_country_code, *wifi_bssid;
} s_runtime_settings;
static bool wired_ready, ethernet_lease_during_sta, wifi_attempted;
static esp_err_t wifi_result;
static const char *lines[3];
static unsigned line_count;

static const char *ui_i18n_get(const char *key, const char *fallback)
{
    (void) fallback;
    return key;
}

static void ui_boot_splash_set_status(const char *text)
{
    assert(line_count < sizeof(lines) / sizeof(lines[0]));
    lines[line_count++] = text;
}

static esp_err_t ui_boot_splash_show(const char *text)
{
    assert(line_count == 0);
    ui_boot_splash_set_status(text);
    return ESP_OK;
}

#if CONFIG_APP_ETHERNET_IP101
static esp_err_t eth_mgr_init(void) { assert(line_count == 1); return ESP_OK; }
static esp_err_t eth_mgr_wait_for_ip(uint32_t ms) { assert(ms > 0); return wired_ready ? ESP_OK : ESP_ERR_TIMEOUT; }
#endif
static bool eth_mgr_has_ip(void) { return wired_ready; }
#define runtime_settings_has_wifi(settings) ((settings)->wifi_ssid[0] != '\0')

esp_err_t wifi_mgr_init(const wifi_mgr_config_t *cfg)
{
    assert(!wifi_attempted && line_count > 0);
    assert(cfg->wait_for_ip == !wired_ready);
    assert(strcmp(lines[line_count - 1], wired_ready ? "boot.initializing_ethernet" : "boot.initializing_wifi") == 0);
    wifi_attempted = true;
    if (ethernet_lease_during_sta) wired_ready = true;
    return wifi_result;
}

#define ESP_LOGW(...) ((void) 0)
#define ESP_LOGI(...) ((void) 0)
#include "firmware.inc"

static void check_boot(bool lease, bool credentials, esp_err_t sta_result, const char *first, const char *second,
                       const char *third)
{
    s_runtime_settings.wifi_ssid = credentials ? "test" : "";
    wired_ready = lease;
    wifi_result = sta_result;
    wifi_attempted = false;
    line_count = 0;
    assert(app_start_network_interfaces() == credentials);
    assert(wifi_attempted == credentials);
    assert(line_count == 1U + (second != NULL) + (third != NULL));
    if (strcmp(lines[0], first) != 0) fprintf(stderr, "First boot status: got %s, expected %s\n", lines[0], first);
    assert(strcmp(lines[0], first) == 0);
    if (second) assert(strcmp(lines[1], second) == 0);
    if (third) assert(strcmp(lines[2], third) == 0);
}

int main(void)
{
    const char *wifi = "boot.initializing_wifi", *failed = "boot.wifi_connect_failed";
#if CONFIG_APP_ETHERNET_IP101
    const char *eth = "boot.initializing_ethernet";
    check_boot(true, false, ESP_OK, eth, NULL, NULL);
    check_boot(true, true, ESP_FAIL, eth, NULL, NULL);
    check_boot(false, true, ESP_OK, eth, wifi, NULL);
    check_boot(false, true, ESP_FAIL, eth, wifi, failed);
    check_boot(false, false, ESP_OK, eth, NULL, NULL);
    /* DHCP continues beyond the initial wait; suppress a Wi-Fi failure if wired is now online. */
    ethernet_lease_during_sta = true;
    check_boot(false, true, ESP_FAIL, eth, wifi, NULL);
#else
    check_boot(false, true, ESP_OK, wifi, NULL, NULL);
    check_boot(false, true, ESP_FAIL, wifi, failed, NULL);
    check_boot(false, false, ESP_OK, wifi, NULL, NULL);
#endif
    return 0;
}
