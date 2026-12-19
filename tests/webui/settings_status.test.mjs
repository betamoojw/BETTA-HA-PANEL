// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
import { test } from "node:test";
import assert from "node:assert/strict";
import { loadEditor } from "./load_editor.mjs";

function delayedStatus() {
  const { run } = loadEditor();
  run(`
    globalThis.nodes = {settingsDeviceSection:{offsetParent:{}}, settingsStatusCpu:{},
      settingsBrightnessNow:{offsetParent:{}}};
    document.getElementById = id => nodes[id] || null;
    renderCrashBanner = () => {};
    globalThis.reads = [];
    globalThis.fetch = async (path, {signal}) => {
      const read = {path, signal};
      reads.push(read);
      return {ok:true, json:() => new Promise((resolve, reject) => {
        read.reply = n => resolve({cpu:{load_percent:[n]}, display:{brightness_percent:n}});
        read.reset = () => reject(new TypeError("connection reset"));
      })};
    };
  `);
  return run;
}

test("11.383 s version body allows only one periodic read per editor, then polling resumes", async () => {
  for (const [fn, interval] of [["refreshDeviceStatus", 3000], ["refreshBrightnessNow", 5000]]) {
    const run = delayedStatus();
    const first = run(fn + "()");
    await Promise.resolve(); // headers received, JSON still pending
    for (let ms = interval; ms < 11383; ms += interval) run(fn + "()");
    assert.deepEqual([...run("reads.map(r => r.path)")], ["/api/version"]);
    run("reads[0].reply(42)");
    await first;
    const next = run(fn + "()");
    await Promise.resolve();
    run("reads[1].reset()");
    await next;
    const recovered = run(fn + "()");
    await Promise.resolve();
    run("reads[2].reply(73)");
    await recovered;
    assert.match(run("nodes.settingsStatusCpu.textContent || nodes.settingsBrightnessNow.textContent"), /73/);
  }
});

test("a fresh status after a device action supersedes the old poll even if its body arrives late", async () => {
  const run = delayedStatus();
  const old = run("refreshDeviceStatus()");
  const fresh = run("refreshDeviceStatus(true)");
  await Promise.resolve();
  assert.equal(run("reads[0].signal.aborted"), true);
  run("reads[1].reply(64)");
  await fresh;
  run("reads[0].reply(12)");
  await old;
  assert.equal(run("nodes.settingsStatusCpu.textContent"), "64 %");
});

test("a stalled poll expires and logout discards the next pending sample", async () => {
  const run = delayedStatus();
  run("setTimeout = (fn, ms) => { globalThis.expire = fn; globalThis.delay = ms; }; clearTimeout = () => {}");
  const stalled = run("refreshDeviceStatus()");
  await Promise.resolve();
  assert.equal(run("delay"), 15000);
  run("expire()");
  assert.equal(run("reads[0].signal.aborted"), true);
  const next = run("refreshDeviceStatus()");
  await Promise.resolve();
  run("reads[0].reset(); userAccess.authenticated = false; invalidateDeviceCapabilities()");
  await stalled;
  assert.equal(run("reads[1].signal.aborted"), true);
  run("reads[1].reply(55)");
  await next;
  await run("refreshDeviceStatus()");
  assert.equal(run("reads.length"), 2);
  assert.equal(run("nodes.settingsStatusCpu.textContent"), undefined);
});

test("device memory status clears previous readings when the API omits memory", async () => {
  const { run } = loadEditor();
  run(`
    globalThis.nodes = new Map();
    for (const id of ["settingsDeviceSection", "settingsStatusRam", "settingsStatusPsram",
        "settingsStatusRamBarFill", "settingsStatusPsramBarFill", "settingsStatusRamBarMin"]) {
      nodes.set(id, {textContent:"", style:{}, classList:{contains:()=>false}});
    }
    document.getElementById = id => nodes.get(id) || null;
    renderCrashBanner = () => {};
    globalThis.statusPayload = {memory:{free_heap_internal:321*1024,
      min_free_heap_internal:210*1024, internal_total:560*1024,
      free_psram:11*1024*1024, psram_total:27*1024*1024}};
    globalThis.fetch = async () => ({ok:true, json:async()=>statusPayload});
  `);
  await run("refreshDeviceStatus()");
  assert.match(run('nodes.get("settingsStatusRam").textContent'), /321 KB/);
  assert.match(run('nodes.get("settingsStatusPsram").textContent'), /11264 KB/);
  assert.equal(run('nodes.get("settingsStatusRamBarMin").hidden'), false);
  run("statusPayload = {}");
  await run("refreshDeviceStatus()");
  for (const id of ["settingsStatusRam", "settingsStatusPsram"]) {
    assert.equal(run(`nodes.get("${id}").textContent`), "-");
  }
  assert.equal(run('nodes.get("settingsStatusRamBarFill").style.width'), "0%");
  assert.equal(run('nodes.get("settingsStatusPsramBarFill").style.width'), "0%");
  assert.equal(run('nodes.get("settingsStatusRamBarMin").hidden'), true);
  assert.equal(run("formatKb(undefined)"), "-");
});
