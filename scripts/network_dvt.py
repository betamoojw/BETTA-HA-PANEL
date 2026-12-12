# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""BETTA network DVT. The default path creates a plan without any network access."""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import sys

DVT = Path(__file__).resolve().parents[1] / "tests" / "network_dvt"
sys.path.insert(0, str(DVT))
from dvt_api import Blocked, ReadOnly, address, credentials, require, validate
from dvt_cases import CASES, PROJECTS, WIRED
from dvt_mock import Transcript
from dvt_report import utc, write_reports
from dvt_runner import Operator, plan, run


def parse_args(argv):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("--mode", choices=("dry-run", "mock", "live"), default="dry-run")
    parser.add_argument("--config", type=Path, help="Local bench JSON. Required for live reads.")
    parser.add_argument("--variant", choices=PROJECTS, help="Filter the offline board matrix.")
    parser.add_argument("--case", choices=CASES, help="Exactly one case per live run.")
    parser.add_argument("--authorize-read", metavar="ASSET", help="Live only. Must match the bench asset.")
    parser.add_argument("--out", type=Path, default=Path(".local/network-dvt"), help="Parent for unique run folders.")
    return parser.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    live = args.mode == "live"
    try:
        if live:
            require(args.config and args.case and args.authorize_read and not args.variant,
                    "live_requires_config_case_and_explicit_asset")
        else:
            require(not args.authorize_read, "authorization_only_for_live")
        path = args.config or DVT / "bench.example.json"
        config = json.loads(path.read_text(encoding="utf-8-sig"))
        validate(config, live, args.case)
        if live:
            require(args.authorize_read == config["asset"], "authorization_mismatch")
            require(args.case not in {"WIFI", "ETH", "POWER"} or config["auth"] == "basic",
                    "reboot_requires_basic_auth")
        boards = [config["variant"]] if args.config else [args.variant] if args.variant else PROJECTS
        require(not args.config or not args.variant, "choose_config_or_variant")
        cases = [args.case] if args.case else CASES
        selection = [(b, c) for b in boards for c in cases if not CASES[c].wired or b in WIRED]
        require(selection, "case_not_applicable")
    except (OSError, ValueError, TypeError, AttributeError, KeyError, RecursionError, Blocked) as error:
        print(str(error) if isinstance(error, Blocked) else "Invalid bench file.", file=sys.stderr)
        return 2

    started = utc()
    directory = args.out / (args.mode + "-" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S%fZ"))
    directory.mkdir(parents=True)
    results = []
    for board, case in selection:
        cfg = dict(config, variant=board)
        if live:
            hosts = {address(cfg, step.via) for step in CASES[case].steps}
            print("只读 HTTP。请核对独立台架、设备身份、下列地址及授权范围。")
            print(config["asset"], board, case, *sorted(hosts))
            print("程序不会写入设备。只有经单独授权才可执行提示中的人工操作。输入 q 随时中止下一步。")
            try:
                require(input("输入台架编号以开始只读采集。 ").strip() == cfg["asset"], "operator_aborted")
                api = ReadOnly(hosts, credentials(cfg["auth"]))
                record = run(cfg, case, "live", api, Operator())
            except (Blocked, KeyboardInterrupt, EOFError) as exc:
                record = plan(board, case, "live")
                record.update(hardware="BLOCKED", reason=str(exc) if isinstance(exc, Blocked) else "interrupted")
        elif args.mode == "mock":
            fake = Transcript(cfg, case)
            record = run(cfg, case, "mock", fake, fake)
        else:
            record = plan(board, case, "dry-run")
        results.append(record)
    summary = write_reports(directory, args.mode, config["asset"] if live else "OFFLINE", started, results)
    print(directory.resolve())
    print(json.dumps(summary, ensure_ascii=False))
    if any(r["status"] in {"MOCK_FAILED", "FAIL"} for r in results):
        return 1
    if live and results[0]["hardware"] != "PASS":
        return 3
    return 0


if __name__ == "__main__":
    sys.exit(main())
