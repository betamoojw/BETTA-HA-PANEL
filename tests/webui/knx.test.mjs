// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
import {test} from "node:test";
import assert from "node:assert/strict";
import {spawnSync} from "node:child_process";
import fs from "node:fs";
import vm from "node:vm";
import {loadEditor} from "./load_editor.mjs";
const source = fs.readFileSync(new URL("../../components/webui/www/js/knx.js",import.meta.url),"utf8");
const shippedRegistry = fs.readFileSync(new URL("../knx/knxConfig.json", import.meta.url), "utf8");
const config = {media_type:"knx_ip",media_parameters:{multicast_address:"224.0.23.12",udp_port:3671,transport_mode:"routing",interface_identifier:"KNX-IP-Interface",nat:false},
  physical_address:"15.15.199",comObjects:[{id:"sensor",name:"温度",description:"Living room",group_address:"1/0/1",datapoint_type:"DPT-9.001",readable:true,writable:false},
  {id:"lamp",name:"Lamp",group_address:"1/0/2",datapoint_type:"DPT-1.001",readable:true,writable:true}]};
function setup(initial={}, override={}) {
  const model={configuration:structuredClone(config),enabled:false,...initial}, nodes=new Map(), requests=[], downloads=[];
  let poll;
  const node=id=>{
    if (!nodes.has(id)) nodes.set(id,{id,value:"",checked:false,listeners:{},children:[],classList:{contains:()=>false},
      addEventListener(k,cb){this.listeners[k]=cb;},replaceChildren(){this.children=[];},appendChild(o){this.children.push(o);},
      click(){if(this.download) downloads.push(this.download);}});
    return nodes.get(id);
  };
  const fetch=async(url,options)=>{
    requests.push({url,...options});
    const body=options.body?JSON.parse(options.body):null;
    if(url==="/api/knx/config" && options.method==="PUT") {
      if (body.physical_address === "bad") return {ok:false,text:async()=>"Invalid physical address"};
      model.configuration=body;
    }
    if(url==="/api/knx" && options.method==="PUT") model.enabled=body.enabled;
    if(url==="/api/layout" && options.method==="PUT") model.layout=body;
    if(url.startsWith("/api/knx/objects?")) {
      const offset=Number(new URLSearchParams(url.split("?")[1]).get("offset"));
      const objects=model.configuration.comObjects.slice(offset,offset+20).map(o=>({...o,valid:false,...model.feedback?.[o.id]}));
      return {ok:true,json:async()=>structuredClone({objects})};
    }
    const data=url==="/api/knx/config"?model.configuration:url==="/api/knx"?{
      enabled:model.enabled,state:model.enabled?"running":"disabled",object_count:model.configuration.comObjects?.length || 0
    }:{queued:true};
    return {ok:true,json:async()=>structuredClone(data),text:async()=>typeof data==="string"?data:JSON.stringify(data)};
  };
  const ctx=vm.createContext({document:{getElementById:node,createElement:tag=>({tag,click(){downloads.push(this.download);}}),hidden:false},
    window:{confirm:()=>true}, editor:{activePane:"settings",editorStarted:true}, userAccess:{authenticated:true},
    userCanEdit:()=>true,userIsAdmin:()=>true,knxAccessChanged:()=>{},TextEncoder,AbortController,Blob,URL:{createObjectURL:()=>"/download",revokeObjectURL(){}},
    setTimeout,clearTimeout,setInterval:cb=>poll=cb,t:k=>k,fetch,...override});
  vm.runInContext(source,ctx);
  return {node,model,requests,downloads,run:code=>vm.runInContext(code,ctx),poll:()=>poll(),fire:async(id,type)=>node(id).listeners[type]({target:node(id)})};
}
test("object actions follow permissions and selection never carries a previous value", async () => {
  const s = setup({enabled:true});
  await s.poll();
  assert.equal(s.node("knxWriteField").hidden, true);
  assert.equal(s.node("knxWrite").hidden, true);
  assert.equal(s.node("knxRead").disabled, false);
  assert.equal(s.node("knxObjectInfo").textContent, "Living room · DPT-9.001");
  await s.fire("knxRefresh", "click");
  assert.match(s.node("knxCache").textContent, /sensor/);
  s.node("knxObject").value = "1";
  await s.fire("knxObject", "change");
  assert.equal(s.node("knxCache").textContent, "");
  assert.equal(s.node("knxWriteField").hidden, false);
  assert.equal(s.node("knxWrite").disabled, false);
  s.node("knxValue").value = "1";
  s.node("knxObject").value = "0";
  await s.fire("knxObject", "change");
  assert.equal(s.node("knxValue").value, "");
  assert.equal(s.node("knxWrite").disabled, true);
  assert.ok(s.requests.every(req => req.method === "GET"));
});

test("load, edit, save, disable/re-enable and reload preserve the whole configuration",async()=>{
  const s=setup(); await s.poll();
  assert.equal(s.node("knxEnabled").checked,false);
  s.node("knxConfig").value=JSON.stringify({...config,physical_address:"1.1.9"});
  await s.fire("knxConfig","input");
  await s.poll(); assert.equal(JSON.parse(s.node("knxConfig").value).physical_address,"1.1.9");
  await s.fire("knxSave","click"); assert.equal(s.model.configuration.physical_address,"1.1.9");
  for(const enabled of [true,false,true]) {
    s.node("knxEnabled").checked=enabled;await s.fire("knxEnabled","change");
    assert.equal(s.model.enabled,enabled);assert.equal(s.node("knxOperations").hidden,!enabled);
  }
  const reload=setup(s.model);await reload.poll();
  assert.equal(reload.node("knxEnabled").checked,true);
  assert.deepEqual(JSON.parse(reload.node("knxConfig").value),s.model.configuration);
});
test("KNX switch follows the saved flag through network loss and a rejected change", async () => {
  let state = "waiting_for_network", reject = true;
  const writes = [];
  const s = setup({}, {fetch: async (url, {method, body}) => {
    if (url === "/api/knx/config") return {ok: true, text: async () => JSON.stringify(config)};
    assert.equal(url, "/api/knx");
    if (method === "PUT") {
      writes.push(JSON.parse(body));
      if (reject) return {ok: false, text: async () => "Save failed"};
      state = "disabled";
    }
    return {ok: true, json: async () => ({state, enabled: state !== "disabled", object_count: 2})};
  }});
  const toggle = s.node("knxEnabled");
  await s.poll();
  assert.equal(toggle.checked, true);
  assert.equal(s.node("knxRead").disabled, true);
  toggle.checked = false;
  await s.fire("knxEnabled", "change");
  assert.match(s.node("knxMessage").textContent, /Save failed/);
  assert.equal(toggle.checked, true);
  state = "running";
  await s.poll();
  assert.equal(toggle.checked, true);
  assert.equal(s.node("knxRead").disabled, false);
  reject = false;
  s.node("knxConfig").value = "draft";
  await s.fire("knxConfig", "input");
  toggle.checked = false;
  await s.fire("knxEnabled", "change");
  assert.equal(toggle.checked, false);
  assert.equal(s.node("knxOperations").hidden, true);
  assert.equal(s.node("knxConfig").value, "draft");
  assert.equal(s.node("knxMessage").textContent, "knx.unsaved");
  assert.deepEqual(writes, [{enabled: false}, {enabled: false}]);
});
test("object selection cannot unlock the KNX switch before the first valid status", async () => {
  let release;
  const s = setup({}, {fetch: async url => {
    if (url === "/api/knx/config") return {ok: true, text: async () => JSON.stringify(config)};
    return new Promise(resolve => { release = resolve; });
  }});
  const toggle = s.node("knxEnabled");
  const first = s.poll();
  await new Promise(resolve => setImmediate(resolve));
  release({ok: false, text: async () => "Unavailable"});
  await first;
  assert.equal(toggle.disabled, true);
  assert.equal(s.node("knxConfig").disabled, false);
  for (const [index, enabled] of [true, false].entries()) {
    const poll = s.poll();
    await s.fire("knxObject", "change");
    assert.equal(toggle.disabled, index === 0);
    assert.equal(s.node("knxRead").disabled, true);
    release({ok: true, json: async () => ({enabled, state: enabled ? "running" : "disabled", object_count: 2})});
    await poll;
    assert.equal(toggle.disabled, false);
    assert.equal(toggle.checked, enabled);
    assert.equal(s.node("knxMessage").textContent, "");
  }
});
function controlledSwitch() {
  const pending = [];
  const s = setup({}, {fetch: (url, {method, body}) => {
    if (url === "/api/knx/config" && method === "GET") return {ok: true, text: () => JSON.stringify(config)};
    assert.equal(url, "/api/knx");
    return new Promise(resolve => pending.push({
      method, body: body && JSON.parse(body),
      reply: enabled => resolve({ok: true, json: () => ({
        enabled, state: enabled ? "running" : "disabled", object_count: 2
      })}),
      fail: () => resolve({ok: false, text: () => "Unavailable"})
    }));
  }});
  const toggle = s.node("knxEnabled");
  function click() {
    assert.equal(toggle.disabled, false);
    toggle.checked = !toggle.checked;
    return s.fire("knxEnabled", "change");
  }
  const tick = () => new Promise(resolve => setImmediate(resolve));
  return {...s, pending, toggle, click, tick, async load() {
    const reading = s.poll();
    await tick();
    pending.shift().reply(true);
    await reading;
  }};
}
test("a disable click during polling wins over an old status or error", async () => {
  for (const order of ["before", "after", "error"]) {
    const s = controlledSwitch();
    await s.load();
    s.node("knxConfig").value = "draft";
    await s.fire("knxConfig", "input");
    const poll = s.poll();
    const stale = s.pending.shift();
    assert.equal(stale.method, "GET");
    const saving = s.click();
    const put = s.pending.shift();
    assert.equal(put.method, "PUT");
    assert.deepEqual(put.body, {enabled:false});
    if (order === "before") {
      stale.reply(true);
      await poll;
      assert.equal(s.toggle.checked, false);
      assert.equal(s.node("knxRead").disabled, true);
    }
    put.reply(false);
    await saving;
    if (order === "after") stale.reply(true);
    if (order === "error") stale.fail();
    await poll;
    assert.equal(s.toggle.checked, false);
    assert.equal(s.node("knxOperations").hidden, true);
    assert.match(s.node("knxStatus").textContent, /disabled/);
    assert.equal(s.node("knxMessage").textContent, "knx.unsaved");
    assert.equal(s.node("knxConfig").value, "draft");
    assert.equal(s.pending.length, 0);
  }
});
test("rapid switch changes serialize writes and keep the latest choice, even after rejection", async () => {
  for (const failFirst of [false, true]) {
    const s = controlledSwitch();
    await s.load();
    const saving = s.click(); // off, then on/off/on before the first response
    s.click(); s.click(); s.click();
    await s.poll();
    await s.fire("knxObject", "change");
    assert.equal(s.node("knxRead").disabled, true);
    assert.equal(s.pending.length, 1);
    const first = s.pending.shift();
    assert.deepEqual(first.body, {enabled:false});
    if (failFirst) first.fail(); else first.reply(false);
    await s.tick();
    assert.equal(s.toggle.checked, true);
    assert.equal(s.pending.length, 1);
    const last = s.pending.shift();
    assert.deepEqual(last.body, {enabled:true});
    last.reply(true);
    await saving;
    assert.equal(s.toggle.checked, true);
    assert.equal(s.node("knxOperations").hidden, false);
    assert.equal(s.node("knxMessage").textContent, "");
    assert.equal(s.node("knxRead").disabled, false);
    assert.equal(s.pending.length, 0);
  }
});
test("a rejected final choice restores the last confirmed switch state and allows a retry", async () => {
  const s = controlledSwitch();
  await s.load();
  const saving = s.click();
  s.click();
  s.pending.shift().reply(false);
  await s.tick();
  s.pending.shift().fail();
  await saving;
  assert.equal(s.toggle.checked, false);
  assert.equal(s.node("knxOperations").hidden, true);
  assert.match(s.node("knxMessage").textContent, /Unavailable/);
  const retry = s.click();
  s.pending.shift().reply(true);
  await retry;
  assert.equal(s.toggle.checked, true);
  assert.equal(s.node("knxMessage").textContent, "");
});
test("the example is a draft until save, exports as knxConfig.json and reloads intact", async () => {
  const s = setup();
  await s.poll();
  s.node("knxFile").files = [{size: Buffer.byteLength(shippedRegistry), text: async () => shippedRegistry}];
  await s.fire("knxFile", "change");
  assert.deepEqual(s.model.configuration, config);
  await s.fire("knxExport", "click");
  assert.deepEqual(s.downloads, ["knxConfig.json"]);
  await s.fire("knxSave", "click");
  await s.fire("knxReload", "click");
  const reloaded = JSON.parse(s.node("knxConfig").value);
  assert.deepEqual(reloaded, JSON.parse(shippedRegistry));
  const types = new Map(reloaded.comObjects.map(o => [o.id, o.datapoint_type]));
  assert.ok(types.size >= 302);
  assert.equal(types.get("dpt_7_010"), "DPT-7.010");
  assert.equal(types.get("dpt_20_1000"), "DPT-20.1000");
});
test("initial reads stay opt-in through registry editing, export and panel backup restore", async () => {
  let blob;
  const url = {createObjectURL(file) { blob = file; return "blob:test"; }, revokeObjectURL() {}};
  const s = setup({}, {URL: url});
  await s.poll();
  const registry = JSON.parse(s.node("knxConfig").value);
  assert.deepEqual(registry, config); // A legacy registry gains no implicit opt-ins.
  registry.initial_sync = {enabled: true, interval_ms: 500, timeout_ms: 3000, retries: 1};
  registry.comObjects[0].initial_read = true;
  const text = JSON.stringify(registry);
  s.node("knxFile").files = [{size: Buffer.byteLength(text), text: async () => text}];
  await s.fire("knxFile", "change");
  await s.poll();
  await s.fire("knxFormat", "click");
  await s.fire("knxExport", "click");
  assert.deepEqual(JSON.parse(await blob.text()), registry);
  assert.deepEqual(s.model.configuration, config);
  assert.ok(s.requests.every(r => r.method === "GET"));
  await s.fire("knxSave", "click");
  await s.fire("knxReload", "click");
  assert.deepEqual(JSON.parse(s.node("knxConfig").value), registry);
  assert.equal(s.model.enabled, false);

  const {run} = loadEditor();
  const endpoints = {"/api/layout": {pages: []}, "/api/camera/config": {local: {}, sources: []}};
  const request = s.run("fetch");
  const requests = [];
  Object.assign(run("globalThis"), {
    document: s.run("document"), window: s.run("window"), Blob, URL: url, setTimeout() {},
    fetch: (path, options) => {
      requests.push(`${options.method || "GET"} ${path}`);
      return path.startsWith("/api/knx") ? request(path, options)
        : {ok: true, json: async () => endpoints[path] || {}};
    }
  });
  await run("downloadBackup()");
  assert.deepEqual(JSON.parse(await blob.text()).knx, {configuration: registry, enabled: false});
  s.model.configuration = structuredClone(config);
  s.node("settingsBackupFile").files = [blob];
  s.model.enabled = true;
  requests.length = 0;
  run('editor.i18nMap = WEB_I18N_BUILTIN["zh-cn"]');
  await run("restoreBackup()");
  assert.match(s.node("settingsBackupMsg").textContent, /关闭 KNXnet\/IP.*恢复/);
  assert.deepEqual(requests, ["GET /api/knx"]);
  assert.deepEqual(s.model.configuration, config);
  assert.equal(s.model.enabled, true);
  s.model.enabled = false;
  requests.length = 0;
  await run("restoreBackup()");
  assert.deepEqual(requests.slice(0, 3), ["GET /api/knx", "PUT /api/knx/config", "PUT /api/knx"]);
  assert.equal(s.node("settingsBackupMsg").textContent, run('t("settings.backup.restored")'));
  assert.deepEqual(s.model.configuration, registry);
  assert.equal(s.model.enabled, false);
  assert.ok(s.requests.every(r => r.url !== "/api/knx/command"));
});
test("shipped registry survives editor import, worker save and reload", {
  skip: !process.env.BETTA_KNX_SERVICE_TEST && "run knx_editor_registry_import with CTest"
}, async () => {
  const registry = JSON.parse(shippedRegistry);

  let stored = JSON.stringify(config);
  const writes = [];
  const s = setup({}, {fetch: async (url, {method, body}) => {
    if (url === "/api/knx/config" && method === "GET") return {ok: true, text: async () => stored};
    if (url === "/api/knx/config" && method === "PUT") {
      writes.push(body);
      const result = spawnSync(process.env.BETTA_KNX_SERVICE_TEST, ["--save-registry"], {
        input: stored + "\n" + body, encoding: "utf8"
      });
      assert.ifError(result.error);
      assert.ok(result.status === 0 || result.status === 1, result.stderr);
      stored = result.stdout;
      if (result.status === 1) return {ok: false, text: async () => result.stderr};
    } else {
      assert.equal(url, "/api/knx");
      assert.equal(method, "GET");
    }
    return {ok: true, json: async () => ({enabled: false, state: "disabled", object_count: JSON.parse(stored).comObjects.length})};
  }});
  await s.poll();
  s.node("knxFile").files = [{size: Buffer.byteLength(shippedRegistry), text: async () => shippedRegistry}];
  await s.fire("knxFile", "change");
  assert.equal(writes.length, 0);
  await s.fire("knxSave", "click");
  assert.equal(writes.length, 1);
  assert.deepEqual(JSON.parse(writes[0]), registry);
  assert.equal(s.node("knxMessage").textContent, "knx.saved");
  const accepted = stored;
  assert.deepEqual(JSON.parse(accepted), registry);
  for (const [dpt, message] of [
    ["DPT-7.099", /dpt_7_010.*DPT-7\.099.*not recognized by this firmware/],
    ["DPT-7.10", /dpt_7_010.*DPT-7\.10'.*use 'DPT-7\.010'/],
    [null, /dpt_7_010.*expected a non-empty DPT string/]
  ]) {
    const draft = structuredClone(registry);
    draft.comObjects.find(o => o.id === "dpt_7_010").datapoint_type = dpt;
    s.node("knxConfig").value = JSON.stringify(draft);
    await s.fire("knxConfig", "input");
    await s.fire("knxSave", "click");
    assert.match(s.node("knxMessage").textContent, message);
    assert.deepEqual(JSON.parse(s.node("knxConfig").value), draft);
    assert.equal(stored, accepted);
    await s.fire("knxReload", "click");
    assert.deepEqual(JSON.parse(s.node("knxConfig").value), registry);
    assert.equal(s.node("knxObject").children.length, registry.comObjects.length);
  }

  // Change the selection, even when the first readable object is already selected.
  const selected = registry.comObjects.find(o => o.initial_read);
  const unselected = registry.comObjects.find(o => o.readable && !o.initial_read);
  delete selected.initial_read;
  unselected.initial_read = true;
  registry.initial_sync.retries = 1;
  s.node("knxConfig").value = JSON.stringify(registry);
  await s.fire("knxConfig", "input");
  await s.fire("knxSave", "click");
  assert.equal(s.node("knxMessage").textContent, "knx.saved");
  assert.deepEqual(JSON.parse(stored), registry);
  const synced = stored;
  const invalid = structuredClone(registry);
  invalid.comObjects.find(o => o.initial_read).initial_read = "true";
  s.node("knxConfig").value = JSON.stringify(invalid);
  await s.fire("knxConfig", "input");
  await s.fire("knxSave", "click");
  assert.match(s.node("knxMessage").textContent, /initial_read.*boolean/);
  assert.deepEqual(JSON.parse(s.node("knxConfig").value), invalid);
  assert.equal(stored, synced);
  await s.fire("knxReload", "click");
  assert.deepEqual(JSON.parse(s.node("knxConfig").value), registry);
});
test("oversized/invalid imports and invalid edits never send a configuration write",async()=>{
  const s=setup();await s.poll();
  s.node("knxFile").files=[{size:262145,text:async()=>JSON.stringify(config)}];await s.fire("knxFile","change");
  s.node("knxConfig").value="[]";await s.fire("knxSave","click");
  assert.equal(s.requests.filter(r=>r.method==="PUT").length,0);
});
test("512 distinct objects survive import, format, export, save, reload and last-object selection",async()=>{
  const s=setup({enabled:true});await s.poll();
  const comObjects=Array.from({length:512},(_,i)=>({...config.comObjects[0],id:"point-"+i,
    group_address:`1/${Math.floor(i/256)}/${i%256}`,description:"窗".repeat(60)}));
  const registry={...config,comObjects},text=JSON.stringify(registry);
  assert.ok(Buffer.byteLength(text)>65535);
  s.node("knxFile").files=[{size:Buffer.byteLength(text),text:async()=>text}];
  await s.fire("knxFile","change");await s.fire("knxFormat","click");await s.fire("knxExport","click");
  assert.deepEqual(s.downloads,["knxConfig.json"]);await s.fire("knxSave","click");
  assert.deepEqual(s.model.configuration,registry);
  const reopened=setup(s.model);await reopened.poll();
  assert.equal(reopened.node("knxObject").children.length,512);
  reopened.node("knxObject").value="511";await reopened.fire("knxObject","change");
  await reopened.fire("knxRefresh","click");assert.equal(reopened.requests.at(-1).url,"/api/knx/objects?offset=500");
  assert.match(reopened.node("knxCache").textContent,/point-511/);
  for(const invalid of [JSON.stringify({...registry,comObjects:[...comObjects,comObjects[0]]}),
                        text+" ".repeat(262145-Buffer.byteLength(text))]){
    reopened.node("knxConfig").value=invalid;await reopened.fire("knxSave","click");
    assert.equal(reopened.requests.filter(r=>r.method==="PUT").length,0);
  }
  // An accepted near-limit compact registry stays saveable after reload/Format.
  const near={...config,comObjects:comObjects.map(o=>({...o,name:"N".repeat(80),id:o.id.padEnd(48,"i"),unit:"u".repeat(32)}))};
  const compact=JSON.stringify(near);
  assert.ok(Buffer.byteLength(compact)<=262144 && Buffer.byteLength(JSON.stringify(near,null,2))>262144);
  reopened.node("knxConfig").value=compact;await reopened.fire("knxSave","click");await reopened.fire("knxFormat","click");
  assert.equal(reopened.node("knxConfig").value,compact);
});
test("read-only objects cannot be written; exact saved ID reaches command API",async()=>{
  const s=setup({enabled:true});await s.poll();
  assert.equal(s.node("knxWrite").disabled,true);
  await s.fire("knxWrite","click");assert.equal(s.requests.filter(r=>r.method==="POST").length,0);
  await s.fire("knxRead","click");
  assert.deepEqual(JSON.parse(s.requests.at(-1).body),{object_id:"sensor",action:"read"});
  s.node("knxObject").value="1";await s.fire("knxObject","change");
  s.node("knxValue").value="on";await s.fire("knxWrite","click");
  assert.deepEqual(JSON.parse(s.requests.at(-1).body),{object_id:"lamp",action:"write",value:"on"});
  await s.fire("knxRefresh","click");assert.match(s.node("knxCache").textContent,/"valid": false/);
});
test("after refusing a 513-object backup the bound 512th object still sends commands and receives independent feedback",async()=>{
  const comObjects=Array.from({length:512},(_,i)=>({...config.comObjects[1],id:"point-"+i,
    group_address:`1/${i>>8}/${i%256}`,datapoint_type:"DPT-5.001"}));
  const full={...config,comObjects},last=comObjects[511].id;
  const layout={pages:[{id:"room",widgets:[{type:"slider",binding:{source:"knx",roles:{brightness_command:last,brightness_feedback:last}}}]}]};
  const backup={format:"betta-panel-backup",layout:{pages:[]},settings:{},knx:{enabled:false,
    configuration:{...full,comObjects:[...comObjects,{...comObjects[0],id:"overflow",group_address:"1/2/0"}]}}};
  const translations=loadEditor();
  const s=setup({enabled:true,configuration:structuredClone(full),layout:structuredClone(layout)},
    {t:translations.fn("t"),localizedRequestError:translations.fn("localizedRequestError")});
  for (const file of ["capabilities.js", "network-settings.js", "network-apply.js", "settings.js", "settings-backup.js"])
    s.run(fs.readFileSync(new URL(`../../components/webui/www/js/${file}`, import.meta.url), "utf8"));
  await s.poll();
  s.node("knxObject").value="511";await s.fire("knxObject","change");
  s.node("settingsBackupFile").files=[{text:async()=>JSON.stringify(backup)}];
  await s.run("restoreBackup()");
  assert.match(s.node("settingsBackupMsg").textContent,/at most 512 communication objects/);
  assert.equal(s.run("settingsSaving"), false);
  assert.deepEqual(s.requests.filter(r=>r.method!=="GET"),[]);
  assert.deepEqual(s.model.configuration,full);assert.deepEqual(s.model.layout,layout);assert.equal(s.model.enabled,true);
  assert.equal(s.node("knxObject").value,"511");
  s.node("knxValue").value="80";await s.fire("knxWrite","click");await s.fire("knxRead","click");
  assert.deepEqual(s.requests.filter(r=>r.method==="POST").map(r=>JSON.parse(r.body)),[
    {object_id:last,action:"write",value:"80"},{object_id:last,action:"read"}]);
  s.model.feedback={[last]:{valid:true,live_feedback:true,value:62}};
  await s.fire("knxRefresh","click");
  assert.equal(s.requests.at(-1).url,"/api/knx/objects?offset=500");
  assert.deepEqual(JSON.parse(s.node("knxCache").textContent),{...comObjects[511],...s.model.feedback[last]});
});
test("polling is single-flight and leaves the draft untouched",async()=>{
  let release,calls=0;
  const s=setup({}, {fetch:()=>{calls++;return new Promise(r=>release=r);}});
  const pending=[s.poll(),s.poll(),s.poll()];assert.equal(calls,1);
  release({ok:true,text:async()=>JSON.stringify(config)});
  await new Promise(r=>setImmediate(r));
  release({ok:true,json:async()=>({enabled:false,state:"disabled",object_count:2})});await Promise.all(pending);
  s.node("settingsKnxSection").classList.contains=()=>true;await s.poll();assert.equal(calls,2);
});
test("server errors leave the draft and saved configuration intact",async()=>{
  const s=setup();await s.poll();
  const invalid={...config,physical_address:"bad"};
  s.node("knxConfig").value=JSON.stringify(invalid);await s.fire("knxConfig","input");
  // Client only checks JSON shape; address/DPT validation is authoritative on device.
  assert.equal(s.node("knxMessage").textContent,"knx.unsaved");
  await s.fire("knxSave","click");
  assert.match(s.node("knxMessage").textContent,/Invalid physical address/);
  assert.deepEqual(JSON.parse(s.node("knxConfig").value),invalid);
  assert.deepEqual(s.model.configuration,config);
  await s.fire("knxReload","click");assert.deepEqual(JSON.parse(s.node("knxConfig").value),config);
});

test("a damaged saved file remains exportable and repairable without overwriting it on load",async()=>{
  const s=setup({configuration:'{"broken":'}); await s.poll();
  assert.equal(s.node("knxConfig").disabled,false);
  assert.equal(s.node("knxConfig").value,'{"broken":');
  await s.fire("knxExport","click"); assert.deepEqual(s.downloads,["knxConfig.json"]);
  assert.equal(s.model.configuration,'{"broken":');
  s.node("knxConfig").value=JSON.stringify(config);await s.fire("knxSave","click");
  assert.deepEqual(s.model.configuration,config);
});
