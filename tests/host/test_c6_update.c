/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the real P4 updater and decoder. All coprocessor RPCs stay in this process. */
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "net/c6_image.h"
#include "util/sha256_soft.h"
#include "zlib.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "C6 OTA line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define CONFIG_ESP_HOSTED 1
#define APP_HAVE_HOSTED_C6_FW_IMAGE 1
#define APP_HOSTED_C6_FW_COMPRESSED 1
#define APP_HOSTED_AUTO_UPDATE_C6_FW 1
#define APP_HOSTED_ALLOW_BUNDLED_C6_VERSION_MISMATCH 0
#define APP_HOSTED_C6_EXPECTED_VERSION "3.1.0"
#define EH_HOST_CP_OTA_CHUNK_MAX 1488U
#define ESP_HOSTED_VERSION_VAL(a, b, c) (((a) << 16) | ((b) << 8) | (c))
#define ESP_IMAGE_HEADER_MAGIC 0xe9
#define ESP_CHIP_ID_ESP32C6 13
#define ESP_APP_DESC_MAGIC_WORD 0xabcd5432U
typedef struct { uint8_t magic, unused[11]; uint16_t chip_id; uint8_t tail[10]; } esp_image_header_t;
typedef struct { uint8_t unused[8]; } esp_image_segment_header_t;
typedef struct { uint32_t magic_word; uint8_t unused[12]; char version[32]; uint8_t tail[208]; } esp_app_desc_t;
typedef struct { uint32_t major1, minor1, patch1; } esp_hosted_coprocessor_fwver_t;
static const esp_hosted_coprocessor_fwver_t old = {3, 0, 10}, current = {3, 1, 0};
static uint8_t original[4 * 1024 * 1024], archive[sizeof(original)];
static size_t original_size, archive_size;
static const uint8_t *_binary_hosted_c6_fw_bin_start = archive;
#define _binary_hosted_c6_fw_bin_end (archive + archive_size)
#define strlcpy(dst, src, cap) snprintf(dst, cap, "%.*s", (int)(cap) - 1, src)

enum fault { NONE, RAW_OOM, ZLIB_OOM, BEGIN, WRITE, END, ACTIVATE, TRIAL, LOCK, TASK };
static struct {
    enum fault fault;
    size_t fail_offset, accepted;
    unsigned allocs, frees, queries, unavailable, writes, begins, ends, activates, marks, restarts, hides, tasks;
    uint8_t *raw;
    bool pending, locked, splash, monitoring;
    int64_t now_us;
    esp_hosted_coprocessor_fwver_t reported;
} sim;

static bool s_boot_transport_setup, s_c6_update_deferred, s_hosted_transport_ready, s_wifi_connected = true;
static uint32_t s_c6_version_word;
static int last_cause;

#if CONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS
#include "check_trace.h"
#else
#define record_allocation(ptr, bytes) ((void) 0)
#define record_free(ptr) ((void) 0)
#define check_trace() ((void) 0)
#endif

void *heap_caps_malloc(size_t size, uint32_t caps)
{
    CHECK(caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    CHECK(!sim.raw && size == original_size);
    if (sim.fault == RAW_OOM) return NULL;
    sim.allocs++;
    sim.raw = malloc(size);
    CHECK(sim.raw);
    record_allocation(sim.raw, size);
    return sim.raw;
}

void *heap_caps_calloc(size_t n, size_t size, uint32_t caps)
{
    CHECK(sim.raw && caps == (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (sim.fault == ZLIB_OOM) return NULL;
    sim.allocs++;
    void *ptr = calloc(n, size);
    CHECK(ptr);
    record_allocation(ptr, n * size);
    return ptr;
}

void heap_caps_free(void *ptr)
{
    if (!ptr) return;
    CHECK(++sim.frees <= sim.allocs);
    record_free(ptr);
    if (ptr == sim.raw) {
        CHECK(sim.frees == sim.allocs);
        sim.raw = NULL;
    }
    free(ptr);
}

static esp_err_t esp_hosted_get_coprocessor_fwversion(esp_hosted_coprocessor_fwver_t *fw)
{
    if (++sim.queries <= sim.unavailable) return ESP_ERR_TIMEOUT;
    *fw = sim.reported;
    return ESP_OK;
}

static esp_err_t esp_hosted_slave_ota_begin(void)
{
    CHECK(!sim.pending && sim.splash && ++sim.begins == 1);
    CHECK(sim.raw && sim.allocs == sim.frees + 1);
    return sim.fault == BEGIN ? ESP_FAIL : ESP_OK;
}

static esp_err_t esp_hosted_slave_ota_write(uint8_t *data, uint32_t len)
{
    CHECK(sim.begins && !sim.ends && sim.raw && data == sim.raw + sim.accepted);
    CHECK(len && len <= EH_HOST_CP_OTA_CHUNK_MAX && sim.accepted + len <= original_size);
    CHECK(memcmp(data, original + sim.accepted, len) == 0);
    sim.writes++;
    if (sim.fault == WRITE && sim.accepted == sim.fail_offset) return ESP_ERR_TIMEOUT;
    sim.accepted += len;
    return ESP_OK;
}

static esp_err_t esp_hosted_slave_ota_end(void)
{
    CHECK(sim.begins && sim.raw && ++sim.ends == 1);
    CHECK(sim.accepted == (sim.fault == WRITE ? sim.fail_offset : original_size));
    return sim.fault == END ? ESP_FAIL : ESP_OK;
}

static esp_err_t esp_hosted_slave_ota_activate(void)
{
    CHECK(sim.ends && sim.raw && ++sim.activates == 1 && sim.accepted == original_size);
    return sim.fault == ACTIVATE ? ESP_ERR_TIMEOUT : ESP_OK;
}

static void esp_restart(void)
{
    CHECK(sim.marks == 1 && ++sim.restarts == 1 && sim.accepted == original_size);
    CHECK(!sim.raw && sim.allocs == sim.frees);
    check_trace();
}

/* Single-threaded scheduler: run a deferred task synchronously against the fake clock. */
#define ESP_LOGI(...) ((void) 0)
#define ESP_LOGW(...) ((void) 0)
#define ESP_LOGE(...) ((void) 0)
#define ESP_RETURN_ON_ERROR(...) ((void) 0)
#define ui_boot_splash_show(arg) (sim.splash = true)
#define ui_boot_splash_hide() do { sim.splash = false; sim.hides++; } while (0)
#define ui_boot_splash_clear_status() ((void) 0)
#define ui_boot_splash_set_title(text) ((void) 0)
#define ui_boot_splash_set_status(text) ((void) 0)
#define ui_boot_splash_set_progress(n) ((void) 0)
#define ota_validate_image_state() (sim.pending ? "pending_verify" : "valid")
#define REBOOT_CAUSE_C6_UPDATE 1
#define reboot_log_last_cause() last_cause
#define reboot_log_mark(cause) do { CHECK((cause) == REBOOT_CAUSE_C6_UPDATE && sim.ends); sim.marks++; } while (0)
#define NETWORK_CONFIRM_SECONDS 180
#define WIFI_API_LOCK_HARD_RECOVER_MS 10000
#define esp_timer_get_time() sim.now_us
#define network_service_busy() (sim.fault == TRIAL)
static bool wifi_mgr_api_lock(unsigned ms)
{
    CHECK(ms == 10000 && !sim.locked && !sim.monitoring);
    if (sim.fault == LOCK) {
        sim.now_us += (int64_t)ms * 1000;
        return false;
    }
    sim.locked = true;
    return true;
}
#define wifi_mgr_api_unlock() do { CHECK(sim.locked); sim.locked = false; } while (0)
#define pdMS_TO_TICKS(n) (n)
#define vTaskDelay(ms) CHECK((sim.now_us += (int64_t)(ms) * 1000) <= 210000000)
#define vTaskDelete(arg) CHECK(!sim.locked)
#define pdPASS 1
#define xTaskCreate(fn, name, size, arg, prio, out) (++sim.tasks, sim.fault == TASK ? 0 : (fn(arg), pdPASS))
#define c6_memory_allow(flag) (sim.monitoring = (flag))
#define c6_memory_init(fn) ((void) 0)
#define HOSTED_TRANSPORT_UP_BIT 1
#define HOSTED_TRANSPORT_FAIL_BIT 2
typedef unsigned EventBits_t;
static void *s_hosted_event_group, *s_hosted_event_instance;
#define xEventGroupCreate() (&sim)
#define xEventGroupWaitBits(...) HOSTED_TRANSPORT_UP_BIT
#define wifi_mgr_connect_hosted() ESP_OK

#include "c6_update.inc"

static void start(enum fault fault)
{
    CHECK(!sim.locked && !sim.raw && sim.allocs == sim.frees);
    memset(&sim, 0, sizeof(sim));
    sim.fault = fault;
    sim.reported = old;
    last_cause = 0;
    s_c6_version_word = 0;
    s_hosted_transport_ready = s_c6_update_deferred = false;
    s_boot_transport_setup = true;
}

static void boot(void)
{
    CHECK(wifi_mgr_init_hosted_transport() == ESP_OK);
    CHECK(!sim.raw && sim.allocs == sim.frees);
    check_trace();
}

static void no_update(void)
{
    CHECK(!sim.begins && !sim.writes && !sim.ends && !sim.activates && !sim.marks && !sim.restarts);
    CHECK(!sim.splash && !sim.raw && sim.allocs == sim.frees && !sim.locked);
}

static void success(unsigned activate)
{
    CHECK(sim.begins == 1 && sim.ends == 1 && sim.activates == activate && sim.restarts == 1);
    CHECK(sim.writes == (original_size + EH_HOST_CP_OTA_CHUNK_MAX - 1) / EH_HOST_CP_OTA_CHUNK_MAX);
    CHECK(!sim.hides && !sim.locked);
}

/* Recompute a valid BC6Z digest even for corrupt inner headers, reaching the updater's checks. */
static void pack(void)
{
    memcpy(archive, "BC6Z", 4);
    for (unsigned i = 0; i < 4; i++) archive[4 + i] = (uint8_t)(original_size >> (8 * i));
    sha256_soft_t hash;
    sha256_soft_init(&hash);
    sha256_soft_update(&hash, original, original_size);
    sha256_soft_final(&hash, archive + 8);
    uLongf size = sizeof(archive) - 40;
    CHECK(compress2(archive + 40, &size, original, original_size, 9) == Z_OK);
    archive_size = 40 + size;
}

static void test_validation(void)
{
    original_size = 4096;
    original[0] = 0xe9;
    original[12] = 13;
    memcpy(original + 32, "\x32\x54\xcd\xab", 4);
    memcpy(original + 48, "3.1.0", 6);
    const unsigned bad_fields[] = {0, 12, 32, 52}; /* magic, chip, descriptor and 3.1.1 */
    for (size_t i = 0; i < sizeof(bad_fields) / sizeof(bad_fields[0]); i++) {
        original[bad_fields[i]] ^= 1;
        pack();
        start(NONE); boot(); no_update();
        CHECK(sim.allocs >= 2);
        original[bad_fields[i]] ^= 1;
    }
    pack();
    archive[8] ^= 1;
    start(NONE); boot(); no_update();
    archive[8] ^= 1;
    archive_size--;
    start(NONE); boot(); no_update();
    archive_size++;
    /* A legacy descriptor without a semantic version falls back to the host pin. */
    memcpy(original + 48, "1\0\0\0\0", 6);
    pack();
    start(NONE); boot(); success(1);
    memcpy(original + 48, "3.1.0", 6);
    pack();
}

static void test_allocation_recovery(void)
{
    start(RAW_OOM); boot(); no_update();
    CHECK(!sim.allocs);
    start(ZLIB_OOM); boot(); no_update();
    CHECK(sim.frees == 1);
    start(NONE); boot(); success(1);
}

static void test_versions(void)
{
    char version[16];
    start(NONE); sim.reported = current; sim.unavailable = 2;
    boot(); no_update();
    CHECK(sim.queries == 3 && sim.now_us == 600000 && !sim.allocs);
    CHECK(wifi_mgr_get_c6_version(version, sizeof(version)) && !strcmp(version, "3.1.0"));
    start(NONE); s_boot_transport_setup = false;
    boot(); no_update();
    CHECK(!sim.allocs);
    start(NONE); sim.unavailable = 3;
    boot(); success(0);
    CHECK(sim.queries == 3 && sim.now_us == 600000 && !wifi_mgr_get_c6_version(version, sizeof(version)));
    start(NONE); sim.reported = (esp_hosted_coprocessor_fwver_t){0};
    boot(); success(0);
    CHECK(wifi_mgr_get_c6_version(version, sizeof(version)) && !strcmp(version, "0.0.0"));
    start(NONE); sim.reported = (esp_hosted_coprocessor_fwver_t){2, 5, 0};
    boot(); success(0);
    start(NONE); sim.reported = (esp_hosted_coprocessor_fwver_t){2, 6, 0};
    boot(); success(1);
    start(NONE); last_cause = REBOOT_CAUSE_C6_UPDATE;
    boot(); no_update();
    CHECK(sim.queries == 1 && sim.allocs >= 2 && sim.allocs == sim.frees);
    puts("C6 versions: matching, query retries, unknown, legacy activation and repeat-update guard OK");
}

static void test_deferred(enum fault fault, bool unavailable, bool same)
{
    start(fault);
    sim.pending = true;
    boot(); no_update();
    CHECK(s_c6_update_deferred && sim.allocs >= 2);
    unsigned first = sim.allocs;
    sim.pending = false;
    if (unavailable) sim.unavailable = 2;
    if (same) sim.reported = current;
    /* A connected station keeps monitoring paused while validation is pending. */
    sim.monitoring = !s_c6_update_deferred;
    wifi_mgr_run_deferred_c6_update();
    CHECK(sim.tasks == 1);
    check_trace();
    if (fault == TASK || fault == TRIAL || fault == LOCK) {
        CHECK(sim.queries == 1 && sim.allocs == first);
        if (fault == TRIAL) CHECK(sim.now_us == 210000000);
        if (fault == LOCK) CHECK(sim.now_us == 10000000);
        if (fault != TASK) CHECK(s_c6_update_deferred && !sim.monitoring);
        no_update();
    } else if (unavailable || same) {
        CHECK(sim.queries == 2 && sim.allocs == first && sim.monitoring);
        no_update();
    } else if (fault != NONE) {
        CHECK(sim.queries == 2 && sim.begins == 1 && sim.ends == (fault != BEGIN));
        CHECK(sim.activates == (fault == ACTIVATE) && !sim.marks && !sim.restarts);
        CHECK(!sim.locked && !sim.splash && !sim.raw && sim.allocs == sim.frees && sim.monitoring);
    } else {
        CHECK(sim.queries == 2 && sim.allocs == 2 * first);
        success(1);
    }
}

static void test_failure(enum fault fault, size_t offset)
{
    start(fault);
    sim.fail_offset = offset;
    boot();
    CHECK(!sim.marks && !sim.restarts && !sim.splash && sim.hides == 1);
    CHECK(sim.begins == 1 && sim.ends == (fault != BEGIN) && sim.activates == (fault == ACTIVATE));
    CHECK(sim.accepted == offset);
    if (fault == WRITE) CHECK(sim.writes == offset / EH_HOST_CP_OTA_CHUNK_MAX + 1);
    /* A timeout during activation may hide a successful switch. Re-query before writing. */
    if (fault == ACTIVATE) {
        start(NONE); sim.reported = current;
        boot(); no_update();
        CHECK(!sim.allocs);
    }
    start(NONE); boot(); success(1);
}

static size_t read_image(const char *path, uint8_t *dst, size_t capacity)
{
    FILE *fp = fopen(path, "rb");
    CHECK(fp);
    size_t size = fread(dst, 1, capacity, fp);
    CHECK(size && fgetc(fp) == EOF && !ferror(fp));
    CHECK(fclose(fp) == 0);
    return size;
}

int main(int argc, char **argv)
{
    CHECK(argc == 1 || argc == 3);
    test_validation();
    if (argc == 3) {
        archive_size = read_image(argv[1], archive, sizeof(archive));
        original_size = read_image(argv[2], original, sizeof(original));
    }
    test_allocation_recovery();
    test_versions();
    test_deferred(TASK, false, false);
    test_deferred(TRIAL, false, false);
    test_deferred(LOCK, false, false);
    test_deferred(NONE, true, false);
    test_deferred(NONE, false, true);
    test_deferred(BEGIN, false, false);
    test_deferred(WRITE, false, false);
    test_deferred(END, false, false);
    test_deferred(ACTIVATE, false, false);
    test_deferred(NONE, false, false);
    puts("C6 deferred update: pending release, task, trial, lock, re-query and begin/write/end/activate cleanup OK");
    size_t last = (original_size - 1) / EH_HOST_CP_OTA_CHUNK_MAX;
    CHECK(last >= 2);
    test_failure(BEGIN, 0);
    test_failure(WRITE, 0);
    test_failure(WRITE, (last / 2) * EH_HOST_CP_OTA_CHUNK_MAX);
    test_failure(WRITE, last * EH_HOST_CP_OTA_CHUNK_MAX);
    test_failure(END, original_size);
    test_failure(ACTIVATE, original_size);
    printf("C6 OTA simulation: %zu bytes in %u writes, begin/write(first,middle,last)/end/activate recovery OK\n",
           sim.accepted, sim.writes);
#if CONFIG_APP_JC_C6_UPDATE_DIAGNOSTICS
    CHECK(trace.attempts && trace.transfers && trace.write_errors == 4 && trace.raw_errors == 1 && trace.zlib_errors == 1);
    puts("C6 diagnostics: allocation peaks, transfer offsets and release before restart verified");
    const char *mode = "diagnostics";
#else
    const char *mode = "default";
#endif
    printf("C6 OTA simulation: all scenarios passed (%s, %zu bytes)\n", mode, original_size);
    return 0;
}
