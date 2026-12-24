# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Run or replay the Guition HA recovery bench. See tests/ha_bench/README.md."""
import argparse
import asyncio
import base64
from datetime import datetime, timezone
from getpass import getpass
from ipaddress import IPv4Address
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/ha_bench"))
from collect import Panel, ProbeError
from evaluate import evaluate


def arguments():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("loopback", "observe", "bench", "replay"), nargs="?", default="loopback")
    parser.add_argument("--out", type=Path, default=ROOT / ".local/ha-bench", help="parent of a new result directory")
    parser.add_argument("--trace", type=Path, help="replay an existing events.jsonl")
    parser.add_argument("--sequence", default="CPLDSR", help="C control, P drop, L late, D duplicate, S batch, R reject, or long")
    parser.add_argument("--panel", help="explicit private Guition IPv4 address (observe or bench)")
    parser.add_argument("--user", help="panel administrator name; password is prompted locally")
    parser.add_argument("--serial", choices=["COM28"], help="optional passive serial log; opening this port can reset the board")
    parser.add_argument("--bind", help="dedicated private test host IPv4 (bench only)")
    parser.add_argument("--port", type=int, default=8123)
    parser.add_argument("--minutes", type=int, default=30, help="observation duration")
    args = parser.parse_args()
    if args.mode == "replay":
        if not args.trace:
            parser.error("--trace is required")
        return args
    from ha_stub import CASES, LONG
    args.cases = LONG if args.sequence == "long" else args.sequence
    if not args.cases.startswith("C") or set(args.cases) - set(CASES):
        parser.error("begin with a control C and use only CPLDSR")
    if args.mode == "loopback" and (args.panel or args.bind or args.serial or args.user):
        parser.error("loopback never accepts device options")
    if args.mode in ("bench", "observe") and not args.panel:
        parser.error("--panel is required")
    if args.mode == "bench":
        if not args.bind or args.bind == args.panel:
            parser.error("supply an independent isolated --bind address")
        Panel(args.bind, args.port)  # same literal private address policy as the reader
        if IPv4Address(args.bind).is_loopback or IPv4Address(args.panel).is_loopback:
            parser.error("use loopback mode for local tests")
    elif args.bind:
        parser.error("--bind is for the isolated bench only")
    if args.minutes < 1:
        parser.error("--minutes must be positive")
    return args


def main():
    args = arguments()
    if args.mode == "replay":
        with args.trace.open(encoding="utf-8") as stream:
            report = evaluate([json.loads(line) for line in stream])
        print(json.dumps(report, indent=2))
        return int(report["verdict"] not in ("PASS", "OBSERVED"))

    from capture import Trace, live, loopback
    panel = token = None
    if args.mode != "loopback":
        panel = Panel(args.panel)
        if args.user:
            credentials = f"{args.user}:{getpass('Panel administrator password: ')}".encode()
            panel.headers["Authorization"] = "Basic " + base64.b64encode(credentials).decode()
        if args.mode == "bench":
            token = getpass("Disposable bench token (never a real HA token): ")
            if not token:
                raise ProbeError("missing_bench_token")
    folder = args.out / datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S-%fZ")
    folder.mkdir(parents=True)
    print(f"Evidence: {folder}", flush=True)
    with (folder / "events.jsonl").open("x", encoding="utf-8") as stream:
        trace = Trace(stream, args.mode, args.cases if args.mode != "observe" else "",
                      bool(args.serial), 20 if args.mode == "loopback" else 1)
        try:
            asyncio.run(loopback(trace) if panel is None else live(trace, panel, args, token))
        except (KeyboardInterrupt, ProbeError, TimeoutError, OSError, RuntimeError, ValueError) as exc:
            trace.record("interrupted", reason=str(exc) if isinstance(exc, ProbeError) else type(exc).__name__)
    report = evaluate(trace.rows)
    (folder / "summary.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(args.mode, report["verdict"], report["issues"])
    for row in report["cycles"]:
        print(row["cycle"], row["case"], row.get("kwh"), "kWh", row["issues"] or "OK")
    print("Memory:", report["memory"]["trend"])
    return int(report["verdict"] not in ("PASS", "OBSERVED"))


if __name__ == "__main__":
    try:
        sys.exit(main())
    except ProbeError as exc:
        sys.exit(str(exc))
