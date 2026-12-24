# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Score the observations independently of the peer that generated the replies."""
from statistics import median

from ha_stub import LONG

METRICS = ("free_heap_internal", "largest_free_block_internal", "free_psram")


def select(rows, event):
    return [r for r in rows if r["event"] == event]


def memory_summary(rows):
    samples = select(rows, "version")
    tasks = select(rows, "tasks")
    result = {"samples": len(samples), "task_probes": len(tasks), "trend": "insufficient_pairs"}
    if not samples:
        return result
    result["minimum"] = {k: min(r[k] for r in samples) for k in (*METRICS, "min_free_heap_internal")}
    result["stack_low"] = {key: min(t["stacks"][key] for t in tasks if key in t["stacks"])
                           for key in {name for t in tasks for name in t["stacks"]}}
    result["task_counts"] = [t["stack_counts"] for t in tasks]
    result["below_kib"] = {str(n): sum(r["free_heap_internal"] < n * 1024 for r in samples) for n in (12, 8, 5)}
    windows = [s for s in samples if s.get("offset") == 180]
    cases = {r["cycle"]: r["case"] for r in select(rows, "begin")}
    controls, faults = [], []
    for c, f in zip(windows, windows[1:]):
        if (cases.get(c["cycle"]) == "C" and cases.get(f["cycle"]) in ("P", "L", "S")
                and f["cycle"] == c["cycle"] + 1):
            controls.append(c)
            faults.append(f)
    result["matched_pairs"] = len(faults)
    if len(faults) < 6:
        return result
    result.update(trend="no_staircase_detected", comparison={})
    for metric in METRICS:
        ref = [c[metric] for c in controls]
        values = [f[metric] for f in faults]
        deltas = [a - b for a, b in zip(values, ref)]
        n = len(values)
        slope = sum((2*i - n + 1) * v for i, v in enumerate(values)) * 6 / (n * (n*n - 1))
        jitter = median(abs(a - b) for a, b in zip(ref, ref[1:]))
        result["comparison"][metric] = {
            "control_first3": median(ref[:3]), "control_last3": median(ref[-3:]),
            "fault_first3": median(values[:3]), "fault_last3": median(values[-3:]),
            "control_step": jitter, "paired_deltas": deltas, "bytes_per_recovery": round(slope, 2)}
        # A rebound in one sample doesn't rule out a sustained decline. Flag for review only.
        if any(median(seq[:3]) - median(seq[-3:]) > 2 * jitter
               and sum(a > b for a, b in zip(seq, seq[1:])) >= 3 for seq in (ref, values, deltas)):
            result["trend"] = "review_decline"
    return result


def score_cycle(case, index, rows, baseline, previous, serial):
    issues = []

    def check(condition, name):
        if not condition:
            issues.append(name)

    def events(event):
        return select(rows, event)

    def single(event):
        hits = events(event)
        check(len(hits) == 1, "expected_one_" + event)
        return hits[0] if hits else {}

    def between(a, b, event="diagnostics"):
        return [r for r in events(event) if a < r["start"] and r["t"] < b]

    outcome = {"cycle": index, "case": case, "issues": issues}
    start, end = single("begin"), single("complete")
    if not start or not end:
        return outcome, previous
    check(start["case"] == case, "wrong_case")
    batches = events("batch")
    check([b["count"] for b in batches] == ([2, 1, 2, 1] if case == "S" else [2, 1]),
          "wrong_batch_sequence")
    ids = [r["id"] for r in (events("begin") + events("retry") + batches)]
    check(len(ids) == len(set(ids)) and batches and batches[-1]["id"] == end["id"], "request_identity")
    check(start["t"] < end["t"], "completion_order")
    timed = case in "PLS"
    fault = case in "PLSR"
    check(len(events("withheld")) == int(timed) and len(events("negative")) == int(case == "R")
          and len(events("retry")) == int(fault), "fault_shape")
    check(len(events("late")) == int(case in "LS") and len(events("duplicate")) == int(case in "LSD"),
          "replay_shape")
    diag = events("diagnostics")
    if not baseline or not diag:
        issues.append("missing_diagnostic_baseline")
    else:
        expected = dict(timeouts=int(timed), recoveries=int(fault), rejected=int(case == "R"),
                        send_failures=0, rx_drops=0)
        delta = {k: diag[-1][k] - baseline[k] for k in expected}
        outcome["delta"] = delta
        check(delta == expected, "counter_delta")
        check(not diag[-1]["degraded"] and not diag[-1]["busy_ms"]
              and diag[-1]["last_success_age_ms"] is not None, "not_recovered")
    if fault:
        lost = single("withheld" if timed else "negative")
        retry = single("retry")
        if lost and retry:
            elapsed = retry["t"] - lost["t"]
            outcome["retry_s"] = round(elapsed, 3)
            check(retry["id"] != lost["id"] and retry["t"] < end["t"], "retry_identity")
            check((79 if timed else 59) <= elapsed <= (87 if timed else 65), "retry_window")
            kind = "energy_statistics" if case == "S" else "energy_preferences"
            reason = "timeout" if timed else "rejected"
            before = between(lost["t"], retry["t"])
            failed = [d for d in before if d["degraded"] and d["busy_ms"] == 0
                      and d["failed_request"] == kind and d["last_failure"] == reason]
            check(failed, "no_idle_failure_evidence")
            if failed and timed:
                age = failed[0]["t"] - lost["t"]
                outcome["timeout_seen_s"] = round(age, 3)
                check(19 <= age <= 22, "expiry_window")
                check(any(d["busy_ms"] >= 15000 for d in before if d["t"] < failed[0]["t"]),
                      "no_inflight_sample")
                check(any(r["id"] == lost["id"] and lost["t"] <= r["t"] < failed[0]["t"]
                          for r in events("ping_ack")),
                      "no_light_round_trip")
            if serial and timed:
                check([(r["id"], r["kind"]) for r in events("timeout")] == [(lost["id"], kind)],
                      "serial_timeout_mismatch")
            if case in "LS":
                stale, release = single("late"), single("release")
                if stale and release:
                    fresh_id = retry["id"] if case == "L" else end["id"]
                    check(stale["id"] == lost["id"] and stale["pending"] == release["id"] == fresh_id
                          and stale["pending"] != stale["id"] and retry["t"] <= stale["t"] < release["t"],
                          "wrong_late_id")
                    pending = between(stale["t"], release["t"])
                    check(any(d["busy_ms"] >= 500 for d in pending), "missing_pending_retry")
                    check(all(d["busy_ms"] and (case != "L" or d["degraded"]) for d in pending),
                          "old_reply_completed_retry")
    values = [r for r in events("energy") if r["start"] > end["t"]]
    check(values, "missing_snapshot")
    if values:
        first = values[0]
        outcome.update(kwh=first["from_grid_kwh"], revision=first["revision"])
        check(all(v["available"] and v["from_grid_kwh"] == 6 + index for v in values), "wrong_total")
        check(all((v["revision"], v["updated_unix_ms"]) == (first["revision"], first["updated_unix_ms"])
                  for v in values), "republished")
        if previous:
            check(first["revision"] == previous["revision"] + 1 and
                  first["updated_unix_ms"] > previous["updated_unix_ms"], "partial_or_stale_snapshot")
        if case in "LSD":
            dup = single("duplicate")
            expected = end if case == "D" else next(iter(events("withheld")), {})
            if dup:
                check(dup["id"] == expected.get("id") and first["t"] < dup["t"] < values[-1]["start"],
                      "duplicate_not_bracketed")
        previous = values[-1]
    check(any(r["start"] > end["t"] for r in diag), "no_post_completion_diagnostics")
    return outcome, previous


def evaluate(rows):
    spec = rows[0]
    issues, cycles = [], []
    summary = dict(mode=spec["mode"], issues=issues, cycles=cycles, memory=memory_summary(rows))
    done = select(rows, "done")
    if not done:
        issues.append("incomplete_capture")
    for event in ("violation", "probe_error", "panic", "reset", "out_of_memory", "ws_disconnected",
                  "rx_drop", "interrupted", "serial_error"):
        if select(rows, event):
            issues.append(event)
    versions = select(rows, "version")
    if not versions or not select(rows, "ota"):
        issues.append("missing_identity")
    if any(b["uptime_s"] < a["uptime_s"] for a, b in zip(versions, versions[1:])):
        issues.append("uptime_reset")
    clocks = select(rows, "clock")
    if not clocks or len({c["ha_epoch"] for c in clocks}) != 1 or not all(
            c["clock_valid"] and c["ha_enabled"] and c["ha_connected"] for c in clocks):
        issues.append("clock_or_connection_change")
    if spec["mode"] == "observe":
        health = select(rows, "diagnostics")
        if health:
            summary["delta"] = {k: health[-1][k] - health[0][k] for k in
                                ("timeouts", "recoveries", "rejected", "rx_drops", "send_failures")}
        summary["verdict"] = "INCOMPLETE" if issues or len(health) < 2 else "OBSERVED"
        return summary
    if len(select(rows, "connected")) != 1 or not select(rows, "subscribed"):
        issues.append("session_or_subscription_missing")
    if done and any(r["t"] < done[-1]["t"] for r in select(rows, "closed")):
        issues.append("early_disconnect")
    if spec["mode"] == "loopback":
        drivers = select(rows, "synthetic")
        expected = [r["id"] for r in rows if r["event"] in ("late", "duplicate")]
        if len(drivers) != 1 or drivers[0]["ignored"] != expected or not drivers[0]["pongs"]:
            issues.append("loopback_evidence")
    starts = select(rows, "begin")
    if len(starts) != len(spec["cases"]):
        issues.append("wrong_cycle_count")
    previous = previous_end = None
    for n, case in enumerate(spec["cases"], 1):
        group = [r for r in rows if r.get("cycle") == n]
        baseline = None
        if group:
            prior = [r for r in select(rows, "diagnostics") if r["t"] < group[0]["t"]]
            baseline = prior[-1] if prior else None
        result, previous = score_cycle(case, n, group, baseline, previous, spec["serial"])
        cycles.append(result)
        if spec["mode"] == "bench" and group and previous_end:
            interval = group[0]["t"] - previous_end["t"]
            result["interval_s"] = round(interval, 3)
            if not 899 <= interval <= 1020:
                result["issues"].append("unexpected_cycle_interval")
        completed = select(group, "complete")
        previous_end = completed[0] if completed else None
        if spec["mode"] == "bench" or spec["cases"] == LONG:
            windows = [r for r in select(group, "version") if "offset" in r]
            if [r["offset"] for r in windows] != [5, 60, 180] or not previous_end or any(
                    abs(r["start"] - previous_end["t"] - r["offset"]) > 2 for r in windows):
                result["issues"].append("missing_memory_window")
    if spec["cases"] == LONG and summary["memory"].get("matched_pairs") != 6:
        issues.append("missing_pairs")
    summary["verdict"] = "FAIL" if issues or any(c["issues"] for c in cycles) else "PASS"
    if summary["verdict"] == "PASS" and summary["memory"]["trend"] == "review_decline":
        summary["verdict"] = "REVIEW"
    return summary
