// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723 -- added in the BETTA-HA-PANEL fork
import test from "node:test";
import assert from "node:assert/strict";
import { loadEditor } from "./load_editor.mjs";

function setup(stored = {}) {
  const { run } = loadEditor();
  run(`
    function node() { return { textContent: '', hidden: true, children: [], innerHTML: '',
      setAttribute() {}, appendChild(child) { this.children.push(child); } }; }
    for (const key of ['haDiagnosticsBanner', 'haDiagnosticsTitle', 'haDiagnosticsHint',
      'haDiagnosticsList', 'haDiagnosticsDismiss']) el[key] = node();
    document.createElement = node;
    globalThis.stored = ${JSON.stringify(stored)};
    storageGet = key => stored[key] ?? null;
    storageSet = (key, value) => { stored[key] = value; };
    globalThis.missing = ['sensor.meter_in', 'sensor.meter_out'];
    apiGet = async () => ({ missing_entities: missing, missing_total: missing.length });
    bindHaDiagnosticsBanner();
  `);
  return run;
}

test("dismissing the missing-entity banner hides it across reloads until the set changes", async () => {
  const run = setup();
  await run("loadHaDiagnostics()");
  assert.equal(run("el.haDiagnosticsBanner.hidden"), false);
  run("el.haDiagnosticsDismiss.onclick()");
  assert.equal(run("el.haDiagnosticsBanner.hidden"), true);
  await run("loadHaDiagnostics()");
  assert.equal(run("el.haDiagnosticsBanner.hidden"), true);

  const reloaded = setup(run("stored"));
  await reloaded("loadHaDiagnostics()");
  assert.equal(reloaded("el.haDiagnosticsBanner.hidden"), true);
  reloaded("missing.push('sensor.other')");
  await reloaded("loadHaDiagnostics()");
  assert.equal(reloaded("el.haDiagnosticsBanner.hidden"), false);
});

test("HA request problems appear only while degraded and preserve missing-entity and auth status", async () => {
  const run = setup();
  run(`
    el.settingsHaInfo = node();
    editor.settings = {ha:{enabled:true, connected:true}};
    globalThis.requests = {degraded:true, last_failure:"timeout"};
    apiGet = async () => ({requests, missing_entities:missing, missing_total:missing.length});
    renderHaSwitch();
  `);
  const status = () => run("el.settingsHaInfo.textContent");
  const connected = status();
  await run("loadHaDiagnostics()");
  assert.match(status(), /Connected.*timed out.*stale/i);
  assert.equal(run("el.haDiagnosticsBanner.hidden"), false);
  run("el.haDiagnosticsDismiss.onclick()");
  for (const reason of ["timeout", "rejected", "send"]) {
    await run(`requests.last_failure = "${reason}"; loadHaDiagnostics()`);
    for (const language of ["en","de","es","fr","pl","zh-cn","zh-tw"]) {
      const catalog = run(`editor.i18nMap = WEB_I18N_BUILTIN["${language}"]`);
      run("renderHaSwitch()");
      const issue = catalog[`ha_diagnostics.${reason}`];
      assert.ok(issue && status().includes(issue), language);
    }
  }
  assert.equal(run("el.haDiagnosticsBanner.hidden"), true);
  run("editor.i18nMap = WEB_I18N_BUILTIN.en; editor.settings.ha.auth = HA_AUTH_REASONS[0]; renderHaSwitch()");
  assert.equal(status(), run('t("ha_auth." + HA_AUTH_REASONS[0] + ".title")'));
  await run("editor.settings.ha.auth = ''; requests.degraded = false; loadHaDiagnostics()");
  assert.equal(status(), connected);
  await run("requests = {degraded:true, last_failure:'untrusted text'}; loadHaDiagnostics()");
  assert.equal(status(), connected);
  await run("requests = undefined; loadHaDiagnostics()");
  assert.equal(status(), connected);
});

test("late HA diagnostics cannot restore a warning after recovery or a switch cycle", async () => {
  const run = setup();
  run(`
    el.settingsHaInfo = node();
    editor.settings = {ha:{enabled:true, connected:true, epoch:1}};
    renderHaSwitch();
    let finish;
    function delayed() {
      apiGet = () => new Promise(resolve => { finish = () => resolve({
        requests:{degraded:true, last_failure:"timeout"}, missing_total:1, missing_entities:["old"]
      }); });
      return loadHaDiagnostics();
    }
  `);
  const connected = run("el.settingsHaInfo.textContent");
  const first = run("delayed()");
  await run("apiGet = async () => ({requests:{degraded:false}}); loadHaDiagnostics()");
  run("finish()");
  await first;
  assert.equal(run("el.settingsHaInfo.textContent"), connected);
  assert.equal(run("el.haDiagnosticsBanner.hidden"), true);
  const second = run("delayed()");
  run(`
    receiveHaStatus({ha_enabled:false, ha_epoch:2}, 1);
    receiveHaStatus({ha_enabled:true, ha_connected:true, ha_epoch:3}, 2);
    finish();
  `);
  await second;
  assert.equal(run("el.settingsHaInfo.textContent"), connected);
  assert.equal(run("el.haDiagnosticsBanner.hidden"), true);
  const last = run("delayed()");
  run("userAccess.authenticated = false; finish()");
  await last;
  assert.equal(run("el.settingsHaInfo.textContent"), connected);
  assert.equal(run("editor.haDiagnostics.names.length"), 0);
});

test("missing entity rows name every affected page and widget, including house rooms", async () => {
  const run = setup();
  run(`
    missing = ['button.printer_pause', 'sensor.meter_in', 'sensor.unmapped'];
    editor.layout = { pages: [
      { id: 'devices', title: 'Geräte', widgets: [
        { id: 'printer', title: 'a1', type: 'bambu_printer', pause_entity_id: missing[0] },
        { id: 'meter', title: '', entity_id: missing[1], sensor_entities: [missing[1]] },
      ] },
      { id: 'house', title: 'Haus', type: 'house_dashboard', house: {
        rooms: [{name:'Küche', room_entities: [missing[1]]}]
      } },
    ] };
  `);
  await run("loadHaDiagnostics()");
  const lines = run("el.haDiagnosticsList.children.map(row => row.children.map(line => line.textContent))");
  assert.deepEqual(JSON.parse(JSON.stringify(lines)), [
    ["button.printer_pause", "Geräte → a1"],
    ["sensor.meter_in", "Geräte → meter", "Haus → Küche"],
    ["sensor.unmapped"],
  ]);
});
