// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
// Scenarios for test_service.cc's production worker and virtual transport.
#pragma once

// Start the production worker with the shipped file as its saved registry.
// Keep the simulated bus silent across both starts, including the retry window.
static void exercise_initial_sync_fixture(const char* path) {
    std::ifstream input(path, std::ios::binary);
    assert(input);
    persisted.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    std::vector<KnxCommunicationObject> registry;
    std::string canonical, error;
    assert(KnxParseConfiguration(persisted, registry, canonical, error, &expected_route));
    const auto& policy = expected_route.initial_sync;
    assert(policy.enabled && policy.interval_ms == 500 && policy.timeout_ms == 3000 && policy.retries == 0);
    assert(registry.size() == 302);
    std::vector<knx_address_t> expected;
    for (const auto& o : registry) {
        const bool named_readable = o.readable && o.id.compare(0, 4, "dpt_") != 0;
        assert(o.initial_read == named_readable);
        if (named_readable) expected.push_back(o.parsed_group_address);
    }
    std::sort(expected.begin(), expected.end());
    assert(expected.size() == 61 && std::adjacent_find(expected.begin(), expected.end()) == expected.end());

    sync_test = true;
    test_enabled = 1;
    knx_init();
    check_installed_registry(persisted.c_str());
    unsigned ticks = 0, completed = 0;
    iteration = [&] {
        assert(++ticks < 1000); // Bound a stalled or incomplete pass.
        assert(queue.empty() && writes.empty() && sends == reads.size());
        if (!test_online) {
            status_is("waiting_for_network");
            assert(stops == 1 && reads.size() == expected.size());
            test_online = true; // Same interface and address after link loss.
            return;
        }
        const size_t first = completed * expected.size();
        const size_t end = first + expected.size();
        assert(reads.size() <= end);
        if (reads.size() < end || test_now / 1000 - reads.back().ms < 4000) return;
        status_is("running");
        assert(starts == completed + 1 && stops == completed);
        int64_t min_gap = reads[first + 1].ms - reads[first].ms;
        for (size_t i = first; i < end; ++i) {
            assert(reads[i].address == expected[i - first]);
            if (i > first) min_gap = std::min(min_gap, reads[i].ms - reads[i - 1].ms);
        }
        assert(min_gap >= policy.interval_ms);
        for (const auto& o : registry) {
            cJSON* snapshot = knx_object(o.id.c_str());
            assert(cJSON_IsFalse(cJSON_GetObjectItem(snapshot, "live_feedback")));
            assert(cJSON_IsFalse(cJSON_GetObjectItem(snapshot, "valid")));
            assert(!cJSON_HasObjectItem(snapshot, "value") && !cJSON_HasObjectItem(snapshot, "last_command"));
            cJSON_Delete(snapshot);
        }
        std::cout << (completed ? "Reconnect" : "Cold start") << " (virtual clock): "
                  << end - first << " distinct reads, min gap " << min_gap
                  << " ms, first to last " << reads.back().ms - reads[first].ms
                  << " ms, silent tail " << test_now / 1000 - reads.back().ms
                  << " ms, no retries or writes\n";
        if (++completed == 2) throw Done{};
        test_online = false;
    };
    try { test_worker(nullptr); } catch (const Done&) {}
    assert(completed == 2);
}

static void exercise_initial_sync() {
    sync_test = true;
    test_enabled = 1;
    std::string media = kKnxDefaultConfiguration;
    media.replace(media.find("3671"), 4, "3672");
    media.replace(media.find("224.0.23.12"), 11, "224.0.23.13");
    auto configuration = [&](const char* policy, const char* objects) {
        std::string json = media;
        json.replace(json.find("[]"), 2, objects);
        json.insert(1, std::string("\"initial_sync\":") + policy + ",");
        return json;
    };
    const char* small = R"([
        {"id":"late","name":"Late","group_address":"1/0/2","datapoint_type":"DPT-1.001","readable":true,"writable":true,"initial_read":true},
        {"id":"early","name":"Early","group_address":"1/0/3","datapoint_type":"DPT-1.001","readable":true,"writable":false,"initial_read":true},
        {"id":"mirror","name":"Mirror","group_address":"1/0/1","datapoint_type":"DPT-1.001","readable":true,"writable":false},
        {"id":"first","name":"First","group_address":"1/0/1","datapoint_type":"DPT-1.001","readable":true,"writable":false,"initial_read":true},
        {"id":"alias","name":"Alias","group_address":"1/0/1","datapoint_type":"DPT-1.001","readable":true,"writable":false,"initial_read":true},
        {"id":"user","name":"User","group_address":"1/0/4","datapoint_type":"DPT-1.001","readable":false,"writable":true}
    ])";
    persisted = configuration(R"({"enabled":true,"interval_ms":200,"timeout_ms":1200,"retries":2})", small);
    knx_init();
    char error[200]{};
    auto install = [&](const std::string& json) {
        assert(knx_configure(json.c_str(), error, sizeof(error)));
    };
    auto publish = [](unsigned sub, knx_command_t command, bool own = false, bool malformed = false) {
        knx_telegram_t t{};
        t.source = own ? source : 0x1102;
        t.destination = knx_group_address(1, 0, sub);
        t.command = command;
        t.data_length = malformed ? 2 : 1; // Only one byte is valid for DPT-1.001.
        callback(&t, nullptr); // false is valid feedback.
    };
    auto check_feedback = [](const char* id, bool live, bool cached) {
        cJSON* o = knx_object(id);
        assert(o && !cJSON_HasObjectItem(o, "last_command"));
        assert(!!cJSON_IsTrue(cJSON_GetObjectItem(o, "live_feedback")) == live);
        assert(!!cJSON_IsTrue(cJSON_GetObjectItem(o, "valid")) == cached);
        if (cached) assert(cJSON_IsFalse(cJSON_GetObjectItem(o, "value")));
        else assert(!cJSON_HasObjectItem(o, "value") && !cJSON_HasObjectItem(o, "last_update_ms"));
        cJSON_Delete(o);
        uint32_t cursor = 0;
        std::string key = std::string("knx:") + id;
        assert(knx_widget_read(key.c_str(), KNX_TILE_BINARY, nullptr, nullptr, &cursor, &scratch) == KNX_VIEW_UPDATED);
        assert(!strcmp(scratch.state, live ? "off" : "unavailable"));
    };
    esp_netif_t other_interface{};
    auto replacement = configuration(R"({"enabled":true,"interval_ms":800,"retries":0})", small);
    replacement.replace(replacement.find("1/0/2"), 5, "1/0/0");

    // Each checkpoint waits for exactly this many read attempts, then optionally
    // requires the same count for additional idle ticks. Commands always run in
    // the worker; a checkpoint is invoked just before its queue wait returns.
    struct Checkpoint { size_t count; unsigned idle_ticks; std::function<void()> action; };
    std::deque<Checkpoint> checks{
        {0, 0, [&] {
            status_is("running");
            publish(3, KNX_COMMAND_WRITE); // No initial read needed for this address.
            assert(knx_command("user", nullptr, "on", true, error, sizeof(error)));
            assert(knx_command("user", nullptr, "off", true, error, sizeof(error)));
            enqueue_at_timeout = true;
        }},
        {0, 0, [&] { assert(queue.size() == 2 && writes.empty()); }},
        {0, 0, [&] { assert(writes.size() == 1 && writes.back().data.back() == 1); }},
        {0, 0, [&] { assert(writes.size() == 2 && writes.back().data.back() == 0); }},
        {1, 0, [&] {
            assert(reads.back().address == 0x0801);
            // Leave aliases unanswered until the next read to catch duplicate requests.
            fail_send = true;
        }},
        {2, 0, [&] {
            assert(reads.back().address == 0x0802);
            fail_send = false;
            publish(1, KNX_COMMAND_RESPONSE);
            for (const char* id : {"first", "alias", "mirror", "early"}) check_feedback(id, true, true);
            publish(2, KNX_COMMAND_RESPONSE, true);
            publish(2, KNX_COMMAND_RESPONSE, false, true);
            check_feedback("late", false, false);
        }},
        {4, 20, [&] {
            for (size_t i : {2u, 3u}) {
                assert(reads[i].address == 0x0802 && reads[i].ms - reads[i-1].ms >= 1200);
            }
            cJSON* status = knx_status();
            assert(cJSON_GetNumberValue(cJSON_GetObjectItem(status, "sent")) == 5); // Two writes and three reads.
            assert(cJSON_GetNumberValue(cJSON_GetObjectItem(status, "rejected")) == 2); // Failed send and malformed reply.
            cJSON_Delete(status);
            check_feedback("late", false, false);
            publish(2, KNX_COMMAND_RESPONSE); // Still accepted after retries run out.
            check_feedback("late", true, true);
            ++test_ip;
        }},
        {5, 0, [&] {
            assert(reads.back().address == 0x0801);
            check_feedback("late", false, true); // Old commissioning value cannot satisfy a new route.
            active_interface = &other_interface; // Same IP, new interface while the second read is due.
        }},
        {6, 0, [&] {
            assert(reads.back().address == 0x0801);
            test_online = false;
        }},
        {6, 3, [&] { status_is("waiting_for_network"); test_online = true; test_ip = 0; }},
        {6, 3, [&] { status_is("waiting_for_network"); test_ip = 3; }},
        {7, 0, [&] {
            assert(reads.back().address == 0x0801);
            install(replacement); // Revoke the old cursor before its second read.
            publish(1, KNX_COMMAND_RESPONSE); // Old transport cannot seed the new registry.
        }},
        {8, 0, [&] {
            assert(reads.back().address == 0x0800);
            check_feedback("first", false, false);
            ++test_ip; // A rapid rebind must preserve pacing.
        }},
        {9, 0, [&] {
            assert(reads.back().address == 0x0800 && reads[8].ms - reads[7].ms >= 800);
            assert(knx_enable(false, error, sizeof(error)));
        }},
        {9, 20, [&] {
            status_is("disabled");
            install(configuration(R"({"enabled":false})", small));
            assert(knx_enable(true, error, sizeof(error)));
        }},
    };

    int64_t installed_ms = 0, last_reply_ms = 0;
    size_t replied = 0;
    bool respond = false;
    size_t previous = 9;
    for (unsigned count : {4u, 512u}) {
        checks.push_back({previous, 20, [&, count] {
            status_is("running");
            std::string full = registry_fixture(512, configuration(R"({"enabled":true,"interval_ms":200,"retries":0})", "[]"));
            for (unsigned i = 0; i < count; ++i) {
                const unsigned index = i * 511 / (count - 1);
                full.insert(full.find("\"id\":\"point-" + std::to_string(index) + "\""), "\"initial_read\":true,");
            }
            install(full);
            installed_ms = test_now / 1000;
            replied = reads.size();
            respond = true;
        }});
        checks.push_back({previous + count, 20, [&, count, previous] {
            for (unsigned i = 0; i < count; ++i) {
                assert(reads[previous + i].address == 0x0800 + i * 511 / (count - 1));
            }
            assert(reads.back().ms - reads[previous].ms == (count - 1) * 200);
            assert(replied == previous + count && last_reply_ms == reads.back().ms + 200);
            std::cout << count << "/512 selected: first/last read " << reads[previous].ms - installed_ms
                      << "/" << reads.back().ms - installed_ms << " ms, last feedback "
                      << last_reply_ms - installed_ms << " ms after installation (virtual clock)\n";
            if (count == 4) check_feedback("point-1", false, false);
            respond = false;
        }});
        previous += count;
    }
    // Interrupt a default-paced pass with an explicit write and read. Only
    // the external response can satisfy the outstanding feedback role.
    checks.push_back({previous, 0, [&] {
        install(configuration(R"({"enabled":true})", small));
    }});
    checks.push_back({previous + 1, 0, [&] {
        assert(reads.back().address == 0x0801);
        publish(1, KNX_COMMAND_RESPONSE);
        assert(knx_command("late", nullptr, "on", true, error, sizeof(error)));
        assert(knx_command("late", nullptr, nullptr, false, error, sizeof(error)));
    }});
    checks.push_back({previous + 2, 0, [&] {
        assert(writes.size() == 3 && writes.back().address == 0x0802);
        assert(reads.back().address == 0x0802 && reads.back().ms - reads[previous].ms < 500);
        cJSON* o = knx_object("late");
        assert(cJSON_IsTrue(cJSON_GetObjectItem(o, "last_command")));
        assert(!cJSON_IsTrue(cJSON_GetObjectItem(o, "live_feedback")));
        cJSON_Delete(o);
        publish(2, KNX_COMMAND_RESPONSE);
        o = knx_object("late");
        assert(cJSON_IsTrue(cJSON_GetObjectItem(o, "last_command")));
        assert(cJSON_IsTrue(cJSON_GetObjectItem(o, "live_feedback")));
        assert(cJSON_IsFalse(cJSON_GetObjectItem(o, "value")));
        cJSON_Delete(o);
    }});
    checks.push_back({previous + 3, 0, [&] {
        assert(reads.back().address == 0x0803 && reads.back().ms - reads[previous].ms == 600);
    }});
    checks.push_back({previous + 4, 20, [&] {
        assert(reads.back().address == 0x0803 && reads.back().ms - reads[previous + 2].ms == 3000);
        check_feedback("early", false, false);
    }});
    unsigned ticks = 0;
    iteration = [&] {
        if (checks.empty()) throw Done{};
        if (respond && reads.size() > replied) {
            // Model a responder exactly one worker tick after each read.
            const auto& request = reads[replied++];
            last_reply_ms = test_now / 1000;
            assert(last_reply_ms - request.ms == 200);
            knx_telegram_t t{};
            t.source = 0x1102;
            t.destination = request.address;
            t.command = KNX_COMMAND_RESPONSE;
            t.data_length = 1;
            callback(&t, nullptr);
            const auto id = "point-" + std::to_string(request.address - 0x0800);
            check_feedback(id.c_str(), true, true);
        }
        auto& next = checks.front();
        assert(++ticks < 1200 && reads.size() <= next.count);
        if (reads.size() != next.count) return;
        if (next.idle_ticks) { --next.idle_ticks; return; }
        next.action();
        checks.pop_front();
    };
    try { test_worker(nullptr); } catch (const Done&) {}
    assert(checks.empty() && writes.size() == 3 && reads.size() == previous + 4);
    for (size_t i = 1; i < previous; ++i) assert(reads[i].ms - reads[i-1].ms >= 200);
}
