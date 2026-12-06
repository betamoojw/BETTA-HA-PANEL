// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
import { test } from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import { loadEditor } from "./load_editor.mjs";
import { boundEditor } from "./bound_editor.mjs";

function setupBindings() {
  const run = boundEditor();
  run(`
    globalThis.puts = [];
    putSettings = async payload => { puts.push(payload); };
  `);
  return run;
}

test("setup URL suggestion inserts an editable value which reaches saved settings", async () => {
  const run = setupBindings();
  const html = fs.readFileSync(new URL("../../components/webui/www/index.html", import.meta.url), "utf8");
  const suggestion = html.match(/id="provHaUrl"[^>]*placeholder="([^"]+)"/)[1];
  run(`el.provHaUrl.placeholder = ${JSON.stringify(suggestion)}; el.provHaUseUrlBtn.onclick()`);
  assert.equal(run("el.provHaUrl.value"), suggestion);
  assert.equal(run("el.provHaUrl.focused"), true);
  assert.equal(run("puts.length"), 0);
  run("el.provHaUrl.value = el.provHaUrl.value.replace('homeassistant.local', '192.0.2.10'); el.provHaToken.value = 'synthetic-token'");
  await run("el.provHaSaveBtn.onclick()");
  assert.equal(run("puts[0].ha.ws_url"), "ws://192.0.2.10:8123/api/websocket");
  assert.equal(run("puts[0].ha.enabled"), true);
  assert.equal(run("puts[0].reboot"), true);
});

test("skipping HA saves only the device choice, opens the editor, and survives a fresh bootstrap", async () => {
  const run = setupBindings();
  run(`
    globalThis.started = 0;
    startEditor = async () => { started++; editor.provisioningStage = null; };
    editor.settings = { wifi: { configured: true }, ha: { configured: false } };
    editor.provisioningStage = provisioningStageForSettings(editor.settings);
    el.provHaUrl.value = 'ws://unsaved.example/api/websocket';
    el.provHaToken.value = 'unsaved-token';
    putSettings = payload => {
      puts.push(payload);
      return new Promise(resolve => { globalThis.finishSkip = resolve; });
    };
  `);
  const skip = run("el.provHaSkipBtn.onclick()");
  await run("el.provHaSaveBtn.onclick()");
  assert.deepEqual(JSON.parse(run("JSON.stringify(puts)")), [{ skip_ha_setup: true }]);
  assert.equal(run("started"), 0);
  run("finishSkip({ok:true,rebooting:false})");
  await skip;
  assert.equal(run("editor.settings.ha.enabled"), false);
  assert.equal(run("started"), 1);
  assert.equal(run("el.provHaToken.value"), "");
  assert.equal(run("el.provHaToken.type"), "password");
  assert.equal(run("provisioningStageForSettings(JSON.parse(JSON.stringify(editor.settings)))"), null);
});

test("failed setup skip keeps the form visible and permits retry", async () => {
  const run = setupBindings();
  run(`
    editor.settings = { wifi: { configured: true }, ha: { configured: false } };
    editor.provisioningStage = 'ha';
    el.provHaToken.value = 'still-typed';
    putSettings = async () => { throw new Error('Panel unavailable'); };
  `);
  await run("el.provHaSkipBtn.onclick()");
  assert.equal(run("editor.provisioningStage"), "ha");
  assert.equal(run("editor.settings.ha.setup_complete"), undefined);
  assert.equal(run("el.provHaToken.value"), "still-typed");
  assert.equal(run("el.provHaSaveBtn.disabled || el.provHaSkipBtn.disabled"), false);
});

test("crash time survives periodic status rendering and banner dismissal without duplication", async () => {
  const { run } = loadEditor({ now: Date.UTC(2026, 9, 15, 12) });
  run(`globalThis.nodes = Object.fromEntries(['crashBanner', 'crashBannerTitle', 'crashBannerHint', 'coredumpRow', 'coredumpText'].map(id => [id, { textContent: '', hidden: false }]));
    document.getElementById = id => nodes[id] || null;
    globalThis.dismissed = null;
    storageGet = () => dismissed;
    apiGet = async () => ({ entries: [{ seq: 1, reason: 'panic', previous_wall_epoch: Math.floor(Date.now()/1000)-300 }] });
    globalThis.dump = { present: true, task: 'taskLVGL', pc: '0x1234', mcause: 2, mcause_name: 'Illegal instruction' };
    renderCrashBanner(dump);`);
  await run("loadCrashTime()");
  assert.equal(run("editor.crashTimeEpoch"), 1792065300);
  const initial = run("nodes.coredumpText.textContent");
  assert.ok(initial.includes(run("formatCrashTime(editor.crashTimeEpoch)")));
  run("dismissed = crashDumpId(dump); renderCrashBanner(dump); renderCrashBanner(dump)");
  assert.equal(run("nodes.crashBanner.hidden"), true);
  assert.equal(run("nodes.coredumpText.textContent"), initial);
  run("renderCrashBanner({ ...dump, pc: '0x5678' })");
  assert.equal(run("editor.crashTimeEpoch"), 0);
  assert.equal(run("nodes.coredumpText.textContent.includes('ago')"), false);
  run("renderCrashBanner({ present: false })");
  assert.equal(run("nodes.coredumpRow.hidden"), true);
});

test("late crash-time response cannot attach to a different dump", async () => {
  const { run } = loadEditor();
  run(`document.getElementById = () => null;
    apiGet = () => new Promise(resolve => { globalThis.resolveTime = resolve; });
    renderCrashBanner({ present: true, task: 'A', pc: '1' });
    globalThis.pendingTime = loadCrashTime();
    renderCrashBanner({ present: true, task: 'B', pc: '2' });
    resolveTime({ entries: [{ seq: 1, reason: 'panic', previous_wall_epoch: 123456 }] });`);
  await run("pendingTime");
  assert.equal(run("editor.crashTimeEpoch"), 0);
});

test("editor menu persists per tab across bootstrap and safely falls back for invalid storage", () => {
  const store = new Map();
  const sessionStorage = {getItem: key => store.get(key) || null, setItem: (key, value) => store.set(key, value)};
  function reload() {
    const run = boundEditor();
    run("window").sessionStorage = sessionStorage;
    run(`el.remoteTabBtn = {textContent: 'Live Display'};
      el.actionsPanel.children = []; el.settingsNavButtons = []; el.settingsContentSections = [];
      renderCanvas = () => {}; renderHaDiagnosticsBanner = () => {}; setActivePane();`);
    return run;
  }
  let run = reload();
  run("setActivePane('settings'); setActiveSettingsSection('settingsHardwareSection')");
  run = reload();
  assert.equal(run("editor.activePane"), "settings");
  assert.equal(run("editor.activeSettingsSection"), "settingsHardwareSection");
  run("setActivePane('remote')");
  run = reload();
  assert.equal(run("editor.activePane"), "layout");
  assert.equal(run("editor.activeSettingsSection"), "settingsHardwareSection");
  store.set('betta-editor-location', '{');
  run = reload();
  assert.equal(run("editor.activePane"), "layout");
  assert.equal(run("editor.activeSettingsSection"), "settingsDeviceSection");
  sessionStorage.getItem = () => { throw new Error('storage blocked'); };
  run = reload();
  assert.equal(run("editor.activePane"), "layout");
});

test("time zone changes use the live settings path without saving the time server", async () => {
  const run = setupBindings();
  run(`globalThis.setTimeout = callback => { callback(); return 0; };
    el.settingsTimezone.value = 'CET-1CEST,M3.5.0/2,M10.5.0/3';
    el.settingsNtpServer.value = 'pool.ntp.org';
    realHardwareBinder();
    el.settingsTimezone.dispatchEvent(new Event('change'));`);
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(run("puts[0].time.timezone"), 'CET-1CEST,M3.5.0/2,M10.5.0/3');
  assert.equal(run("puts[0].reboot"), false);
  assert.equal(run("puts[0].time.ntp_server"), undefined);
});

test("an older full settings response cannot restore a superseded timezone", async () => {
  const run = setupBindings();
  run(`
    apiGet = () => new Promise(resolve => { globalThis.finishSettingsRead = resolve; });
    loadI18nLanguage = async () => {};
    renderSettings = () => renderTimezoneSettings(editor.settings.time);
    renderRestoreNotice = resetSettingsDirty = () => {};
  `);
  const loading = run("loadSettings(true)");
  run(`
    receiveTimezoneClock({active_timezone: 'Asia/Tokyo', date_pattern: 'Y/M/D'}, ++timezonePicker.requestId);
    finishSettingsRead({time: {timezone: 'Europe/Berlin', active_timezone: 'Europe/Berlin', date_pattern: 'D.M.Y', ntp_server: 'pool.ntp.org'}});
  `);
  assert.ok(await loading, run("editor.settingsLoadError"));
  assert.equal(run("editor.settings.time.timezone"), "Asia/Tokyo");
  assert.equal(run("editor.settings.time.date_pattern"), "Y/M/D");
  assert.equal(run("el.settingsTimezone.value"), "Asia/Tokyo");
  assert.equal(run("editor.settings.time.ntp_server"), "pool.ntp.org");
});

test("other settings saves leave the last timezone chosen at the device alone", async () => {
  const run = setupBindings();
  run(`
    globalThis.setTimeout = callback => { callback(); return 0; };
    el.settingsTimezone.value = 'America/New_York';
    el.settingsNtpServer.value = 'pool.ntp.org';
    el.settingsWifiCountryCode.value = 'US';
    pushUiLive();
  `);
  await run("saveSettings()");
  assert.equal(run("puts.length"), 2);
  assert.equal(run("puts[0].time"), undefined);
  assert.equal(run("puts[1].time.timezone"), undefined);
  assert.equal(run("puts[1].time.ntp_server"), "pool.ntp.org");
});

test("custom translation upload uses the adjacent language code and JSON file", async () => {
  const run = setupBindings();
  run(`el.uploadLanguageCode.value = 'nl';
    el.uploadLanguageFile.files = [{ text: async () => JSON.stringify({ 'tabs.settings': 'Instellingen' }) }];
    fetch = async (url, options) => { globalThis.translationRequest = { url, options }; return { ok: true }; };`);
  await run("uploadLanguageJson()");
  assert.equal(run("translationRequest.url"), '/api/i18n/custom?lang=nl');
  assert.equal(run("translationRequest.options.method"), 'PUT');
  assert.deepEqual(JSON.parse(run("translationRequest.options.body")), { 'tabs.settings': 'Instellingen' });
});

test("named timezone selection dispatches live save and survives reload", async () => {
  const run = setupBindings();
  run(`globalThis.setTimeout = callback => { callback(); return 0; };
    closeTimezoneOptions = () => {};
    document.getElementById = id => id === 'settingsTimezoneHint' ? ({textContent: ''}) : null;
    realHardwareBinder();
    selectTimezone('Asia/Shanghai');`);
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(run("puts[0].time.timezone"), 'Asia/Shanghai');
  assert.equal(run("puts[0].reboot"), false);
  run(`editor.settings = {time: {timezone: puts[0].time.timezone}};
    el.settingsTimezone.value = '';
    renderTimezoneSettings(editor.settings.time);`);
  assert.equal(run("el.settingsTimezone.value"), 'Asia/Shanghai');
});
