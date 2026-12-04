/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 */
/** @file
 * @brief Inspect JPEG frame headers before choosing a still-image decoder.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** @brief Read the first frame before the first scan, skipping metadata by segment length. */
static inline bool cover_jpeg_find_sof(const uint8_t *buf, size_t len, uint8_t *marker_out, uint16_t *width_out, uint16_t *height_out,
                                       uint8_t *components_out)
{
    if (buf == NULL || len < 4 || buf[0] != 0xFF || buf[1] != 0xD8)
    {
        return false;
    }

    size_t pos = 2;
    while (pos < len)
    {
        while (pos < len && buf[pos] != 0xFF)
        {
            pos++;
        }
        while (pos < len && buf[pos] == 0xFF)
        {
            pos++;
        }
        if (pos >= len)
        {
            break;
        }

        uint8_t marker = buf[pos++];
        if (marker == 0xD9 || marker == 0xDA)
        {
            break;
        }
        if ((marker >= 0xD0 && marker <= 0xD7) || marker == 0x01)
        {
            continue;
        }
        if (len - pos < 2)
        {
            break;
        }

        uint16_t seg_len = ((uint16_t) buf[pos] << 8) | buf[pos + 1];
        if (seg_len < 2 || seg_len > len - pos)
        {
            break;
        }

        bool is_sof = (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC);
        if (is_sof)
        {
            if (seg_len < 8)
            {
                return false;
            }
            if (marker_out != NULL)
            {
                *marker_out = marker;
            }
            if (height_out != NULL)
            {
                *height_out = ((uint16_t) buf[pos + 3] << 8) | buf[pos + 4];
            }
            if (width_out != NULL)
            {
                *width_out = ((uint16_t) buf[pos + 5] << 8) | buf[pos + 6];
            }
            if (components_out != NULL)
            {
                *components_out = buf[pos + 7];
            }
            return true;
        }

        pos += seg_len;
    }

    return false;
}

/** @brief SOF1 and SOF2 are supported by stb_image but rejected by the P4 SOF0-only decoder. */
static inline bool cover_jpeg_software_only(const uint8_t *buf, size_t len)
{
    uint8_t marker;
    return cover_jpeg_find_sof(buf, len, &marker, NULL, NULL, NULL) && (marker == 0xC1 || marker == 0xC2);
}
