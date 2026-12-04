/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
#include "ui/text_font.h"
#include "xiaozhi/xiaozhi_font_store.h"
#include "ui/fonts/cjk_reply_resource.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SDL_MAIN_HANDLED
#include <SDL.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "Reply font line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static bool drawable(const lv_font_t *font, uint32_t cp)
{
    lv_font_glyph_dsc_t glyph = {0};
    return lv_font_get_glyph_dsc(font, &glyph, cp, 0) &&
           !glyph.is_placeholder && glyph.adv_w && (cp == ' ' || (glyph.box_w && glyph.box_h));
}

/* Language selection must not gate chat glyphs. Test the exact roles used by
 * both speech bubbles before and after verifying the shared file at runtime. */
static void check_transcript(text_board_t board, bool installed)
{
    static const uint_least32_t basic[] = U"Hello! 请从一慢慢数到50。";
    static const uint_least32_t speech[] =
        U"现在几点了？现在是早上8点16分哦！請問現在幾點了？"
        U"你好，请帮我打开客厅的灯。已将卧室空调温度调整至26摄氏度。"
        U"请关闭窗帘，并将灯光亮度调整至百分之六十二。"
        U"当前室内温度为25.6°C，湿度为48%。"
        U"智能家居、设备联动、环境监测、语音助手。"
        U"燈光控制、智慧家庭、溫度調節、語音助理。"
        U"AI Assistant：客厅 RGB 灯光已调整至 62%。"
        U"静谧、璀璨、氛围、雾霾、燥热、舒适。";
    ui_fonts_set_board(board);
    const lv_font_t *bases[] = {ui_font_role(UI_TEXT_LABEL), ui_font_role(UI_TEXT_VALUE)};
    for (size_t i = 0; i < sizeof(bases) / sizeof(bases[0]); ++i) {
        const lv_font_t *fallback = bases[i]->fallback;
        const lv_font_t *font = ui_font_reply(bases[i]);
        CHECK((font != bases[i]) == installed);
        CHECK(font->line_height == bases[i]->line_height && font->base_line == bases[i]->base_line);
        CHECK(bases[i]->fallback == fallback);
        for (size_t j = 0; basic[j]; ++j) CHECK(drawable(font, basic[j]));
        unsigned missing = 0;
        for (size_t j = 0; speech[j]; ++j) {
            if (drawable(font, speech[j])) continue;
            ++missing;
            if (installed) fprintf(stderr, "Missing U+%04X\n", (unsigned)speech[j]);
        }
        printf("%s %s, %s: %u missing characters in sample\n",
               board == TEXT_BOARD_PANEL4 ? "720" : "1280", i == 0 ? "question" : "reply",
               installed ? "extended" : "embedded", missing);
        if (!installed) continue;
        CHECK(missing == 0);
        for (unsigned cp = 0x3400; cp <= 0x4db5; ++cp) CHECK(drawable(font, cp));
        for (unsigned cp = 0x4e00; cp <= 0x9fef; ++cp) CHECK(drawable(font, cp));
        CHECK(drawable(font, 0x1f642)); /* Emoji fallback still reachable. */

        static const char mixed[] = "请关闭窗帘，并将灯光亮度调整至百分之六十二。\n"
                                    "AI Assistant：客厅 RGB 灯光已调整至 62%。";
        lv_obj_t *label = lv_label_create(lv_screen_active());
        lv_obj_set_width(label, 240);
        lv_obj_set_style_text_font(label, font, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_label_set_text(label, mixed);
        lv_obj_update_layout(label);
        CHECK(lv_obj_get_height(label) >= 3 * font->line_height);
        CHECK(!strcmp(lv_label_get_text(label), mixed));
        lv_obj_delete(label);

        int count = ui_fonts_stats().instances;
        for (int j = 0; j < 100; ++j) CHECK(ui_font_reply(bases[i]) == font);
        CHECK(ui_fonts_stats().instances == count && count <= UI_FONT_MAX_INSTANCES);
    }
}

static void check_reinstall(lv_obj_t *label)
{
    const lv_font_t *bases[] = {ui_font_role(UI_TEXT_LABEL), ui_font_role(UI_TEXT_VALUE)};
    const lv_font_t *borrowed[] = {ui_font_reply(bases[0]), ui_font_reply(bases[1])};
    const lv_font_t *original[] = {bases[0]->fallback, bases[1]->fallback};
    for (int cycle = 0; cycle < 4; ++cycle) {
        int before = ui_fonts_stats().instances;
        CHECK(xiaozhi_font_deactivate());
        ui_font_reply_detach();
        ui_font_reply_detach(); /* An already removed file must not be closed twice. */
        int detached = ui_fonts_stats().instances;
        CHECK(detached < before);
        CHECK(lv_obj_get_style_text_font(label, 0) == borrowed[0]);
        for (int i = 0; i < 2; ++i) {
            CHECK(ui_font_reply(bases[i]) == bases[i]);
            CHECK(borrowed[i]->fallback == original[i]);
            CHECK(drawable(borrowed[i], 0x4e00)); /* Old label still safe to draw. */
        }
        if (cycle == 1) {
            /* Ordinary widgets can consume the remaining slots in between. */
            for (int px = 8; px <= 64; ++px) ui_font_emphasis(ui_font_text_px(px));
            CHECK(ui_fonts_stats().budget_hits);
            before += ui_fonts_stats().instances - detached;
        }
        /* Reverify the same file without modifying the shared test fixture. */
        xiaozhi_font_store_init();
        CHECK(xiaozhi_font_available());
        for (int i = 0; i < 2; ++i) {
            CHECK(ui_font_reply(bases[i]) == borrowed[i]);
            CHECK(bases[i]->fallback == original[i]);
            CHECK(drawable(borrowed[i], 0x9f98));
        }
        CHECK(ui_fonts_stats().instances == before && before <= UI_FONT_MAX_INSTANCES);
    }
}

int main(int argc, char **argv)
{
    CHECK(argc >= 2); lv_init(); ui_fonts_set_board(TEXT_BOARD_WIDE10);
    lv_display_t *d = lv_display_create(1280, 800);
    lv_timer_pause(lv_display_get_refr_timer(d));
    const lv_font_t *base = ui_font_role(UI_TEXT_LABEL);
    CHECK(ui_font_reply(base) == base); /* No resource: safe built-in fallback. */
    check_transcript(TEXT_BOARD_PANEL4, false);
    check_transcript(TEXT_BOARD_WIDE10, false);
    xiaozhi_font_test_paths(argv[1], CJK_REPLY_BYTES, CJK_REPLY_SHA256);
    xiaozhi_font_store_init(); CHECK(xiaozhi_font_available());
    check_transcript(TEXT_BOARD_PANEL4, true);
    check_transcript(TEXT_BOARD_WIDE10, true);
    CHECK(!ui_fonts_stats().create_failures && !ui_fonts_stats().budget_hits);
    const lv_font_t *reply = ui_font_reply(base);
    lv_obj_t *screen = lv_screen_active(); lv_obj_set_style_bg_color(screen, lv_color_hex(0x101820), 0);
    lv_obj_t *label = lv_label_create(screen); lv_obj_set_pos(label, 30, 80); lv_obj_set_width(label, 1220);
    lv_obj_set_style_text_font(label, reply, 0); lv_obj_set_style_text_color(label, lv_color_hex(0xeeeeee), 0);
    lv_label_set_text(label, "Recognized speech / AI reply\n\n今天是星期天喔，十月二十五号。\n出门记得带雨伞，看起来可能会下点雨。\n\n請攜帶雨傘，臺灣與香港的天氣預報：\n憂鬱、蘋果、鬧鐘、龍、龜、麵包。\n\nClassic Emoji  /  Otto Robot");
    lv_obj_update_layout(screen);
    lv_draw_buf_t *shot = lv_snapshot_take(screen, LV_COLOR_FORMAT_RGB888); CHECK(shot);
    if (argc > 2) {
        SDL_Surface *surface = SDL_CreateRGBSurfaceFrom(shot->data, 1280, 800, 24, shot->header.stride,
            0xff0000, 0x00ff00, 0x0000ff, 0);
        CHECK(surface && SDL_SaveBMP(surface, argv[2]) == 0); SDL_FreeSurface(surface);
    }
    lv_draw_buf_destroy(shot);
    check_reinstall(label);
    puts("Reply CJK: 20976 unified and 6582 Extension A ideographs per profile and role, "
         "fallbacks, cache reuse, live detach/reinstall and real glyph rendering passed");
    return 0;
}
