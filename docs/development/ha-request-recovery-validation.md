<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Home Assistant request recovery

The 2026-12-21 offline checks on `dev` base `4248cd7` used a simulated monotonic clock, synthetic payloads and a local transport stub.
The [COM24 checks](#com24-energy-preference-rejections) below used a real Panel10 and Home Assistant.

## Reproduction

The baseline checked for a busy WebSocket before evicting expired callbacks. Admission and registration locked separately.
A lost reply kept the busy flag set beyond the 15-second callback deadline and the 20-second timeline wait.

A probe of the compiled gate, registration, send and cancellation paths withheld one accepted result at 1,000 ms in a connected epoch.

| Elapsed simulated time | Baseline observation |
| --- | --- |
| 15,001, 20,000, 45,000 and 60,000 ms | Each new large request returned `ESP_ERR_INVALID_STATE`. Total sends stayed at one. |
| While blocked | Light traffic remained eligible. |
| 500 ms after explicit cancellation | A second large send succeeded. |

The assessment reported two Energy preference failures on COM28 and 15 in a COM24 voice test. The client saw no positive success flag.
The probe did not establish a cause, a link to memory pressure or concurrent double admission.

## Recovery and limits

- The client reserves one record under the state mutex for callback commands, weather bootstrap, Energy discovery, preferences or statistics.
  Discovery, HTTP load and the 400 ms cooldown limit admission. Pings and subscriptions continue. No new task, timer or unbounded queue.
- The receive worker checks the 20 s deadline even on an empty queue and before accepting a result. First completion detaches the record.
  Callbacks run after unlocking. Disabled sessions, stale IDs and duplicates cannot complete new registrations. Cancellation matches callback and token.
- UI teardown revokes its token first. If the mutex is busy, completion or expiry retires the registration. Destroyed cards cannot receive results.
  Recorder workers drain a claimed local completion before reusing buffers.
- Timeline reads check registration versions before requesting another channel or publishing data or backoff.
  A replacement can reuse a slot in the same session. Re-registering the same binding keeps its valid data.
- A failed statistics batch discards partial results. Saved HA Energy pages retry preferences after 60 s.
  Missing forecasts trigger a layout check after five minutes, subject to weather, connection and load checks. Recovery never replays a user control.
- Large requests become eligible 400 ms after expiry processing. Load, other limits and scheduled reads can delay fresh widget data.

## Diagnostics

Administrators can inspect `requests` in `GET /api/ha/diagnostics` separately from the missing-entity list.
Fixed categories, durations and counters exclude service data, tokens and server error text.

| Field | Interpretation |
| --- | --- |
| `busy_ms` | Monotonic request age in whole milliseconds. Zero can mean idle or a request less than 1 ms old. |
| `last_success_age_ms` | Age of the last positive tracked result affecting health, null before one succeeds |
| `timeouts`, `rejected`, `send_failures` | Missing result by deadline, rejected or invalid result, or failure preparing or sending an admitted request |
| `rx_drops` | Incoming queue payload allocation failures and messages discarded on overflow, across all message types |
| `failed_request`, `last_failure` | Most recent failed category and reason, retained after recovery |
| `degraded`, `recoveries` | Active failure and count of transitions back to healthy on a positive tracked result |

Suspending HA or restarting resets counters. A busy slot refusing admission does not count as a failed send.
The [editor warning](../home-assistant.md#connected-but-readings-have-stopped-updating) tracks shared request health, not individual entity freshness.

## Offline results

`tools/test_host.sh` runs `tests/host/test_ha_requests.c` with production state, send, reservation, receive step, result dispatch and diagnostics.
The fixture replaces clock, transport, RTOS primitives and parser. The 2026-12-21 Windows run used Zig and repository cJSON.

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

The review exercised the actual worker and builders. Windows history used a POSIX time shim and fixture clock, without daylight-saving tests.

| Probe | Before the review fixes | Result after correction |
| --- | --- | --- |
| Replace a timeline card during a read | The new card inherited 42 kWh from the old binding and waited 900 s to refresh. | The replacement stayed in loading state until its own 7 kWh reply. Late failure, changed source, unchanged registration, multi-channel reads, busy retry and session change passed. |
| Fail weekly worker creation at the lock, signal, queue and task | Four failed starts left six semaphore handles including mutexes, plus three queues. | Zero handles or tasks left by each failed start. The next start succeeded. After 1,000 mixed requests only one resident worker, one queue and two semaphore handles remained, with zero live result allocations. |
| Fail timeline startup | A failed reply semaphore left the mutex installed. A task exiting on work-buffer allocation failure could leave its handle set. | Signal, work-buffer and task failures allowed another registration. No card was published on failure. The reusable synchronization pair remains after a failed buffer or task allocation. |
| Fail the 17th allocation in the old weekly request builder | The transport received a command without `statistic_ids`. Deleting it left three allocations live. | The parent owns attached arrays from creation. All required fields must succeed before sending. |

The cJSON hook failed one allocation at a time and checked for zero tracked allocations after cleanup.
Each client profile covered 92 failures across preferences (8), statistics (32), weather (26) and a service with a response (26).
No failed payload was sent. Admitted failures released the slot. Late replies did not repeat callbacks.
Separate suites covered 61 weekly Recorder points, 26 timeline points and 13 Parqet points.
Complete requests worked again after injection. The HA MCP service payload suite also passed.

The 480-pixel Energy test missed Gas and Water at x=560. It now taps their compact centers at (405, 80) and (405, 278)
and Solar at (242, 80). Both geometries passed the same assertions. Guition CI selects `energy-480x480` separately
with the fixed clock and fails if absent. SDL simulates replies. The worker tests above cover transport recovery.

## Firmware builds

On 2026-12-21, `scripts/build.ps1` built both variants serially from `dev` based on `4248cd7` (v0.9.2, ESP-IDF 6.1.1)
using their own manifests and unchanged locks. Checks covered the application stamp, checksum, embedded ELF digest,
archived ELF and linked HA objects. Both tables allocate 6,815,744 bytes each to `ota_0` and `ota_1`. Neither image was installed.

| Variant | Stamp | BIN bytes | Free bytes per slot | BIN SHA-256 |
| --- | --- | ---: | ---: | --- |
| `panels3` (Guition) | 22:38:27 | 4,658,112 | 2,157,632 | `c390221b2cf6d12b416df2f80f9aea72a6f1b53b13cbec4fd7677bf7e0686f12` |
| `panel10` | 22:27:53 | 6,654,368 | 161,376 | `dae3eab7d5a9a7fea3fcadb138538cd8122d8e969a956cea464e710438f6438e` |

ESP-IDF warned of 2% free on Panel10. Partition layout and request limits stayed unchanged.

## Remaining device checks

On a low-memory S3 and camera/voice P4 with matched layouts, withhold one test server reply while keeping the socket alive.
Check timeout, light traffic, post-cooldown read and fresh widget data without reconnecting. Compare rejection, reconnect and late reply.
Compare idle and loaded worker intervals, queue occupancy, free and largest internal blocks and stack margins for sustained losses.

## COM24 Energy preference rejections

### Device evidence from 2026-12-27

Waveshare Panel10, v0.9.3, `a05f78a1`, application stamp 18:41:12.
WebSocket connected at 18:51:01.845, `HA auth ok` at 18:51:01.954. The 18:51:02.064 entry was a memory sample.
The first `HA energy preferences request failed` at 18:51:06.767 appears in both the serial and HTTP boot logs. It counts once.

| Evidence | Result |
| --- | --- |
| Earlier firmware `935566f4`, pre-flash HTTP log | 81 warnings from 17:21:37.240 to 18:41:43.844. Median separation 60.081 s, range 60.040–60.190 s. |
| `a05f78a1`, previous read-only check | 12 warnings including the first, through 19:02:07.646, 60.069–60.090 s apart. The last 75 s sampled `rejected` at 11 then 12, `failed_request=energy_preferences`, `busy_ms=0`, zero timeouts, send failures and receive drops. |

The boot archives cover only the first warning on this build. The later counts come from the earlier check.
The client counted a matched result without `success:true` as rejected. Neither the code, body nor initiating page was logged,
so these archives alone cannot distinguish server permissions, configuration and protocol errors.

### Offline reproduction on 2026-12-28

The baseline sent a numeric `id` and `type: "energy/get_prefs"`. On failure it released the slot but always retried after 60 s.
Showing any Energy page or requesting a missing editor snapshot set persistent demand, even for manual sensors or an unsaved preview.

A Windows host probe compared the original and `d8a1b4d5` paths over 661 simulated seconds from the first eligible read.
It invoked the page-show callback with a stub renderer, one preview request or a saved HA Energy page.
Replies matched their IDs. The injected result was `success:false`, `not_found` after 80 ms. No timeouts or send failures.

| Scenario | Baseline sends | Updated sends |
| --- | ---: | ---: |
| Open a manual live page once | 12 | 0, with one repaint |
| Request one preview without a saved HA Energy page | 12 | 1 |
| Saved HA Energy page | 12 | 4 at 0, 60.080, 180.160 and 420.240 s |

On `d8a1b4d5`, only matching explicit preference rejections extended the delay to 60, 120, 240, 480 and then 900 s.
Success, new authentication or a change in saved Energy demand reset it. The 20 s deadline, 400 ms shared cooldown,
60 s transport recovery and 15 minute normal refresh remained. A preview could finish its batches but respected the deadline.
Logs showed the delay and a fixed category (`malformed_result` for an invalid success flag), never server messages or unknown codes.

Before installation the worker fixture passed on Panel10, Panel4, JC and Guition host profiles with duplicate replies,
cooldown, backoff, recovery, 100 lost-response cycles and 92 allocation faults each. Panel10 passed 22 preference parser
and 262 entity checks. All 12 loopback tests and three C syntax checks with archived Panel10 ESP-IDF 6.1.1 flags passed.

### COM24 firmware and baseline on 2026-12-28

One saved `ha_energy` page had no manual bindings. Boot 353 logged 35 rejections without codes from 20:25:27.552 to 20:59:30.281.
Median gap 60.081 s (60.064–60.111 s). No timeouts, send failures or receive drops.

| Panel10 check | Result |
| --- | --- |
| Build | `dev` workspace, ESP-IDF `v6.1.1-dirty`, unchanged lock and partitions. 6,737,856 bytes (+256), 77,888 free per 6,815,744-byte slot. |
| BIN SHA-256 | `d8a1b4d549d878ebf532e09620d1b7297dd345f97f4785cf36d08ba556604892` |
| Backup | Web and ROM identities matched the P4 v3.2. Verified 32 MiB against Flash and disk, original app against archive. |
| Installation | Only `ota_0` written. Full slot identical to padded BIN, all other regions unchanged, expected whole-chip digest verified before reset. |
| Boot 354 | v0.9.3, `a05f78a1-dirty`, API 20:48:28, ELF prefix `2d3f12618`. Valid `ota_0`, idle OTA, rollback enabled, no rollback or retained crash. |
| Preservation | Layout (10 pages, 61 widgets), KNX registry, camera configuration, themes and language list byte-identical. Settings differed only in RSSI and time. Login protection and assistant configuration unchanged. |

### COM24 Energy observations

HA authenticated at 21:17:46.233. All six `energy/get_prefs` rejections reported `unknown_command`.
Upstream [WebSocket dispatch](https://github.com/home-assistant/core/blob/dev/homeassistant/components/websocket_api/connection.py) returns it for a missing handler.
The [Energy handler](https://github.com/home-assistant/core/blob/dev/homeassistant/components/energy/websocket_api.py) returns `not_found` for missing preferences.
The owner subsequently confirmed that Energy was not enabled and the page was for display. The server version was not verified.

Gaps between panel log entries include scheduling and reply time. Serial capture stopped after rejection two and resumed at 21:25:01.
The retained log covers the gap on the same boot. Matching events count once.

| Panel time | Gap (s) | Next delay (s) | Evidence |
| --- | ---: | ---: | --- |
| 21:17:51.068 | — | 60 | Serial and panel log |
| 21:18:51.164 | 60.096 | 120 | Serial and panel log |
| 21:20:51.242 | 120.078 | 240 | Panel log |
| 21:24:51.328 | 240.086 | 480 | Panel log |
| 21:32:51.417 | 480.089 | 900 | Serial and panel log |
| 21:47:51.520 | 900.103 | 900 | Serial and panel log |

All 16 samples at uptime 493–1,870 s showed HA connected in epoch 1, `busy_ms=0`, `degraded=true` and `failed_request=energy_preferences`.
Timeouts, send failures, receive drops and recoveries stayed at zero. Five cache reads found one of 29 ordinary states changed per interval.
Internal free heap was 137,003–141,071 bytes, largest block 94,208–96,256 bytes.

After rejections five and six, `/api/ha/energy` returned `available=false`, `revision=0`, `updated_unix_ms=0`. Neither read increased rejections.
**Device recovery remains open.** Once the command succeeds, verify the final statistics batch, source flags and advancing revision and timestamp.

### Separate recovery replay

A temporary Panel10 host test replayed six `unknown_command` results on the `d8a1b4d5` path with a simulated clock and transport.
Preview reads 1 ms early respected the 60/120/240/480/900/900 s deadlines. Valid preferences reset backoff.
Three sources used two batches (2 + 1) after 2 s, spaced 400 ms apart. Losing the last batch triggered a 20 s timeout and preserved 99 kWh at revision 1.
Retrying preferences 60 s later led to one revision 2 publication (7 kWh imported, 2 exported, 12 solar).
Late and duplicate replies had no effect. After the regular 900 s interval, another rejection restarted at 60 s.

### Optional Energy integration, offline follow-up

Replaying six `unknown_command` replies on the previous worker produced six warnings and six rejections with `degraded=true`.
The updated worker uses the existing serialized request slot. A saved HA Energy page or an editor preview triggers discovery.

| Simulated condition | Observed result |
| --- | --- |
| No Energy in `get_config` | One preview probe, no work after closing it. Six saved-page checks 900 s apart sent only `get_config`. One informational transition, no warnings, preference reads or statistics. |
| Energy becomes available | A matching presence check allowed preferences after 400 ms and statistics after 2 s. The model published 7 kWh solar. Authentication resets discovery. |
| Unsupported preference command | Six `unknown_command` results at 900 s intervals produced one informational transition, zero warnings and no new rejections. |
| Preferences absent or no supported counters | `not_found` and empty sources left the page without readings. No statistics requests. The next successful query restored values. |
| Shared health | Optional outcomes neither set nor cleared `degraded` and did not update the last success. A failed unrelated command stayed visible until a real success. |
| Discovery unsupported, denied or lost | Direct preference fallback. Denial and the 20 s timeout remained visible. Late replies were ignored. Preference permission failures retained the 60/120/240/480/900 s backoff. |
| Invalid final statistics batch | A null result preserved the last complete reading. After 60 s the two batches published once with 7 kWh imported, 2 exported and 12 solar. |

Panel10, Panel4, JC and Guition each passed 100 lost-response cycles and 100 allocation faults on the host.
Windows passed 29 parser, 262 entity, 92 history/model, 14 loopback and 70 editor checks. A stub renderer verified four `-- kWh` values.

Panel10 v0.9.3, `a05f78a1-dirty`, API 2026-12-28 22:27:48, ESP-IDF `v6.1.1-dirty`. BIN 6,736,896 bytes, 78,848 free per slot.
SHA-256 `bbb983a5d20645d2924ecd44f9cdac413f0a7f6957e955abe5fe54e400b58cb1`. Static DRAM 140,023 and IRAM code 77,176 bytes, unchanged.
The offline resolver used a local version-type correction. Component files, lock, effective config and partitions matched `d8a1b4d5`.
Link order selected Espressif's LZ4 instead of LVGL's copy, so the 960-byte reduction includes an unrelated linker difference.

### COM24 without Energy on 2026-12-28

Before flashing, boot 354 showed nine `energy_preferences` rejections, HA authenticated and `degraded=true`.
The 32 MiB backup matched Flash and disk. The old app matched `d8a1b4d5`. Only the running `ota_0` was written.
All 6,815,744 bytes matched the padded BIN. The other partitions and expected whole-chip digest matched before reset.
Boot 355 loaded `bbb983a5` at 0x20000, ELF prefix `22f939857`, matching API stamp, valid `ota_0`, idle OTA and no rollback.

**LCD.** The owner saw page 3 intact with four unavailable readings, no stale values or disconnect banner, then returned to the original page.

**Serial.** HA authenticated at reset +25.965 s. At +30.786 s the panel logged `HA Energy unavailable (component not loaded)`.
In 1,260.076 s of continuous capture this appeared once, with no Energy warnings, preference failures or statistics messages.
Startup clock sync timed out separately. The clock was valid by the first sample at uptime 51 s.
At 23:07:44 one camera control read failed. At 23:10:57.670–58.092 a busy I²C bus timed out with four touch and four camera control read errors.
Ambient sampling resumed at 23:11:17.236. There is no evidence linking the bus errors to HA.

**15-minute check.** Relative to the first missing-component log, all 18 probes around +600 s returned `busy_ms=0`.
Of 20 probes around +900 s, one returned `busy_ms=2` between two zeros. This is the age of a shared request. The last success age did not reset.
The timing supports a recheck. Only offline tests identified `get_config` and counted zero preference and statistics requests.

**Runtime.** 21 regular samples (uptime 51–1,257 s) showed authenticated HA in epoch 1, healthy, with no rejections, timeouts, send failures or drops.
Eight Energy snapshots had `available=false`, revision 1, zero update time and no source flags. Ordinary values changed in six of seven cache intervals (29 entities).
Free internal heap 140,491–142,075 bytes, low-water mark 112,820. Largest block fell from 100,352 to 94,208 bytes and held there from 293 s.
Free PSRAM 7,590,460–7,603,376 bytes. The 10-page layout (61 widgets), KNX config, camera config, themes and languages were byte-identical.
Only signal and time varied in settings. Login protection and assistant settings were unchanged. No new crash or reset.

**After the device test.** A second editor read during final batch completion could queue another fetch 900 s later, even after closing the preview.
The worker now commits results and deadlines under one lock and notifies after unlocking. All four host profiles passed this replay.
This change postdates `bbb983a5`. Recovery after enabling Energy was tested offline only. Energy stayed disabled on the household server.
