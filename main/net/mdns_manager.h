/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once

#include <stdint.h>

/** @brief Apply the validated, saved host label from the network worker only. */
void mdns_manager_sync(const char *hostname, int64_t now_us);
