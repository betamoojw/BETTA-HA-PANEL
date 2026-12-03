<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel86 offline checks and acceptance JSON

Use these examples alongside the [field acceptance procedure](panel86-io-network-acceptance.md). All commands on this page operate on a host, local files or test doubles. They require no panel address or serial port.

## Existing offline tests

Run from the repository root in the host test environment with the C/C++ compiler, cJSON, zlib and KNX component sources already available locally.

```bash
VARIANT=panel86-v1 bash tools/test_host.sh
VARIANT=panel86-v3 bash tools/test_host.sh
python -m unittest discover -s tests/tools -p 'test_panel86*.py' -v
node --test tests/webui/panel86_io.test.mjs
cmake -S tests/knx -B .local/panel86-acceptance-host
cmake --build .local/panel86-acceptance-host --target net_mgr_test knx_service_test knx_api_test
ctest --test-dir .local/panel86-acceptance-host --no-tests=error --output-on-failure -R '^(net_mgr|knx_service|knx_api)$'
```

| Fixture | Assertions to retain in the software report |
| --- | --- |
| `test_panel86_io.c`, `test_user_auth.c`, `test_user_http.c` | GPIO preload/independent commands, guarded endpoints, role policy, JSON validation, bounded/partial UART writes and draining reads. |
| `test_panel86.py`, `panel86_io.test.mjs` | Revision/project rejection before any OTA write to the fake sink, provisioning/route changes, board/role visibility and hex input handling. |
| CTest `net_mgr`, `knx_service`, `knx_api` | Ethernet/station lease selection, service stop/restart on simulated network loss or address change, and guarded KNX handlers with a fake transport. Route selection and KNX service lifecycle are separate fixtures. |

Save the commit/worktree state, variant, command, exit status and test counts. Count skips and missing targets separately. A host C compiler is needed for the Python fixtures. Keep these logs under a software run ID.

## Peer transcript replay

This standalone Python example emits a JSON result for each synthetic transcript. For a bench transcript, pass the current four-byte nonce, peer RX, peer TX and assembled panel RX from the independent logs to the same predicate. Use a fresh nonce for each exchange.

```python
import json
from functools import reduce
from operator import xor

def frame(tag, nonce):
    body = bytes([tag]) + nonce + b"\x00\xff"
    return body + bytes([reduce(xor, body)])

def matched(nonce, peer_rx, peer_tx, panel_rx):
    request, reply = frame(0xA5, nonce), frame(0x5A, nonce)
    return len(nonce) == 4 and peer_rx == request and peer_tx == reply and panel_rx == reply

n = bytes.fromhex("01020304")
q, r = frame(0xA5, n), frame(0x5A, n)
vectors = {
    "independent_reply": (q, r, bytes.fromhex("5A0102030400FFA1"), True),
    "local_send_only": (b"", b"", b"", False),
    "echo": (q, q, q, False),
    "stale": (q, r, frame(0x5A, bytes.fromhex("01020303")), False),
    "bad_checksum": (q, r, r[:-1] + b"\x00", False),
    "duplicate": (q, r, r + r, False),
    "silent_peer": (q, b"", b"", False),
}
results = {name: matched(n, rx, tx, panel) == expected for name, (rx, tx, panel, expected) in vectors.items()}
print(json.dumps({"mode": "offline_fixture", "cases": results, "field_measured": False}))
raise SystemExit(0 if all(results.values()) else 1)
```

## Acceptance JSON

The following worksheet reads saved evidence and prints one JSON report. To use it, copy the Python block to a private work folder as `report.py`. Supply a folder containing:

- `expected.json` from the independently verified build and slot record, with the profile, full SHA-256 values, expected running slot, editor build stamp and run ID. The example below identifies the **historical v1.3 image**. Use the actual unit's records for a v3.x report.
- `app.bin` and `slot.bin` (the original application and its previously verified complete slot readback), `version.json` and `ota.json` (the corresponding HTTP captures). Use private copies. The slot includes padding/tail bytes past the application.
- Optional `observations.json` keyed by case ID from the worksheet. Each entry contains `status`, `source`, `actual` and `evidence` mapping each required source to a nonempty local file. For a pass, use `source: "bench"` and describe the actual measurement in `actual`. Use `blocked` with the reason when a prerequisite is missing; use `fail` for a completed observation that disagrees. An absent case defaults to `not_run`.

```json
{
  "run_id": "com27-20261202-archived",
  "variant": "panel86-v1",
  "git_commit": "ec7abea6",
  "build_date": "Dec  2 2026",
  "build_time": "22:36:40",
  "slot": "ota_0",
  "slot_bytes": 6815744,
  "bin_sha256": "e536368d03cfb916ac84e038412f5440e7d34dada9df17de85f74f32dab82405",
  "slot_sha256": "d6cc7bddd98847918b764c7db3d0af49e456cbeb3b03b1feb69b826af62dc5ad"
}
```

For example, this observation records an explicit equipment gap:

```json
{
  "contacts": {
    "status": "blocked",
    "source": "bench",
    "actual": "The operator had HTTP output levels and no continuity instrument.",
    "evidence": {}
  }
}
```

```python
import hashlib
import json
import sys
from pathlib import Path

base = Path(sys.argv[1])
def load(name):
    return json.loads((base / name).read_text(encoding="utf-8-sig"))

def sha(data):
    return hashlib.sha256(data).hexdigest()

def invalid_input(reason):
    print(json.dumps({"schema": 1, "mode": "archived_evidence", "overall": "blocked", "reason": str(reason)}))
    raise SystemExit(2)

try:
    expected = load("expected.json")
    if not isinstance(expected, dict) or not expected.get("run_id") or not expected.get("variant"):
        invalid_input("Missing run ID or variant in expected.json")
except (OSError, ValueError) as exc:
    invalid_input(exc)
profiles = {"panel86-v1": ("betta-ha-panel-86-v1", 103, 103, 100, 199),
            "panel86-v3": ("betta-ha-panel-86-v3", 300, 399, 300, 399)}
checks = {}
identity = {"status": "blocked", "checks": checks}
try:
    project, low, high, image_min, image_max = profiles[expected["variant"]]
    version = load("version.json")
    silicon = version["silicon"]
    identity.update(project=version["project"], chip_revision=silicon["chip_revision"], git_commit=version["git_commit"])
    checks.update(
        board=version["board"] == "Waveshare ESP32-P4-86-Panel-ETH-2RO",
        project=version["project"] == project,
        chip=low <= silicon["chip_revision"] <= high,
        revision_range=(silicon["image_min_revision"], silicon["image_max_revision"]) == (image_min, image_max),
        build=all(expected[k] and version[k] == expected[k] for k in ("git_commit", "build_date", "build_time")),
        boot=version["ota_image_state"] == "valid" and version["safe_mode"] is False,
    )
    identity["running_slot"] = load("ota.json")["running_partition"]
    checks["running_slot"] = expected["slot"] in ("ota_0", "ota_1") and identity["running_slot"] == expected["slot"]
    image = (base / "app.bin").read_bytes()
    identity["bin_sha256"] = sha(image)
    checks["image"] = bool(image) and identity["bin_sha256"] == expected["bin_sha256"]
    slot = (base / "slot.bin").read_bytes()
    identity["slot_sha256"] = sha(slot)
    checks["slot"] = len(slot) == expected["slot_bytes"] and identity["slot_sha256"] == expected["slot_sha256"]
    checks["application_in_slot"] = bool(image) and slot.startswith(image)
    identity["status"] = "pass" if all(checks.values()) else "fail"
except (OSError, ValueError, KeyError, TypeError) as exc:
    identity["status"] = "fail" if False in checks.values() else "blocked"
    identity["reason"] = str(exc)

required = {
    "unit": ("inventory", "http", "image_info"),
    "access": ("http",), "invalid_parameters": ("http", "peer"),
    "contacts": ("http", "meter"), "rs485_peer": ("http", "peer"),
    "ethernet_dhcp": ("http", "dhcp"), "wifi_fallback": ("http", "dhcp", "timeline"),
    "ethernet_return": ("http", "dhcp", "timeline"), "knx_rebind": ("http", "timeline"),
    "restoration": ("http", "meter", "timeline"),
}
try:
    observed = load("observations.json") if (base / "observations.json").exists() else {}
except (OSError, ValueError) as exc:
    invalid_input(exc)
if not isinstance(observed, dict):
    invalid_input("Expected an object keyed by case ID")
if unknown := observed.keys() - required.keys():
    invalid_input(f"Unknown case IDs: {sorted(unknown)}")

def attached(path):
    if not isinstance(path, str) or not path:
        return False
    target = (base / path).resolve()
    return target.is_relative_to(base.resolve()) and target.is_file() and target.stat().st_size > 0

cases = {}
for name, sources in required.items():
    row = observed.get(name, {"status": "not_run"})
    if not isinstance(row, dict) or row.get("status") not in ("pass", "fail", "blocked", "not_run"):
        invalid_input(f"Invalid status for {name}")
    if row["status"] == "pass":
        reasons = []
        if identity["status"] != "pass" or (name != "unit" and cases["unit"]["status"] != "pass"):
            reasons.append("Device or image identity unverified")
        if row.get("source") != "bench" or not row.get("actual"):
            reasons.append("Missing bench observation")
        refs = row.get("evidence", {})
        for source in sources:
            if not isinstance(refs, dict) or not attached(refs.get(source)):
                reasons.append(f"Missing {source} evidence")
        if reasons:
            row.update(status="blocked", reason=", ".join(reasons))
    cases[name] = row
states = {identity["status"], *(row["status"] for row in cases.values())}
overall = next(s for s in ("fail", "blocked", "not_run", "pass") if s in states)
print(json.dumps({"schema": 1, "mode": "archived_evidence", "run_id": expected["run_id"],
                  "variant": expected["variant"], "identity": identity, "cases": cases, "overall": overall}, indent=2))
raise SystemExit({"pass": 0, "fail": 1, "blocked": 2, "not_run": 2}[overall])
```

Run `python report.py <capture-folder>` with Python 3.9 or newer. Save its UTF-8 JSON output as the report. Exit 0 means all required cases passed, 1 records a failure, and 2 indicates blocked or incomplete evidence.
With the historical expected values, matching archived files and no observations, `identity.status` is `pass` and `overall` is `not_run`.
A wrong project, revision or hash fails identity. Missing files block it. A relay pass without the meter trace or an RS485 pass without the peer transcript becomes blocked.
The worksheet verifies file presence and image identity. The reviewer checks the contents of the meter, peer, permission and network records against the field procedure before entering a pass. Keep synthetic transcripts, secrets and raw private archives out of published reports.
