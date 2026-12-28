# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Guition bench probes. Keep only evidence needed for request and memory checks."""
from http.client import HTTPConnection, HTTPException
from ipaddress import IPv4Address, IPv4Network
import json
import math
import re


PATHS = {
    "version": "/api/version",
    "tasks": "/api/version?tasks=1",
    "diagnostics": "/api/ha/diagnostics",
    "clock": "/api/settings?time_only=1",
    "energy": "/api/ha/energy",
    "ota": "/api/ota/status",
}
MAX_BYTES = 128 * 1024
PROJECT = "betta-ha-panel-s3"
BOARD = "Guition ESP32-S3-4848S040"
KINDS = ("energy_config", "energy_preferences", "energy_statistics", "command", "weather")
TASKS = ("ha_client", "websocket_task", "httpd", "ha_cover")


class ProbeError(Exception):
    """Safe to include in the trace. Never pass through a body or transport error."""


def identify_board(version: dict):
    """Verify the public identity before sending credentials on other probes."""
    if (version.get("project") != PROJECT or version.get("board") != BOARD
            or (version.get("screen_w"), version.get("screen_h")) != (480, 480)):
        raise ProbeError("wrong_board")


def identify(version: dict, ota: dict):
    identify_board(version)
    if (version.get("ota_image_state") != "valid" or ota.get("running") is not False
            or ota.get("state") != "idle" or ota.get("running_partition") not in ("ota_0", "ota_1")
            or ota.get("slot_size") != 6815744):
        raise ProbeError("unexpected_ota_state")


def counter(value):
    if type(value) is not int or value < 0:
        raise ProbeError("invalid_counter")
    return value


def flag(value):
    if type(value) is not bool:
        raise ProbeError("invalid_flag")
    return value


def version_sample(data, tasks):
    identify_board(data)
    if not (re.fullmatch(r"[0-9a-f]{7,40}(?:-dirty)?", data["git_commit"])
            and re.fullmatch(r"\d\d:\d\d:\d\d", data["build_time"])
            and re.fullmatch("[a-z_]{1,24}", data["ota_image_state"])):
        raise ProbeError("invalid_version")
    sample = {key: data[key] for key in
              ("board", "project", "screen_w", "screen_h", "git_commit", "build_time", "ota_image_state")}
    sample["uptime_s"] = counter(data["uptime_s"])
    for key in ("free_heap_internal", "min_free_heap_internal", "largest_free_block_internal", "free_psram"):
        sample[key] = counter(data["memory"][key])
    if tasks:
        if not isinstance(data["tasks"], list) or not data["tasks"]:
            raise ProbeError("missing_tasks")
        stacks, counts = {}, {}
        for task in data["tasks"]:
            name = task["name"]
            if name in TASKS:
                low = counter(task["stack_free_min"])
                stacks[name] = min(low, stacks.get(name, low))
                counts[name] = counts.get(name, 0) + 1
        sample.update(stacks=stacks, stack_counts=counts)
    return sample


def project(kind, data):
    """Project a single API response. A missing counter must not look like zero."""
    if not isinstance(data, dict) or data.get("ok", True) is not True:
        raise ProbeError("invalid_response")
    if kind in ("version", "tasks"):
        return version_sample(data, kind == "tasks")
    if kind == "diagnostics":
        if "requests" not in data:
            raise ProbeError("missing_requests")
        req = data["requests"]
        if (req["failed_request"] not in (*KINDS, "none")
                or req["last_failure"] not in ("timeout", "rejected", "send", "none")):
            raise ProbeError("invalid_request_status")
        fields = ("timeouts", "rejected", "send_failures", "rx_drops", "recoveries", "busy_ms")
        sample = {key: counter(req[key]) for key in fields}
        age = req["last_success_age_ms"]
        sample.update(last_success_age_ms=None if age is None else counter(age),
                      degraded=flag(req["degraded"]), failed_request=req["failed_request"],
                      last_failure=req["last_failure"])
        return sample
    if kind == "clock":
        return dict(clock_valid=flag(data["clock_valid"]), ha_connected=flag(data["ha_connected"]),
                    ha_enabled=flag(data["ha_enabled"]), ha_epoch=counter(data["ha_epoch"]))
    if kind == "energy":
        kwh = data["from_grid_kwh"]
        if type(kwh) not in (int, float) or not math.isfinite(kwh):
            raise ProbeError("invalid_energy")
        return dict(available=flag(data["available"]), revision=counter(data["revision"]),
                    updated_unix_ms=counter(data["updated_unix_ms"]), from_grid_kwh=kwh)
    if kind == "ota":
        if data["running_partition"] not in ("ota_0", "ota_1") or data["state"] != "idle":
            raise ProbeError("unexpected_ota_state")
        return dict(state="idle", running=flag(data["running"]), running_partition=data["running_partition"],
                    slot_size=counter(data["slot_size"]))
    raise ProbeError("unknown_probe")


class Panel:
    """One explicit private IPv4 endpoint. No proxy, redirects, writes or retries."""

    def __init__(self, host: str, port: int = 80, headers: dict | None = None):
        try:
            ip = IPv4Address(host)
        except ValueError:
            raise ProbeError("invalid_address") from None
        private = ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "127.0.0.0/8")
        if str(ip) != host or not any(ip in IPv4Network(block) for block in private):
            raise ProbeError("private_ipv4_required")
        if type(port) is not int or not 1 <= port <= 65535:
            raise ProbeError("invalid_port")
        self.host, self.port = host, port
        self.headers = dict(headers or {})

    def read(self, kind: str) -> dict:
        if kind not in PATHS:
            raise ProbeError("unknown_probe")
        conn = HTTPConnection(self.host, self.port, timeout=3)
        try:
            auth = {} if kind == "version" else self.headers
            conn.request("GET", PATHS[kind], headers={**auth, "Connection": "close",
                                                      "Accept": "application/json", "Cache-Control": "no-cache"})
            with conn.getresponse() as response:
                if response.status != 200:
                    raise ProbeError(f"HTTP_{response.status}")
                raw = response.read(MAX_BYTES + 1)
                if len(raw) > MAX_BYTES:
                    raise ProbeError("response_too_large")
                return project(kind, json.loads(raw.decode("utf-8")))
        except (HTTPException, OSError):
            raise ProbeError("transport_error") from None
        except (KeyError, ValueError, TypeError, RecursionError, OverflowError):
            raise ProbeError("malformed_response") from None
        finally:
            conn.close()


def serial_event(line: str) -> dict | None:
    """Decode selected log events without copying raw serial text or entity names."""
    match = re.search(r"HA (\w+) request timed out \(id=(\d{1,10})\)", line)
    if match and match[1] in KINDS:
        return dict(event="timeout", kind=match[1], id=int(match[2]))
    match = re.search(r"BG budget=(normal|pressure|protect|critical) free_internal=(\d+) "
                      r"ws_q=(\d+)/(\d+) \(\d+%\) ws_err_streak=(\d+)", line)
    if match:
        return dict(event="budget", level=match[1], free_heap_internal=int(match[2]), ws_queue=int(match[3]),
                    ws_capacity=int(match[4]), ws_err_streak=int(match[5]))
    match = re.search(r"mem\[\w+\] int_free=(\d+) int_largest=(\d+) int_min=(\d+) heap8_free=\d+ psram_free=(\d+)", line)
    if match:
        return dict(event="memory", free_heap_internal=int(match[1]), largest_free_block_internal=int(match[2]),
                    min_free_heap_internal=int(match[3]), free_psram=int(match[4]))
    match = re.search(r"HA energy (preferences|statistics) request failed", line)
    if match:
        return dict(event="rejected", kind="energy_" + match[1])
    for marker, event in (
        ("WebSocket disconnected", "ws_disconnected"), ("WebSocket connected", "ws_connected"),
        ("HA energy preferences loaded", "energy_preferences_loaded"),
        ("HA energy statistics updated", "energy_statistics_updated"),
        ("rx queue full", "rx_drop"), ("out of memory", "out_of_memory"), ("ESP_ERR_NO_MEM", "out_of_memory"),
        ("rst:0x", "reset"), ("Guru Meditation", "panic"), ("Stack overflow", "panic"), ("abort()", "panic"),
    ):
        if marker in line:
            return dict(event=event)
    return None
