/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include "net/mdns_manager.h"

#include <stdbool.h>
#include <string.h>

#include "app_config.h"
#include "esp_log.h"
#include "mdns.h"
#include "settings/network_settings.h"

void mdns_manager_sync(const char *hostname, int64_t now_us)
{
    /* The component tracks STA, AP and Ethernet address changes and resolves name conflicts.
     * Compare the saved label, not the possibly suffixed name announced on the network. */
    static char requested[NETWORK_MDNS_HOSTNAME_CAPACITY];
    static bool active;
    static bool init_oom;
    static int64_t retry_at;
    if (init_oom || (!strcmp(requested, hostname) && (!retry_at || now_us < retry_at)))
    {
        return;
    }
    strcpy(requested, hostname);
    retry_at = 0;
    if (!hostname[0])
    {
        if (active)
        {
            mdns_free();
            active = false;
        }
        return;
    }

    esp_err_t err = active ? ESP_OK : mdns_init();
    if (err == ESP_ERR_NO_MEM)
    {
        /* mdns 1.15.1 can leave a dangling responder when its init semaphore allocation fails. */
        init_oom = true;
        ESP_LOGW("mdns", "Out of memory during init, advertising disabled until restart");
        return;
    }
    if (err == ESP_OK)
    {
        err = mdns_hostname_set(hostname);
        if (err == ESP_OK && !active)
        {
            err = mdns_service_add(NULL, "_http", "_tcp", APP_HTTP_PORT, NULL, 0);
        }
        if (err == ESP_OK)
        {
            active = true;
            return;
        }
        mdns_free();
        active = false;
    }
    ESP_LOGW("mdns", "Could not advertise editor: %s", esp_err_to_name(err));
    retry_at = now_us + 60000000;
}
