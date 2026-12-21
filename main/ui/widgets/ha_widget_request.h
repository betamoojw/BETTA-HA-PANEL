/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/** @file
 * @brief Hand off HA replies without exposing widget pointers to detached callbacks.
 */
#pragma once

#include "ha/ha_client.h"
#ifndef BETTA_SIMULATOR
#  include "freertos/FreeRTOS.h"
#endif

/** Embedded in the card. Only live requests are linked, at most one per card. */
typedef struct ha_widget_request
{
    struct ha_widget_request *next;
    void *owner;
    uint32_t token;
    uint32_t epoch;
} ha_widget_request_t;

/** One list per callback. The simulator delivers replies on the UI thread. */
typedef struct
{
    ha_widget_request_t *head;
    uint32_t serial;
#ifndef BETTA_SIMULATOR
    portMUX_TYPE lock;
#endif
} ha_widget_requests_t;

#ifndef BETTA_SIMULATOR
#  define HA_WIDGET_REQUESTS_INIT {.lock = portMUX_INITIALIZER_UNLOCKED}
#  define HA_WIDGET_LOCK(list)    portENTER_CRITICAL(&(list).lock)
#  define HA_WIDGET_UNLOCK(list)  portEXIT_CRITICAL(&(list).lock)
#else
#  define HA_WIDGET_REQUESTS_INIT {0}
#  define HA_WIDGET_LOCK(list)    ((void) 0)
#  define HA_WIDGET_UNLOCK(list)  ((void) 0)
#endif

/** Register before sending, including for synchronous failure callbacks. */
static inline void *ha_widget_request_begin(ha_widget_requests_t *list, ha_widget_request_t *request, void *owner)
{
    request->epoch = ha_client_epoch();
    HA_WIDGET_LOCK(*list);
    uint32_t token = ++list->serial;
    if (!token)
    {
        token = ++list->serial;
    }
    request->token = token;
    request->owner = owner;
    request->next = list->head;
    list->head = request;
    HA_WIDGET_UNLOCK(*list);
    return (void *) (uintptr_t) token;
}

/** Use the owner only while locked. Finish removes it before handing off the result. */
static inline void *ha_widget_request_owner_locked(ha_widget_requests_t *list, void *user, bool finish)
{
    for (ha_widget_request_t **link = &list->head; *link; link = &(*link)->next)
    {
        ha_widget_request_t *request = *link;
        if (request->token == (uint32_t) (uintptr_t) user)
        {
            if (finish)
            {
                *link = request->next;
                request->token = 0;
            }
            return request->owner;
        }
    }
    return NULL;
}

/** Revoke the token before cancelling. HA may have already detached the callback. */
static inline void ha_widget_request_cancel(ha_widget_requests_t *list, ha_widget_request_t *request, ha_client_response_cb_t cb)
{
    HA_WIDGET_LOCK(*list);
    void *user = (void *) (uintptr_t) request->token;
    if (user)
    {
        ha_widget_request_owner_locked(list, user, true);
    }
    HA_WIDGET_UNLOCK(*list);
    if (user)
    {
        ha_client_cancel_pending_response(cb, user);
    }
}
