# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Read consecutive samples, preserve failures and time trials with a monotonic clock."""
import json
import re
from time import monotonic, sleep

from dvt_api import Blocked, Failed, ReadOnly, Unreachable, address, capture, check_rejection, require
from dvt_cases import CASES, witnesses
from dvt_checks import Waiting, check_route, evaluate, invariant, ready, timer_observation


class Operator:
    time = staticmethod(monotonic)
    sleep = staticmethod(sleep)

    def arm(self, step):
        print(f"\n{step.name}  {step.action}")
        if step.name == "expired":
            return
        if step.name in {"base", "identity", "dual", "only", "rejoin", "normal", "clear", "wired_only", "rejected"}:
            prompt = "完成准备或操作后按 Enter 取样，输入 q 结束。"
        else:
            prompt = "准备好后先按 Enter 启动采集，再立即执行操作。输入 q 结束。"
        require(input(prompt).strip() == "", "operator_aborted")

    def attest(self, item):
        print(item["check"])
        answer = input("符合时输入证据编号 EV-数字，失败输入 FAIL，直接回车留待复核。 ").strip()
        if answer == "FAIL":
            item["status"] = "FAIL"
            raise Failed("manual_failure")
        if re.fullmatch(r"EV-[0-9]{1,12}", answer):
            item.update(status="ATTESTED", reference=answer)

    def rejection(self):
        raw = input("粘贴脱敏后的单行响应 JSON，仅包含 status 与 body。没有响应请直接回车。 ")
        require(0 < len(raw) <= 1024, "missing_rejection_evidence")
        return json.loads(raw)


def plan(board, case, mode):
    return dict(variant=board, case=case, status="PLANNED" if mode == "dry-run" else "BLOCKED",
                hardware="NOT_TESTED", steps=[], manual=[dict(check=text, status="OPEN")
                                                        for text in witnesses(board, case)])


def stable_key(row):
    net = row["network"]
    return (row["identity"], row.get("instance"), row.get("relays"), row.get("saved"), row.get("integrity"),
            net["interface"], net["ip"], net["apply"]["state"], row.get("services", {}).get("routing_epoch"))


def observe(config, case, step, phase, done, api, clock, zero):
    host = address(config, step.via)
    phase["host"] = host
    clock.arm(step)
    if step.name == "rejected":
        phase["operator_response"] = check_rejection(clock.rejection())
    armed = clock.time() - zero
    deadline = armed + 60
    timer = step.name == "expired"
    if timer:
        start = prior = list(done.values())[-1]
        deadline = start["t"] + start["network"]["apply"]["seconds"] + 10
        phase["countdown"] = []
    stable = None
    issue = "no_response"
    while clock.time() - zero <= deadline:
        now = round(clock.time() - zero, 3)
        # A static trial moves the management address. Only the two pre-authorized addresses are used.
        target = start["host"] if timer and now < deadline - 11 else host
        row = dict(host=target, t=now, armed=round(armed, 3), requests=[])
        phase["samples"].append(row)
        try:
            # Hash at phase boundaries. During the countdown avoid repeated copies of the dashboard.
            full = not timer or row["t"] >= deadline - 14
            capture(api, config, case, target, row, fingerprint=full)
            row["end"] = round(clock.time() - zero, 3)
            if done and "relays" in row and step.name not in {"boot_static", "boot_dhcp", "power"}:
                invariant(row["relays"] == list(done.values())[-1]["relays"], "relay_changed")
            require(row["end"] <= deadline, "capture_deadline")
            if timer:
                invariant(row["instance"] == start["instance"], "unexpected_reboot")
                invariant(row["saved"] == start["saved"], "timer_persisted_candidate")
                if not timer_observation(start, row, prior):
                    trial = row["network"]["apply"]
                    if trial["state"] == "awaiting_confirmation":
                        check_route(row["network"], target)
                        ready(row["network"], config, "wifi", "static" if case == "TIMEOUT" else "dhcp")
                        if case == "BROWSER":
                            invariant(row["network"]["ap"]["active"] and row["network"]["ap"]["policy"] == "always",
                                      "ap_trial_ended_early")
                    if isinstance(clock, Operator) and len(phase["countdown"]) % 8 == 0:
                        print(f'{target}  剩余 {trial["seconds"]} 秒')
                    phase["countdown"].append(dict(t=row["t"], host=target, remaining=trial["seconds"], state=trial["state"],
                                                   relays=row.get("relays")))
                    phase["samples"].pop()
                    prior = row
                    clock.sleep(2)
                    continue
                require(full, "missing_final_fingerprint")
                prior = row
                phase.setdefault("observed_delay_s", round(row["t"] - start["t"], 3))
            evaluate(case, step.name, row, done, config)
            row["check"] = "MATCH"
            if stable is not None:
                invariant(row.get("relays") == stable.get("relays"), "relay_changed")
                if stable_key(stable) == stable_key(row):
                    phase["elapsed_s"] = round(row["end"] - armed, 3)
                    phase["status"] = "MATCH"
                    return row
            stable = row
            issue = "missing_second_observation"
        except Unreachable as error:
            row["check"] = issue = "unreachable " + str(error)
            stable = None
        except Waiting as error:
            row["check"] = issue = str(error)
            stable = None
        clock.sleep(2)
    if issue.startswith("unreachable") or not done or issue in {"missing_second_observation", "trial_not_observed"}:
        raise Blocked(issue)
    raise Failed(issue)


def run(config, case, mode, api, clock):
    result = plan(config["variant"], case, mode)
    if mode == "dry-run":
        return result
    simulated = mode == "mock"
    done = {}
    zero = clock.time()
    try:
        require(simulated or (mode == "live" and isinstance(api, ReadOnly) and isinstance(clock, Operator)),
                "live_transport_required")
        for step in CASES[case].steps:
            phase = dict(name=step.name, status="INCOMPLETE", samples=[])
            result["steps"].append(phase)
            done[step.name] = observe(config, case, step, phase, done, api, clock, zero)
            if not simulated:
                last = done[step.name]["network"]
                print(f'{step.name}  两次匹配，出口 {last["interface"]}，状态 {last["apply"]["state"]}')
        if simulated:
            result["status"] = "MOCK_OK"
        else:
            result["automatic"] = "MATCH"
            for item in result["manual"]:
                clock.attest(item)
            complete = all(item["status"] == "ATTESTED" for item in result["manual"])
            result["hardware"] = result["status"] = "PASS" if complete else "PENDING_REVIEW"
    except (Blocked, Failed, KeyboardInterrupt, EOFError, ValueError, TypeError, KeyError, AttributeError,
            IndexError, RecursionError) as error:
        result["reason"] = (str(error) if isinstance(error, (Blocked, Failed)) else
                            "interrupted" if isinstance(error, (KeyboardInterrupt, EOFError)) else "invalid_api_schema")
        if simulated:
            result["status"] = "MOCK_FAILED"
        else:
            result["hardware"] = result["status"] = "FAIL" if isinstance(error, Failed) else "BLOCKED"
    return result
