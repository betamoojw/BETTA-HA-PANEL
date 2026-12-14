<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Read-only network DVT

Run at the repository or extracted kit root on Windows with Python 3.10 or newer. Only the standard library is needed.
The Chinese prompts and Markdown report are for bench operators. Keep reports and real bench files outside source control.

## Offline checks

```powershell
python -X utf8 scripts/network_dvt.py
python -X utf8 scripts/network_dvt.py --mode mock
python -X utf8 scripts/network_dvt.py --mode mock --variant panel86-v3 --case FAILOVER
python -X utf8 -m unittest discover -s tests/tools -p test_network_dvt.py -v
```

The default creates a plan. Mock mode replays synthetic API responses with a virtual monotonic clock.
Neither mode opens sockets or prompts for secrets. The HTTP transport test binds only to IPv4 loopback.
The repository-only manifest comparison uses the existing editor fixture and skips in a standalone kit.
No result from these modes, a host fixture or CI qualifies a device.

The 14 cases cover 112 applicable board/case combinations. Use `--out DIR` to change the parent of unique
run folders under `.local/network-dvt`. Each folder contains the following files.

- `results.json` records the source baseline, UTC run times, per-step monotonic offsets in seconds,
  requested paths, allowed measurements, intermediate observations and witness references.
- `report.zh-CN.md` contains the Chinese procedure, case results and manual evidence still required.
- `matrix.csv` uses UTF-8 with a BOM for Excel. It represents this run only. N/A means absent hardware.
  NOT_TESTED means the case is applicable but was outside this run.

## Authorized bench only

Use a physically isolated test bench, a known unit and a dedicated administrator. The existing firmware serves HTTP
in clear text. Reserve each management IP for that unit and independently verify ownership before starting.
The reader never scans, follows redirects, uses proxies or visits advertised reconnect targets.
It requests the public version first. A subsequent authenticated status read is needed to verify MACs.
No endpoint writes, serial access, automation of relays, service commands, firmware updates or router changes are implemented.
A read authorization does not authorize manual configuration changes, cable moves, reboots or power interruption.

1. Record the configuration, loaded project, screen orientation and recovery route independently. Use a private test
   dashboard with representative widgets and KNX bindings, isolated outputs and a separate contact recorder.
2. Copy `tests/network_dvt/bench.example.json` to a private file. Set the asset ID, variant, exact clean
   `git_commit` returned by the target, station MAC and, for wired targets, Ethernet MAC. The example identity is blocked.
   WIRED_ONLY uses the Ethernet MAC because station initialization can be skipped.
3. Set the router reservations and unused static addresses on private IPv4 networks. Keep both interface blocks
   in the template. Use distinct resolver sets per interface, distinguish static from DHCP DNS and leave unused
   optional gateway or DNS2 fields empty. The addresses in the file are expected readings. No values are written.
4. Select one case. Set `BETTA_DVT_USER` and enter the password at the hidden prompt. Alternatively choose
   `"auth": "session"` and supply the existing 64-character `betta_session` value in the process environment variable
   `BETTA_DVT_SESSION`. Clear it after use. Restart cases require Basic because a session can expire across boots.
5. Only after explicit authorization, replace the example inventory label below. Check all destinations before
   typing the same label at the prompt. Prepare the requested baseline first, then follow each prompt in order.
   The clock starts when a transition is armed. For a timed trial press Enter just before saving, then act immediately.
   For INVALID supply only the sanitized response fragment described below.

```powershell
Copy-Item tests/network_dvt/bench.example.json .local/bench.json
# Edit the copy with the approved inventory and IP plan before starting any live read.
$env:BETTA_DVT_USER = "bench-admin"
python -X utf8 scripts/network_dvt.py --mode live --config .local/bench.json --case CAP --authorize-read LAB-001
```

In a new extraction, run the default plan once to create `.local`. Do not pass secrets as arguments.
Use an existing lab client for the separately authorized INVALID submission. The browser may reject the edit locally.
An actual rejection must include the following HTTP status and fields. A browser-only validation warning is insufficient.

```json
{"status":400,"body":{"ok":false,"field":"wifi.ipv4.netmask","error":"invalid_netmask"}}
```

## Criteria and limits

- CAP checks the exact project, clean source stamp, silicon range, manifest schema, native or hosted Wi-Fi,
  AP, independent IPv4 capabilities, Ethernet and local I/O. The two ETH-2RO presets use separate projects.
  Panel10 uses the same project with Ethernet off or with the explicit external IP101 option.
- WIFI and ETH compare the candidate, confirmed profile and rebooted state, then repeat in DHCP. Use the changed
  ready address to confirm in the Web UI. Keep other profiles fixed. Check each resolver with independent query logs.
- FAILOVER and NOLEASE require both upstreams, HA, MQTT, valid time and KNX routing on the isolated bench.
  Check status, object count and a new routing epoch at each route change. Use independent HA, broker, multicast
  and NTP records to establish actual service recovery. Clock validity alone cannot show a new SNTP exchange.
- AP, CONFLICT and RECOVER need an independent client. Rejoin after a subnet move. A safe alternate subnet can
  remain in use. Do not assume an immediate move back. WIRED_ONLY uses a separate unprovisioned sample.
  During AP, verify that the final uplink switch is locked. Interrupt the isolated test signal while keeping
  the Wi-Fi profile enabled, verify local access, then restore the signal and check automatic reconnection.
- TIMEOUT follows a Wi-Fi static candidate back to the original DHCP reservation. BROWSER observes an always-on
  AP candidate through the unchanged station after the operator closes the UI. Only the AP can confirm that change.
  Both require an initial reading of at least 165 s, a countdown consistent with an armed 180 s trial,
  monotonic samples within 3 s of expectation, gaps no larger than 10 s, a timeout reason and restored settings.
  The terminal window allows 2 s early for measurement and 10 s late including two matching samples.
  A missing response cannot establish rollback. CANCEL requires a different reason.
  POWER needs a new boot instance, power-on reset, consistent uptime and independent evidence of the interruption.
- Require two matching observations separated by at least two seconds within 60 s per ordinary transition.
  A failed request is never used as a positive observation. Record every missing prerequisite and re-run the case.
  Dashboard/Widget and KNX configuration are compared as canonical JSON hashes. The API projects the current
  orientation, so hold it fixed. Relay samples check both readback bits between reboots. An independent trace must
  cover gaps, transients and both contacts. Evaluate cold start separately. Never drive a relay as a test stimulus.
- Record each independent witness in the external bench log with the run ID, operator, exact times and verdict.
  Enter its `EV-123` style reference only for a verified result, FAIL for a failure or Enter to leave it open.
  References are operator attestations. The program does not authenticate external records.
  Stop with q at a step or Ctrl+C. An interrupted run cannot pass.
  After any run, independently verify recovery and restore the pre-test configuration with separate authorization.

The result codes are 0 for a completed plan, successful mock or fully attested live case, 1 for a failed check,
2 for invalid arguments or bench data and 3 for blocked or incomplete live evidence.
Only a live case with matching observations and every required witness can be PASS.
Reports contain private IPs, hardware identity and hashes. Protect them as bench records.

## Repository cross-checks

See [network capabilities](../../docs/development/hardware-capabilities.md),
[ETH-2RO acceptance](../../docs/development/panel86-io-network-acceptance.md) and
[offline acceptance](../../docs/development/panel86-acceptance-replay.md).
The existing host harness extracts the production functions for the trial, IPv4/DNS and route fixtures.
Use a native host C compiler through CC. Do not use an ESP cross-compiler for this step.

```powershell
python -X utf8 -m unittest discover -s tests/tools -p test_panel86.py -k bounded_network_trial -k ipv4_client_and_dns -k provisioning_and_route_changes -v
```
