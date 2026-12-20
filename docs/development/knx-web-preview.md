<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# KNX Web preview

The visible Layout page reads the panel's KNX cache. This path never queues a
GroupValueRead or Write. [Initial synchronization](knx-initial-sync.md),
LCD updates, the DPT formatter and the five-second HA refresh are independent.

## Choosing a transport

| Option | Cost and behavior |
| --- | --- |
| Batch bound objects on every tick | Reduces directory traffic. Unchanged values still need encoding and can span several pages. |
| Batch bound objects with a revision | Reuses the LCD service revisions. An idle poll skips the registry scan. No per-client allocation, subscription table or event history on the panel. |
| Push via the existing Live Display WebSocket | Live Display has a single viewer and its own frame, control and authentication lifecycle. Additional simultaneous subscribers would need socket and backpressure handling. |

The editor batches by revision and samples the latest value. Changes between polls can coalesce.
Each active editor sends about 2.86 requests/s for up to 20 changes per tick. Full scans every five
seconds cost 0.2, 3.2 or 5.2 requests/s for 20, 302 or 512 objects. Small registries trade more
requests for lower latency. Even idle polls incur HTTP header overhead.

## Wire contract

- Authenticated, rate-limited `GET /api/knx/objects?offset=0` returns directory metadata and values
  in pages of 20. Load on first use, for the picker and after registry changes or reboot.
  Servers missing the new fields keep the five-second directory fallback.
- `GET /api/knx/objects?watch=12&since=0&offset=0` selects indices 0 and 5. Each lowercase hex digit
  covers four consecutive indices, low bit first. A 128-digit mask covers 512 objects without IDs
  in the URL. Include every role and legacy ID bound on the current page.
- Each browser tracks its own revision. Zero, a mask change or revision wrap triggers a snapshot.
  Later polls filter watched objects by feedback and command revision. After 32-bit rollover,
  a high pre-rollover revision may produce redundant entries on non-idle polls.
- Responses contain `updates`, `has_more`, `next_offset`, `instance`, `generation`, `routing_epoch`,
  `state` and `revision`. Follow the returned offset but retain the **first** page's revision
  to replay changes to earlier pages.
- Validate the whole batch before publishing. A new boot ID or generation invalidates the directory.
  Routing transitions invalidate the cursor and readings. Merge only watched aliases. Clear missing
  command or feedback sources. Preserve live zero and false. Old requests cannot override a newer
  picker or edited binding.
- Start polls at least 350 ms apart. Run one overdue poll when a long batch finishes. Skip hidden
  tabs, other panes, viewers and HA-only pages. Idle replies skip redraws. Offline or missing
  bindings slow polling to about two seconds. Retry the same page at most twice on 429.
  Failed refreshes clear stale views and back off for five seconds.
- Disabling KNX stops directory and watch requests, clears readings and preserves saved bindings.
  Other editors detect changes via lightweight `GET /api/knx`. Its `instance` and `enable_session`
  identify each enable period, even an off/on cycle between polls. Reopening the picker reloads the directory.

## Windows offline results

On 2026-12-06 the native fake Routing worker supplied synthetic directories with three bound objects.
One slider used separate command and feedback addresses. A second shared the command and a sensor
aliased the feedback at the last index. The 302-object sample file stayed unchanged.

The table shows **one warm refresh per client** after a report changed both readable aliases.
JSON sizes count only response bodies. Removing the two new envelope fields recreated the old format.
Initial loads take 1, 16 or 26 directory requests plus one snapshot for these bindings.
More than 20 simultaneous updates require additional pages.

| Objects | Full requests / bytes | Changed requests / bytes | Idle bytes | Full ms | Changed ms, two clients | Chrome DOM ms, two clients |
| ---: | ---: | ---: | ---: | ---: | --- | --- |
| 20 | 1 / 9,804 | 1 / 331 | 129 | 5,034 | 440, 441 | 413, 412 |
| 302 | 16 / 144,079 | 1 / 333 | 130 | 5,528 | 392, 393 | 401, 401 |
| 512 | 26 / 244,124 | 1 / 333 | 130 | 5,869 | 408, 411 | 399, 400 |

Node 24.15.0 replayed loopback HTTP with 25 ms added per request. Wall time includes a full poll
period and preview markup generation. Two Chrome 158 contexts separately loaded the embedded editor
with synthetic login and layout. Both tiles' visible DOM timings include the 350 ms timer and browser
observation overhead. Both checks met the 500 ms candidate target in these single-sample warm cases.
They exclude device scheduling, HTTP contention, foreground throttling, network jitter and LCD timing.

### Memory and firmware

A directory page requested up to 81,864 bytes across cJSON allocations on the 64-bit host.
The changed pair used up to 2,658 bytes and idle responses 1,049 bytes. Totals include freed print
buffers, overstating peak live cJSON bytes, and exclude allocator overhead, HTTP buffers and the registry.

Both Windows ESP-IDF 6.1.1 Panel10 builds used the same effective configuration, manifest,
dependency lock and partition table. Baseline commit `622b2ec7` supplied the reference BIN.

| Bytes | Baseline | Patched |
| --- | ---: | ---: |
| Application BIN | 6,755,472 | 6,757,632 |
| Free in each OTA slot | 60,272 | 58,112 |
| Embedded gzip JavaScript | 576,302 | 577,765 |
| ELF `.dram0.bss` | 100,608 | 100,616 |

Static growth includes the boot ID and alignment. The HTTP handler adds 204 bytes of local arrays
for the mask and cursor, with no new worker or socket. Device heap and task stack high-water marks
remain unmeasured. Patched BIN SHA-256 `71390e5e24a7538a756cc0dc378d18d47af0f97d9bd547b843ab0dd1a88ff1d9`.

## Repeat offline

Use PowerShell, CMake, Ninja, Node and native Zig (set `$zig` if outside PATH). Supply locked KNX
and cJSON sources via `managed_components` or `ESP_KNX_IP_DIR` and `CJSON_DIR`.

~~~powershell
$b = ".local/knx-host-zig"
if (!(Test-Path "$b/CMakeCache.txt")) {
    if (!$zig) { $zig = (Get-Command zig).Source }
    cmake -S tests/knx -B $b -G Ninja "-DCMAKE_C_COMPILER=$zig" "-DCMAKE_C_COMPILER_ARG1=cc" "-DCMAKE_CXX_COMPILER=$zig" "-DCMAKE_CXX_COMPILER_ARG1=c++"
}
cmake --build $b
ctest --test-dir $b --output-on-failure
$env:BETTA_KNX_SERVICE_TEST = (Resolve-Path "$b/knx_service_test.exe").Path
node --test tests/webui/*.test.mjs
node tests/knx/preview_benchmark.mjs --timed
python tools/check_web.py
~~~

With Node, CTest runs `knx_editor_preview` without timers or sockets. Optional timed replay uses
only loopback and prints JSON per size. CI has no timing threshold. On isolated hardware, time each
browser's first visible DOM update from the simulated response. Separate cold and warm median and
95th percentile results. Check heap, rate limiting and recovery after a link change. See the
[earlier Panel86 measurements](panel86-knx-initial-sync-validation.md) for the full-directory preview.

## Panel10 hardware validation, 2026-12-06

**Both windows displayed all 100 reports. The combined P95 exceeded 500 ms.** This single Wi-Fi run
used a Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 (COM24, P4 revision 3.2). The operator confirmed
the changed DHCP address and isolation of the panel and PC from live KNX networks.

### Image and data checks

Preflight matched the authenticated device ID, USB identity, P4 eFuse MAC, running application,
partition table and OTA selection. The 32 MiB backup reused archived blocks matching the chip’s current
block MD5s and read changed blocks over COM24. Full-device MD5 and on-disk SHA-256 passed. LittleFS
layout, registry and installed Chinese font matched the HTTP backup or font manifest.

Only the current `ota_0` application at `0x20000` changed. The 6,757,632-byte BIN and original
tail matched the full 6,815,744-byte slot readback. Its SHA-256 was
`8a1eb4ef0eb742cc53d5d6d7ec9db7cd2749bf5616d1c310813d4269c65a37a3`.
Before reset, full-device MD5 matched the backup with just the BIN replaced. The other slot,
OTA metadata and all data partitions were unchanged.

Serial logged one boot at `0x20000` with ELF prefix `19ddf25a4` over 582.458 s. The API reported
v0.9.2, `622b2ec7-dirty`, built at 06:20:27. Served JavaScript matched the archive. After serial
closed, boot count stayed at 304 (303 before update), `ota_0` was `valid`, OTA idle and C6 still
3.1.0. No rollback or new crash was observed.

### Warm feedback latency

Two independent foreground headless Chrome 158 contexts on one Windows PC shared an administrator
session and loaded the editor directly from the panel. The original KNX page had 14 widgets watching
17 distinct IDs. The test temporarily enabled KNX, changing only multicast destination and port in
the 302-object registry. Initial reads stayed off. No layout was uploaded. Two setup attempts ended
before sending any telegram and restored the original configuration.

After two warm-ups, the PC sent 100 DPT-5.001 GroupValueResponses to one read-only feedback address
via private multicast (TTL 1). Values cycled through 0, 60, 20, 100, 40 and 80 percent at randomized
1.058–2.618 s gaps without overlaps or retries. The panel received all 100. Both windows' gauges
and light brightness bars agreed on every value across 100 consecutive revisions.

One monotonic PC clock timed UDP submission to browser notification, including scheduling and
notification overhead. The DOM observer checked the visible gauge and live value, then waited two
animation frames. UDP submission callbacks took at most 0.68 ms. P95 uses nearest rank and the
paired row takes the slower window per report.

| Warm observations | Median ms | P95 ms | Maximum ms | Under 500 ms |
| --- | ---: | ---: | ---: | ---: |
| Window A | 269.03 | 686.42 | 2,542.91 | 91 / 100 |
| Window B | 281.59 | 453.57 | 1,465.48 | 96 / 100 |
| Both windows pooled | 276.96 | 573.96 | 2,542.91 | 187 / 200 |
| Both updated per report | 357.83 | 695.98 | 2,542.91 | 89 / 100 |

Only B met the P95 target. Each window fetched 16 initial directory pages. During sampling A and B
completed 405 and 408 incremental GETs respectively, all HTTP 200, without directory reloads or
sample timeouts. Of 13 slow observations, eight GETs started over 350 ms after submission and five
took over 350 ms to finish. On report 24, A's previous GET was pending until 2,242 ms after submission.
The next GET started at 2,468 ms. All 13 HTTP completions came over 500 ms after submission, before
browser notification. Traces cannot separate radio delays from panel scheduling.

### Reconnection and restoration

- Disabling KNX cleared 100% in both windows. Re-enabling advanced routing epoch 8 to 9 and
  generation 11 through 12 to 13. Both editors reloaded the directory, showed `--` without new
  feedback and were ready by 4.04 s after re-enable. Fresh 0% appeared in 416 ms in A and 291 ms in B.
- Taking A offline in Chrome cleared its reading. B showed 60% in 250 ms. A caught up within
  4.92 s of reconnecting without a reload or second telegram. Both then showed a fresh 20%.
- Final counters including warm-up and recovery showed 105 received, zero sent and zero rejected.
  KNX was disabled before restoring multicast settings. The registry and layout matched byte for byte,
  retaining all 10 pages, 59 widgets and both graph bindings. The backup held no local graph samples
  for individual comparison.
- Login protection, users, camera and theme settings, language, assistant preferences, cloud pairing
  and font status matched. Only local time and Wi-Fi signal strength varied in the settings response.

The panel remained on Wi-Fi. Physical Wi-Fi loss, a real KNX actuator, wire timing and optical LCD
latency remain untested. Raw Flash, HTTP/serial logs and per-report timings stay local.

## Slow polls and offline follow-up, 2026-12-06

The COM24 results above apply only to `71390e5e`. Its loading guard skipped 350 ms ticks during
pending batches. A reply just past the deadline could leave almost another 350 ms idle. Matching
cursors, revisions and timestamps identified all 13 slow observations by report and window.

| Observations | Evidence |
| --- | --- |
| 24A, 24B, 25B | Previous GET still pending 2,242, 1,190 and 915 ms after submission, respectively. Already beyond target. |
| 28A, 31A, 73A, 77A | Previous GET exceeded 350 ms. The next GET used the same cursor after another 212–335 ms idle. |
| 93A | Previous GET took 348 ms. Starts were 693 ms apart. Browser processing could have crossed the tick. |
| 12A, 15B, 69A, 69B, 95A | Normal spacing between starts. The matching GET itself took 353–511 ms in addition to the initial wait. |

HTTP and DOM traces cannot isolate timer callbacks, cache sampling, Wi-Fi stalls or panel contention.
Removing inferred idle gaps with other timings fixed still gives an optimistic 686 ms paired P95.

The revised editor arms one timer after each complete batch for the time left until the next deadline.
Overruns allow immediate polling. Access checks, backoff, page cursors, HA timers, device scheduling
and transport are unchanged.

### Controlled Chrome comparison

Two local Chrome contexts per archived script each replayed 73A 20 times with a synthetic 302-entry
catalog and one sensor. Feedback arrived 84 ms into a 369 ms stale GET. The next GET took 61 ms.
Timing ended two animation frames after the visible change. Paired P95 fell from **703.0 to 382.4 ms**.
Each build made 80 mock GETs with at most one pending per context.

### Continuous virtual-clock replay

Point `$traceDirectory` at local `samples.jsonl`, `painted.jsonl` and `http.jsonl`. The offline script
reports the observed trace, an optimistic gap calculation and two simulated cache arrival delays.

~~~powershell
node tests/knx/preview_poll_replay.mjs $traceDirectory
node --test tests/webui/knx_preview.test.mjs
~~~

Replay preserves each window's GET durations in order from its first warm GET, using its median
for extra GETs. It fixes the original 100 send times and per-report display overhead, samples the
latest value at GET start and runs until three seconds after the final send.

| Assumed cache delay | Pooled P95 ms, interval → deadline | Paired P95 ms, interval → deadline | Both under 500 ms | GETs |
| --- | ---: | ---: | ---: | ---: |
| 0 ms | 683 → 479 | 697 → 648 | 88 → 92 of 100 | 829 → 846 |
| 60 ms | 683 → 604 | 697 → 704 | 85 → 88 of 100 | 829 → 846 |

Rescheduling shifts long GETs relative to reports. In both new simulations A missed intermediate
report 23, which ranks last in the percentiles. The physical run missed none. Neither scenario meets the
paired target. The model excludes contention between windows. Repeat on isolated hardware to measure
actual request volume, missed readings and latency under contention.

### Build and checks

Windows ESP-IDF 6.1.1 with the same Panel10 configuration, lock and partition table produced
a BIN of **6,757,744 bytes** (+112), leaving **58,000 bytes per slot**.
SHA-256 `674986f2f132a1fd50112022441ae05dd461b73d28f8853b760882adc4d18ad2`.
Gzip JavaScript grew by 114 bytes. ELF DRAM data and BSS stayed at 33,391 and 100,616 bytes.
The per-request encoder is unchanged. Runtime heap peaks remain unmeasured. All 728 Web and
18 native KNX tests passed. The [Panel10 follow-up](panel10-knx-preview-validation.md) measures
this build on COM24 with two editors and the same 302-object registry.
