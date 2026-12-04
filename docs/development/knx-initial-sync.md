<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# KNX initial state synchronization

[Configuration](../knx.md#initial-state-synchronization) uses the existing
admin-only registry editor and atomic save path. No new endpoint, task
or persistent feedback store is required.

## Scope of a read

| Selection rule | Trade-off |
| --- | --- |
| Bound feedback roles | Limits traffic to widgets. Requires tracking layout changes, legacy bindings and roles across pages. Excludes objects used only by MCP. |
| Explicit readable objects | The administrator chooses which groups can answer. Works independently of layout and requires no list of IDs in RAM. |
| All readable objects | Requires no selection. Could send hundreds of requests, including to devices that never answer. |

Only explicit selection is implemented. Missing policy or flags cause no
automatic reads. The flag adds no permission. A write-only object cannot
opt in, even if the policy is disabled. A readable command alias alone does
not imply its address represents actuator feedback.

## Worker and cache

HA synchronizes entity subscriptions on its own transport. KNX reuses the
[Routing worker and feedback cache](knx.md), its sorted address index, and
the same transport and counters as explicit commands.

- Each successful start resets the cursor and pass budget. Startup, IP or
  interface changes, re-enabling and registry replacement follow this path.
  Leaving the running state invalidates live feedback and command revisions.
- After a 200 ms queue wait expires, the worker checks the link, handle and
  configuration generation again. Under the command admission lock it checks
  the queue again and may send one GroupValueRead. No automatic work enters
  the eight-slot queue. Sustained user traffic can delay the entire pass.
- The worker visits groups in address order. It skips unselected addresses
  and those with current live feedback, including unsolicited writes. A failed
  send consumes an attempt and increments the rejection counter. An expired
  response window alone does not count as a transport failure.
- The interval runs from the end of the last attempt, including across rapid
  reconnects. Before the next pass, both the interval and the timeout must
  have elapsed since the last attempt. Early addresses can wait longer than
  the timeout. A silent group cannot stall the first pass. At most three attempts per
  address per connection are possible. There is no periodic polling.
- Only valid external writes or responses supply live feedback. A response
  never sets `last_command`. A late reply can still update the cache after
  retries end. The old cursor cannot resume on a replacement route. KNX
  Routing has no request ID to distinguish a delayed external telegram
  arriving on the new route from a fresh report for that address.

Restoring a backup with KNX off and automatic reads selected requires KNX
to be off before the registry is written. The editor checks this first.
Avoid other administrators changing the switch during this multi-request restore.

## Host CI

[Run #137](https://github.com/betamoojw/BETTA-HA-PANEL/actions/runs/47089558102)
on `1166516` omitted the KNX CTests. The standalone Web job can skip the
native integration when no service binary is provided. Run the Host group
to build and test it together with the existing panel4 and paneljc suites.

~~~sh
uv run --locked --only-group checks scripts/check.sh --group host --force --verbose
~~~

The KNX step needs C and C++17 compilers, CMake/CTest 3.21 or newer and Node.
It reuses managed sources matching `dependencies.lock`. On a clean
checkout, CMake fetches the locked KNX commit and the upstream commit
from the locked cJSON package's software bill of materials. Only host
code is built. CTest sets `BETTA_KNX_SERVICE_TEST` to the executable
from that build. The Routing transport and HTTP handler are simulated.

In the Host log, look for both `Verified knx_initial_sync_fixture` and
`Verified knx_editor_registry_import`. The check requires one passing
result per name in a fresh CTest report, both virtual-clock measurements
and the named Node test's passing TAP record. A missing case, disabled
case, skip, failure or empty Node match fails the check.

On Windows on 2026-12-03, the Host change based on `1166516` passed
all 17 KNX CTests. In temporary copies of the two CTest registrations,
removing, disabling, skipping or failing either case was rejected.
Unsetting the Node service path and selecting a nonexistent Node case
both returned zero from CTest and were also rejected. The tooling
regression runs the real Node skip and checks invalid reports and pins.

## Offline results

Windows, 2026-12-03, working tree based on `4e1b6d2`. All 17 KNX host
tests and 708 Web tests passed with the native editor integration enabled.
To replay the production worker on a virtual clock and an in-memory
transport, run this in the KNX host build.

~~~sh
ctest -R "knx_initial_sync|knx_editor_registry_import" -V
~~~

### Shipped registry

The staged and working copies of `tests/knx/knxConfig.json` matched
(Git blob `90cee0b`). Compared with the earlier seven-point copy
(`4afedeb`), 54 flags were added and retries decreased from one to zero.
Removing the sync fields reproduced the base file byte for byte after
line-ending normalization. All 302 objects retained their IDs, group
addresses, DPTs and permissions.

The editor test imported, saved and reloaded the full JSON through a
mock HTTP handler and the native service. It also swapped two selections
and changed the retry count in memory. An invalid flag left the last
accepted registry intact.

`knx_initial_sync_fixture` loaded the original file. Only the 61 named
readable objects were selected. The 204 readable DPT test objects and
37 write-only objects were excluded. Every send succeeded and the bus
remained silent.

| Virtual-clock run | Distinct reads | Shortest gap | First to last read | Retries | Writes |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cold start | 61 | 600 ms | 36 s | 0 | 0 |
| Link loss and reconnect at the same IP | 61 | 600 ms | 36 s | 0 | 0 |

Each run checked the exact addresses and observed a further 4 s of silence
after the last read, beyond the configured 3 s retry window. All objects
remained unknown without a value or command. The 200 ms idle ticks explain
the 600 ms spacing for a 500 ms minimum. These measurements cover sending
requests only. Actual feedback and LCD update times require hardware.

### Synthetic feedback and load

`knx_initial_sync` supplied early and late feedback, changed interfaces and
replaced a registry mid-pass. Early feedback suppressed the read. A late
response became live after retries ended. The worker abandoned the old
cursor and prioritized queued user reads and writes, including commands
admitted as the queue wait expired.

The load scenario sets a 200 ms minimum interval, zero retries and a
simulated response exactly 200 ms after each read. Times start at registry
installation. All 512 addresses are distinct and readable.

| Selected | Requests | First read | Last read | Last live value |
| ---: | ---: | ---: | ---: | ---: |
| 4 | 4 | 0.2 s | 0.8 s | 1.0 s |
| 512 | 512 | 0.2 s | 102.4 s | 102.6 s |

The simulated rate was 5 reads/s. With the 500 ms default interval, the
200 ms worker ticks gave 600 ms spacing and a 3 s retry wait. These timings
exclude real network, actuator and display latency.

### Panel86 v1 build

ESP-IDF 6.1.1 on Windows. The baseline is the archived pre-commit build
of the [KNX top bar change](panel86-knx-header-validation.md#offline-review-after-the-com27-trial).
The effective sdkconfig, dependency lock and partition table matched. The
source and time stamps differ. The new image was not flashed.

| Measurement | Baseline | With initial sync |
| --- | ---: | ---: |
| Application bytes | 6,574,624 | 6,576,608 |
| Free bytes in each 6,815,744-byte OTA slot | 241,120 | 239,136 |
| Static DRAM data bytes | 32,295 | 32,303 |
| Communication object bytes | 200 | 200 |
| Routing parameter bytes | 28 | 36 |
| Worker stack frame bytes at entry | 464 | 480 |

The 18:12:16 BIN (`4e1b6d2e-dirty`) grew by 1,984 bytes.

| Artifact | SHA-256 |
| --- | --- |
| Application | `24b4be8fb10d753a2ec70eac76aff4ac2edadd26ef2a7f9588a365a7610559fc` |

ELF type sizes and the worker prologue show a 16-byte cursor on the existing
stack. The object flag fits in padding. BSS sizes are unchanged. The compact
registry string grows by 20 bytes per true flag plus the policy. The parser
also allocates temporary JSON nodes. Peak heap and stack usage were not measured.

## Isolated hardware follow-up

The [COM27 Ethernet trial](panel86-knx-initial-sync-validation.md) measured
the shipped selection on a P4 v1.3 with a simulated responder. For a full
timing check, collect panel-side packet timestamps and synchronized video.

1. Use a spare panel and an isolated test network with a simulated KNX
   responder. Keep operational networks and actuators disconnected. Back up
   the registry, settings and layout. Start a packet trace before enabling.
2. Use a copy of the shipped file on a private group and port with the responder silent.
   Include `"entity_id": ""` on hand-built KNX sensors. Check the 61 destinations,
   minimum 500 ms spacing and zero retries on cold start and reconnect.
   Then use two readable aliases on one address, a silent selected address and an
   unselected address. Bind the first group as independent slider feedback.
   Confirm that the legacy configuration issues no reads.
3. Enable the policy and select the feedback aliases and silent address.
   Return 0%, then 62%, from the responder. Verify both aliases, the preview
   and LCD. Compare receive timestamps to a synchronized screen recording.
4. Count distinct requests, intervals and retries. The silent group must
   stay unknown. Confirm zero automatic writes and no unselected reads.
5. Drop the link mid-pass, reconnect, then replace the registry during a
   retry wait. Verify fresh feedback, new destinations and no resumed old
   work. Repeat from cold start and record task stack and heap headroom.
6. Disable KNX, restore the original layout and registry, then restore the
   previous switch state. COM27 used a simulated responder. Real actuators,
   mid-pass cancellation and feedback aliases still need hardware coverage.
