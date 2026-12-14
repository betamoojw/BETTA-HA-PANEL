# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Read-only transport, bench validation and allowlisted evidence projection."""
import base64
from getpass import getpass
from hashlib import sha256
from http.client import HTTPConnection, HTTPException
from ipaddress import IPv4Address, IPv4Network
import json
import os
import re

from dvt_cases import FIELDS, INTERFACES, NATIVE_WIFI, PROJECTS, RELAYS, SERVICES, WIRED

VERSION = "/api/version"
NETWORK = "/api/settings?network_only=1"
SETTINGS = "/api/settings"
LAYOUT = "/api/layout"
KNX_CONFIG = "/api/knx/config"
KNX = "/api/knx"
OBJECTS = "/api/knx/objects?offset=0"
IO = "/api/board/io"
TASKS = VERSION + "?tasks=1"
PATHS = (VERSION, NETWORK, SETTINGS, LAYOUT, KNX_CONFIG, KNX, OBJECTS, IO, TASKS)
MAX_SIZE = 2 * 1024 * 1024


class Blocked(Exception):
    """Insufficient evidence, wrong target or invalid input. Never include response bodies."""


class Unreachable(Exception):
    """Only transient connectivity errors may be retried."""


class Failed(Exception):
    """A conclusive observation violates a bench invariant."""


def require(condition, reason):
    if not condition:
        raise Blocked(reason)


def digest(value):
    return sha256(json.dumps(value, sort_keys=True, separators=(",", ":")).encode()).hexdigest()


def address(config, via):
    if via in ("ap", "backup_ap"):
        return config[via]
    interface, _, mode = via.partition("_")
    return config[interface][mode or "dhcp"]["ip"]


def private_ip(value):
    ip = IPv4Address(value)
    require(str(ip) == value and any(ip in IPv4Network(block) for block in
            ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")), "private_ipv4_required")
    return ip


def check_rejection(record):
    """Verify the operator's sanitized response fragment, never a request or HAR."""
    require(set(record) == {"status", "body"} and isinstance(record["body"], dict), "invalid_rejection_record")
    body = record["body"]
    if not (record["status"] == 400 and body.get("ok") is False and body.get("field") == "wifi.ipv4.netmask"
            and body.get("error") == "invalid_netmask"):
        raise Failed("unexpected_rejection_response")
    return dict(status=400, field="wifi.ipv4.netmask", error="invalid_netmask")


def validate(config, live=False, case=None):
    require(set(config) == {"asset", "variant", "wifi_mac", "ethernet_mac", "git_commit", "auth", "wifi", "ethernet",
                            "ap", "backup_ap", "conflict_sta"}, "bench_keys")
    require(config["variant"] in PROJECTS, "variant")
    require(re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_-]{2,39}", config["asset"]), "asset")
    require(re.fullmatch(r"[0-9a-f]{8,40}", config["git_commit"]), "source_stamp")
    require(config["auth"] in ("basic", "session"), "auth_mode")
    for key in ("wifi_mac", "ethernet_mac"):
        if (key == "wifi_mac" and case == "WIRED_ONLY") or (key == "ethernet_mac" and config["variant"] not in WIRED):
            continue
        require(re.fullmatch(r"(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}", config[key]), key)
        if live:
            require(config["asset"] != "EXAMPLE-ONLY" and config[key].upper() not in
                    ("02:00:00:00:00:01", "02:00:00:00:00:02", "00:00:00:00:00:00"), "replace_example_identity")
    require(config["ap"] == "192.168.4.1" and config["backup_ap"] in
            ("172.31.255.1", "10.255.255.1"), "ap_plan")
    require(private_ip(config["conflict_sta"]) in IPv4Network("192.168.4.0/24").hosts()
            and config["conflict_sta"] != config["ap"], "conflict_lease")
    used = {config["ap"], config["backup_ap"], config["conflict_sta"]}
    dns = {}
    for interface in INTERFACES:
        require(set(config[interface]) == {"dhcp", "static"}, "profile_modes")
        for profile in config[interface].values():
            require(set(profile) == set(FIELDS), "profile_fields")
            ip = private_ip(profile["ip"])
            network = IPv4Network((ip, profile["netmask"]), strict=False)
            require(profile["ip"] not in used and ip not in (network.network_address, network.broadcast_address)
                    and str(network.netmask) == profile["netmask"], "duplicate_or_invalid_target")
            used.add(profile["ip"])
            if profile["gateway"]:
                require(private_ip(profile["gateway"]) in network and profile["gateway"] != profile["ip"],
                        "invalid_gateway")
            for resolver in (profile["dns1"], profile["dns2"]):
                if resolver:
                    IPv4Address(resolver)
                    require(dns.setdefault(resolver, interface) == interface, "use_distinct_resolvers")
            require(profile["dns1"], "dns1_required")
            require(profile["dns1"] != profile["dns2"], "duplicate_resolver")
        profiles = config[interface]
        require(any(profiles["static"][k] != profiles["dhcp"][k] for k in ("dns1", "dns2")),
                "distinguish_static_dns")


def credentials(auth):
    if auth == "session":
        session = os.environ.get("BETTA_DVT_SESSION", "")
        require(re.fullmatch("[A-Za-z0-9_-]{64}", session), "session_required")
        return {"Cookie": "betta_session=" + session}
    user = os.environ.get("BETTA_DVT_USER", "")
    require(user and ":" not in user, "set_BETTA_DVT_USER")
    secret = getpass("台架管理员密码（不写入报告） ")
    require(secret, "password_required")
    return {"Authorization": "Basic " + base64.b64encode(f"{user}:{secret}".encode()).decode()}


class ReadOnly:
    def __init__(self, allowed, headers):
        self.allowed = frozenset(str(private_ip(ip)) for ip in allowed)
        self.headers = headers

    def get(self, host, path):
        require(host in self.allowed and path in PATHS, "outside_allowlist")
        conn = HTTPConnection(host, timeout=3)
        try:
            headers = {} if path == VERSION else self.headers
            conn.request("GET", path, headers={**headers, "Accept": "application/json",
                                               "Connection": "close", "Cache-Control": "no-cache"})
            with conn.getresponse() as response:
                if response.status != 200:
                    raise Blocked(f"HTTP_{response.status} {path}")
                raw = response.read(MAX_SIZE + 1)
                require(len(raw) <= MAX_SIZE, "response_too_large")
                return json.loads(raw.decode("utf-8"))
        except (OSError, HTTPException):
            raise Unreachable(path) from None
        except (ValueError, RecursionError):
            raise Blocked("invalid_json " + path) from None
        finally:
            conn.close()


def number(value):
    require(type(value) is int and value >= 0, "invalid_counter")
    return value


def flag(value):
    require(type(value) is bool, "invalid_flag")
    return value


def ip(value):
    return str(IPv4Address(value)) if value != "" else ""


def word(value):
    require(isinstance(value, str) and re.fullmatch(r"[A-Za-z0-9_.+-]{1,64}", value), "invalid_status")
    return value


def identify(version, config):
    board = config["variant"]
    require(version["ok"] is True and version["project"] == "betta-ha-panel" + PROJECTS[board],
            "wrong_project")
    require(version["git_commit"] == config["git_commit"], "wrong_source_stamp")
    manifest = version["capabilities"]
    require(number(manifest["schema_version"]) == 1, "unsupported_manifest")
    expected = dict(wifi=True, wifi_ipv4=True, wifi_ap=True, hosted_c6=board not in NATIVE_WIFI,
                    ethernet=board in WIRED, ethernet_ipv4=board in WIRED,
                    local_relay=board in RELAYS, rs485=board in RELAYS)
    for key, value in expected.items():
        require(manifest["features"][key] is value, "capability_mismatch_" + key)
    limits = manifest["limits"]
    require(number(limits["relay_count"]) == (2 if board in RELAYS else 0)
            and number(limits["rs485_port_count"]) == int(board in RELAYS), "wrong_io_limits")
    silicon = {k: number(version["silicon"][k]) for k in
               ("chip_revision", "image_min_revision", "image_max_revision")}
    chip = silicon["chip_revision"]
    low, high = silicon["image_min_revision"], silicon["image_max_revision"]
    require(low <= chip <= high, "chip_outside_image_range")
    if board in RELAYS:
        require((chip == 103 and (low, high) == (100, 199)) if board == "panel86-v1" else
                (low, high) == (300, 399), "wrong_eth2ro_revision")
    return dict(project=version["project"], version=word(version["version"]), git_commit=version["git_commit"],
                silicon=silicon, features=expected, relay_count=limits["relay_count"],
                build_date=word(version["build_date"].replace(" ", "_")),
                build_time=word(version["build_time"].replace(":", "-")))


def live_status(data, config, case):
    require(data["ok"] is True, "missing_network")
    net = data["network"]
    # Without credentials the wired boot path can skip creating the STA netif entirely.
    if case != "WIRED_ONLY":
        require(net["wifi"]["mac"].upper() == config["wifi_mac"].upper(), "wrong_unit")
    if case == "WIRED_ONLY" or net["ethernet"]["has_ip"] is True:
        require(net["ethernet"]["mac"].upper() == config["ethernet_mac"].upper(), "wrong_wired_unit")
    require(net["ethernet"]["enabled"] is (config["variant"] in WIRED), "ethernet_build_mismatch")
    result = dict(interface=word(net["interface"]), connected=flag(net["connected"]), ip=ip(net["ip"]))
    for name in INTERFACES:
        link = net[name]
        result[name] = {k: ip(link[k]) for k in FIELDS}
        result[name].update({k: flag(link[k]) for k in ("configured_enabled", "initialized", "address_ready",
                                                         "link_up", "has_ip")})
        result[name].update(mode=word(link["mode"]), state=word(link["state"]), error=word(link["error"]))
    sta = net["wifi"]
    result["wifi"].update(channel=number(sta["channel"] or 0), provisioning=flag(sta["provisioning_required"]))
    ap, trial = net["ap"], net["apply"]
    result["ap"] = dict(active=flag(ap["active"]), policy=word(ap["policy"]), ip=ip(ap["ip"]),
                        clients=number(ap["clients"]), channel=number(ap["channel"]), state=word(ap["state"]))
    require(isinstance(trial["reconnect"], list) and len(trial["reconnect"]) <= 3, "reconnect_list")
    result["apply"] = dict(state=word(trial["state"]), error=word(trial["error"]),
                           confirmable=flag(trial["confirmable"]), seconds=number(trial["seconds_remaining"]),
                           reconnect=[ip(x) for x in trial["reconnect"]])
    return result


def saved_profiles(settings, wired):
    require(settings["ok"] is True and ("ethernet" in settings) == wired, "settings_capability_mismatch")
    saved = {"ap": word(settings["wifi"]["ap"]["policy"]), "configured": flag(settings["wifi"]["configured"])}
    for name in INTERFACES if wired else ("wifi",):
        profile = settings[name]["ipv4"]
        saved[name] = {k: ip(profile["address" if k == "ip" else k]) for k in FIELDS}
        saved[name].update(mode=word(profile["mode"]), enabled=flag(profile["enabled"]))
    return saved


def capture(api, config, case, host, row, fingerprint=False):
    """Keep only typed measurements and canonical hashes, even on incomplete captures."""
    def get(path):
        row["requests"].append(path)
        return api.get(host, path)

    board = config["variant"]
    v = get(VERSION)
    row["identity"] = identify(v, config)
    require(v.get("safe_mode") is not True and v.get("ota_image_state") != "pending_verify",
            "unsafe_or_pending_image")
    row["uptime_s"] = number(v["uptime_s"])
    row["reset"] = word(v["reset_reason"])
    row["network"] = live_status(get(NETWORK), config, case)
    if case == "CAP":
        return
    if board in RELAYS:
        values = get(IO)["relays"]
        require(isinstance(values, list) and len(values) == 2, "relay_readback_missing")
        row["relays"] = [flag(value) for value in values]
    settings = get(SETTINGS)
    row["saved"] = saved_profiles(settings, board in WIRED)
    status = get(KNX)
    row["instance"] = number(status["instance"])
    if case in SERVICES:
        objects = get(OBJECTS)
        row["services"] = dict(
            ha=flag(settings["ha"]["enabled"]) and flag(settings["ha"]["connected"]),
            mqtt=flag(settings["mqtt"]["enabled"]) and flag(settings["mqtt"]["connected"]),
            clock_valid=flag(settings["time"]["clock_valid"]),
            knx=flag(status["enabled"]) and flag(status["configuration_valid"])
            and status["state"] == "running" and status["last_error"] == "",
            object_epoch=number(objects["routing_epoch"]), object_state=word(objects["state"]),
            **{k: number(status[k]) for k in ("routing_epoch", "object_count", "received", "sent", "rejected")})
    if fingerprint:
        layout, knx = get(LAYOUT), get(KNX_CONFIG)
        pages = layout["pages"]
        require(isinstance(pages, list) and isinstance(knx, dict) and isinstance(knx.get("comObjects"), list),
                "invalid_config")
        require(all(isinstance(page["widgets"], list) for page in pages), "invalid_widgets")
        row["integrity"] = dict(dashboard_sha256=digest(layout), knx_sha256=digest(knx),
                                pages=len(pages), widgets=sum(len(page["widgets"]) for page in pages),
                                knx_objects=len(knx["comObjects"]))
        if board in NATIVE_WIFI and case == "WIFI":
            diag = get(TASKS)
            row["min_free_heap_internal"] = number(diag["memory"]["min_free_heap_internal"])
            row["stack_free_min"] = {word(t["name"]): number(t["stack_free_min"]) for t in diag["tasks"]
                                     if re.search("http|net|wifi|tcpip", t["name"], re.I)}
