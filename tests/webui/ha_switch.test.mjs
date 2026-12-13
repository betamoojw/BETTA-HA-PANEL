// SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
import {test} from "node:test";
import assert from "node:assert/strict";
import fs from "node:fs";
import {boundEditor} from "./bound_editor.mjs";

const json = o => JSON.parse(JSON.stringify(o));
const settle = () => new Promise(resolve => setImmediate(resolve));
const fixture = () => ({
  ha: {enabled: true, epoch: 1, configured: true, ws_url: "wss://panel.test/", rest_enabled: true,
    access_token_set: true, connected: true},
  mqtt: {enabled: true, broker_host: "broker.test"},
  wifi: {configured: true},
});

async function browser(server = fixture()) {
  const run = boundEditor(), requests = [];
  const api = {wait: null, fail: false, items: [], knx: false};
  const reply = value => ({ok: true, json: async () => json(value)});
  const status = () => ({ha_enabled: server.ha.enabled, ha_epoch: server.ha.epoch, ha_connected: server.ha.connected});
  run("globalThis").fetch = async (path, options) => {
    const payload = options?.body ? JSON.parse(options.body) : undefined;
    requests.push({path, payload});
    if (api.wait) {
      const result = await api.wait(path, payload);
      if (result) return reply(result);
    }
    if (path === "/api/settings") {
      if (!payload) return reply(server);
      if (api.fail) return {ok:false, text:async () => "Save failed"};
      if (payload.ha?.enabled !== undefined) {
        server.ha.enabled = payload.ha.enabled;
        ++server.ha.epoch;
        server.ha.connected = false;
      }
      return reply({...status(), ok:true, rebooting:false});
    }
    if (path === "/api/state") return reply({...status(), items:api.items});
    if (path === "/api/settings?time_only=1") return reply(status());
    if (path === "/api/knx") return reply({enabled:api.knx});
    if (path.startsWith("/api/ha/light_entities")) return reply({status:"ready", items:[]});
    if (path === "/api/entities") return reply({items:[]});
    throw new Error(path);
  };
  run(`
    window.clearTimeout = clearTimeout;
    loadI18nLanguage = async () => {};
    renderRestoreNotice = receiveTimezoneClock = renderEntityOptions = renderCanvas = () => {};
    renderSettings = () => {
      renderHaSwitch();
      el.settingsHaUrl.value = editor.settings.ha.ws_url;
      el.settingsHaRestEnabled.checked = editor.settings.ha.rest_enabled;
      el.settingsHaToken.value = "";
      el.settingsMqttEnabled.checked = editor.settings.mqtt.enabled;
      el.settingsMqttHost.value = editor.settings.mqtt.broker_host;
      el.settingsWifiCountryCode.value = "US";
    };
    const sensor = {id:"w", type:"sensor", entity_id:"sensor.example", rect:{w:200,h:200}};
    editor.layout = {pages:[{id:"p", widgets:[sensor]}]};
    editor.selectedPageId = "p";
    editor.selectedWidgetId = sensor.id;
    el.addTileOverlay.classList = {
      hidden:true, contains(){return this.hidden;}, remove(){this.hidden = false;}, add(){this.hidden = true;}
    };
    const toggle = enabled => {el.settingsHaEnabled.checked = enabled; return el.settingsHaEnabled.onchange();};
  `);
  assert.ok(await run("loadSettings(true)"));
  run("editor.editorStarted = true");
  return {run, api, requests, server};
}

test("connection summaries show one current state without repeating credential fields", async () => {
  const {run} = await browser();
  assert.equal(run("el.settingsHaInfo.textContent"), run('t("settings.info.connected")'));
  assert.equal(run('serviceStatus({enabled:true,configured:false}, "mqtt")'), run('t("settings.mqtt.setup_needed")'));
  assert.equal(run('serviceStatus({enabled:true,configured:true,connected:false}, "mqtt")'), run('t("network.state_disconnected")'));
  assert.equal(run('serviceStatus({enabled:true,auth:HA_AUTH_REASONS[0]}, "ha")'), run('t("ha_auth." + HA_AUTH_REASONS[0] + ".title")'));
  await run("toggle(false)");
  await run("toggle(true)");
  assert.equal(run("el.settingsHaConnection.open"), true);
});

test("MQTT toggles keep connection drafts until Save without sending a request", async () => {
  const {run, requests} = await browser();
  const before = requests.length;
  run(`el.settingsMqttPassword.value = "draft";
       el.settingsMqttEnabled.checked = false;
       el.settingsMqttEnabled.dispatchEvent(new Event("change"));`);
  assert.equal(run("el.settingsMqttConnection.open"), false);
  assert.equal(run("el.settingsMqttInfo.textContent"), run('t("layout.status.unsaved_badge")'));
  run('el.settingsMqttEnabled.checked = true; el.settingsMqttEnabled.dispatchEvent(new Event("change"))');
  assert.equal(run("el.settingsMqttConnection.open"), true);
  assert.equal(run("el.settingsMqttHost.value"), "broker.test");
  assert.equal(run("el.settingsMqttPassword.value"), "draft");
  assert.equal(requests.length, before);
});

test("the localized checkbox precedes credentials, saves just the choice and survives reload", async () => {
  const html = fs.readFileSync(new URL("../../components/webui/www/index.html", import.meta.url), "utf8");
  assert.match(html, /id="settingsHaHeading"[^]*?<label class="row"><input type="checkbox" id="settingsHaEnabled"[^]*?id="settingsHaUrl"/);
  const {run, server, requests} = await browser();
  for (const language of ["en","de","es","fr","pl","zh-cn","zh-tw"]) {
    for (const key of ["settings.ha.enable","settings.ha.disabled"]) {
      assert.ok(run("WEB_I18N_BUILTIN")[language][key].includes("Home Assistant"));
    }
  }
  run(`el.settingsHaUrl.value = "ws://draft.test";
       el.settingsHaToken.value = "draft"; el.settingsMqttHost.value = "draft.test"; updateSettingsDirty();`);
  const before = run("settingsFormSnapshot()");
  await run("toggle(false)");
  assert.deepEqual(requests.at(-1).payload, {ha:{enabled:false},reboot:"auto"});
  assert.equal(run("editor.settingsDirty"), true);
  assert.equal(run("settingsFormSnapshot()"), before);
  assert.equal(run("haEnabled()"), false);
  assert.equal(run("el.settingsHaInfo.textContent"), run('t("settings.connection.off")'));
  assert.equal(run("el.settingsHaConnection.open"), false);
  assert.equal(server.ha.access_token_set, true);
  assert.equal(server.ha.ws_url, fixture().ha.ws_url);
  assert.equal(server.ha.rest_enabled, true);
  const reload = await browser(server);
  assert.equal(reload.run("el.settingsHaEnabled.checked"), false);
  assert.equal(reload.run("el.settingsMqttEnabled.checked"), true);
  await reload.run("saveSettings()");
  assert.equal(reload.requests.at(-1).payload.mqtt.enabled, true);
  assert.equal("enabled" in reload.requests.at(-1).payload.ha, false);
  assert.equal(server.ha.enabled, false);
});

test("writes are serialized and coalesced; stale settings and save failures cannot erase drafts", async () => {
  const {run, api, requests} = await browser();
  let finishRead, finishPut;
  api.wait = (path,payload) => path !== "/api/settings" ? null : !payload
    ? new Promise(resolve => {finishRead = () => resolve(fixture());})
    : !payload.ha.enabled ? new Promise(resolve => {finishPut = resolve;}) : null;
  const old = run("loadSettings(true)");
  run('el.settingsHaToken.value = "new draft"');
  const first = run("toggle(false)");
  await run("toggle(true); toggle(false); toggle(true)");
  finishPut();
  await first;
  finishRead();
  await old;
  assert.deepEqual(requests.filter(r => r.payload).map(r => r.payload.ha.enabled), [false,true]);
  assert.equal(run("el.settingsHaEnabled.checked && haEnabled()"), true);
  assert.equal(run("el.settingsHaToken.value"), "new draft");
  api.wait = null; api.fail = true;
  await run("toggle(false)");
  assert.equal(run("el.settingsHaEnabled.checked && haEnabled()"), true);
  assert.match(run("el.status.textContent"), /save failed/i);
  assert.equal(run("el.settingsHaToken.value"), "new draft");
  run('userAccess.role = "installer"; renderHaSwitch()');
  assert.equal(run("el.settingsHaEnabled.disabled"), true);
  const writes = requests.filter(r=>r.payload).length;
  await run("toggle(false)");
  assert.equal(requests.filter(r=>r.payload).length,writes);
});

test("two windows retire stale readings and searches, even when off/on both happen between polls", async () => {
  const a = await browser(), b = await browser(a.server);
  const {run, api, requests} = b;
  run(`editor.states.set(sensor.entity_id, "87");
       editor.lightPicker.itemsByDomain.sensor = ["stale"]; el.settingsHaToken.value = "draft";
       knxPreview.set("keep",{state:"on"});`);
  let finishSearch;
  api.wait = path => path.includes("light_entities") && new Promise(resolve => {finishSearch = resolve;});
  const old = run('getEntityDiscovery(new URLSearchParams({search:"thermo"}), {})');
  await settle();
  await a.run("toggle(false)");
  await run("refreshEditorStates()");
  assert.equal(run("el.settingsHaEnabled.checked"), false);
  assert.equal(run("editor.states.size"), 0);
  assert.equal(run("editor.lightPicker.itemsByDomain.sensor"), undefined);
  assert.match(run("tilePreviewMarkup(sensor)"), /Unavailable/);
  assert.equal(run("knxPreview.get('keep').state"), "on");
  requests.length = 0;
  await run("Promise.all([loadEntities(),refreshStates(),loadEnergyPreview(),refreshEditorStates()])");
  assert.deepEqual(requests.map(r=>r.path), ["/api/settings?time_only=1"]);
  await a.run("toggle(true)");
  await run("refreshEditorStates()");
  assert.equal(run("el.settingsHaEnabled.checked"), true);
  assert.match(run("tilePreviewMarkup(sensor)"), /Unavailable/);
  finishSearch({status:"ready",items:[{id:"sensor.stale"}]});
  await assert.rejects(old);
  b.server.ha.connected = true;
  api.items = [{entity_id:"sensor.example",state:"0"}];
  await run("refreshEditorStates()");
  assert.equal(run("editor.states.get(sensor.entity_id)"), "0");
  assert.equal(run("haPreviewUnavailable(sensor)"), false);
  await a.run("toggle(false)"); await a.run("toggle(true)");
  api.items = [];
  await run("refreshEditorStates()");
  assert.equal(run("editor.states.size"), 0);
  assert.equal(run("el.settingsHaToken.value"), "draft");
  assert.equal(run("sensor.entity_id"), "sensor.example");
});

test("a click during either status poll wins over the late reply and stale value", async () => {
  const {run, api, requests} = await browser();
  for (const [path, enabled] of [["/api/state", false], ["/api/settings?time_only=1", true]]) {
    const epoch = run("editor.settings.ha.epoch");
    let finish;
    api.wait = url => url === path ? new Promise(resolve => {finish = resolve;}) : null;
    const poll = run("refreshEditorStates()");
    assert.ok(finish);
    assert.equal(run("el.settingsHaEnabled.disabled"), false);
    await run(`toggle(${enabled})`);
    finish({ha_enabled:!enabled, ha_epoch:epoch, items:[{entity_id:"sensor.example",state:"87"}]});
    await poll;
    assert.equal(run("el.settingsHaEnabled.checked"), enabled);
    assert.equal(run("haEnabled()"), enabled);
    assert.equal(run("editor.settings.ha.epoch"), epoch + 1);
    assert.equal(run("editor.states.size"), 0);
    assert.match(run("tilePreviewMarkup(sensor)"), /Unavailable/);
  }
  assert.deepEqual(requests.filter(r => r.payload).map(r => r.payload.ha.enabled), [false,true]);
});

test("a lifecycle change between state pages drops the whole mixed batch until fresh data arrives", async () => {
  const {run, api, server} = await browser();
  run('editor.states.set(sensor.entity_id, "87")');
  api.wait = path => {
    if (path === "/api/state") return {ha_enabled:true, ha_epoch:1, total:2,
      items:[{entity_id:"sensor.example", state:"88"}]};
    if (path === "/api/state?offset=1") return {ha_enabled:true, ha_epoch:3, total:2,
      items:[{entity_id:"sensor.other", state:"89"}]};
  };
  await run("refreshEditorStates()");
  assert.equal(run("editor.settings.ha.epoch"), 3);
  assert.equal(run("editor.states.size"), 0);
  assert.match(run("tilePreviewMarkup(sensor)"), /Unavailable/);
  api.wait = null;
  server.ha.epoch = 3;
  api.items = [{entity_id:"sensor.example", state:"0"}];
  await run("refreshEditorStates()");
  assert.equal(run("editor.states.get(sensor.entity_id)"), "0");
  assert.equal(run("haPreviewUnavailable(sensor)"), false);
});

test("the open add dialog follows HA availability without changing existing bindings or KNX drafts", async () => {
  const {run, api, requests} = await browser();
  run(`for (const id of ["addTileSource","addTileHaOption","addTileLocalOption"]) el[id] = {};
       startKnxWidgetPicker = () => {knxPickerTarget = {roles:{value_feedback:"temperature"}}; showWidgetSource("knx");};
       openAddTileDialog();`);
  await settle();
  assert.equal(run("el.addTileSource.value"),"ha");
  requests.length = 0;
  await run("toggle(false)"); await settle();
  assert.equal(run("el.addTileSource.value"),"local");
  assert.equal(run("el.addTileHaOption.disabled && el.addTileSearch.disabled"),true);
  assert.match(run("el.addTileHaStatus.textContent"), /Settings/);
  assert.equal(run("el.addTileHaSettings.hidden"),false);
  api.knx = true;
  run("openAddTileDialog()"); await settle();
  assert.equal(run("el.addTileSource.value"),"knx");
  assert.equal(run('haWidgetDisabled({binding:{source:"knx"},entity_id:"sensor.example"})'),false);
  assert.equal(requests.some(r=>r.path.startsWith("/api/ha/")),false);
  await run("toggle(true)");
  assert.equal(run("knxPickerTarget.roles.value_feedback"),"temperature");
  assert.equal(run("el.addTileSource.value"),"knx");
  assert.equal(run("el.addTileHaOption.disabled"),false);
  assert.equal(run("sensor.binding"),undefined);
});

test("backup omits a legacy choice, retains explicit false, and rejects invalid types before any write", async () => {
  const {run,requests} = await browser();
  assert.equal(run('"enabled" in settingsForBackup({ha:{}}).ha'),false);
  assert.deepEqual(json(run("settingsForBackup({ha:{enabled:false,access_token:'hidden'}}).ha")),
    {ws_url:"",rest_enabled:false,enabled:false});
  requests.length=0;
  for (const invalid of [null,"false",1,[],{}]) {
    const backup = {format:"betta-panel-backup",layout:{},settings:{ha:{enabled:invalid}}};
    run("el").settingsBackupFile = {files:[{text:async ()=>JSON.stringify(backup)}]};
    run("el").settingsBackupMsg = {};
    await run("restoreBackup()");
    assert.equal(run("el.settingsBackupMsg.textContent"), run('t("settings.backup.invalid")'));
  }
  assert.deepEqual(requests,[]);
});
