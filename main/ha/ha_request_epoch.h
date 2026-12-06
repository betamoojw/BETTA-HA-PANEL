/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 */
#pragma once
#include "ha/ha_client.h"
#include <stdint.h>

/** @brief Check an asynchronous HA request again before sending or delivering a result. */
static inline bool ha_request_current(uint32_t epoch)
{
    return ha_client_active() && epoch == ha_client_epoch();
}
