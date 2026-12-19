/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "mdns.h"
#include "net/mdns_manager.h"

static int starts, names, services, stops;
static esp_err_t init_result, name_result, service_result;
static const char *last_name;

esp_err_t mdns_init(void)
{
    ++starts;
    return init_result;
}

esp_err_t mdns_hostname_set(const char *name)
{
    ++names;
    last_name = name;
    return name_result;
}

esp_err_t mdns_service_add(const char *instance, const char *service, const char *proto, uint16_t port,
                           mdns_txt_item_t txt[], size_t count)
{
    assert(!instance && !strcmp(service, "_http") && !strcmp(proto, "_tcp"));
    assert(port == 80 && !txt && count == 0);
    ++services;
    return service_result;
}

void mdns_free(void)
{
    ++stops;
}

int main(void)
{
    mdns_manager_sync("", 0);
    assert(!starts && !stops);
    mdns_manager_sync("kitchen", 1);
    mdns_manager_sync("kitchen", 90000000);
    assert(starts == 1 && names == 1 && services == 1 && !stops);
    mdns_manager_sync("hall", 90000001);
    assert(starts == 1 && names == 2 && !strcmp(last_name, "hall") && services == 1);
    mdns_manager_sync("", 90000002);
    mdns_manager_sync("", 90000003);
    assert(stops == 1);

    init_result = ESP_FAIL;
    mdns_manager_sync("hall", 100000000);
    init_result = ESP_OK;
    mdns_manager_sync("hall", 159999999);
    assert(starts == 2 && stops == 1);
    mdns_manager_sync("hall", 160000000);
    assert(starts == 3 && services == 2);

    name_result = ESP_FAIL;
    mdns_manager_sync("office", 160000001);
    assert(stops == 2);
    name_result = ESP_OK;
    service_result = ESP_FAIL;
    mdns_manager_sync("bedroom", 160000002);
    assert(starts == 4 && services == 3 && stops == 3);
    service_result = ESP_OK;
    mdns_manager_sync("", 160000003);
    mdns_manager_sync("", 230000000);
    assert(starts == 4 && stops == 3);
    init_result = ESP_ERR_NO_MEM;
    mdns_manager_sync("hall", 240000000);
    mdns_manager_sync("hall", 310000000);
    mdns_manager_sync("kitchen", 310000001);
    assert(starts == 5 && stops == 3);
    puts("mDNS lifecycle tests passed");
    return 0;
}
