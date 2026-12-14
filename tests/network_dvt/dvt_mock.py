# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Synthetic GET transcripts. No socket, firmware driver, write API or credential access."""
from copy import deepcopy

from dvt_api import IO, KNX, KNX_CONFIG, LAYOUT, NETWORK, OBJECTS, SETTINGS, TASKS, VERSION
from dvt_cases import FIELDS, NATIVE_WIFI, PROJECTS, RELAYS, WIRED


class Transcript:
    def __init__(self, config, case):
        self.config, self.case = config, case
        self.now = 0
        self.boot = -500
        self.instance = 11
        self.epoch = 20
        self.start = 0
        self.calls = []

    def time(self):
        return self.now

    def sleep(self, seconds):
        self.now += seconds

    def rejection(self):
        return {"status": 400, "body": {"ok": False, "field": "wifi.ipv4.netmask", "error": "invalid_netmask"}}

    def arm(self, step):
        self.step = step.name
        if self.step != "expired":
            self.start = self.now
        if self.step in {"power", "boot_static", "boot_dhcp"}:
            self.boot = self.now
            self.instance += 1
        if self.step in {"unplug", "restore"}:
            self.epoch += 1

    def get(self, host, path):
        self.calls.append((host, path))
        return deepcopy(self.responses()[path])

    def responses(self):
        cfg, case, step = self.config, self.case, self.step
        board = cfg["variant"]
        wired, relay = board in WIRED, board in RELAYS
        rev = (103, 100, 199) if board == "panel86-v1" else (301, 300, 399)
        if board in NATIVE_WIFI:
            rev = (2, 0, 99)
        version = dict(ok=True, version="v0.9.2", git_commit=cfg["git_commit"],
                       project="betta-ha-panel" + PROJECTS[board], build_date="Dec 11 2026", build_time="10:20:30",
                       uptime_s=int(self.now - self.boot), reset_reason="power_on",
                       silicon=dict(zip(("chip_revision", "image_min_revision", "image_max_revision"), rev)),
                       capabilities=dict(schema_version=1, features=dict(
                           wifi=True, wifi_ipv4=True, wifi_ap=True, hosted_c6=board not in NATIVE_WIFI,
                           ethernet=wired, ethernet_ipv4=wired, local_relay=relay, rs485=relay),
                           limits=dict(relay_count=2 if relay else 0, rs485_port_count=int(relay))))
        active_trial = step.startswith("trial_") or (step == "expired" and self.now - self.start < 180)
        current_static = step in {"trial_static", "saved_static", "boot_static"} or (
            case == "TIMEOUT" and step == "expired" and active_trial)
        saved_static = step in {"saved_static", "boot_static", "trial_dhcp"}
        target = "ethernet" if case == "ETH" else "wifi"
        settings = dict(ok=True, ha=dict(enabled=True, connected=True), mqtt=dict(enabled=True, connected=True),
                        time=dict(clock_valid=True))
        net = {}
        for name in ("wifi", "ethernet"):
            wifi = name == "wifi"
            enabled = (wifi or wired) and (wifi or case != "AP")
            up = enabled and (step not in {"wired_only", "rescue", "only"} if wifi else
                              case in {"CAP", "ETH", "WIFI", "FAILOVER", "NOLEASE", "WIRED_ONLY"}
                              and step != "unplug")
            ready = up and (wifi or step != "no_lease")
            mode = "static" if current_static and name == target else "dhcp"
            state = ("unsupported" if not (wifi or wired) else "disabled" if not enabled else
                     mode + "_ready" if ready else "awaiting_address" if up else "disconnected")
            data = cfg[name][mode] if ready else dict.fromkeys(FIELDS, "")
            net[name] = dict(data, state=state, mode=mode, configured_enabled=enabled, initialized=wifi or wired,
                             address_ready=ready, has_ip=ready, link_up=up, error="ESP_OK")
            if wifi or wired:
                profile = dict(cfg[name]["static"])
                profile["address"] = profile.pop("ip")
                profile.update(enabled=enabled, mode="static" if saved_static and name == target else "dhcp")
                settings[name] = {"ipv4": profile}
        if step == "conflict":
            net["wifi"].update(ip=cfg["conflict_sta"], gateway="192.168.4.254")
        net["wifi"].update(mac=cfg["wifi_mac"], channel=6 if net["wifi"]["has_ip"] else None,
                           provisioning_required=step == "rescue")
        net["ethernet"].update(enabled=wired, mac=cfg["ethernet_mac"] if wired else "")
        if step == "wired_only":
            net["wifi"].update(mac="", initialized=False, state="initializing")
        route = "ethernet" if net["ethernet"]["has_ip"] else "wifi" if net["wifi"]["has_ip"] else "none"
        net.update(interface=route, connected=route != "none", ip=net.get(route, {}).get("ip", ""))
        always = step in {"dual", "only", "rejoin", "conflict", "clear"}
        settings["wifi"].update(ap={"policy": "always" if always else "auto"}, configured=step != "wired_only")
        trial_ap = step in {"trial_ap", "expired"} and active_trial and case != "TIMEOUT"
        active = always or trial_ap or step == "rescue"
        ap_address = cfg["backup_ap" if step == "conflict" else "ap"]
        net["ap"] = dict(active=active, state="active" if active else "inactive",
                         policy="always" if always or trial_ap else "auto", ip=ap_address if active else "",
                         channel=6 if active else 0, clients=int(active))
        state = ("awaiting_confirmation" if active_trial else
                 "rolled_back" if step in {"cancelled", "expired"} else
                 "confirmed" if step.startswith("saved_") or (case == "AP" and step != "base") else "idle")
        net["apply"] = dict(state=state, confirmable=active_trial and not trial_ap,
                            seconds_remaining=int(180 - self.now + self.start) if active_trial else 0,
                            error="ESP_ERR_TIMEOUT" if step == "expired" and not active_trial else "ESP_OK",
                            reconnect=[net[k]["ip"] for k in ("wifi", "ethernet", "ap") if net[k]["ip"]])
        return {
            VERSION: version, NETWORK: dict(ok=True, network=net), SETTINGS: settings,
            IO: {"relays": [False, True]},
            KNX: dict(instance=self.instance, enabled=True, configuration_valid=True, state="running",
                      last_error="", object_count=1, routing_epoch=self.epoch, received=3, sent=1, rejected=0),
            OBJECTS: dict(routing_epoch=self.epoch, state="running"),
            KNX_CONFIG: {"media_type": "knx_ip", "comObjects": [{"id": "synthetic"}]},
            LAYOUT: {"pages": [{"id": "demo", "widgets": [{"id": "w1", "type": "switch"}]}]},
            TASKS: {"memory": {"min_free_heap_internal": 51200}, "tasks": [{"name": "httpd", "stack_free_min": 3640}]},
        }
