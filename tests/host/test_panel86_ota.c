/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
/* Exercise the real upload path without writing any device. Optional arguments are built BINs. */
#include "api/ota_transfer.h"
#include "util/ota_chip_rev.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

_Static_assert(OTA_APP_DESC_OFFSET == 32 && OTA_HEADER_CHECK_LEN == 288, "ESP image ABI");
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

static size_t copy_text(char *dst, const char *src, size_t cap)
{
    size_t n = strlen(src);
    assert(n < cap);
    memcpy(dst, src, n + 1);
    return n;
}

#define strlcpy copy_text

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

static void check(const uint8_t *prefix, int board, uint16_t revision, bool accepted)
{
    api_ota_stream_t stream = {.partition = &slot, .total = OTA_HEADER_CHECK_LEN + 1};
    copy_text(running.project_name, names[board], sizeof(running.project_name));
    chip.revision = revision;
    begins = writes = 0;
    written = 0;
    assert(ota_stream_write_checked(&stream, prefix, OTA_HEADER_CHECK_LEN - 1) == ESP_OK);
    assert(!stream.header_checked && !begins && !writes);
    esp_err_t err = ota_stream_write_checked(&stream, prefix + OTA_HEADER_CHECK_LEN - 1, 2);
    if (accepted)
    {
        assert(err == ESP_OK && stream.header_checked && begins == 1 && writes == 2 && written == stream.total);
    }
    else
    {
        assert(err == ESP_ERR_INVALID_RESPONSE && stream.error[0] && !stream.header_checked && !begins && !writes);
    }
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
            prefix[0] = ESP_IMAGE_HEADER_MAGIC;
            prefix[15] = minimum & 255;
            prefix[16] = minimum >> 8;
            prefix[17] = maximum & 255;
            prefix[18] = maximum >> 8;
            esp_app_desc_t desc = {.magic_word = 0xabcd5432, .version = "test"};
            copy_text(desc.project_name, names[image], sizeof(desc.project_name));
            memcpy(prefix + OTA_APP_DESC_OFFSET, &desc, sizeof(desc));
        }
        for (int board = 0; board < 3; ++board)
        {
            check(prefix, board, minimum, board == image);
            check(prefix, board, maximum, board == image);
        }
        check(prefix, image, minimum - 1, false);
        check(prefix, image, maximum + 1, false);
        identity_available = false;
        check(prefix, image, minimum, false);
        identity_available = true;
        prefix[OTA_APP_DESC_OFFSET] ^= 1;
        check(prefix, image, minimum, false);
    }
    puts("OTA: 30 split-header board/revision/identity cases passed, zero writes on rejection");
    return 0;
}
