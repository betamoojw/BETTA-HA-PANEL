/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 */
/** @file
 * @brief Home Assistant diagnostics exposed to the editor.
 */
#include "api/api_routes.h"

#include "cJSON.h"

#include "ha/ha_client.h"

static void set_json_headers(httpd_req_t *req)
{
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

/** @brief Return bounded, local request health alongside the existing missing-entity snapshot. */
esp_err_t api_ha_diagnostics_get_handler(httpd_req_t *req)
{
    ha_client_diagnostics_t diag;
    ha_client_get_diagnostics(&diag);

    cJSON *root = cJSON_CreateObject();
    cJSON *missing = cJSON_CreateArray();
    if (root == NULL || missing == NULL)
    {
        cJSON_Delete(root);
        cJSON_Delete(missing);
        return httpd_resp_send_500(req);
    }

    cJSON_AddBoolToObject(root, "ok", true);
    cJSON_AddNumberToObject(root, "updated_unix_ms", (double) diag.updated_unix_ms);
    cJSON_AddNumberToObject(root, "missing_total", (double) diag.total);
    cJSON_AddNumberToObject(root, "missing_listed", (double) diag.listed);
    for (uint16_t i = 0; i < diag.listed; i++)
    {
        cJSON_AddItemToArray(missing, cJSON_CreateString(diag.names[i]));
    }
    cJSON_AddItemToObject(root, "missing_entities", missing);
    cJSON *requests = cJSON_AddObjectToObject(root, "requests");
    if (requests == NULL)
    {
        cJSON_Delete(root);
        return httpd_resp_send_500(req);
    }
    cJSON_AddNumberToObject(requests, "timeouts", diag.requests.timeouts);
    cJSON_AddNumberToObject(requests, "rejected", diag.requests.rejected);
    cJSON_AddNumberToObject(requests, "send_failures", diag.requests.send_failures);
    cJSON_AddNumberToObject(requests, "rx_drops", diag.rx_drops);
    cJSON_AddNumberToObject(requests, "recoveries", diag.requests.recoveries);
    cJSON_AddNumberToObject(requests, "busy_ms", (double) diag.busy_ms);
    if (diag.last_success_age_ms < 0)
    {
        cJSON_AddNullToObject(requests, "last_success_age_ms");
    }
    else
    {
        cJSON_AddNumberToObject(requests, "last_success_age_ms", (double) diag.last_success_age_ms);
    }
    cJSON_AddBoolToObject(requests, "degraded", diag.requests.degraded);
    cJSON_AddStringToObject(requests, "last_failure", ha_request_failure_name(diag.requests.last_failure));
    cJSON_AddStringToObject(requests, "failed_request", ha_request_kind_name(diag.requests.failed_request));

    char *payload = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (payload == NULL)
    {
        return httpd_resp_send_500(req);
    }

    set_json_headers(req);
    esp_err_t err = httpd_resp_sendstr(req, payload);
    cJSON_free(payload);
    return err;
}
