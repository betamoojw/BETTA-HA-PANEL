/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Real routes, guard, account sessions, CSRF policy and resource store.
 * Only the HTTP transport, display, flash gate and storage accounting are simulated. */
#define LICENSE_HTTP_REUSE
#define httpd_req_get_hdr_value_str account_header
#define httpd_register_uri_handler account_register
#include "test_user_http.c"
#undef httpd_register_uri_handler
#undef httpd_req_get_hdr_value_str

enum { HTTPD_400_BAD_REQUEST = 400, HTTPD_408_REQ_TIMEOUT = 408 };
static const char *digest, *state, *offset;
static httpd_uri_t routes[HTTP_DELETE + 1];

esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *r, const char *key, char *out, size_t n)
{
    const char *value;
    if (!strcmp(key, "X-Font-SHA256")) value = digest;
    else if (!strcmp(key, "X-Font-State")) value = state;
    else if (!strcmp(key, "X-Font-Offset")) value = offset;
    else return account_header(r, key, out, n);
    if (!value || strlen(value) >= n) return ESP_FAIL;
    strcpy(out, value);
    return ESP_OK;
}

esp_err_t httpd_register_uri_handler(httpd_handle_t server, const httpd_uri_t *route)
{
    CHECK(!strcmp(route->uri, "/api/xiaozhi/font"));
    CHECK(route->method == HTTP_GET || route->method == HTTP_PUT || route->method == HTTP_DELETE);
    CHECK(!routes[route->method].handler);
    routes[route->method] = *route;
    return account_register(server, route);
}

esp_err_t httpd_resp_send_err(httpd_req_t *r, int code, const char *text)
{
    snprintf(r->status, sizeof(r->status), "%d", code);
    return httpd_resp_sendstr(r, text);
}

#include "xiaozhi/xiaozhi_font_api.c"

static bool flash, display, detached, block_flash, block_display, info_unavailable;
static unsigned detachments, flash_attempts;
static xiaozhi_font_files_t held_files;
static const size_t storage_total = 16U * 1024U * 1024U;

void *heap_caps_malloc(size_t size, unsigned caps)
{
    CHECK(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    return malloc(size);
}

esp_err_t esp_littlefs_info(const char *label, size_t *total, size_t *used)
{
    CHECK(!display && !strcmp(label, "storage"));
    xiaozhi_font_files_t files;
    if (info_unavailable || !xiaozhi_font_inspect(&files)) return ESP_FAIL;
    *total = storage_total;
    *used = files.stored_bytes + files.pending_bytes;
    return ESP_OK;
}

bool flash_gate_enter(uint32_t ms)
{
    CHECK(!flash && !display && ms == 2000);
    detached = false;
    ++flash_attempts;
    return flash = !block_flash;
}

void flash_gate_leave(void)
{
    CHECK(flash && !display);
    if (detached) {
        xiaozhi_font_files_t files;
        CHECK(xiaozhi_font_inspect(&files) && !files.partial && !files.present);
    }
    flash = false;
}

bool display_lock(uint32_t ms)
{
    CHECK(flash && !display && ms == 100 && xiaozhi_font_inspect(&held_files));
    CHECK(xiaozhi_font_available() == !strcmp(state, "installed"));
    return display = !block_display;
}

void ui_font_reply_detach(void)
{
    CHECK(flash && display && !detached && !xiaozhi_font_available());
    detached = true;
    ++detachments;
}

void display_unlock(void)
{
    xiaozhi_font_files_t files;
    CHECK(flash && display && detached && !xiaozhi_font_available());
    CHECK(xiaozhi_font_inspect(&files));
    CHECK(files.present == held_files.present && files.partial == held_files.partial);
    display = false;
}

static char owner[96];
static const char *origin = "http://panel.local";
static httpd_req_t font_request(int method, const char *cookie, const char *body, int code)
{
    clock_us += 1000000;
    httpd_req_t r = {.method = method, .uri = routes[method].uri, .cookie = cookie, .origin = origin,
                     .marker = "1", .content_type = "application/octet-stream", .body = body,
                     .content_len = body ? (int)strlen(body) : 0};
    strcpy(r.status, "200 OK");
    CHECK(routes[method].handler(&r) == ESP_OK);
    CHECK(!flash && !display);
    expect(r, code);
    return r;
}

static void check_metadata(httpd_req_t r, bool ready, unsigned stored, unsigned pending)
{
    cJSON *j = cJSON_Parse(r.response);
    CHECK(j && cJSON_IsTrue(cJSON_GetObjectItem(j, "can_remove")));
    CHECK(cJSON_GetNumberValue(cJSON_GetObjectItem(j, "bytes")) == CJK_REPLY_BYTES);
    const char *sha = cJSON_GetStringValue(cJSON_GetObjectItem(j, "sha256"));
    CHECK(sha && !strcmp(sha, CJK_REPLY_SHA256));
    CHECK(cJSON_IsBool(cJSON_GetObjectItem(j, "ready")) && cJSON_IsTrue(cJSON_GetObjectItem(j, "ready")) == ready);
    CHECK(cJSON_IsBool(cJSON_GetObjectItem(j, "present")) && cJSON_IsTrue(cJSON_GetObjectItem(j, "present")) == (stored > 0));
    CHECK(cJSON_IsBool(cJSON_GetObjectItem(j, "partial")) && cJSON_IsTrue(cJSON_GetObjectItem(j, "partial")) == (pending > 0));
    CHECK(cJSON_GetNumberValue(cJSON_GetObjectItem(j, "stored_bytes")) == stored);
    CHECK(cJSON_GetNumberValue(cJSON_GetObjectItem(j, "pending_bytes")) == pending);
    cJSON *space = cJSON_GetObjectItem(j, "free_bytes");
    CHECK(info_unavailable ? cJSON_IsNull(space) : cJSON_GetNumberValue(space) == storage_total - stored - pending);
    cJSON_Delete(j);
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    fresh();
    CHECK(xiaozhi_font_api_register((void *)1) == ESP_OK && route_count == 3);
    CHECK(user_auth_update("owner", "password1", USER_ROLE_ADMIN, true, true) == ESP_OK);
    CHECK(user_auth_update("installer", "password1", USER_ROLE_INSTALLER, true, true) == ESP_OK);
    char installer[96];
    login("owner", owner);
    login("installer", installer);
    /* A tiny, pinned store fixture keeps the real verifier and atomic publication path. */
    xiaozhi_font_test_paths(argv[1], 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    xiaozhi_font_store_init();
    check_metadata(font_request(HTTP_GET, owner, NULL, 200), false, 0, 0);
    offset = "0";
    check_metadata(font_request(HTTP_PUT, owner, "abc", 200), true, 3, 0);
    unsigned attempts = flash_attempts;
    digest = CJK_REPLY_SHA256;
    state = "installed";
    for (int i = HTTP_GET; i <= HTTP_DELETE; ++i) {
        if (!routes[i].handler) continue;
        font_request(i, NULL, NULL, 401);
        font_request(i, installer, NULL, 403);
    }
    origin = "http://other.invalid";
    font_request(HTTP_DELETE, owner, NULL, 403);
    origin = "http://panel.local";
    font_request(HTTP_DELETE, owner, "x", 400);
    digest = NULL;
    font_request(HTTP_DELETE, owner, NULL, 400);
    digest = "other";
    font_request(HTTP_DELETE, owner, NULL, 400);
    digest = CJK_REPLY_SHA256;
    state = NULL;
    font_request(HTTP_DELETE, owner, NULL, 400);
    state = "partial";
    font_request(HTTP_DELETE, owner, NULL, 409);
    CHECK(flash_attempts == attempts);
    state = "installed";
    block_flash = true;
    font_request(HTTP_DELETE, owner, NULL, 503);
    block_flash = false;
    block_display = true;
    font_request(HTTP_DELETE, owner, NULL, 503);
    block_display = false;
    CHECK(detachments == 0 && xiaozhi_font_available());
    xiaozhi_font_store_init();
    check_metadata(font_request(HTTP_GET, owner, NULL, 200), true, 3, 0);
    check_metadata(font_request(HTTP_DELETE, owner, NULL, 200), false, 0, 0);
    CHECK(detachments == 1);
    check_metadata(font_request(HTTP_PUT, owner, "a", 200), false, 0, 1);
    state = "partial";
    check_metadata(font_request(HTTP_DELETE, owner, NULL, 200), false, 0, 0);
    FILE *f = fopen(argv[1], "wb");
    CHECK(f && fwrite("bad", 1, 3, f) == 3 && !fclose(f));
    xiaozhi_font_store_init();
    info_unavailable = true;
    check_metadata(font_request(HTTP_GET, owner, NULL, 200), false, 3, 0);
    info_unavailable = false;
    state = "invalid";
    check_metadata(font_request(HTTP_DELETE, owner, NULL, 200), false, 0, 0);
    CHECK(detachments == 3);
    puts("Assistant font HTTP: admin, CSRF, identity, stale state, lock order and removal passed");
    return 0;
}
