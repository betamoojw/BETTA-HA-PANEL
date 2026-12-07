// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Production worker snapshots with simulated Routing and independent editor contexts.
import assert from "node:assert/strict";
import {execFileSync} from "node:child_process";
import {createServer} from "node:http";
import {setTimeout as wait} from "node:timers/promises";
import {loadEditor} from "../webui/load_editor.mjs";

const timed = process.argv.includes("--timed");
const binary = process.env.BETTA_KNX_SERVICE_TEST;
assert.ok(binary, "Set BETTA_KNX_SERVICE_TEST to the native knx_service_test executable");

async function benchmark(count) {
  const lines = execFileSync(binary, ["--preview-fixture", String(count)],
    {encoding: "utf8", maxBuffer: 2 * 1024 * 1024}).trim().split(/\r?\n/);
  const fixture = new Map(lines.map(line => {
    const [phase, offset, allocated, json] = line.split("\t");
    return [phase + offset, {json, allocated: Number(allocated)}];
  }));
  const row = phase => JSON.parse(fixture.get(phase + 0).json);
  const feedback = row("delta");
  assert.deepEqual(feedback, row("second")); // Reading a cursor never consumes an update.
  assert.deepEqual(feedback.updates.map(o => o.id), ["point-1", "point-" + (count - 1)]);
  assert.equal(feedback.updates[0].value, Math.fround(158 * 100 / 255));
  assert.deepEqual(row("idle").updates, []);
  assert.deepEqual(row("unrelated").updates, []);
  assert.equal(row("command").updates[0].last_command, 0);
  assert.equal(row("command").updates[0].live_feedback, false);
  for (const phase of ["offline", "reconnected"]) {
    assert.notEqual(row(phase).routing_epoch, feedback.routing_epoch);
    assert.ok(row(phase).updates.every(o => !o.live_feedback && !("value" in o) && !("last_command" in o)));
  }
  assert.notEqual(row("replaced").generation, feedback.generation);

  const server = timed && createServer(async (req, res) => {
    await wait(25); // Synthetic per-request delay, in addition to actual loopback HTTP overhead.
    res.end(fixture.get(req.headers["x-replay"]).json);
  });
  if (server) await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
  try {
    const clients = [true, false, false].map(legacy => {
      const {run} = loadEditor();
      run('Object.defineProperty(knxSettings, "status", {value: {enabled: true}})');
      run('editor.activePane = "layout"; editor.selectedPageId = "a"; editor.states.set("point-0", "HA")');
      const widgets = [
        {type: "slider", binding: {roles: {brightness_command: "point-0", brightness_feedback: "point-1"}}},
        {type: "sensor", binding: {object_id: "point-" + (count - 1)}},
        {type: "slider", binding: {roles: {brightness_command: "point-0"}}}
      ];
      for (const w of widgets) {
        w.binding.source = "knx";
        w.rect = {w: 320, h: 120};
      }
      run("editor.layout = " + JSON.stringify({pages: [{id: "a", widgets}]}));
      run("let draws = 0, html; renderCanvas = () => { draws++; html = selectedPage().widgets.map(w => tilePreviewMarkup(w)); }");

      return {run, async poll(phase, delay = 0) {
        const acc = {requests: 0, bytes: 0, maxAllocated: 0};
        const paths = [];
        const since = run("knxCursor?.revision || 0");
        run("get => {apiGet = get}")(async path => {
          const params = new URL(path, "http://127.0.0.1").searchParams;
          paths.push(params);
          const key = phase + params.get("offset");
          const record = fixture.get(key);
          // Reconstruct the old directory format by omitting only the two new envelope fields.
          let body = record.json;
          if (legacy) body = body.replace(/,"instance":\d+,"revision":\d+/, "");
          if (server && delay) {
            fixture.set("replay" + key, {json: body});
            const url = "http://127.0.0.1:" + server.address().port + path;
            body = await (await fetch(url, {headers: {"X-Replay": "replay" + key}})).text();
          }
          acc.requests++;
          acc.bytes += Buffer.byteLength(body);
          acc.maxAllocated = Math.max(acc.maxAllocated, record.allocated);
          return JSON.parse(body);
        });
        const start = performance.now();
        if (timed && delay) await wait(delay);
        // A tick arriving with a GET pending must not launch a second chain.
        await Promise.all([run("refreshKnxWidgetPreview()"), run("refreshKnxWidgetPreview()")]);
        if (timed && delay) acc.ms = Math.round(performance.now() - start);
        const directory = phase === "before" || phase === "after";
        assert.equal(paths.length, directory ? Math.ceil(count / 20) : 1);
        assert.equal(acc.requests, paths.length);
        if (!directory) {
          const mask = paths[0].get("watch");
          const selected = Array.from({length: count}, (_, i) => i)
            .filter(i => parseInt(mask[i >> 2], 16) & (1 << (i % 4)));
          assert.deepEqual(selected, [0, 1, count - 1]);
          assert.equal(paths[0].get("since"), String(since));
        }
        return acc;
      }};
    });
    const [old, a, b] = clients;
    const [, directory] = await Promise.all(clients.map(c => c.poll("before")));
    await Promise.all([a.poll("initial"), b.poll("initial")]);
    const period = a.run("KNX_PREVIEW_MS");
    const [full, changed, second] = await Promise.all([
      old.poll("after", 5000), a.poll("delta", period), b.poll("second", period)
    ]);
    for (const c of clients) {
      assert.match(c.run("html[0]"), />62 %</);
      assert.match(c.run("html[1]"), />62%</);
      assert.equal(c.run('previewSourceState("point-0")'), "HA");
    }
    const draws = a.run("draws");
    const idle = await a.poll("idle");
    await a.poll("unrelated");
    assert.equal(a.run("draws"), draws);
    await a.poll("command");
    assert.match(a.run("html[0]"), />62 %</);
    assert.match(a.run("html[2]"), />0 %</);
    await a.poll("offline");
    assert.equal(a.run("knxRoutingActive"), false);
    await a.poll("reconnected");
    assert.equal(a.run("knxRoutingActive"), true);
    assert.match(a.run("html[0]"), />--</);
    assert.match(a.run("html[2]"), />--</);
    await a.poll("fresh");
    assert.match(a.run("html[0]"), />0 %</);
    assert.match(a.run("html[1]"), />0%</);
    assert.match(a.run("html[2]"), />--</);
    await a.poll("replaced");
    assert.equal(a.run("knxRegistry.size"), 0);
    assert.equal(a.run("knxLatestSnapshot.index"), undefined);
    assert.equal(b.run("knxCursor.revision"), feedback.revision);
    console.log(JSON.stringify({count, period, directory, full, changed, second, idle}));
  } finally {
    if (server) server.close();
  }
}

for (const count of [20, 302, 512]) await benchmark(count);
