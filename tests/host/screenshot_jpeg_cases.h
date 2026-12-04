/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
static void jpeg_retry_succeeded(void)
{
    const int rows = display_h <= 2048 ? 16 : 32;
    CHECK(!status[0] && !strcmp(type, "image/jpeg") && send_calls == 1);
    CHECK(retries == 1 && strstr(capture_log, "stage=complete.packed"));
    CHECK(jpeg_calls == (display_h + rows - 1) / rows && jpeg_rows == (unsigned)display_h);
    CHECK(dma_bytes == (size_t)display_w * rows * 4 + 4096);
    /* Joined dimensions, 4:4:4 restart interval and EOI of the structural fixture. */
    CHECK(body_len > 53 && be16(body + 17) == (unsigned)display_h && be16(body + 19) == (unsigned)display_w &&
          body[31] == 255 && body[32] == 0xdd && be16(body + 35) == ((unsigned)display_w + 7) / 8 * (rows / 8) &&
          body[body_len - 2] == 255 && body[body_len - 1] == 217);
    clean();
}

#if SOC_JPEG_ENCODE_SUPPORTED
static void fragmented_jpeg_cases(void)
{
    /* Panel10 samples at first capture. Model the observed largest hole late
     * in allocation, not a global limit that would shrink JPEG output first.
     * A reported 122880-byte hole didn't satisfy the aligned final band.
     * The DMA case models fragmentation persisting after overlay release. */
    const struct {
        size_t largest, free;
        const char *stage;
    } samples[] = {
        {122880, 964240, "stage=frame.allocate band=24"},
        {118784, 913788, "stage=top.allocate band=25"},
        {159744, 844656, "stage=top.allocate band=25"},
        {96256, 320756, "stage=complete band=25"}
    };
    for (unsigned i = 0; i < sizeof(samples) / sizeof(samples[0]); ++i) {
        reset(); display_w = 1280; display_h = 800;
        opaque_cover = i == 2; popup = i == 1 || i == 3;
        const bool dma = i == 3;
        fragment_at = 1048576 + (i == 0 ? 24 : 25) * 122880;
        fragmented_limit = samples[i].largest;
        fragment_after_capture = dma;
        total_limit = fragment_at + (dma ? 163840 : 0) + samples[i].free;
        if (i == 0) fail_alloc_at = 26; /* Output and 24 aligned bands already held. */
        CHECK(invoke(1) == ESP_OK);
        char sample[80];
        snprintf(sample, sizeof(sample), "psram_free=%zu psram_largest=%zu", samples[i].free, samples[i].largest);
        CHECK(strstr(first_capture_log, samples[i].stage) && strstr(first_capture_log, sample));
        printf("JPEG %s largest=%zu: HTTP %s peak=%zu retry_peak=%zu DMA=%zu\n",
               samples[i].stage, fragmented_limit, status[0] ? status : "200", peak_bytes, retry_peak_bytes, dma_bytes);
        if (LV_USE_LZ4_INTERNAL) {
            jpeg_retry_succeeded();
            CHECK(diag_logs == 2 && lock_calls == (dma ? 4 : 3) && unlock_calls == lock_calls);
            CHECK(dma_calls == (dma ? 2 : 1) && retry_peak_bytes < 2610460);
            CHECK(strstr(first_capture_log, dma ? "wait_us=5000 hold_us=15100" : "wait_us=2500 hold_us=0"));
            CHECK(strstr(capture_log, "wait_us=5000") && strstr(capture_log, opaque_cover ? "hold_us=15100" : "hold_us=30100"));
            /* Include the failed attempt in capture time. Each codec call
             * costs 200 us, the send 1500 us and the final log 5000 us. */
            snprintf(sample, sizeof(sample), "capture %d ms, encode 10 ms, send 1 ms", (int)((fake_us - 16500) / 1000));
            CHECK(strstr(jpeg_log, sample));
        } else {
            CHECK(!retries && diag_logs == 1 && !body_len && !strcmp(status, "500 Internal Server Error"));
        }
        clean();
    }
}

static void jpeg_failure_cases(void)
{
    reset(); change_geometry = true;
    CHECK(invoke(1) == ESP_OK && !strcmp(status, "500 Internal Server Error") && !retries && !render_calls);
    clean();
    for (int call = 1; call <= 2; ++call) {
        reset(); fail_lock_at = call;
        CHECK(invoke(1) == ESP_OK && !strcmp(status, "503 Service Unavailable") && !retries && !body_len);
        clean();
    }
#if LV_USE_LZ4_INTERNAL
    /* Short DMA allocations also need to be released before recapture.
     * The last band is partial; tall screens must fit the fixed band table. */
    const int heights[] = {799, 2048, 2049, 4096};
    for (unsigned i = 0; i < sizeof(heights) / sizeof(heights[0]); ++i) {
        reset(); display_w = i ? 32 : 1280; display_h = heights[i]; popup = true; short_dma_at = 1;
        CHECK(invoke(1) == ESP_OK && dma_calls == 2);
        jpeg_retry_succeeded();
    }
    /* Reject every allocation of the retry in turn, including partially
     * populated packed pools, the second output, overlay and DMA. */
    reset(); display_w = 1280; display_h = 800; fail_alloc_at = 1;
    CHECK(invoke(1) == ESP_OK);
    jpeg_retry_succeeded();
    const int count = heap_calls;
    for (int i = 2; i <= count; ++i) {
        reset(); display_w = 1280; display_h = 800; fail_alloc_at = 1; fail_again_at = i;
        CHECK(invoke(1) == ESP_OK && !strcmp(status, "500 Internal Server Error") && !body_len);
        CHECK(retries == 1 && send_calls == 1 && !jpeg_calls);
        clean();
    }
    reset(); display_w = 1280; display_h = 800; largest_limit = 81920;
    CHECK(invoke(1) == ESP_OK && !strcmp(status, "500 Internal Server Error") && !body_len);
    CHECK(retries == 1 && dma_bytes == 86016 && !jpeg_calls && strstr(jpeg_log, "DMA allocation"));
    clean();
    for (int call = 2; call <= 3; ++call) {
        reset(); display_w = 1280; display_h = 800; fail_alloc_at = 26; fail_lock_at = call;
        CHECK(invoke(1) == ESP_OK && !strcmp(status, "503 Service Unavailable") && !body_len);
        CHECK(retries == 1 && unlock_calls == call - 1 && !render_calls);
        clean();
    }
#endif
}
#endif
