/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
static void early_panel10(void)
{
    reset();
    display_w = 1280;
    display_h = 800;
    total_limit = 2610460; /* Early Panel10 PSRAM, less than even the raw RGB frame. */
}

static void packed_cases(void)
{
    for (unsigned f = 0; f <= SOC_JPEG_ENCODE_SUPPORTED; ++f) {
        early_panel10();
#if LV_USE_LZ4_INTERNAL
        opaque_cover = true;
        CHECK(invoke(f) == ESP_OK && !status[0] && strstr(capture_log, "stage=complete.packed"));
        CHECK(lock_calls == 2 && peak_bytes <= total_limit && body_len);
        if (!f) verify_pixels(f);
        clean();
        const int count = heap_calls;
        printf("Compact %s 1280x800: peak=%zu B, largest=%zu B\n", f ? "JPEG" : "PNG", peak_bytes, largest_alloc);
        for (int i = 1; i <= count; ++i) {
            early_panel10(); opaque_cover = true; fail_alloc_at = i;
            CHECK(invoke(f) == ESP_OK);
            if (f) jpeg_retry_succeeded();
            else CHECK(!strcmp(status, "500 Internal Server Error") && !body_len);
            clean();
        }
        early_panel10(); fail_lock_at = 2;
        CHECK(invoke(f) == ESP_OK && !strcmp(status, "503 Service Unavailable") && !body_len && !retries);
        clean();
        early_panel10(); fail_render_at = 50;
        CHECK(invoke(f) == ESP_OK && !strcmp(status, "500 Internal Server Error") && !body_len && !retries);
        clean();
        early_panel10(); noise = true;
        CHECK(invoke(f) == ESP_OK && !strcmp(status, "500 Internal Server Error") && !body_len);
        CHECK(strstr(capture_log, "stage=frame.pack") && !jpeg_calls && !deflate_calls && !retries);
        clean();
        early_panel10(); fail_send_at = 1;
        CHECK(invoke(f) == ESP_FAIL && !body_len && !retries && send_calls == 1);
        clean();
        /* Retry with a blended overlay, a shorter last band and no MiB-sized hole. */
        early_panel10(); popup = true; display_h--; largest_limit = 256 * 1024;
        CHECK(invoke(f) == ESP_OK && !status[0] && body_len && strstr(capture_log, "stage=complete.packed"));
        if (!f) verify_pixels(f);
        else CHECK(jpeg_calls == 25);
        clean();
#else
        CHECK(invoke(f) == ESP_OK && !strcmp(status, "500 Internal Server Error") && !body_len);
        clean();
#endif
    }
#if LV_USE_LZ4_INTERNAL
    early_panel10();
    screenshot_frame_t frame;
    CHECK(api_screenshot_capture("PNG", &frame, SCREENSHOT_AUTO) == SCREENSHOT_OK && frame.packed);
    if (frame.packed) {
        frame.packed->lengths[frame.count - 1] = 0;
        png_output_t out = {0};
        CHECK(!encode_png(&frame, &out));
        png_output_free(&out);
        screenshot_frame_free(&frame);
        screenshot_frame_free(&frame);
    }
    clean();
#endif
}
