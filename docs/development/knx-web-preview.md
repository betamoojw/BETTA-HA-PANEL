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

The editor uses the second option. It samples the latest value, so changes between
polls can coalesce. Each active editor sends about 2.86 requests/s with up to 20
changed objects per tick. Full scans every five seconds cost 0.2, 3.2 or 5.2
requests/s at 20, 302 or 512 objects. A small registry therefore trades more
requests for lower latency. HTTP headers add overhead even when nothing changes.

## Wire contract

- The existing authenticated, rate-limited `GET /api/knx/objects?offset=0`
  returns directory metadata and values in pages of 20. The editor loads this
  catalog on first use, for the picker and after a change of registry or boot.
  A server without the new fields retains the five-second directory fallback.
- `GET /api/knx/objects?watch=12&since=0&offset=0` selects indices 0 and 5.
  Each lowercase hex digit covers four consecutive indices, low bit first.
  A 128-digit mask covers 512 objects without placing object IDs in a URL.
  The mask includes all roles and legacy IDs bound on the current page.
- Each browser keeps its own revision. Zero, a changed mask or a wrapped
  revision requests a fresh snapshot. Subsequent polls filter selected
  objects by feedback and command revision. After a 32-bit rollover,
  a high pre-rollover revision can cause redundant entries on non-idle
  polls. The response has
  `updates`, `has_more`, `next_offset`, `instance`, `generation`,
  `routing_epoch`, `state` and `revision`. Follow the returned offset.
  Retain the **first** page's revision so updates to earlier pages are replayed.
- The browser checks the complete batch before publishing. A new boot ID or
  generation invalidates the directory. A routing transition invalidates the
  cursor and displayed readings. An absent command or feedback clears that
  source. A live zero or false is a value. Only watched aliases take part in
  the merge. An older request cannot override a newer picker or edited binding.
- Polls start at least 350 ms apart. A long batch schedules one overdue poll
  upon completion. Hidden tabs, other panes, viewers and HA-only pages skip
  polling. Idle responses do not redraw tiles. Offline or missing
  bindings slow polls to about two seconds. A 429 retries the same page at most
  twice. Failed refreshes clear stale views and back off for five seconds.
- While KNX is disabled, the editor stops directory and watch requests, clears
  live readings and keeps saved bindings. A lightweight `GET /api/knx` lets
  another open editor discover a switch change. Its `instance` and
  `enable_session` identify each enable period, including an off/on transition
  between polls. Reopening the picker loads the current directory.

## Windows offline results

On 2026-12-06 the native fake Routing worker supplied synthetic directories,
including three bound objects. A slider used separate command and feedback
addresses. A sensor shared the feedback address through an alias at the last
index. Another slider shared the command. The 302-object sample file was unchanged.

The table compares **one warm refresh per client** after a report changed both
readable aliases. JSON sizes are response bodies only. The old directory format
was reconstructed by removing the two new envelope fields. Initial directory
loading still takes 1, 16 or 26 requests, followed by one snapshot for these
bindings. More than 20 simultaneous updates require additional pages.

| Objects | Full requests / bytes | Changed requests / bytes | Idle bytes | Full ms | Changed ms, two clients | Chrome DOM ms, two clients |
| ---: | ---: | ---: | ---: | ---: | --- | --- |
| 20 | 1 / 9,804 | 1 / 331 | 129 | 5,034 | 440, 441 | 413, 412 |
| 302 | 16 / 144,079 | 1 / 333 | 130 | 5,528 | 392, 393 | 401, 401 |
| 512 | 26 / 244,124 | 1 / 333 | 130 | 5,869 | 408, 411 | 399, 400 |

Node 24.15.0 replayed HTTP over loopback with 25 ms added per request.
Wall time includes one entire polling period and preview markup generation.
A separate check loaded the embedded editor in two Chrome 158 contexts with
synthetic login and layout. It timed publication to visible DOM text for both
tiles, including the 350 ms timer and browser observation overhead. Each
reported time is one sample. Both checks met the 500 ms candidate target for
these warm cases. Device scheduling, HTTP contention, foreground throttling,
network jitter and physical LCD timing are outside these measurements.

### Memory and firmware

The biggest single directory page requested 81,864 bytes across all cJSON
allocations on the 64-bit host. The maximum was 2,658 bytes for the changed
pair and 1,049 bytes for an idle response. These cumulative totals include
freed print buffers. They overestimate peak live cJSON bytes and exclude
allocator overhead, HTTP buffers and the registry itself.

Windows ESP-IDF 6.1.1 builds of Panel10 used identical effective configuration,
manifest, dependency lock and partition table. The baseline was `622b2ec7`.

| Bytes | Baseline | Patched |
| --- | ---: | ---: |
| Application BIN | 6,755,472 | 6,757,632 |
| Free in each OTA slot | 60,272 | 58,112 |
| Embedded gzip JavaScript | 576,302 | 577,765 |
| ELF `.dram0.bss` | 100,608 | 100,616 |

The static increase includes the boot identifier and alignment. The HTTP
handler adds 204 bytes of local arrays for the mask and cursor. There is no
new worker or socket. Device heap and task stack high-water marks remain unmeasured.
The patched BIN SHA-256 is
`71390e5e24a7538a756cc0dc378d18d47af0f97d9bd547b843ab0dd1a88ff1d9`.

## Repeat offline

Use PowerShell with CMake, Ninja, Node and a native Zig compiler. Set
`$zig` to the installed compiler if it is outside PATH. The locked KNX and cJSON sources must be
present in `managed_components` or supplied as `ESP_KNX_IP_DIR` and `CJSON_DIR`.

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

CTest runs `knx_editor_preview` without timers or sockets when Node is present.
The optional timed replay binds only to loopback and prints JSON per size.
A timing threshold does not gate CI. For an isolated device test, compare the
timestamp of a simulated response with the first visible DOM update in each
browser. Measure cold and warm runs separately, record median and 95th
percentile, and check heap, rate limiting and recovery after a link change.
The [earlier Panel86 measurements](panel86-knx-initial-sync-validation.md)
describe the previous full-directory preview.

## Panel10 hardware validation, 2026-12-06

**Both windows displayed all 100 reports. The combined P95 exceeded 500 ms.**
This was one isolated Wi-Fi run on a Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1
(COM24, P4 revision 3.2). The operator confirmed the changed DHCP address
and isolation of both the panel and the PC from live KNX networks.

### Image and data checks

The authenticated device ID, USB identity, P4 eFuse MAC, running application,
partition table and OTA selection matched before writing. A 32 MiB backup
used previously archived blocks only where the chip's current block MD5
matched. Changed blocks were read over COM24. The full device MD5 and
on-disk SHA-256 checks passed. LittleFS layout, registry and installed
Chinese font matched the HTTP backup or the font manifest.

Only the current `ota_0` application was written, starting at `0x20000`.
The 6,757,632-byte BIN above and the original slot tail matched the entire
6,815,744-byte readback. Its SHA-256 was
`8a1eb4ef0eb742cc53d5d6d7ec9db7cd2749bf5616d1c310813d4269c65a37a3`.
Before reset, the full device MD5 matched the backup with just the new BIN
substituted. The other slot, OTA metadata and all data partitions were unchanged.

Serial logged one boot at `0x20000` and the matching ELF prefix `19ddf25a4`
in 582.458 s. The API reported v0.9.2, `622b2ec7-dirty`, built at 06:20:27.
The served JavaScript matched the archived asset. After closing serial,
the boot sequence remained at 304 (303 before the update), `ota_0` was
`valid`, OTA was idle and C6 was still 3.1.0. No rollback or new crash was observed.

### Warm feedback latency

Two independent foreground headless Chrome 158 contexts on one Windows PC
loaded the editor directly from the panel using the same administrator session.
The original KNX page contained 14 widgets watching 17 distinct IDs.
The test changed only the multicast destination and port in the 302-object
registry and temporarily enabled KNX. Initial reads remained off.
No layout was uploaded. Two setup attempts ended before any telegram
was sent and restored the original configuration.

After two warm-up reports, the PC sent 100 DPT-5.001 GroupValueResponses
to one read-only feedback address over private multicast with TTL 1.
Values cycled through 0, 60, 20, 100, 40 and 80 percent. Send gaps were
1.058–2.618 s with randomized waits and no overlapping trials or retries.
The panel received all 100. In both windows the gauge and the light
brightness bar agreed on every value, across 100 consecutive revisions.

The PC used a single monotonic clock from UDP submission to receipt of a
browser notification. A DOM observer checked the visible gauge and live value,
then waited two animation frames. The measurement includes scheduling and
notification overhead. UDP submission callbacks took at most 0.68 ms.
P95 uses the nearest rank. The paired row uses the slower window per report.

| Warm observations | Median ms | P95 ms | Maximum ms | Under 500 ms |
| --- | ---: | ---: | ---: | ---: |
| Window A | 269.03 | 686.42 | 2,542.91 | 91 / 100 |
| Window B | 281.59 | 453.57 | 1,465.48 | 96 / 100 |
| Both windows pooled | 276.96 | 573.96 | 2,542.91 | 187 / 200 |
| Both updated per report | 357.83 | 695.98 | 2,542.91 | 89 / 100 |

Only B met the P95 target. Each window fetched 16 initial directory pages.
During sampling A and B completed 405 and 408 incremental GETs respectively,
all HTTP 200, with no directory reload or sample timeout. Of the 13 slow
observations, eight update requests started over 350 ms after submission and
five took over 350 ms to finish. For report 24, A's previous GET was pending
until 2,242 ms after submission. The next GET started at 2,468 ms.
All 13 slow HTTP completions already exceeded 500 ms before the browser
notification. The traces cannot separate radio delays from panel scheduling.

### Reconnection and restoration

- Disabling KNX cleared the previous 100% reading in both windows.
  On re-enable, the routing epoch had advanced from 8 to 9 and the generation
  from 11 through 12 to 13. Both editors reloaded the directory and showed
  `--` without new feedback. Both were ready by 4.04 s after re-enable.
  Fresh 0% appeared in 416 ms in A and 291 ms in B.
- With A offline in Chrome, A cleared its reading and B displayed 60% in
  250 ms. A caught up within 4.92 s of restoring connectivity, without a
  reload or a second telegram. Both then displayed a fresh 20%.
- Final counters showed 105 received, zero sent and zero rejected, including
  warm-up and recovery. KNX was disabled before restoring the original
  multicast settings. The registry and layout matched their original bytes.
  All 10 pages, 59 widgets and both graph bindings survived. The backup
  contained no local graph samples for a record-by-record comparison.
- Login protection, users, camera and theme settings, language, assistant
  preferences, cloud pairing and font status matched. Only local time and
  Wi-Fi signal strength varied in the settings response.

The panel stayed on Wi-Fi throughout. Physical Wi-Fi loss, a real KNX
actuator, packet timing on the wire and optical LCD latency remain untested.
The raw Flash image, HTTP/serial logs and per-report timings stay local.

## Slow polls and offline follow-up, 2026-12-06

The COM24 results above apply only to `71390e5e`. That editor used a
350 ms interval. If the previous batch was pending, the loading guard
discarded the tick. A reply just past the deadline could leave almost
another 350 ms idle. The following rows identify all 13 slow observations
by report number and window, joined by cursor, revision and timestamps.

| Observations | Evidence |
| --- | --- |
| 24A, 24B, 25B | Previous GET still pending 2,242, 1,190 and 915 ms after submission, respectively. Already beyond target. |
| 28A, 31A, 73A, 77A | Previous GET exceeded 350 ms. The next GET used the same cursor after another 212–335 ms idle. |
| 93A | Previous GET took 348 ms. Starts were 693 ms apart. Browser processing could have crossed the tick. |
| 12A, 15B, 69A, 69B, 95A | Normal spacing between starts. The matching GET itself took 353–511 ms in addition to the initial wait. |

The trace records HTTP and DOM events. It cannot pinpoint timer callbacks,
cache sampling, Wi-Fi stalls or panel contention. Even optimistically removing
the inferred idle gaps while holding other timings fixed gives 686 ms paired P95.

The revised editor waits for the complete batch and arms one timer for the
remaining time to its next deadline. An overrun makes the next poll eligible
immediately. Access checks, backoff, page cursors and HA timers are unchanged.
No device-side scheduling or transport changes were made.

### Controlled Chrome comparison

Two local Chrome contexts loaded each archived script. Each repeated report
73A's timing 20 times with a synthetic 302-entry catalog and one sensor.
Feedback became available 84 ms into a 369 ms stale GET. The next GET took
61 ms. Requests were mocked. Timing ended two animation frames after the
visible value changed. Paired P95 fell from **703.0 to 382.4 ms**.
Each build made 80 mock GETs with at most one pending per context.

### Continuous virtual-clock replay

Use the local directory containing `samples.jsonl`, `painted.jsonl` and
`http.jsonl`. The script reports the observed trace, an optimistic gap
calculation and two simulated cache arrival delays. No network access is needed.

~~~powershell
node tests/knx/preview_poll_replay.mjs $traceDirectory
node --test tests/webui/knx_preview.test.mjs
~~~

Each window keeps its measured GET durations in order, starting at its first
warm GET. Extra GETs use the window's median duration. The original 100 send
times and per-report display overhead are fixed. The simulation samples the
latest value at GET start and runs until three seconds after the final send.

| Assumed cache delay | Pooled P95 ms, interval → deadline | Paired P95 ms, interval → deadline | Both under 500 ms | GETs |
| --- | ---: | ---: | ---: | ---: |
| 0 ms | 683 → 479 | 697 → 648 | 88 → 92 of 100 | 829 → 846 |
| 60 ms | 683 → 604 | 697 → 704 | 85 → 88 of 100 | 829 → 846 |

Changing the schedule shifts long GETs relative to the reports. In both new
simulations A missed intermediate report 23. It ranks last in the percentiles.
The physical run missed none. The model excludes contention between windows.
Neither scenario meets the paired target. Repeat on isolated hardware to
measure actual request volume, missed readings and latency under contention.

### Build and checks

Windows ESP-IDF 6.1.1, same Panel10 configuration, lock and partition table.
The new BIN is **6,757,744 bytes** (+112), leaving **58,000 bytes per slot**.
SHA-256 `674986f2f132a1fd50112022441ae05dd461b73d28f8853b760882adc4d18ad2`.
Gzip JavaScript grew by 114 bytes. ELF DRAM data and BSS stayed at 33,391
and 100,616 bytes. The per-request encoder is unchanged. Runtime heap peaks
remain unmeasured. All 728 Web and 18 native KNX tests passed.
The [Panel10 follow-up](panel10-knx-preview-validation.md) measures this
build on COM24 with two editors and the same 302-object registry.
