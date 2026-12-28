<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Guition HA recovery bench

This local harness complements the [host evidence](../../docs/development/ha-request-recovery-validation.md).
The server implements the HA WebSocket subset needed for a Guition Energy dashboard.
It has no upstream, rejects service calls and uses a disposable test credential.

## Loopback

The Web job runs the collection and recovery tests on 127.0.0.1 with the locked
`ha-loopback` dependency group. Replay the tests from the repository root.

```powershell
uv run --locked --only-group ha-loopback python -X utf8 -m unittest discover -s tests/ha_bench -p 'test_*.py' -v
```

For standalone traces use Python 3.11+ with `websockets` 15+.
Only optional bench serial capture uses pyserial.

```powershell
python -X utf8 scripts/ha_bench.py loopback
python -X utf8 scripts/ha_bench.py loopback --sequence long
python -X utf8 scripts/ha_bench.py replay --trace <run-directory>/events.jsonl
```

The default mode opens two ephemeral listeners on 127.0.0.1. A synthetic panel
uses a real WebSocket and serves synthetic GET responses. It learns the scenario
only from the wire. Before the first preference request, it sends `get_config`
once and checks that `result.components` includes `energy`.
The client uses a 20× clock, 20 s deadline, 60 s failure delay,
2 s before statistics and 400 ms between batches. Healthy cycles wait 10 model
seconds, or 190 for the long run. The measured gaps include host scheduling.
These tests do not run the embedded client or measure physical memory.

## Scenarios

Start each sequence with C. The default is `CPLDSR`. Use `--sequence CP` for
a shorter control and recovery run. Each completed cycle should advance the
revision once and import exactly 7, 8, 9, … kWh from three grid statistics.

| Case | Peer behavior | Required evidence |
| --- | --- | --- |
| C | Valid preferences and two batches of 2+1 | One fresh snapshot, no error |
| P | Withhold preferences A and answer light traffic | Timeout, idle slot, new ID B and fresh data on the same socket |
| L | Send A while B is pending, hold B for 3 s, replay A after completion | B remains busy, no old statistic requested, no premature recovery |
| D | Repeat the final positive statistics reply after 4 s | Snapshot revision, timestamp and total stay unchanged |
| S | Stage 40+2, withhold the second batch, send its stale 100 during and after the new second batch | A fresh preference fetch and both batches, no partial or mixed publication |
| R | Reject the first preference request with `unauthorized` | One rejection, no timeout, successful retry after 60 s |

The server probes responsiveness with a JSON ping and a subscribed state event.
It keeps processing frames while a reply is withheld. Statistics retries can clear
the degraded flag at the successful preferences step. A positive flag alone does
not prove a fresh completed snapshot.

## Authorized bench only

1. Identify the capacitive Guition S3, IP, running image and slot independently.
   Back up the panel and verify the original credentials are recoverable. Use a
   dedicated isolated test network and test token. Changing the HA URL requires a
   token in the same save and a restart. The harness never writes panel settings.
   Keep the HA Energy page, entity subscriptions, valid clock and normal services
   stable. Disable unrelated editor polling at the client. Avoid page changes.
2. For a passive check with existing settings, use
   `python scripts/ha_bench.py observe --panel <panel-ip> --minutes 30`.
   This only reports observations. It cannot verify injected timeouts.
3. For an isolated trial, start
   `python scripts/ha_bench.py bench --panel <panel-ip> --bind <test-pc-ip> --sequence long`.
   Supply literal private IPv4 addresses. The listener accepts only the specified
   peer at `ws://<test-pc-ip>:8123/api/websocket`. It waits up to ten minutes
   for the panel. Enter the disposable secret at the hidden prompt. Never use a
   production token. If panel login is protected, add `--user <admin-name>`
   and enter the panel password locally. HTTP and ws are unencrypted.
4. The server authenticates one client, checks public identity and the firmware
   source stamp, idle valid OTA slot and diagnostic counters before releasing
   auth_ok. Use a stable boot, a valid clock and the existing Guition dashboard.
   The harness cannot prove that the serial port belongs to this HTTP endpoint.
   `--serial COM28` explicitly enables filtered 115200-baud reception. Opening a
   port can reset the board. A reset, disconnect, control attempt or missing probe
   invalidates the trial. Without serial, no serial evidence is claimed.
5. After the run, restore any authorized changes locally. Verify the original HA
   connection, layout and chart history, MQTT, KNX, login and OTA state separately.

## Evidence

Each run creates a new folder under `.local/ha-bench/` (or `--out`).
`events.jsonl` records relative monotonic seconds, request IDs, event categories,
bounded HTTP measurements and selected serial events. No raw frames, credentials,
settings dump or entity names are retained. `summary.json` contains cycle verdicts
and memory comparisons. Replay uses no network. Missing evidence or a failed check
returns a nonzero exit status. Review failures against raw timing before diagnosis.

The energy GET can schedule a preview when the refresh interval has elapsed. Only probe it after the
peer has sent the final batch, about +1 s and +7 s. An unavailable snapshot stops
the trial. A sampled timeout at 19–22 s and retry around 80 s (60 s for R) are
idle-bench review windows. Only the firmware's reservation clock defines expiry.
Tests use the peer's receive time and HTTP observation interval, not LCD timing.

The long sequence runs a warm-up and six control/fault pairs. Allow roughly
3 h 15 min on hardware at a 15 min natural refresh interval. Compare +5, +60
and +180 s heap samples and 30 min task snapshots. The summary counts low-memory
samples below 12, 8 and 5 KiB, tracks minimum stack margins and compares paired
+180 s deltas and first/last three medians. A persistent decline exceeding twice
the median absolute consecutive control change triggers REVIEW. Inspect heap
fragmentation and workload before inferring a leak. Low-water marks need not recover.
