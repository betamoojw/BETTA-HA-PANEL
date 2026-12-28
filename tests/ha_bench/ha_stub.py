# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""One isolated WebSocket peer. Never connect to HA or forward calls."""
import asyncio
import json
import secrets

from websockets.asyncio.server import serve
from websockets.exceptions import ConnectionClosed

PREFS = "energy/get_prefs"
STATS = "recorder/statistics_during_period"
GRID = ["sensor.bench_day", "sensor.bench_night", "sensor.bench_peak"]
CASES = "CPLDSR"
LONG = "CCPCLCSCPCLCS"  # warm-up, then six control/fault pairs
EMPTY_LISTS = {"get_states", "config/area_registry/list", "config/floor_registry/list",
               "config/entity_registry/list", "config/device_registry/list", "config/label_registry/list"}


def prefs(names):
    return {"energy_sources": [{"type": "grid", "stat_energy_from": name} for name in names]}


def result(mid, data=None):
    return {"type": "result", "id": mid, "success": True, "result": data}


def error(mid, code):
    return {"type": "result", "id": mid, "success": False, "error": {"code": code, "message": "Bench only"}}


class Bench:
    def __init__(self, cases, token, record, peer="127.0.0.1", speed=1, gated=False):
        if not token or not cases or set(cases) - set(CASES):
            raise ValueError("Missing bench token or invalid sequence")
        self.cases, self.token, self.record = cases, token, record
        self.peer, self.speed = peer, speed
        self.connected = asyncio.Event()
        self.ready = asyncio.Event()
        if not gated:
            self.ready.set()
        self.subscribed = asyncio.Event()
        self.finished = asyncio.Event()
        self.lost = asyncio.Event()

    def listen(self, host="127.0.0.1", port=0):
        return serve(self.handle, host, port, compression=None, max_size=32768, close_timeout=2)

    async def handle(self, ws):
        if ws.remote_address[0] != self.peer or ws.request.path != "/api/websocket":
            await ws.close(1008)
            return
        session = Session(self, ws)
        try:
            await session.send({"type": "auth_required", "ha_version": "2026.10.0"})
            packet = json.loads(await asyncio.wait_for(ws.recv(), timeout=10))
            supplied = packet.get("access_token") if isinstance(packet, dict) else None
            if not (isinstance(supplied, str) and packet.get("type") == "auth"
                    and secrets.compare_digest(supplied.encode(), self.token.encode())):
                await session.send({"type": "auth_invalid", "message": "Bench authentication failed"})
                return
            if self.connected.is_set():
                self.record("violation", reason="second_session")
                await ws.close(1008)
                return
            self.connected.set()
            session.active = True
            self.record("connected", connection=1)
            # Take the diagnostics baseline before auth_ok starts the first energy timer.
            await asyncio.wait_for(self.ready.wait(), 12)
            await session.send({"type": "auth_ok", "ha_version": "2026.10.0"})
            async for packet in ws:
                await session.receive(json.loads(packet))
        except (ValueError, TypeError, TimeoutError):
            if session.active:
                self.record("violation", reason="bad_frame")
            await ws.close(1008)
        except ConnectionClosed:
            pass
        finally:
            if session.pending:
                session.pending.cancel()
                await asyncio.gather(session.pending, return_exceptions=True)
            if session.active:
                self.record("closed", connection=1)
                self.lost.set()


class Session:
    def __init__(self, bench, ws):
        self.bench, self.ws, self.log = bench, ws, bench.record
        self.active = False
        self.index = 0
        self.stage = "start"
        self.first = None
        self.pending = None
        self.subscription = None

    async def send(self, packet):
        await self.ws.send(json.dumps(packet, separators=(",", ":"), allow_nan=False))

    async def receive(self, msg):
        if not isinstance(msg, dict) or type(msg.get("id")) is not int or not 0 < msg["id"] <= 0xffffffff:
            raise ValueError("invalid ID")
        mid, kind = msg["id"], msg.get("type")
        if kind == "ping":
            await self.send({"id": mid, "type": "pong"})
            self.log("pong", id=mid)
        elif kind == "pong":
            self.log("ping_ack", id=mid)
        elif kind == "subscribe_entities":
            names = msg.get("entity_ids", [])
            if not isinstance(names, list) or not names or not all(isinstance(n, str) for n in names):
                raise ValueError("expected targeted subscription")
            self.subscription = (mid, names[0])
            await self.send(result(mid))
            added = {name: {"s": "unknown", "a": {}} for name in names}
            await self.send({"type": "event", "id": mid, "event": {"a": added}})
            self.log("subscribed", id=mid, count=len(added))
            self.bench.subscribed.set()
        elif kind in {"subscribe_events", "subscribe_trigger", "unsubscribe_events", "supported_features"}:
            await self.send(result(mid))
        elif kind in EMPTY_LISTS:
            await self.send(result(mid, []))
        elif kind == "config/entity_registry/get_entries":
            await self.send(result(mid, {}))
        elif kind == "config/entity_registry/list_for_display":
            await self.send(result(mid, {"entities": []}))
        elif kind == "get_config" and set(msg) == {"id", "type"}:
            await self.send(result(mid, {"components": ["energy"]}))
            self.log("energy_config", id=mid)
        elif kind == PREFS:
            await self.preferences(mid)
        elif kind == STATS and set(msg.get("statistic_ids", ())).intersection(GRID + ["sensor.bench_old"]):
            await self.statistics(mid, msg)
        else:
            reason = "control" if kind == "call_service" else "unexpected_command"
            await self.reject(mid, reason)

    async def reject(self, mid, reason):
        self.log("violation", id=mid, reason=reason)
        await self.send(error(mid, "unsupported"))

    async def preferences(self, mid):
        if self.stage == "start" and self.index < len(self.bench.cases):
            self.case = self.bench.cases[self.index]
            self.index += 1
            self.first = None
            self.log("begin", case=self.case, cycle=self.index, id=mid)
            if self.case in "PLR":
                self.stage = "retry"
                self.first = result(mid, prefs(["sensor.bench_old"]))
                if self.case == "R":
                    await self.send(error(mid, "unauthorized"))
                    self.log("negative", id=mid, code="unauthorized")
                else:
                    await self.drop(mid, "energy_preferences")
                return
        elif self.stage == "retry" and mid != self.first["id"]:
            self.log("retry", id=mid)
            if self.case == "L":
                await self.late(result(mid, prefs(GRID)), "batch1")
                return
        else:
            return await self.reject(mid, "unexpected_preferences")
        await self.send(result(mid, prefs(GRID)))
        self.log("preferences", id=mid)
        self.stage = "batch1"

    async def drop(self, mid, kind):
        self.log("withheld", id=mid, kind=kind)
        # Normal client pings may not be due for 30 s. Probe while the slot is busy.
        await self.send({"type": "ping", "id": mid})
        if self.subscription:
            sub_id, name = self.subscription
            await self.send({"type": "event", "id": sub_id, "event": {"c": {name: {"+": {"s": "unavailable"}}}}})
            self.log("light_event", id=sub_id)

    async def statistics(self, mid, msg):
        ids = msg["statistic_ids"]
        first_batch = self.stage == "batch1"
        if (self.stage not in {"batch1", "batch2"} or ids != (GRID[:2] if first_batch else GRID[2:])
                or msg.get("types") != ["change"] or msg.get("period") != "hour"
                or msg.get("units") != {"energy": "kWh"} or (self.first and self.first["id"] == mid)):
            return await self.reject(mid, "unexpected_batch")
        poison = self.case == "S" and not self.first
        values = [40 if poison else self.index, 2] if first_batch else [100 if poison else 4]
        reply = result(mid, {key: [{"change": value}] for key, value in zip(ids, values)})
        self.log("batch", id=mid, batch=1 if first_batch else 2, count=len(ids))
        if first_batch:
            self.stage = "batch2"
            await self.send(reply)
        elif poison:
            self.first = reply
            self.stage = "retry"
            await self.drop(mid, "energy_statistics")
        elif self.case == "S":
            await self.late(reply, "finish")
        else:
            await self.finish(reply)

    async def late(self, fresh, next_stage):
        self.stage = "waiting"
        await self.send(self.first)
        self.log("late", id=self.first["id"], pending=fresh["id"])

        async def release():
            await asyncio.sleep(3 / self.bench.speed)
            self.log("release", id=fresh["id"])
            if next_stage == "finish":
                await self.finish(fresh)
            else:
                await self.send(fresh)
                self.stage = next_stage

        self.pending = asyncio.create_task(release())

    async def finish(self, reply):
        await self.send(reply)
        self.log("complete", id=reply["id"])
        if self.case in "LSD":
            self.stage = "duplicate"
            packet = self.first if self.case in "LS" else reply

            async def duplicate():
                await asyncio.sleep(4 / self.bench.speed)
                await self.send(packet)
                self.log("duplicate", id=packet["id"])
                self.advance()

            self.pending = asyncio.create_task(duplicate())
        else:
            self.advance()

    def advance(self):
        self.stage = "start"
        if self.index == len(self.bench.cases):
            self.bench.finished.set()
