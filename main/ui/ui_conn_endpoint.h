/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Settings-derived display data for one open service popup.
 */
#pragma once

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "settings/runtime_settings.h"

/** @brief Last successful settings read for this card. Connection status is always sampled separately. */
typedef struct
{
    char address[160];   /**< Rendered host or broker with port, never the full URL. */
    bool needs_ha_setup; /**< The configured URL or access token was missing. */
} ui_conn_endpoint_t;

/** @brief Try once per refresh. Only a successful read can replace or clear the displayed endpoint. */
static inline void ui_conn_endpoint_refresh(ui_conn_endpoint_t *endpoint, bool ha)
{
    /* Keep the full settings snapshot off the LVGL stack and out of the popup cache. */
    runtime_settings_t *settings = calloc(1, sizeof(*settings));
    if (settings == NULL)
    {
        return;
    }
    if (runtime_settings_load(settings) == ESP_OK)
    {
        endpoint->needs_ha_setup = ha && (!settings->ha_ws_url[0] || !settings->ha_access_token[0]);
        if (ha)
        {
            /* Keep [IPv6]:port, excluding user info, path, query and fragment. */
            const char *scheme = strstr(settings->ha_ws_url, "://");
            const char *authority = scheme ? scheme + 3 : settings->ha_ws_url;
            const char *end = authority + strcspn(authority, "/?#");
            const char *host = end;
            while (host > authority && host[-1] != '@')
            {
                --host;
            }
            snprintf(endpoint->address, sizeof(endpoint->address), "%.*s", (int) (end - host), host);
        }
        else if (settings->mqtt_enabled && settings->mqtt_broker_host[0])
        {
            snprintf(endpoint->address, sizeof(endpoint->address), "%s:%d", settings->mqtt_broker_host,
                     settings->mqtt_broker_port > 0 ? settings->mqtt_broker_port : 1883);
        }
        else
        {
            endpoint->address[0] = '\0';
        }
    }
    free(settings);
}
