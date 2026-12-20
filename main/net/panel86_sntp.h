/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#pragma once

#include <pthread.h>

/** @brief Arm one boot attempt. The server name and route mutex must outlive the timers. */
void panel86_sntp_schedule_boot_check(char *server, pthread_mutex_t *route_lock);
/** @brief Invalidate a pending boot check on loss or replacement of the active route. */
void panel86_sntp_cancel_boot_check(void);
