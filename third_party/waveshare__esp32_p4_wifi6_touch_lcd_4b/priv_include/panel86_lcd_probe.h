/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef enum {
    PANEL86_LCD_UNKNOWN = 0,
    PANEL86_LCD_ST7703,
    PANEL86_LCD_JD9365DA,
} panel86_lcd_id_t;

typedef struct {
    uint8_t dcs[3], jd[2];
    int dcs_status, jd_hi_status, jd_lo_status;
    int reset_release_status;
} panel86_lcd_sample_t;

static inline panel86_lcd_id_t panel86_lcd_sample_id(const panel86_lcd_sample_t *sample)
{
    if (sample->dcs_status != 0 || sample->reset_release_status != 0) {
        return PANEL86_LCD_UNKNOWN;
    }
    if (sample->dcs[0] == 0x38 && sample->dcs[1] == 0x21 && sample->dcs[2] == 0x1f) {
        return PANEL86_LCD_ST7703;
    }
    if (sample->jd_hi_status == 0 && sample->jd_lo_status == 0 &&
        sample->jd[0] == 0x93 && sample->jd[1] == 0x65) {
        return PANEL86_LCD_JD9365DA;
    }
    return PANEL86_LCD_UNKNOWN;
}

/* Each sample comes from a fresh host and panel reset. DCS 04 is a module ID
 * on the JD part, so even a blank 04 can be corroborated by its silicon ID. */
static inline panel86_lcd_id_t panel86_lcd_identify(const panel86_lcd_sample_t *samples, size_t count)
{
    if (samples == NULL || count < 3) {
        return PANEL86_LCD_UNKNOWN;
    }
    panel86_lcd_id_t id = panel86_lcd_sample_id(&samples[0]);
    for (size_t i = 1; i < count; ++i) {
        if (panel86_lcd_sample_id(&samples[i]) != id ||
            memcmp(samples[0].dcs, samples[i].dcs, sizeof(samples[0].dcs)) != 0) {
            return PANEL86_LCD_UNKNOWN;
        }
    }
    return id;
}
