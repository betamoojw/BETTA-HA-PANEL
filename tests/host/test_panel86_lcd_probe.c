/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
#include "../../third_party/waveshare__esp32_p4_wifi6_touch_lcd_4b/priv_include/panel86_lcd_probe.h"
#include "esp_err.h"
#include <assert.h>
#include <string.h>

/* Synthetic bus replies. ST completes on DCS 04; JD additionally requires page-1 registers 8D and 8E. */
static const panel86_lcd_sample_t st = {
    .dcs = {0x38, 0x21, 0x1f},
    .dcs_status = ESP_OK,
    .jd_hi_status = ESP_FAIL,
    .jd_lo_status = ESP_FAIL,
};
static const panel86_lcd_sample_t jd = {
    .dcs = {0, 0, 0},
    .jd = {0x93, 0x65},
    .dcs_status = ESP_OK,
    .jd_hi_status = ESP_OK,
    .jd_lo_status = ESP_OK,
};

static void test_agreement(void)
{
    panel86_lcd_sample_t reads[] = {st, st, st, st};
    assert(panel86_lcd_identify(NULL, 0) == PANEL86_LCD_UNKNOWN);
    assert(panel86_lcd_identify(NULL, 3) == PANEL86_LCD_UNKNOWN);
    for (size_t count = 0; count < 3; ++count)
        assert(panel86_lcd_identify(reads, count) == PANEL86_LCD_UNKNOWN);
    assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_ST7703);
    assert(panel86_lcd_identify(reads, 4) == PANEL86_LCD_ST7703);
    reads[3] = jd;
    assert(panel86_lcd_identify(reads, 4) == PANEL86_LCD_UNKNOWN);
    reads[0] = reads[1] = reads[2] = jd;
    assert(panel86_lcd_identify(reads, 4) == PANEL86_LCD_JD9365DA);
    /* A uniform standard-ID response alone identifies neither controller. Independent JD registers count. */
    for (size_t i = 0; i < 3; ++i)
        memset(reads[i].dcs, 0xff, sizeof(reads[i].dcs));
    assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_JD9365DA);
    assert(panel86_lcd_identify(reads, 4) == PANEL86_LCD_UNKNOWN);
}

static void test_invalid_bytes(void)
{
    panel86_lcd_sample_t reads[] = {jd, jd, jd};
    for (int fill = 0; fill <= 255; fill += 255)
    {
        for (size_t i = 0; i < 3; ++i)
        {
            memset(reads[i].dcs, fill, sizeof(reads[i].dcs));
            memset(reads[i].jd, fill, sizeof(reads[i].jd));
        }
        assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_UNKNOWN);
    }
    for (size_t i = 0; i < 3; ++i)
    {
        reads[i] = st;
        reads[i].dcs[2] = 0x1e;
    }
    assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_UNKNOWN);
    for (size_t byte = 0; byte < sizeof(jd.jd); ++byte)
    {
        reads[0] = reads[1] = reads[2] = jd;
        reads[1].jd[byte] ^= 1;
        assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_UNKNOWN);
    }
}

static void test_transfer_failures(void)
{
    const int errors[] = {ESP_ERR_TIMEOUT, ESP_FAIL};
    for (size_t e = 0; e < sizeof(errors) / sizeof(errors[0]); ++e)
    {
        for (size_t i = 0; i < 3; ++i)
        {
            panel86_lcd_sample_t reads[] = {st, st, st};
            /* Valid-looking receive bytes must not mask a failed transfer. */
            reads[i].dcs_status = errors[e];
            assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_UNKNOWN);
            reads[0] = reads[1] = reads[2] = jd;
            reads[i].dcs_status = errors[e];
            assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_UNKNOWN);
            reads[i] = jd;
            reads[i].jd_hi_status = errors[e];
            assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_UNKNOWN);
            reads[i] = jd;
            reads[i].jd_lo_status = errors[e];
            assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_UNKNOWN);
            reads[i] = jd;
            assert(panel86_lcd_identify(reads, 3) == PANEL86_LCD_JD9365DA);
        }
    }
}

int main(void)
{
    test_agreement();
    test_invalid_bytes();
    test_transfer_failures();
    return 0;
}
