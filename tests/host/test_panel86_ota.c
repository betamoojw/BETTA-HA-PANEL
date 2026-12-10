/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the real upload path without writing any device. Optional arguments are built BINs. */
#include "api/ota_transfer.h"
#include "util/ota_chip_rev.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

_Static_assert(OTA_APP_DESC_OFFSET == 32 && OTA_CAP_DESC_OFFSET == 288 && OTA_HEADER_CHECK_LEN == 296, "ESP image ABI");
#define OTA_SIZE_UNKNOWN ((size_t) -1)

typedef struct
{
    uint16_t revision;
} esp_chip_info_t;

static esp_chip_info_t chip;
static esp_app_desc_t running;
static unsigned begins, writes;
static bool identity_available = true;
static size_t written;
static const esp_partition_t slot = {.size = 0x680000};
static const char *const names[] = {"betta-ha-panel", "betta-ha-panel-86-v1", "betta-ha-panel-86-v3"};

const esp_app_desc_t *esp_app_get_description(void)
{
    return identity_available ? &running : NULL;
}

static void esp_chip_info(esp_chip_info_t *out)
{
    *out = chip;
}

static const char *confirmation_header;
static const char *cached_digest;
static bool url_confirmed, url_digest_required;

static esp_err_t httpd_req_get_hdr_value_str(httpd_req_t *req, const char *name, char *out, size_t size)
{
    assert(req && !strcmp(name, "X-Betta-Allow-Capability-Change"));
    if (confirmation_header == NULL || strlen(confirmation_header) >= size)
    {
        return ESP_FAIL;
    }
    strcpy(out, confirmation_header);
    return ESP_OK;
}

static esp_err_t ota_start_url(const char *url, bool confirmed, bool digest_required)
{
    assert(url);
    url_confirmed = confirmed;
    url_digest_required = digest_required;
    return ESP_OK;
}

static size_t copy_text(char *dst, const char *src, size_t cap)
{
    size_t n = strlen(src);
    assert(n < cap);
    memcpy(dst, src, n + 1);
    return n;
}

#define strlcpy copy_text

static bool update_check_expected_sha256(const char *url, char out[65])
{
    assert(url);
    if (cached_digest == NULL)
    {
        return false;
    }
    copy_text(out, cached_digest, 65);
    return true;
}

void ota_stream_set_error(api_ota_stream_t *s, const char *msg)
{
    copy_text(s->error, msg, sizeof(s->error));
}

static void ota_set_image_info(const char *version, const char *project)
{
    assert(version[0] && !strcmp(project, running.project_name));
}

static void ota_update_progress(size_t n, size_t total)
{
    assert(n == written && total == OTA_HEADER_CHECK_LEN + 1);
}

static esp_err_t esp_ota_begin(const esp_partition_t *p, size_t total, esp_ota_handle_t *h)
{
    assert(p == &slot && total <= p->size);
    ++begins;
    *h = 1;
    return ESP_OK;
}

static esp_err_t esp_ota_write(esp_ota_handle_t h, const void *data, size_t n)
{
    assert(h == 1 && data && n);
    ++writes;
    written += n;
    return ESP_OK;
}

#include "firmware.inc"

static void check(const uint8_t *prefix, const char *project, uint16_t revision, bool confirmed, const char *digest,
                  const char *expected_error)
{
    api_ota_stream_t stream = {.partition = &slot, .total = OTA_HEADER_CHECK_LEN + 1, .allow_capability_change = confirmed};
    if (digest)
    {
        cached_digest = digest;
        assert(ota_stream_bind_release_digest(&stream, "https://example.invalid/path", true) == ESP_OK);
        cached_digest = NULL;
    }
    copy_text(running.project_name, project, sizeof(running.project_name));
    chip.revision = revision;
    begins = writes = 0;
    written = 0;
    assert(ota_stream_write_checked(&stream, prefix, OTA_HEADER_CHECK_LEN - 1) == ESP_OK);
    assert(!stream.header_checked && !begins && !writes);
    esp_err_t err = ota_stream_write_checked(&stream, prefix + OTA_HEADER_CHECK_LEN - 1, 2);
    if (!expected_error)
    {
        assert(err == ESP_OK && stream.header_checked && begins == 1 && writes == 2 && written == stream.total);
    }
    else
    {
        if (!strstr(stream.error, expected_error))
        {
            fprintf(stderr, "Expected %s, got %s (error %d)\n", expected_error, stream.error, (int) err);
        }
        assert(err == ESP_ERR_INVALID_RESPONSE && strstr(stream.error, expected_error) && !stream.header_checked && !begins && !writes);
    }
}

static void set_profile(uint8_t *prefix, uint32_t profile)
{
    ota_capability_record_t record = {.magic = profile ? OTA_CAP_MAGIC : 0, .profile = profile};
    memcpy(prefix + OTA_CAP_DESC_OFFSET, &record, sizeof(record));
}

static void make_image(uint8_t *prefix, const char *project, uint16_t min, uint16_t max, uint32_t profile)
{
    uint16_t image_chip = CONFIG_IDF_FIRMWARE_CHIP_ID;
    uint32_t segment_len = 0x1000;
    prefix[0] = ESP_IMAGE_HEADER_MAGIC;
    memcpy(prefix + 12, &image_chip, sizeof(image_chip));
    prefix[15] = min & 255;
    prefix[16] = min >> 8;
    prefix[17] = max & 255;
    prefix[18] = max >> 8;
    memcpy(prefix + 28, &segment_len, sizeof(segment_len));
    esp_app_desc_t desc = {.magic_word = ESP_APP_DESC_MAGIC_WORD, .version = "v0.9.2"};
    copy_text(desc.project_name, project, sizeof(desc.project_name));
    memcpy(prefix + OTA_APP_DESC_OFFSET, &desc, sizeof(desc));
    set_profile(prefix, profile);
}

static void test_profile_switch(void)
{
    uint8_t prefix[OTA_HEADER_CHECK_LEN + 1] = {0};
    const char *panel10 = "betta-ha-panel-10.1";
    const uint32_t running_profile = betta_ota_capability_record.profile;
    const char *loss = "image removes firmware capabilities";
    const char *unknown = "unknown image capabilities";
    const char *url = "https://example.invalid/panel10.ota.bin";
    httpd_req_t req = {0};

    assert(!ota_manual_capability_change(&req));
    confirmation_header = "true";
    assert(!ota_manual_capability_change(&req));
    confirmation_header = "1";
    assert(ota_manual_capability_change(&req));
    api_ota_stream_t empty = {0};
    assert(api_ota_start_auto_url(url) == ESP_OK && !url_confirmed && url_digest_required);
    assert(ota_stream_bind_release_digest(&empty, url, url_digest_required) == ESP_ERR_INVALID_RESPONSE && !empty.verify);
    assert(api_ota_start_url(url) == ESP_OK && !url_confirmed && !url_digest_required);
    assert(ota_stream_bind_release_digest(&empty, url, url_digest_required) == ESP_OK && !empty.verify);
    make_image(prefix, panel10, 300, 399, OTA_CAP_FORMAT_V1 | OTA_CAP_ALL);
    check(prefix, panel10, 302, false, NULL, NULL);

    const uint32_t removed[] = {OTA_CAP_ETHERNET, OTA_CAP_SENSING | OTA_CAP_CAMERA, OTA_CAP_LIVE};
    for (unsigned i = 0; i < sizeof(removed) / sizeof(removed[0]); ++i)
    {
        set_profile(prefix, running_profile & ~removed[i]);
        check(prefix, panel10, 302, false, NULL, (running_profile & removed[i]) ? loss : NULL);
        check(prefix, panel10, 302, ota_manual_capability_change(&req), NULL, NULL);
    }
    set_profile(prefix, 0);
    check(prefix, panel10, 302, false, NULL, unknown);
    check(prefix, panel10, 302, true, NULL, NULL);
    const char *legacy = "67040140cfd4f10abe4179bd7034e0b82e454111ddd0faeef3dac373d10a6bb3";
    check(prefix, panel10, 302, false, legacy, (running_profile & OTA_CAP_ALL & ~OTA_CAP_SENSING) ? loss : NULL);
    check(prefix, panel10, 302, false, "0000000000000000000000000000000000000000000000000000000000000000", unknown);
    set_profile(prefix, OTA_CAP_FORMAT_V1 | UINT32_C(0x8000));
    check(prefix, panel10, 302, true, NULL, "Invalid OTA image capability descriptor");
    set_profile(prefix, running_profile);
    uint32_t short_segment = sizeof(esp_app_desc_t) + sizeof(uint32_t);
    memcpy(prefix + 28, &short_segment, sizeof(short_segment));
    check(prefix, panel10, 302, true, NULL, "Invalid OTA image capability descriptor");
    make_image(prefix, panel10, 300, 399, running_profile);
    prefix[12] ^= 1;
    check(prefix, panel10, 302, true, NULL, "chip does not match");

    make_image(prefix, names[0], 100, 199, OTA_CAP_FORMAT_V1);
    check(prefix, names[0], 103, false, NULL, (running_profile & OTA_CAP_ALL) ? loss : NULL);
    check(prefix, names[0], 103, true, NULL, NULL);
}

int main(int argc, char **argv)
{
    assert(argc == 1 || argc == 4);
    for (int image = 0; image < 3; ++image)
    {
        uint8_t prefix[OTA_HEADER_CHECK_LEN + 1] = {0};
        uint16_t minimum = image == 2 ? 300 : 100, maximum = minimum + 99;
        if (argc == 4)
        {
            FILE *file = fopen(argv[image + 1], "rb");
            assert(file && fread(prefix, 1, sizeof(prefix), file) == sizeof(prefix));
            fclose(file);
        }
        else
        {
            make_image(prefix, names[image], minimum, maximum, betta_ota_capability_record.profile);
        }
        for (int board = 0; board < 3; ++board)
        {
            check(prefix, names[board], minimum, argc == 4, NULL, board == image ? NULL : "project name");
            check(prefix, names[board], maximum, argc == 4, NULL, board == image ? NULL : "project name");
        }
        check(prefix, names[image], minimum - 1, true, NULL, "this chip is");
        check(prefix, names[image], maximum + 1, true, NULL, "this chip is");
        identity_available = false;
        check(prefix, names[image], minimum, true, NULL, "project name");
        identity_available = true;
        prefix[OTA_APP_DESC_OFFSET] ^= 1;
        check(prefix, names[image], minimum, true, NULL, "application descriptor");
    }
    test_profile_switch();
    puts("OTA: split-header identity, legacy, additive and manual profile transitions passed; no writes on rejection");
    return 0;
}
