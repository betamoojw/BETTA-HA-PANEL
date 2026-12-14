# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Machine-readable evidence, Excel-compatible matrix and Chinese acceptance record."""
from collections import Counter
import csv
from datetime import datetime, timezone
import json
from pathlib import Path

from dvt_cases import BASE, CASES, NATIVE_WIFI, PROJECTS, RELAYS, WIRED, witnesses

LABELS = {
    "NOT_TESTED": "未测", "N/A": "不适用", "PLANNED": "待测", "MOCK_OK": "模拟符合",
    "MOCK_FAILED": "模拟异常", "PASS": "通过", "FAIL": "失败", "BLOCKED": "证据不足",
    "PENDING_REVIEW": "待人工复核", "ATTESTED": "已签认", "OPEN": "待核对",
}
HEADINGS = {
    "dry-run": "离线测试计划 · 未连接设备，未执行验收",
    "mock": "模拟 API 回放 · 未连接设备，所有模拟结果均不计入实机验收",
    "live": "实机只读取证 · 仅签认记录覆盖的板型和用例有效",
}


def utc():
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def matrix(results):
    cells = {(r["variant"], r["case"]): r["status"] for r in results}
    for variant in PROJECTS:
        row = [variant, "Native" if variant in NATIVE_WIFI else "Hosted C6",
               "IP101" if variant == "panel10-ip101" else "ETH-2RO" if variant in RELAYS else "—",
               2 if variant in RELAYS else 0]
        for key, spec in CASES.items():
            row.append("N/A" if spec.wired and variant not in WIRED else cells.get((variant, key), "NOT_TESTED"))
        yield row


def table(headers, rows):
    def line(row):
        return "| " + " | ".join(str(x) for x in row) + " |"
    return [line(headers), line(["---"] * len(headers)), *map(line, rows), ""]


def snapshot(phase):
    if not phase["samples"]:
        return "—"
    row = phase["samples"][-1]
    if "network" not in row:
        return row.get("check", "缺少网络响应")
    net = row["network"]
    trial = net["apply"]
    fields = [net["interface"], net["ip"] or "无上游", trial["state"]]
    if trial["seconds"]:
        fields.append(f'{trial["seconds"]} s')
    if "observed_delay_s" in phase:
        fields.extend([trial["error"], f'观察 {phase["observed_delay_s"]} s'])
    if "relays" in row:
        fields.append("R1/R2 " + "/".join(str(int(x)) for x in row["relays"]))
    if "services" in row:
        fields.append("KNX epoch " + str(row["services"]["routing_epoch"]))
    return " · ".join(fields)


def report(data):
    mode = data["mode"]
    results = data["results"]
    summary = data["summary"]
    lines = ["# BETTA HA Panel 网络 DVT 验收记录", "", f"**{HEADINGS[mode]}**", "",
             f'运行编号 {data["run_id"]}　|　记录时间 {data["finished_utc"]}　|　台架 {data["asset"]}', "",
             f"工具基线 `{BASE}`。实机固件标记和芯片修订号以 JSON 样本为准。", "",
             "　·　".join(f"{LABELS[k]} {v}" for k, v in summary["counts"].items()) +
             f'　·　**已通过实机验收 {summary["hardware_pass"]} 项**', "",
             "## 多板型矩阵", "",
             "单元格按本次运行计数。完整矩阵见 matrix.csv，未覆盖的板型与用例保持未测。", ""]
    rows = list(matrix(results))
    lines += table(["配置", "Wi-Fi", "有线", "继电器", "适用", "本次覆盖", "实机通过"],
                   [r[:4] + [len(CASES) - r.count("N/A"), sum(v not in ("NOT_TESTED", "N/A") for v in r[4:]),
                             r.count("PASS")] for r in rows])
    lines += ["## 操作与判据", "",
              "仅在隔离且获授权的台架操作。预留 DHCP 地址，排除静态地址冲突，固定屏幕方向，备份原配置和独立取证记录。"
              "浏览器、测试路由器、网线、电源和其他外部操作均需人工完成。结束或中止后由授权人员复核并恢复原配置。", "",
              "每个稳定阶段需两次匹配，间隔至少 2 秒。单阶段采样上限 60 秒，超时用例按设备剩余秒数单独计时。"
              "断联不能证明回滚。任何待核对项都会阻止实机通过。", "",
              "自动比对运行地址、保存值、路由与确认状态。配置完整性按规范化 JSON 的 SHA-256 比对。"
              "两路继电器读数只代表采样时刻，时钟有效不证明 SNTP 刚刚同步，接口 DNS 不证明实际解析出口。", ""]
    for key, spec in CASES.items():
        selected = [r for r in results if r["case"] == key]
        if not selected:
            continue
        lines.extend([f"### {key}　{spec.title}", "",
                      "　·　".join(f'{r["variant"]} {LABELS[r["status"]]}' for r in selected), ""])
        lines += table(["阶段", "采集路径", "人工操作与核对项"],
                       [[s.name, s.via, s.action] for s in spec.steps])
        if mode == "live":
            record = selected[0]
            lines += table(["阶段", "访问地址", "取样数", "末次观测", "结果"], [
                [p["name"], p["host"], len(p["samples"]) + len(p.get("countdown", [])), snapshot(p),
                 "符合" if p["status"] == "MATCH" else "未完成"] for p in record["steps"]])
            lines += table(["独立证据", "复核", "编号"],
                           [[i["check"], LABELS[i["status"]], i.get("reference", "—")] for i in record["manual"]])
        else:
            checks = dict.fromkeys(x for r in selected for x in witnesses(r["variant"], key))
            lines.extend(["- " + x for x in checks] + [""])
        for record in selected:
            if "reason" in record:
                lines += [f'- {record["variant"]}　`{record["reason"]}`', ""]
    lines += ["## 证据边界", "",
              "自动记录仅包含允许的状态字段和配置摘要。外部证据编号需在台架记录中对应到本次运行、操作者和时间。"
              "Host 测试、模拟回放、CI 和编译结果均不能证明实际联网、服务连续性或物理触点状态。", ""]
    return "\n".join(lines)


def write_reports(directory, mode, asset, started, results):
    data = dict(schema=1, mode=mode, run_id=Path(directory).name, asset=asset, source=BASE,
                started_utc=started, finished_utc=utc(), timebase="virtual" if mode == "mock" else "monotonic",
                summary=dict(counts=dict(Counter(r["status"] for r in results)),
                             hardware_pass=sum(r["hardware"] == "PASS" for r in results) if mode == "live" else 0),
                cases={k: dict(title=s.title, steps=[vars(t) for t in s.steps], wired=s.wired)
                       for k, s in CASES.items()}, results=results)
    with (directory / "results.json").open("w", encoding="utf-8") as stream:
        json.dump(data, stream, indent=2, ensure_ascii=False, allow_nan=False)
        stream.write("\n")
    with (directory / "matrix.csv").open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["固件配置", "Wi-Fi", "有线", "继电器", *CASES, "模式"])
        writer.writerows([*row, mode] for row in matrix(results))
    (directory / "report.zh-CN.md").write_text(report(data), encoding="utf-8")
    return data["summary"]
