# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Compile the production boot query and updater against the host's fake ESP-Hosted RPCs."""
from pathlib import Path

source = (Path(__file__).resolve().parents[2] / "main/net/wifi_mgr.c").read_text(encoding="utf-8")


def emit(first, last):
    start = source.index(first)
    end = source.index("\n}", source.index(last, start)) + 2
    print(f'#line {source.count(chr(10), 0, start) + 1} "main/net/wifi_mgr.c"')
    print(source[start:end])


print(source[source.index("#  ifdef EH_HOST_CP_OTA_CHUNK_MAX"):source.index("static EventGroupHandle_t s_hosted_event_group")])
emit("static uint32_t hosted_version_pack(", "void wifi_mgr_run_deferred_c6_update(void)")
emit("static esp_err_t wifi_mgr_init_hosted_transport(void)", "wifi_mgr_init_hosted_transport(void)")
