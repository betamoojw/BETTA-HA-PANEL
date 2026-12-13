# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Acceptance predicates, shared by synthetic transcripts and authorized read-only sampling."""
from ipaddress import IPv4Network

from dvt_api import Failed, require
from dvt_cases import FIELDS, INTERFACES, SERVICES, TIMED, WIRED


class Waiting(Exception):
    """Possibly transient measurement while a route, service or application settles."""


def expect(condition, reason):
    if not condition:
        raise Waiting(reason)


def invariant(condition, reason):
    if not condition:
        raise Failed(reason)


def compare_profile(actual, expected, name):
    for field in FIELDS:
        expect(actual[field] == expected[field], name + "_" + field)


def ready(net, config, interface, mode="dhcp"):
    link = net[interface]
    expect(link["configured_enabled"] and link["initialized"] and link["link_up"] and link["has_ip"]
           and link["address_ready"] and link["state"] == mode + "_ready" and link["mode"] == mode,
           interface + "_" + mode + "_not_ready")
    compare_profile(link, config[interface][mode], interface)


def check_route(net, host):
    addresses = []
    route = "none"
    for name in INTERFACES:
        link = net[name]
        expect(link["address_ready"] == link["has_ip"], "address_readiness")
        if link["address_ready"]:
            expect(link["link_up"] and link["configured_enabled"] and link["ip"], "missing_uplink")
            route = name
            addresses.append(link["ip"])
    if net["ap"]["active"]:
        addresses.append(net["ap"]["ip"])
    expect(host in addresses, "wrong_management_address")
    expect(net["interface"] == route and net["connected"] == (route != "none") and
           net["ip"] == (net[route]["ip"] if route != "none" else ""), "route_priority")


def compare_history(case, step, row, done):
    first = next(iter(done.values()))
    previous = list(done.values())[-1]
    invariant(row["identity"] == first["identity"], "firmware_changed")
    if "integrity" in row:
        invariant(row["integrity"] == first["integrity"], "dashboard_or_knx_changed")
    reboot = step.startswith("boot_") or step == "power"
    if reboot:
        expect(row["instance"] != previous["instance"], "no_reboot_evidence")
        expect(row["uptime_s"] <= row["t"] - previous["t"] + 3, "inconsistent_uptime")
        if step == "power":
            expect(row["reset"] == "power_on" and row["network"]["apply"]["state"] == "idle",
                   "no_cold_boot_evidence")
            require(row["t"] - previous["t"] - row["uptime_s"] < previous["network"]["apply"]["seconds"],
                    "power_loss_time_unproven")
    else:
        invariant(row["instance"] == previous["instance"] and row["uptime_s"] >= previous["uptime_s"],
                  "unexpected_reboot")
        if "relays" in first:
            invariant(row["relays"] == previous["relays"], "relay_changed")
    saved = row["saved"]
    if step.startswith("trial_"):
        invariant(saved == previous["saved"], "candidate_already_persisted")
    elif case == "AP" and step in {"only", "rejoin"}:
        invariant(saved == previous["saved"], "uplink_config_changed_during_outage")
    elif case not in {"WIFI", "ETH", "AP"} or reboot or step == "normal":
        expected = previous if reboot and case != "POWER" else first
        invariant(saved == expected["saved"], "saved_profiles_changed")
    if case in {"WIFI", "ETH"}:
        other = "ethernet" if case == "WIFI" else "wifi"
        invariant(saved.get(other) == first["saved"].get(other) and saved["ap"] == first["saved"]["ap"]
                  and saved["configured"] == first["saved"]["configured"],
                  "other_profile_changed")


def check_apply(case, step, row, done):
    net = row["network"]
    trial = net["apply"]
    state = trial["state"]
    invariant(state != "failed", "driver_or_rollback_failure")
    if step.startswith("trial_"):
        expect(state == "awaiting_confirmation", "trial_not_observed")
        expect(0 < trial["seconds"] <= 180 and trial["error"] == "ESP_OK", "bad_trial_timer")
        expect(row["host"] in trial["reconnect"], "missing_reconnect_address")
        # An always-on AP is the changed destination. STA is deliberately read-only for this trial.
        expect(trial["confirmable"] == (step != "trial_ap"), "wrong_confirmation_path")
        if step == "trial_ap":
            expect(net["ap"]["active"] and net["ap"]["policy"] == "always"
                   and net["ap"]["ip"] in trial["reconnect"], "ap_not_ready")
        if case in TIMED:
            require(165 <= trial["seconds"], "start_capture_too_late")
            require(trial["seconds"] + row["t"] - row["armed"] >= 178, "short_trial_or_late_capture")
        return
    expect(state in {"idle", "rolled_back", "confirmed"} and not trial["confirmable"] and trial["seconds"] == 0,
           "not_settled")
    if step.startswith("saved_") or (case == "AP" and step != "base"):
        expect(state == "confirmed" and trial["error"] == "ESP_OK", "confirmation_missing")
    if step in {"cancelled", "expired"}:
        expected = "ESP_ERR_TIMEOUT" if step == "expired" else "ESP_OK"
        expect(state == "rolled_back" and trial["error"] == expected, "wrong_rollback_reason")
    if step == "rejected":
        invariant(trial == done["base"]["network"]["apply"], "invalid_input_changed_trial")


def check_services(step, row, done):
    services = row["services"]
    for name in ("ha", "mqtt", "clock_valid", "knx"):
        expect(services[name], name + "_not_ready")
    expect(services["object_state"] == "running" and services["object_epoch"] == services["routing_epoch"],
           "knx_objects_not_ready")
    if done:
        prior = list(done.values())[-1]["services"]
        invariant(services["object_count"] == prior["object_count"], "knx_objects_changed")
        if step in {"unplug", "restore"}:
            expect(services["routing_epoch"] != prior["routing_epoch"], "knx_route_not_renewed")


def check_ap(case, step, row, config):
    net = row["network"]
    ap, sta = net["ap"], net["wifi"]
    expect(not net["ethernet"]["address_ready"], "disconnect_ethernet")
    if step in {"base", "normal", "cancelled", "power", "expired", "rejected"}:
        expect(not ap["active"] and ap["policy"] == row["saved"]["ap"] == "auto", "ap_not_retired")
    if case == "AP" and "ethernet" in row["saved"]:
        expect(not row["saved"]["ethernet"]["enabled"], "disable_ethernet_before_ap_case")
    if step in {"dual", "rejoin", "only", "conflict", "clear", "rescue"}:
        policy = "auto" if step == "rescue" else "always"
        expect(ap["active"] and ap["state"] == "active" and ap["policy"] == row["saved"]["ap"] == policy,
               "ap_policy")
        if step not in {"rejoin", "clear"}:
            expect(ap["clients"] > 0, "join_ap_first")
        if step in {"only", "rescue"}:
            expect(net["interface"] == "none" and sta["provisioning"] == (step == "rescue"), "provisioning")
            if step == "only":
                expect(sta["configured_enabled"] and row["saved"]["wifi"]["enabled"]
                       and row["saved"]["configured"] and not sta["link_up"] and not net["ethernet"]["configured_enabled"],
                       "expected_station_link_loss")
        else:
            expect(sta["address_ready"] and ap["channel"] == sta["channel"] > 0, "ap_channel")
            shared = IPv4Network((ap["ip"], 24), strict=False).overlaps(
                IPv4Network((sta["ip"], sta["netmask"]), strict=False))
            expect(not shared, "overlapping_ap")
            if step == "conflict":
                expect(sta["ip"] == config["conflict_sta"] and sta["netmask"] == "255.255.255.0"
                       and ap["ip"] == config["backup_ap"], "conflict_not_reproduced")


def evaluate(case, step, row, done, config):
    net = row["network"]
    wired = config["variant"] in WIRED
    if done:
        compare_history(case, step, row, done)
    check_route(net, row["host"])
    expect((net["ethernet"]["state"] != "unsupported") == wired, "unsupported_state")
    if case == "CAP":
        return
    check_apply(case, step, row, done)
    if case in SERVICES:
        ready(net, config, "wifi")
        if step in {"base", "restore"}:
            ready(net, config, "ethernet")
        else:
            eth = net["ethernet"]
            expect(not eth["address_ready"] and eth["configured_enabled"]
                   and eth["link_up"] == (step == "no_lease") and eth["mode"] == "dhcp"
                   and eth["state"] == ("awaiting_address" if step == "no_lease" else "disconnected"),
                   "wrong_link_or_lease_state")
        check_services(step, row, done)
    elif case in {"WIFI", "ETH"}:
        target = "wifi" if case == "WIFI" else "ethernet"
        mode = "static" if step.endswith("_static") else "dhcp"
        for name in INTERFACES if wired else ("wifi",):
            ready(net, config, name, mode if name == target else "dhcp")
            profile = row["saved"][name]
            if name != target or not step.startswith("trial_"):
                expect(profile["mode"] == net[name]["mode"] and profile["enabled"], "saved_mode")
        if mode == "static" and not step.startswith("trial_"):
            compare_profile(row["saved"][target], config[target]["static"], "saved_static")
        if step in {"saved_dhcp", "boot_dhcp"}:
            compare_profile(row["saved"][target], config[target]["static"], "retained_static")
    elif case == "WIRED_ONLY":
        ready(net, config, "ethernet")
        expect(not row["saved"]["configured"] and not net["wifi"]["address_ready"], "sta_credentials_present")
    else:
        check_ap(case, step, row, config)
        if step not in {"only", "rescue", "conflict"}:
            ready(net, config, "wifi", "static" if step == "trial_static" else "dhcp")
            expect(row["saved"]["wifi"]["mode"] == "dhcp" and row["saved"]["wifi"]["enabled"], "saved_wifi")


def timer_observation(start, current, previous):
    """Only an observed timeout can qualify. Missing replies are never a rollback."""
    trial = current["network"]["apply"]
    elapsed = current["t"] - start["t"]
    left = start["network"]["apply"]["seconds"] - elapsed
    require(current["t"] - previous["t"] <= 10, "timer_observation_gap")
    if trial["state"] == "awaiting_confirmation":
        invariant(trial["seconds"] <= previous["network"]["apply"]["seconds"] and
                  abs(trial["seconds"] - left) <= 3, "countdown_drift")
        return False
    if trial["state"] == "rolling_back":
        invariant(left <= 2, "early_rollback")
        return False
    invariant(trial["state"] == "rolled_back" and trial["error"] == "ESP_ERR_TIMEOUT", "not_a_timeout")
    invariant(-10 <= left <= 2, "rollback_outside_window")
    return True
