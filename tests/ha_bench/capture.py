# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""A single monotonic timeline for the isolated server and serialized panel probes."""
import asyncio
from contextlib import AsyncExitStack
from datetime import datetime, timezone
import json
import secrets
import time

from collect import Panel, ProbeError, identify, serial_event
from ha_stub import Bench, LONG

BASE = "b72b7bb6bd74bd53aa24dcb326b2eee27ff47378"


class Trace:
    def __init__(self, stream, mode, cases, serial=False, speed=1):
        self.stream, self.mode, self.speed = stream, mode, speed
        self.start = time.monotonic()
        self.rows = []
        self.cycle = 0
        self.last = {}
        self.abort = False
        self.record("run", mode=mode, cases=cases, serial=serial, speed=speed,
                    utc=datetime.now(timezone.utc).isoformat(), base=BASE)

    def now(self):
        return round((time.monotonic() - self.start) * self.speed, 4)

    def record(self, event, **fields):
        if event == "begin":
            self.cycle += 1
            self.last.clear()
        row = {"event": event, "t": self.now(), "cycle": self.cycle, **fields}
        self.last[event] = row
        self.rows.append(row)
        self.stream.write(json.dumps(row, allow_nan=False) + "\n")
        self.stream.flush()
        if event in ("panic", "reset", "violation", "serial_error", "out_of_memory"):
            self.abort = True


async def monitor_serial(trace, port):
    # Opt-in only. Request a closed port so line states are set before open.
    import serial
    reader = serial.Serial(None, baudrate=115200, timeout=0.25)
    reader.port = port
    reader.dtr = reader.rts = False
    try:
        reader.open()
        while True:
            raw = await asyncio.to_thread(reader.read_until, b"\n", 1024)
            event = serial_event(raw.decode("utf-8", "replace"))
            if event:
                trace.record(**event)
    except serial.SerialException:
        trace.record("serial_error")
    finally:
        reader.close()


async def sample(panel, trace, kind, **labels):
    start = trace.now()
    try:
        reading = await asyncio.to_thread(panel.read, kind)
    except ProbeError as exc:
        trace.record("probe_error", start=start, probe=kind, reason=str(exc))
        raise
    trace.record(kind, start=start, **reading, **labels)
    return reading


async def preflight(panel, trace, bench):
    version = await sample(panel, trace, "version")
    if trace.mode != "observe" and not BASE.startswith(version["git_commit"]):
        raise ProbeError("wrong_source")
    identify(version, await sample(panel, trace, "ota"))
    await sample(panel, trace, "diagnostics")
    if bench:
        bench.ready.set()
        await asyncio.wait_for(bench.subscribed.wait(), timeout=20)
    clock = await sample(panel, trace, "clock")
    if bench and not (clock["ha_enabled"] and clock["ha_connected"] and clock["clock_valid"]):
        raise ProbeError("clock_or_session_not_ready")
    await sample(panel, trace, "tasks")
    return version["uptime_s"]


async def capture(panel, trace, bench=None, duration=1800, tail=180):
    up = await preflight(panel, trace, bench)
    now = trace.now()
    heap_due, health_due, task_due = now + 30, now + 60, now + 1800
    deadline, cycle = now + duration, -1
    while True:
        now = trace.now()
        if trace.abort or (bench and bench.lost.is_set()):
            raise ProbeError("session_interrupted")
        if cycle != trace.cycle:
            cycle = trace.cycle
            pending = [(1, "energy"), (5, "version"), (7, "energy"), (60, "version"), (180, "version")]
            health_due = now
        if bench and cycle:
            phase = trace.last
            done = phase.get("complete")
            if done:
                elapsed = now - done["t"]
                if pending and elapsed >= pending[0][0]:
                    offset, kind = pending.pop(0)
                    data = await sample(panel, trace, kind, offset=offset)
                    if kind == "energy" and not data["available"]:
                        # A missing snapshot may schedule an extra read. Stop here.
                        raise ProbeError("no_snapshot_after_completion")
                    if kind == "version":
                        heap_due = trace.now() + 30
                    if offset == 7:
                        await sample(panel, trace, "diagnostics")
                        await sample(panel, trace, "clock")
                    continue
                if bench.finished.is_set() and elapsed >= tail:
                    break
                if elapsed > 1020:
                    raise ProbeError("next_cycle_missing")
            elif now - phase["begin"]["t"] > 150:
                raise ProbeError("no_recovery")
        if now >= deadline:
            if bench:
                raise ProbeError("run_deadline")
            break
        if now >= health_due:
            await sample(panel, trace, "diagnostics")
            if not bench:
                await sample(panel, trace, "clock")
            health_due = trace.now() + 60
        if bench and cycle and "complete" not in trace.last:
            # Dense only around transitions. A delayed retry must not overlap an older poll.
            since = now - trace.last.get("withheld", trace.last["begin"])["t"]
            if since < 24 or since >= 56 or "retry" in trace.last:
                latest = trace.last.get("diagnostics", {}).get("t", 0)
                health_due = min(health_due, latest + 0.85)
            else:
                health_due = min(health_due, now + 56 - since)
        if now >= heap_due:
            data = await sample(panel, trace, "version")
            if data["uptime_s"] < up:
                raise ProbeError("uptime_reset")
            up = data["uptime_s"]
            heap_due = trace.now() + 30
        if now >= task_due:
            await sample(panel, trace, "tasks")
            task_due = trace.now() + 1800
        await asyncio.sleep(0.2 / trace.speed)
    await sample(panel, trace, "tasks")
    await sample(panel, trace, "diagnostics")
    await sample(panel, trace, "clock")
    trace.record("done")


async def loopback(trace):
    from loop_panel import LoopPanel
    cases = trace.rows[0]["cases"]
    long_run = cases == LONG
    token = secrets.token_urlsafe(24)
    bench = Bench(cases, token, trace.record, speed=trace.speed, gated=True)
    async with LoopPanel(trace.speed, 190 if long_run else 10) as fake, bench.listen() as server:
        reader = Panel("127.0.0.1", fake.port)
        port = server.sockets[0].getsockname()[1]
        driver = asyncio.create_task(fake.drive(f"ws://127.0.0.1:{port}/api/websocket", token, len(cases)))
        try:
            await asyncio.wait_for(bench.connected.wait(), 5)
            await capture(reader, trace, bench, duration=360 * len(cases), tail=181 if long_run else 8)
            await driver
            trace.record("synthetic", ignored=fake.ignored, pongs=fake.pongs, changes=fake.changes)
        finally:
            driver.cancel()
            await asyncio.gather(driver, return_exceptions=True)


async def live(trace, panel, args, token):
    bench = None
    async with AsyncExitStack() as stack:
        if args.mode == "bench":
            bench = Bench(args.cases, token, trace.record, peer=panel.host, gated=True)
            await stack.enter_async_context(bench.listen(args.bind, args.port))
            print("Waiting for the designated test panel on /api/websocket", flush=True)
            await asyncio.wait_for(bench.connected.wait(), timeout=600)
            stack.callback(bench.ready.set)
        serial_task = None
        if args.serial:
            # Check the public identity before touching a serial handle.
            await sample(panel, trace, "version")
            serial_task = asyncio.create_task(monitor_serial(trace, args.serial))
        try:
            await capture(panel, trace, bench, duration=(1100 * len(args.cases) + 240 if bench else args.minutes * 60))
        finally:
            if serial_task:
                serial_task.cancel()
                try:
                    await serial_task
                except asyncio.CancelledError:
                    pass
