# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Exercise the HA worker's actual request paths without FreeRTOS or a network."""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests/simulator"))
from generate_panel10_lock_fixture import declaration, function

source = (ROOT / "main/ha/ha_client.c").read_text(encoding="utf-8")
parts = [
    declaration(source, r"#define HA_ENERGY_SYNC_INTERVAL_MS[^\n]+")[0],
    declaration(source, r"#define HA_ENERGY_SYNC_RETRY_MS[^\n]+")[0],
    declaration(source, r"#define HA_ENERGY_STATS_BATCH_SIZE[^\n]+")[0],
    declaration(source, r"#define HA_ENERGY_STATS_BATCH_DELAY_MS[^\n]+")[0],
    declaration(source, r"static const int64_t HA_WS_PRIORITY_BOOST_MS\s*=[^;]+;")[0],
    declaration(source, r"static const int64_t HA_WEATHER_FORECAST_RETRY_MIN_MS\s*=[^;]+;")[0],
    declaration(source, r"static const int HA_WS_RX_DRAIN_BUDGET\s*=[^;]+;")[0],
    function(source, r"char \*ha_client_energy_error_code"),
]
for name in (
    "epoch", "active", "is_connected", "get_diagnostics", "heavy_in_flight_locked", "heavy_gate_is_busy",
    "peek_message_id_locked", "mark_ws_priority_boost", "is_energy_request", "energy_in_flight_locked", "energy_due_locked", "reserve",
    "request_energy_refresh", "retry_energy_locked", "request_failed", "energy_clear_refs_locked", "energy_parse_prefs_locked",
    "energy_query_result_locked", "energy_sum_change", "energy_apply_stats_locked", "poll_requests", "cancel_requests",
    "send_current", "send_json_impl", "send_json", "send_command_for_epoch",
    "cancel_pending_response", "free_ws_msg", "enqueue_ws_text", "service_rx",
    "send_energy_query_ws", "send_energy_stats_ws",
):
    parts.append(function(source, "ha_client_" + name))

parts.append(function(source, r"\*ha_client_response_service"))
parts.append(function(source, "ha_client_send_weather_daily_forecast_ws"))
parts.append(function(source, "ha_client_call_service_with_response"))

api = (ROOT / "main/api/api_ha_diagnostics.c").read_text(encoding="utf-8")
parts.extend(function(api, name) for name in ("set_json_headers", "api_ha_diagnostics_get_handler"))
energy = (ROOT / "main/api/api_energy.c").read_text(encoding="utf-8")
parts.append(function(energy, "api_ha_energy_get_handler"))
Path(sys.argv[1]).write_text("\n\n".join(parts) + "\n", encoding="utf-8")
