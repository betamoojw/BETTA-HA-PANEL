/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
/** @file
 * @brief Owner of live network changes and bounded, reboot-safe management trials.
 */
#pragma once

#include "settings/runtime_settings.h"

#define NETWORK_CONFIRM_SECONDS 180

typedef struct
{
    runtime_settings_t *settings; /**< Candidate followed by the confirmed baseline. */
    uint32_t revision;
    unsigned changes;
    bool reboot;
    bool timezone_requested;
} network_trial_t;

/** @brief Start Ethernet, station and the needed AP, then own subsequent changes in a single worker. */
esp_err_t network_service_start(const runtime_settings_t *settings);
bool network_service_provisioning_required(void);
/** @brief Deliberate AP management can run the dashboard without an uplink. */
bool network_service_local_management_ready(void);
bool network_service_upstream_expected(void);
bool network_service_busy(void);

/** @brief On success take ownership of the candidate/baseline allocation. */
esp_err_t network_service_prepare(network_trial_t trial);
/** @brief Start the trial only after successfully sending the pending response. */
void network_service_release(bool response_sent);
/** @brief Reserve a trial for commit from a usable local destination address (network byte order). */
bool network_service_confirm(uint32_t destination, network_trial_t *trial);
/** @brief Publish commit success; on storage failure schedule restoration of live settings. */
void network_service_finish(esp_err_t commit_error);
bool network_service_cancel(void);
/** @brief Write the full admin-only network status or a trial-only response. */
bool network_service_add_status(cJSON *root, uint32_t destination);
bool network_service_add_trial(cJSON *root, const char *key, uint32_t destination);
