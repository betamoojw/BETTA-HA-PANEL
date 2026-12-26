<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Agent prompt — Wi-Fi CSI Phase F on COM28 Guition

Use this prompt only when the owner explicitly starts the hardware session. Saving this
file does not authorize a flash, a settings change or a scheduled job. Give all operator
prompts, progress updates and the final report in Chinese.

Validate movement-triggered display wake on one Guition ESP32-S3-4848S040. Follow
[AGENTS.md](AGENTS.md), the [Guition guide](docs/hardware/panels3.md),
[CSI controls](docs/display.md#wi-fi-csi) and the [validation record](docs/development/wifi-csi-validation.md).
Preserve the working tree, index, local backups and retained crash reports. Do not
commit or push. Never operate HA, MQTT or KNX devices, change the router or load a
test layout. Keep credentials and raw device logs out of the report.

## 1. Before the session — agree on scope and timing

- Confirm the owner is ready for a short outage, one application-slot update, reversible
  CSI and display changes, and a later uninterrupted 24-hour observation. Reserve about
  1–2 hours of hands-on time, allowing extra time for the configured dim delay.
- Ask the owner to keep USB, power, panel position and access point placement fixed.
  Have them read the current IP from the network popup and confirm the Guition board.
  Treat COM28 and previous IPs as hints. Identify the panel before opening any serial port.
- Agree on a quiet area, distance markers, a cue for each walk and a way to label activity
  during the long run. Ask before any additional restart, network interruption or flash.
  If startup can issue bus reads or trigger automations, confirm isolation first.

## 2. Before writing — identify, back up and verify

1. Check the web identity, 480 × 480 display, ESP32-S3, device ID, current version,
   running slot, OTA state, boot counter, uptime and station connection. Capture tasks,
   logs, reboot history and every retained crash report by digest. Match the running ELF.
2. Save the original layout, graph bindings and history, KNX registry, settings and
   authentication state locally. Record station, CSI, night schedule, brightness, dim
   delay and saver settings. Preserve the recovery copy of the credentials privately.
3. Match the serial chip and MAC to the identified board. Read the full flash and the
   current application slot. Verify flash size, partition table and active OTA selection.
   Compare an independent read against the backup and the extracted slot against its
   separate read. Record SHA-256 digests and confirm the original can be restored.
4. Use the archived **Guition OTA application** below. Verify the file against the
   manifest, board identifier, matching ELF and slot capacity. Stop on a mismatch,
   an unexpected slot change or an unverified backup.

| Item | Required value |
| --- | --- |
| Directory | `build/wifi-csi-review-a8e0b7b2/packages/` |
| File | `betta86-ha-panel-v0.9.3-panels3.ota.bin` |
| SHA-256 | `162226678dfc7600689ec00f2e5e510322b869f7eb0e2bf4423f7c12d927f667` |
| Application / slot / spare | 4,704,752 / 6,815,744 / 2,110,992 bytes |
| Build | `panels3`, v0.9.3, 2026-12-26 08:42:54, ESP-IDF 6.1.1 |

## 3. Flash once and verify before testing

1. Write only the running application slot at its verified offset. Never use a factory
   image, LCD-4 image, full erase or a hard-coded slot. Before reset, compare the whole
   slot with the expected image including the specified tail treatment. Compare all
   bytes outside the slot with the pre-write backup. Halt on any discrepancy.
2. Start timestamped serial capture. Prompt the owner **before reset** to check that the
   logo is centred, the dashboard appears and a normal tab responds to one touch.
3. Confirm the new build stamp and ELF digest, same running slot, valid OTA state,
   no rollback, working Wi-Fi and web access. Check layout, history and original settings.
   Record boot ID, time zone, device uptime and host monotonic time together.

## 4. Establish the daytime baseline

1. Capture memory and task margins with CSI off. Confirm sampling and CSI wakes stop.
   Keep the station connected. Enable motion wake, sensitivity **5**, hold **30 s**,
   night wake **off**. Save and reload. Confirm 24 usable calibration samples.
2. Ask the owner to leave the area still. Take snapshots before and after at least
   60 seconds with the editor closed and all host polling stopped. Repeat with the
   editor open for the same duration. Keep serial capture running. Compare valid and
   standby frames, ACK/data source, gateway replies, sample gaps, resets and drops.
3. Confirm detection works without editor traffic. Record actual cadence, including
   sparse periods near 1 Hz if available. The earlier E.4 walk near 8 Hz is a reference
   only. Investigate missing samples before proceeding. Do not generate extra traffic
   to conceal gaps. A saved setting can take effect before the next boot's rate selection.

## 5. Guided walks and quiet controls

Keep the editor closed for the main trials. Mark distance from the panel, the route
relative to the access point and the start and end of each path. Give one cue at a
time. Wait for the previous hold **and** the normal dim delay to expire. Verify the
screen is dim or in the saver before counting a new trial.

| Order | Owner action | Planned observations |
| --- | --- | --- |
| A | Remain still, then leave the area empty | Label quiet intervals separately from movement. |
| B | At 0.5, 1 and 2 m, approach, retreat, cross laterally and walk diagonally at slow, normal and fast speeds | 36 baseline trials, one per combination. Repeat questionable runs separately. |
| C | Repeat the four directions at 3, 4 and 5 m at normal speed | 12 range trials. Record the practical limit without pooling these with group B. |
| D | Move a door or run a fan separately, then return to quiet | Identify environmental triggers. Keep these outside confirmed quiet time. |
| E | Repeat a fixed path at sensitivities 1, 3, 5, 7 and 10 | Compare only after the baseline. Restore 5 and recalibrate. |

For each walk record the actual distance, direction, speed, start cue, observed movement
start, source, score, threshold, event and wake deltas, brightness, physical result and
any interference. Count at most one hit per walk. Keep valid misses in the denominator.
Flag early movement, an already bright display or touch interference as invalid and repeat.
The detector reports recent motion. A still person can outlast the hold.

Use a common time base for movement onset and visible brightening when possible.
Report the timing method and uncertainty. Keep motion confirmation, firmware request,
software backlight change and visible light distinct. `wake_latency_ms` covers only
request to software brightness increase. The E.4 value of 453 ms is not a physical
latency measurement. With visual confirmation alone report the wake outcome and
leave precise physical latency unverified.

## 6. Night, priority and recovery checks

- Verify the panel is in its configured night interval. Use the real schedule or an
  approved temporary window. Do not change the clock or time zone. Repeat the same
  known-good walk three times per policy, recalibrating after changes.
- **Night wake off** — confirm motion was detected, `night_wake_blocked` increases
  and the display stays dim. A missed detection cannot demonstrate blocking.
- **Night wake on** — confirm the owner sees the screen brighten, then return to
  its scheduled level after inactivity. Check that touch wakes once without activating
  a widget and that CSI cannot override an active brightness preview.
- If a brief station interruption was approved, verify stale samples cannot wake the
  display and fresh samples recalibrate after reconnection. Otherwise mark it untested.
  Restore the original schedule and the agreed long-run baseline before proceeding.

## 7. Decide whether to begin the 24-hour run

Report trial counts, hits, misses, unexpected wakes and latency by group. Use the
following proposed acceptance criteria. Start the long run only after the functional
checks pass. If a required outcome cannot be measured, report the gap and agree on
the scope with the owner before proceeding. Stop on a confirmed failure.

| Measure | Acceptance |
| --- | --- |
| Detection within 2 m | At least 95% of valid group B walks, at least 35 of 36 for the planned set. Report visible wakes separately. |
| Physical wake | Within 2 seconds of movement onset. Report sample count, median, P95, maximum and all late or missed wakes. |
| Display and policy | Stable screen, both night policies correct, normal touch and preview priority, no stale wake. |
| Queue drops | Below 0.1% of queue attempts. State the counter basis and any missing denominator. |
| False wakes | At most one per 24 verified quiet hours. A shorter quiet observation remains provisional. |
| Stability | No crash, unexpected reset, sustained memory decline, exhausted stack or unexplained HA disconnection. |

## 8. Continuous stability test — T+0 to T+24 h

Use one unchanged firmware, station and CSI profile throughout. Keep serial capture
timestamped and local. Verify host power, disk space and log continuity before leaving
the setup unattended. Keep the editor and live mirror closed. No stress traffic.

| Time | Work |
| --- | --- |
| T+0 | Record the build, boot ID, counter epoch, baseline settings, clocks and initial resource snapshot. Confirm the owner can leave power and network stable. |
| Every 5 min | Collect a read-only CSI and resource snapshot with a bounded timeout and at most one request in flight. Log missed samples. Keep explicit no-poll quiet windows with start and end readings. |
| T+1, 6, 12 and 18 h | Check continuity, night transitions, unexpected wakes, source changes, network health, heap and stack trends. Record owner-labelled activity and quiet intervals. |
| T+24 h | Collect final counters, tasks, logs, reboot history and retained crash inventory. Verify continuous uptime and unchanged settings before closing the run. |

Track free and minimum internal heap, largest internal block, free PSRAM, CPU, Wi-Fi,
event and HTTP task stack low-water marks, Wi-Fi disconnects, HA timeouts and watchdogs.
Compare equivalent idle windows over time. A historical low-water mark alone cannot
establish a leak. Capture usable rate, probe replies and failures, queue drops, source
switches, gaps, calibration resets, motion events, blocked requests and screen wakes.

Compute deltas within each boot and CSI epoch. Reconnects and settings changes can
reset counters. Separate verified quiet hours from unattended or unlabelled time.
Do not claim a 24-hour quiet result from 24 hours of uptime alone. Record collection
gaps and their effect on confidence. A reset or firmware change ends that run.
Preserve evidence on failure and report before attempting a new run or any reflash.

## 9. Restore and report

On completion or early stop, revert only the approved temporary changes when safe.
Verify original CSI, network, night, brightness and saver settings, layout, graph
bindings and comparable history, login protection and integration settings. Preserve
new user changes and crash reports. Keep the tested firmware unless separately directed.

Update [the validation record](docs/development/wifi-csi-validation.md) in English
with dated evidence for this build. Report in Chinese, separating owner observations,
serial and API evidence, prior offline results and untested items. Include per-group
results, observation duration, false-wake exposure, memory trend, anomalies and
restoration checks. Recommend tuning only where the evidence supports it.
