// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Included by test_service.cc to exercise the real worker and JSON encoder.
static void preview_fixture(int count) {
    assert(count == 20 || count == 302 || count == 512);
    expected_route.multicast_address = "224.0.23.12";
    expected_route.port = 3671;
    persisted = registry_fixture(count);
    uint8_t watch[KNX_MAX_OBJECTS / 8] = {};
    for (int index : {0, 1, count - 1}) {
        watch[index / 8] |= 1 << (index % 8);
        size_t start = persisted.find("\"point-" + std::to_string(index) + "\"");
        persisted.replace(persisted.find("DPT-1.001", start), 9, "DPT-5.001");
        if (index == count - 1) {
            size_t address = persisted.find("\"1/", start) + 1;
            persisted.replace(address, persisted.find('"', address) - address, "1/0/1");
        }
    }
    test_enabled = 1;
    knx_init();
    // Capture unformatted response bytes and cumulative cJSON allocations per request.
    // This upper bound includes every print buffer, even those freed during growth.
    auto emit = [&](const char *phase, int offset, uint32_t since, bool directory = false) {
        cJSON_Hooks hooks{page_allocate, page_free};
        cJSON_InitHooks(&hooks);
        requested_bytes = 0;
        cJSON *page = directory ? knx_objects(offset, 20) : knx_preview(offset, watch, since);
        char *body = cJSON_PrintUnformatted(page);
        assert(body);
        std::cout << phase << '\t' << offset << '\t' << requested_bytes << '\t' << body << '\n';
        cJSON_free(body);
        cJSON_Delete(page);
        assert(!live_allocations);
        cJSON_InitHooks(nullptr);
    };
    uint32_t cursor = 0;
    int step = 0;
    iteration = [&]() {
        char error[160];
        switch (step++) {
        case 0: {
            status_is("running");
            uint8_t all[sizeof(watch)];
            memset(all, 255, sizeof(all));
            for (int i = 0; i < count; i += 20) {
                emit("before", i, 0, true);
                cJSON *page = knx_preview(i, all, 0);
                assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(page, "updates")) == std::min(20, count - i));
                assert(cJSON_GetObjectItemCaseSensitive(page, "next_offset")->valueint == std::min(i + 20, count));
                cJSON_Delete(page);
            }
            emit("initial", 0, 0);
            cursor = knx_widget_revision();
            knx_telegram_t report{};
            report.source = 0x1102;
            report.destination = 0x0801;
            report.command = KNX_COMMAND_RESPONSE;
            report.data_length = 2;
            report.data[1] = 158;
            callback(&report, nullptr);
            for (int i = 0; i < count; i += 20) emit("after", i, 0, true);
            emit("delta", 0, cursor);
            emit("second", 0, cursor);
            cursor = knx_widget_revision();
            emit("idle", 0, cursor);
            report.destination = 0x0802;
            report.data_length = 1;
            callback(&report, nullptr);
            emit("unrelated", 0, cursor);
            assert(!sends && reads.empty() && writes.empty());
            assert(knx_command("point-0", nullptr, "0", true, error, sizeof(error)));
            break;
        }
        case 1:
            emit("command", 0, cursor);
            cursor = knx_widget_revision();
            test_online = false;
            break;
        case 2:
            emit("offline", 0, cursor);
            test_online = true;
            break;
        case 3: {
            status_is("running");
            emit("reconnected", 0, cursor);
            cursor = knx_widget_revision();
            knx_telegram_t zero{};
            zero.source = 0x1102;
            zero.destination = 0x0801;
            zero.command = KNX_COMMAND_RESPONSE;
            zero.data_length = 2;
            callback(&zero, nullptr);
            emit("fresh", 0, cursor);
            cJSON *wrapped = knx_preview(0, watch, UINT32_MAX);
            assert(cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(wrapped, "updates")) == 3);
            cJSON_Delete(wrapped);
            assert(knx_configure(registry_fixture(20).c_str(), error, sizeof(error)));
            break;
        }
        default:
            emit("replaced", 0, cursor);
            assert(sends == 1 && reads.empty() && writes.size() == 1);
            throw Done{};
        }
    };
    try { test_worker(nullptr); } catch (const Done&) {}
}
