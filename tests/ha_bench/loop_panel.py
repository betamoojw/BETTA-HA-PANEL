# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Synthetic panel for the loopback bench only. No firmware or fault script is loaded."""
import asyncio
from datetime import datetime, timezone
import json
import re

from websockets.asyncio.client import connect


class LoopPanel:
    """Exercise the actual WS and HTTP transports on a shared accelerated clock."""

    def __init__(self, speed=20, interval=10):
        self.speed = speed
        self.interval = interval
        self.connected = False
        self.last_id = self.pongs = self.changes = 0
        self.ignored = []
        self.busy_since = self.last_success = None
        self.health = dict(timeouts=0, rejected=0, send_failures=0, rx_drops=0,
                           recoveries=0, degraded=False, failed_request="none", last_failure="none")
        self.energy = dict(available=False, revision=0, updated_unix_ms=0, from_grid_kwh=0)

    async def __aenter__(self):
        self.loop = asyncio.get_running_loop()
        self.start = self.loop.time()
        self.http = await asyncio.start_server(self._get, "127.0.0.1", 0)
        self.port = self.http.sockets[0].getsockname()[1]
        return self

    async def __aexit__(self, *exc):
        self.http.close()
        await self.http.wait_closed()

    def _now(self):
        return (self.loop.time() - self.start) * self.speed

    def _sample(self, path):
        now = self._now()
        if path in ("/api/version", "/api/version?tasks=1"):
            # Fixed synthetic budgets with a transient cost while one reply is pending.
            memory = dict(free_heap_internal=24000 if self.busy_since is None else 22000,
                          min_free_heap_internal=4000, largest_free_block_internal=14000,
                          free_psram=1300000)
            version = dict(project="betta-ha-panel-s3", board="Guition ESP32-S3-4848S040",
                           git_commit="b72b7bb6", build_time="00:00:00", uptime_s=int(now),
                           screen_w=480, screen_h=480, ota_image_state="valid", memory=memory)
            if path.endswith("?tasks=1"):
                version["tasks"] = [dict(name=name, stack_free_min=stack) for name, stack in
                                    (("ha_client", 5200), ("websocket_task", 5600), ("httpd", 4500))]
            return version
        if path == "/api/ota/status":
            return dict(state="idle", running=False, running_partition="ota_1", slot_size=6815744)
        if path == "/api/settings?time_only=1":
            return dict(clock_valid=True, ha_enabled=True, ha_connected=self.connected, ha_epoch=1)
        if path == "/api/ha/diagnostics":
            age = None if self.last_success is None else int((now - self.last_success) * 1000)
            busy = 0 if self.busy_since is None else int((now - self.busy_since) * 1000)
            return dict(requests=dict(self.health, busy_ms=busy, last_success_age_ms=age))
        if path == "/api/ha/energy":
            return self.energy

    async def _get(self, reader, writer):
        try:
            headers = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 3)
            method, path, _ = headers.split(b"\r\n", 1)[0].decode("ascii").split()
            sample = self._sample(path) if method == "GET" else None
            status = "200 OK" if sample else "404 Not Found"
            data = json.dumps(sample).encode()
            writer.write((f"HTTP/1.1 {status}\r\nContent-Type: application/json\r\n"
                          f"Content-Length: {len(data)}\r\nConnection: close\r\n\r\n").encode() + data)
            await writer.drain()
        except (ValueError, TimeoutError, asyncio.IncompleteReadError, asyncio.LimitOverrunError, ConnectionError):
            pass
        finally:
            writer.close()
            await writer.wait_closed()

    async def _send(self, command, **fields):
        self.last_id += 1
        await self.ws.send(json.dumps(dict(type=command, id=self.last_id, **fields)))
        return self.last_id

    async def _receive(self, deadline, pending=None):
        """Keep light traffic moving both while waiting and during cooldown."""
        while (now := self._now()) < deadline:
            if now >= self.next_ping:
                await self._send("ping")
                self.next_ping = now + 5
                continue
            try:
                raw = await asyncio.wait_for(self.ws.recv(), (min(deadline, self.next_ping) - now) / self.speed)
            except TimeoutError:
                continue
            msg = json.loads(raw)
            kind, mid = msg["type"], msg.get("id")
            if kind == "ping":
                await self.ws.send(json.dumps(dict(type="pong", id=mid)))
            elif kind == "pong":
                self.pongs += 1
            elif kind == "event" and mid == self.subscription:
                if "sensor.bench" in msg["event"].get("a", {}):
                    self.initial = True
                if "sensor.bench" in msg["event"].get("c", {}):
                    self.changes += 1
            elif kind == "result":
                if pending is not None and mid == pending and self._now() < deadline:
                    return msg
                self.ignored.append(mid)
        return None

    async def _request(self, category, command, **fields):
        self.busy_since = self._now()
        try:
            mid = await self._send(command, **fields)
            reply = await self._receive(self.busy_since + 20, mid)
        finally:
            self.busy_since = None
        if reply is None or reply["success"] is not True:
            failure = "timeout" if reply is None else "rejected"
            self.health["timeouts" if reply is None else "rejected"] += 1
            self.health.update(degraded=True, failed_request=category, last_failure=failure)
            return None
        self.last_success = self._now()
        self.health["recoveries"] += int(self.health["degraded"])
        self.health["degraded"] = False
        return reply["result"]

    async def _refresh(self):
        prefs = await self._request("energy_preferences", "energy/get_prefs")
        if prefs is None:
            return False
        ids = [source["stat_energy_from"] for source in prefs["energy_sources"] if source["type"] == "grid"]
        if not ids:
            raise ValueError("missing grid sources")
        total = 0
        for offset in range(0, len(ids), 2):
            await self._receive(self._now() + (2 if offset == 0 else 0.4))
            batch = ids[offset:offset + 2]
            today = datetime.now(timezone.utc).strftime("%Y-%m-%d")
            series = await self._request("energy_statistics", "recorder/statistics_during_period",
                                         statistic_ids=batch, types=["change"], period="hour", units={"energy": "kWh"},
                                         start_time=today + "T00:00:00Z", end_time=today + "T23:59:59Z")
            if series is None:
                return False  # Discard all partial batches before reloading preferences.
            total += sum(point["change"] for key in batch for point in series[key])
        self.energy.update(available=True, revision=self.energy["revision"] + 1,
                           updated_unix_ms=int(self._now() * 1000), from_grid_kwh=total)
        return True

    async def drive(self, uri, token, cycles):
        if not re.fullmatch(r"ws://127\.0\.0\.1:[0-9]{1,5}/api/websocket", uri):
            raise ValueError("loopback WebSocket required")
        async with connect(uri, host="127.0.0.1", proxy=None, compression=None) as ws:
            self.ws = ws
            try:
                async with asyncio.timeout(5):
                    if json.loads(await ws.recv())["type"] != "auth_required":
                        raise ValueError("expected authentication challenge")
                    await ws.send(json.dumps(dict(type="auth", access_token=token)))
                    if json.loads(await ws.recv())["type"] != "auth_ok":
                        raise ValueError("bench authentication failed")
                    self.connected = True
                    self.initial = False
                    self.next_ping = self._now() + 5
                    self.subscription = await self._send("subscribe_entities", entity_ids=["sensor.bench"])
                    reply = await self._receive(self._now() + 20, self.subscription)
                    await self._receive(self._now() + 2)
                    if not reply or not reply["success"] or not self.initial:
                        raise ValueError("missing initial subscription state")
                if cycles:
                    config = await self._request("energy_config", "get_config")
                    components = config.get("components") if isinstance(config, dict) else None
                    if not isinstance(components, list) or "energy" not in components:
                        raise ValueError("missing Energy integration")
                for _ in range(cycles):
                    if not await self._refresh():
                        await self._receive(self._now() + 60)
                        if not await self._refresh():
                            raise RuntimeError("energy refresh failed twice")
                    # Leave room for the +180 s sample in the paired memory run.
                    await self._receive(self._now() + self.interval)
            finally:
                self.connected = False
