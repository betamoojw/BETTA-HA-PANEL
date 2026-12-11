/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#pragma once

#include "sdkconfig.h"
#include "soc/soc_caps.h"

#if CONFIG_ESP_HOSTED && CONFIG_ESP_WIFI_REMOTE_ENABLED && CONFIG_ESP_WIFI_REMOTE_LIBRARY_HOSTED
#  define APP_NETWORK_HOSTED_WIFI 1
#else
#  define APP_NETWORK_HOSTED_WIFI 0
#endif

#if SOC_WIFI_SUPPORTED || APP_NETWORK_HOSTED_WIFI
#  define APP_NETWORK_WIFI 1
#else
#  define APP_NETWORK_WIFI 0
#endif

/* Hosted AP mode runs on the C6; host ESP_WIFI_SOFTAP_SUPPORT selects native Wi-Fi only. */
#if (SOC_WIFI_SUPPORTED && CONFIG_ESP_WIFI_SOFTAP_SUPPORT) || APP_NETWORK_HOSTED_WIFI
#  define APP_NETWORK_AP 1
#else
#  define APP_NETWORK_AP 0
#endif

#if CONFIG_APP_ETHERNET_IP101
#  define APP_NETWORK_ETHERNET 1
#else
#  define APP_NETWORK_ETHERNET 0
#endif
