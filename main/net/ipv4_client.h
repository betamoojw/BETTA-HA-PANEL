/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#pragma once

#include "esp_netif.h"
#include "settings/network_settings.h"

/** @brief Set address and DNS policy before an interface is brought up. DNS is per netif. */
esp_err_t ipv4_client_apply(esp_netif_t *netif, const ipv4_profile_t *profile);
/** @brief Drop the learned IPv4 DNS slots after losing a DHCP lease or physical link. */
void ipv4_client_forget_lease(esp_netif_t *netif);
/** @brief Reapply route-owned DNS after DHCP starts or renews, even on the same route. */
void ipv4_client_sync_route(esp_netif_t *netif);
