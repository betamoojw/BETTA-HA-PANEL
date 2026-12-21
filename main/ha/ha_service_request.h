/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Build a complete WebSocket service request without accepting partial service data.
 */
#pragma once
#include <stdint.h>
#include "cJSON.h"

/** @brief Build a WebSocket service request with complete service data.
 * @param id Request ID, or zero to defer assignment until the response slot is reserved.
 * @param domain Nonempty service domain.
 * @param service Nonempty service name.
 * @param json_data Optional complete JSON object; NULL or empty creates an empty object.
 * @return A caller-owned command tree or NULL on invalid service data or allocation failure.
 */
cJSON *ha_service_request_create(uint32_t id, const char *domain, const char *service, const char *json_data);
