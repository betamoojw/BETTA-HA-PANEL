<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Home Assistant request recovery

Offline validation on 2026-12-21 against `dev` base `4248cd7`.
The tests used a simulated monotonic clock, synthetic payloads and a local transport stub.
No panel, account or Home Assistant server participated.

## Reproduction

In the baseline, the client checked whether a large WebSocket request was active
before entering the only registration path that could evict an expired callback.
A lost reply kept the busy flag set even after the callback's 15-second deadline.
The energy timeline could stop waiting after 20 seconds without releasing that flag.
Admission and registration were also separate critical sections.

A probe compiled the baseline gate, registration, send and cancellation functions.
It started at 1,000 ms in one connected epoch, accepted the send and withheld its result.

| Elapsed simulated time | Baseline observation |
| --- | --- |
| 15,001, 20,000, 45,000 and 60,000 ms | Each new large request returned `ESP_ERR_INVALID_STATE`. Total sends stayed at one. |
| While blocked | Light traffic remained eligible. |
| 500 ms after explicit cancellation | A second large send succeeded. |

The assessment also reported two energy preference failures on COM28 and 15 in an
earlier COM24 voice test. That warning is emitted when the client receives a result
without a positive success flag. The probe cannot explain those replies or attribute
them to memory pressure. The baseline probe did not demonstrate concurrent double admission.

## Recovery and limits

- A single fixed record covers callback commands, weather bootstrap, energy preferences
  and energy statistics. The client reserves it under the state mutex before sending.
  Discovery, auxiliary HTTP pressure and the 400 ms cooldown still restrict admission.
  Pings and subscriptions can proceed. No task, timer or unbounded request queue was added.
- The receive worker checks the 20-second deadline even on an empty queue and again
  before accepting a result. The first completion detaches the record. The callback
  runs after unlocking. A disabled session, stale ID or duplicate result cannot complete
  a new registration. Explicit cancellation matches both callback and token.
- UI teardown revokes its token first. If the client mutex is busy, normal completion
  or expiry retires the registration. Destroyed cards cannot receive a detached result.
  Recorder workers drain an already claimed local completion before reusing buffers.
- A timeline fetch also checks the registration version before requesting another
  channel or publishing data or backoff. Replacing a card can reuse its slot without
  changing the HA session. Re-registering the same binding keeps its valid data.
- A failed energy batch discards partial results and schedules preferences again after
  60 seconds. A missing forecast response schedules a check of the current layout after
  five minutes, subject to the usual weather, connection and load checks.
  Recovery never resubmits a user control.
- The next large request becomes eligible 400 ms after expiry is processed, subject
  to the other limits. A busy worker can delay that check. A widget's next scheduled
  read and the arrival of fresh data can take longer.

## Diagnostics

Administrators can inspect `requests` in `GET /api/ha/diagnostics`. The existing
missing-entity list remains separate. The added fields contain fixed categories,
durations and counters. They do not include service data, tokens or server error text.

| Field | Interpretation |
| --- | --- |
| `busy_ms` | Monotonic age of the outstanding large request, zero when idle |
| `last_success_age_ms` | Age of the last positive tracked result, null before one succeeds |
| `timeouts`, `rejected`, `send_failures` | Missing result by deadline, negative result, or failure preparing or sending an admitted request |
| `rx_drops` | Incoming queue payload allocation failures and messages discarded on overflow, across all message types |
| `failed_request`, `last_failure` | Most recent failed category and reason, retained after recovery |
| `degraded`, `recoveries` | Active failure and count of transitions back to healthy on a positive tracked result |

Counters reset when HA is suspended or the device restarts. A rejected admission while
busy does not count as a failed send. The [editor warning](../home-assistant.md#connected-but-readings-have-stopped-updating)
describes the shared request path. Its disappearance cannot establish the freshness of any one entity.

## Offline results

The host suite runs `tests/host/test_ha_requests.c` through `tools/test_host.sh`.
The fixture compiles the production send, reservation, receive-loop step, result
dispatch and diagnostics functions with the production request state machine.
It substitutes the clock, transport, RTOS primitives and message parser.
The Windows run compiled the individual targets with Zig and repository cJSON.

| Check | Observed result |
| --- | --- |
| `panels3`, `panel10`, `panel4` and `paneljc` host profiles | 100 cycles each. Each cycle dropped one queued reply, processed a light message and sent a ping. The request remained active at 19,999 ms, expired at 20,000 ms and blocked admission for another 399 ms. Admission succeeded at +400 ms. |
| Completion accounting per profile | 100 timeouts, 100 recoveries, 100 queue drops and 300 sends during those cycles. No outstanding record or extra callback after late and duplicate replies. |
| Contention and cancellation | Two callers, one admitted. Same token with another callback, wrong token, old epoch, busy cancellation, disconnect during retry and disable/re-enable passed. An ambiguous service send failed after one attempt. |
| Diagnostics JSON | Parsed the production handler's response through a fake HTTP sink. Timeout, rejection, send failure, recovery, inactive HA, age before and after success and the existing missing-entity array passed. |
| Energy and weather | Both energy phases released the slot and scheduled the 60-second retry. One weather refresh was due at 300 seconds after expiry. |
| Recorder and Parqet | 226 weekly-history checks with the suite's shortened wait and 11 scheduler scenarios passed. A temporary timeline probe ran 100 cycles with 200 completion races. |
| 480 × 480 and 720 × 720 SDL, fixed clock | Each passed 404 controls including to-do and vacuum lifetime, 42 weather, 2,351 energy, 6,179 history and 72 Parqet checks. The energy page and history popup probes each measured zero net growth over 300 cycles on the Windows host heap. |
| Web editor | 829 Node tests passed again with the local native KNX fixture, none skipped. Earlier Chrome checks covered seven languages, two themes, two viewport widths and three failure reasons in 84 synthetic combinations, plus recovery. |

## Pre-commit fault injection

The review used the same baseline and tested the actual worker and request builders.
Windows history tests used a local POSIX time shim and the fixture clock. They do
not establish behavior across daylight-saving changes.

| Probe | Before the review fixes | Result after correction |
| --- | --- | --- |
| Replace a timeline card during a read | The new card inherited 42 kWh from the old binding and waited 900 s to refresh. | The replacement stayed in loading state until its own 7 kWh reply. Late failure, changed source, unchanged registration, multi-channel reads, busy retry and session change passed. |
| Fail weekly worker creation at the lock, signal, queue and task | Four failed starts left six semaphore handles including mutexes, plus three queues. | Zero handles or tasks left by each failed start. The next start succeeded. After 1,000 mixed requests only one resident worker, one queue and two semaphore handles remained, with zero live result allocations. |
| Fail timeline startup | A failed reply semaphore left the mutex installed. A task exiting on work-buffer allocation failure could leave its handle set. | Signal, work-buffer and task failures allowed another registration. No card was published on failure. The reusable synchronization pair remains after a failed buffer or task allocation. |
| Fail the 17th allocation in the old weekly request builder | The transport received a command without `statistic_ids`. Deleting it left three allocations live. | The parent owns attached arrays from creation. All required fields must succeed before sending. |

The shared cJSON fault hook fails one allocation at a time, then checks that no
tracked allocation remains. The four client profiles each covered 92 failure
points across preferences (8), statistics (32), weather (26) and a service with
a response (26). No failed payload was sent. An admitted failure released the
slot and a late reply did not redeliver its callback. Separate suites exercised
61 weekly Recorder points, 26 timeline points and 13 Parqet points. Complete
requests worked again after injection. The HA MCP service payload suite also passed.

The additional 480-pixel energy regression initially missed its tap target. The test
used x=560 for Gas and Water on every display. It now taps the compact node centers
at (405, 80) and (405, 278) and Solar at (242, 80). The same assertions passed on
both geometries. The Guition CI group now selects `energy-480x480` separately
with the fixed clock and fails if the case is absent. SDL uses simulated replies,
so the host worker tests above provide the evidence for transport recovery.

## Firmware builds

Local `dev` working tree based on `4248cd7`, v0.9.2, ESP-IDF 6.1.1.
`scripts/build.ps1` built the variants serially with their own manifests and
unchanged dependency locks. The table uses the application stamp on 2026-12-21.
The image checksum, embedded ELF digest, archived ELF and linked HA objects
were verified. Both generated partition tables allocate 6,815,744 bytes to
each of `ota_0` and `ota_1`. Neither image was installed.

| Variant | Stamp | BIN bytes | Free bytes per slot | BIN SHA-256 |
| --- | --- | ---: | ---: | --- |
| `panels3` (Guition) | 22:38:27 | 4,658,112 | 2,157,632 | `c390221b2cf6d12b416df2f80f9aea72a6f1b53b13cbec4fd7677bf7e0686f12` |
| `panel10` | 22:27:53 | 6,654,368 | 161,376 | `dae3eab7d5a9a7fea3fcadb138538cd8122d8e969a956cea464e710438f6438e` |

Panel10 triggered the ESP-IDF low partition headroom warning (2% free).
The partition layout and the request limits were unchanged by the review.

## Remaining device checks

Use a test server and matched layouts on a low-memory S3 and a camera/voice P4.
Withhold a read reply while keeping the socket alive. Compare idle and loaded worker
intervals, queue occupancy, free and largest internal blocks and task stack margins.
Verify one timeout, continued light traffic, another read after cooldown and a fresh
widget value without reconnecting. Compare a rejected reply and a reconnect with a
late reply. Check for monotonic resource loss over repeated cycles. These timings,
heap margins and real server behavior remain unmeasured.
