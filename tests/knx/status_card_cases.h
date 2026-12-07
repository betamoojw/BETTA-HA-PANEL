// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
// Run against the real service and the host driver's fake NVS and transport.
static void check_status_counters(const cJSON *status, unsigned rejected) {
    for (const char *key : {"sent", "received", "last_received_ms", "rejected"}) {
        const auto *field = cJSON_GetObjectItemCaseSensitive(status, key);
        assert(cJSON_IsNumber(field) && field->valuedouble == (!strcmp(key, "rejected") ? rejected : 0));
    }
}

// Independent processes reproduce identical public counters with different causes.
static int exercise_rejected_counters(const std::string &scenario) {
    const bool bad_frame = scenario == "--status-rejected-frame";
    const bool revoked = scenario == "--status-rejected-revoked";
    assert(bad_frame || revoked || scenario == "--status-rejected-transport");
    char error[160]{};
    expected_route = {"224.0.23.12", 3671, knx_physical_address(15, 15, 199), {}, "KNX-IP-Interface"};
    persisted = kKnxDefaultConfiguration;
    persisted.replace(persisted.find("[]"), 2,
        R"([{"id":"lamp","name":"Lamp","group_address":"1/0/1","datapoint_type":"DPT-1.001","readable":true,"writable":false}])");
    sync_test = true;
    test_enabled = 1;
    knx_init();
    unsigned step = 0;
    iteration = [&] {
        status_is("running");
        if (step == 0) {
            auto *status = knx_status();
            check_status_counters(status, 0);
            cJSON_Delete(status);
            if (bad_frame) {
                knx_telegram_t frame{};
                frame.source = knx_physical_address(1, 1, 2);
                frame.destination = knx_group_address(1, 0, 1);
                frame.command = KNX_COMMAND_RESPONSE;
                frame.data_length = 2; // DPT-1.001 expects one byte.
                callback(&frame, nullptr);
                callback(&frame, nullptr);
            } else {
                fail_send = !revoked;
                for (int i = 0; i < 2; ++i)
                    assert(knx_command("lamp", nullptr, nullptr, false, error, sizeof(error)));
                if (revoked) {
                    assert(knx_enable(false, error, sizeof(error)) && knx_enable(true, error, sizeof(error)));
                }
            }
        } else if (step == 2) {
            knx_service_info_t info{};
            assert(knx_service_try_info(&info));
            assert(!!info.last_error[0] == fail_send);
            assert(reads.size() == (fail_send ? 2u : 0u));
            assert(knx_enable(false, error, sizeof(error)) && knx_enable(true, error, sizeof(error)));
        } else if (step == 3) {
            auto *status = knx_status();
            check_status_counters(status, 2);
            assert(!*cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(status, "last_error")));
            cJSON_Delete(status);
            throw Done{};
        }
        ++step;
    };
    try { test_worker(nullptr); } catch (const Done &) {}
    return 0;
}

static int exercise_status_card(const std::string &scenario) {
    if (scenario.rfind("--status-rejected-", 0) == 0)
        return exercise_rejected_counters(scenario);
    char error[160]{};
    knx_service_info_t info{};
    assert(!knx_service_try_info(nullptr));
    if (scenario == "--status-boot") {
        // Value from the first process after committing off. All service globals are fresh.
        unsigned saved = 255;
        assert(std::cin >> saved && saved == 0);
        test_enabled = static_cast<uint8_t>(saved);
        persisted = kKnxDefaultConfiguration;
        knx_init();
        assert(test_worker && knx_service_try_info(&info));
        assert(info.configuration_valid && !info.enabled && !strcmp(info.state, "disabled"));
        assert(!starts && !sends);
        return 0;
    }
    if (scenario == "--status-invalid") {
        test_enabled = 1;
        persisted = "{}";
        knx_init();
        assert(test_worker && knx_service_try_info(&info));
        assert(info.enabled && !info.configuration_valid && !strcmp(info.state, "error"));
        assert(info.last_error[0] && !info.media_type[0] && !info.interface_identifier[0]);
        assert(!info.physical_address[0] && !info.multicast_address[0] && info.udp_port == 0);
        assert(!starts && !sends);
        return 0;
    }
    assert(scenario == "--status-switch");
    check_busy_info = true;
    sync_test = true; // Advance in 200 ms worker ticks, including error backoff.
    persisted = kKnxDefaultConfiguration;
    knx_init();
    assert(knx_service_try_info(&info) && !info.enabled && !info.enable_session);
    const std::string label(80, 'x');
    std::string config = persisted;
    config.replace(config.find("KNX-IP-Interface"), strlen("KNX-IP-Interface"), label);
    config.replace(config.find("224.0.23.12"), strlen("224.0.23.12"), "239.2.3.4");
    config.replace(config.find("3671"), 4, "4001");
    config.replace(config.find("15.15.199"), strlen("15.15.199"), "1.2.3");
    expected_route = {"239.2.3.4", 4001, knx_physical_address(1, 2, 3), {}, label};
    assert(knx_configure(config.c_str(), error, sizeof(error)));
    assert(!knx_configure("{}", error, sizeof(error)));
    assert(knx_enable(true, error, sizeof(error)));
    assert(knx_enable(true, error, sizeof(error))); // idempotent
    const auto opened = knx_service_enable_session();
    const auto snapshot = [&](const char *state) {
        assert(knx_service_try_info(&info));
        assert(info.enable_session == knx_service_enable_session());
        assert(info.enabled == !!(info.enable_session & 1) && !strcmp(info.state, state));
        assert(info.configuration_valid && !strcmp(info.media_type, "knx_ip") && !strcmp(info.transport_mode, "routing"));
        assert(label == info.interface_identifier && !strcmp(info.multicast_address, "239.2.3.4"));
        assert(info.udp_port == 4001 && !strcmp(info.physical_address, "1.2.3") && !info.nat);
        auto *status = knx_status(), *page = knx_objects(0, 1);
        check_status_counters(status, 0);
        assert(cJSON_GetObjectItemCaseSensitive(status, "enable_session")->valuedouble == info.enable_session);
        for (auto key : {"instance", "generation", "routing_epoch"}) {
            assert(cJSON_GetObjectItemCaseSensitive(status, key)->valuedouble ==
                   cJSON_GetObjectItemCaseSensitive(page, key)->valuedouble);
        }
        cJSON_Delete(page);
        cJSON_Delete(status);
        assert(!sends && reads.empty());
    };
    assert(opened == 1);
    snapshot("starting");
    unsigned step = 0;
    iteration = [&] {
        switch (step++) {
        case 0:
            snapshot("running");
            test_online = false;
            break;
        case 1:
            snapshot("waiting_for_network");
            assert(info.enable_session == opened && stops == 1);
            test_online = true;
            break;
        case 2:
            snapshot("running");
            test_storage_failure = true;
            assert(!knx_enable(false, error, sizeof(error)) && knx_service_enable_session() == opened);
            test_storage_failure = false;
            assert(knx_enable(false, error, sizeof(error)) && knx_enable(true, error, sizeof(error)));
            snapshot("starting");
            assert(info.enable_session == opened + 2);
            break;
        case 3:
            snapshot("running");
            // Losing this IP forces a rebind. Disable just before the old socket closes.
            ++test_ip;
            during_stop = [&] { assert(knx_enable(false, error, sizeof(error))); };
            break;
        case 4:
            during_stop = {};
            snapshot("disabled");
            assert(stops == starts && starts == 3);
            assert(knx_enable(true, error, sizeof(error)));
            // A late start error belongs to the session that initiated the open.
            during_start = [&] { assert(knx_enable(false, error, sizeof(error))); };
            fail_start = true;
            break;
        case 5:
            snapshot("disabled");
            assert(!test_enabled && !info.last_error[0] && starts == 4);
            during_start = {};
            assert(knx_enable(true, error, sizeof(error)));
            break;
        case 6:
            snapshot("error");
            assert(info.last_error[0] && starts == 5);
            fail_start = false;
            break;
        case 7:
            snapshot("error"); // Preserve the error throughout this session's retry window.
            assert(starts == 5);
            assert(knx_enable(false, error, sizeof(error)));
            snapshot("disabled");
            assert(!info.last_error[0]);
            assert(knx_enable(true, error, sizeof(error)));
            break;
        case 8:
            snapshot("running"); // The new session does not inherit the previous 10 s backoff.
            assert(starts == 6 && !info.last_error[0]);
            assert(knx_enable(false, error, sizeof(error)));
            break;
        default:
            snapshot("disabled");
            throw Done{};
        }
    };
    try { test_worker(nullptr); } catch (const Done &) {}
    std::cout << unsigned(test_enabled) << '\n';
    return 0;
}
