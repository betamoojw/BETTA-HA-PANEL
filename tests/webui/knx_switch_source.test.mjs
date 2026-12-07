// SPDX-License-Identifier: LicenseRef-FNCL-1.1
import {test} from "node:test";
import assert from "node:assert/strict";
import {loadEditor} from "./load_editor.mjs";

const copy = x => JSON.parse(JSON.stringify(x));
const directory = [{id:"percent", group_address:"1/2/3", readable:true, valid:true, live_feedback:true,
  datapoint_type:"DPT-5.001", widget_roles:["number_feedback"], widget_types:["graph"], value:62}];
const server = () => ({enabled:true, state:"running", generation:1, instance:26, enable_session:1, routing_epoch:1});

function browser(state, pane) {
  const nodes = new Map(), paths = [];
  function node(id) {
    if (nodes.has(id)) return nodes.get(id);
    const classes = new Set(), listeners = new Map();
    const n = {value:"", dataset:{}, style:{}, children:[], classList:{
      add:k=>classes.add(k), remove:k=>classes.delete(k), contains:k=>classes.has(k),
      toggle:(k,b)=>b?classes.add(k):classes.delete(k)},
      addEventListener:(k,cb)=>listeners.set(k,cb), fire:k=>listeners.get(k)?.(),
      replaceChildren(...options){this.options=options;this.value=options[0]?.value??"";},
      append(){},appendChild(){},focus(){},setAttribute(){}};
    if (id) nodes.set(id,n);
    return n;
  }
  const {run} = loadEditor({setupDocument(doc){
    const original = doc.getElementById;
    doc.getElementById = id => /^(knx|addTile|settingsKnxSection)/.test(id) ? node(id) : original(id);
    doc.createElement = () => node();
  }});
  const io = {hold:null};
  run("globalThis").TextEncoder = TextEncoder;
  run("globalThis").fetch = async (path, options={}) => {
    paths.push(path);
    if (path === "/api/knx/config") return {ok:true,text:async()=>JSON.stringify({media_type:"knx_ip",media_parameters:{},comObjects:[]})};
    if (path === "/api/knx") {
      if (options.method === "PUT") {
        state.enabled = JSON.parse(options.body).enabled;
        state.state = state.enabled ? "running" : "disabled";
        ++state.enable_session; ++state.routing_epoch;
      }
      return {ok:true,json:async()=>copy(state)};
    }
    if (path.startsWith("/api/knx/objects?")) {
      const page = copy({...state, revision:1, objects:directory, has_more:false, next_offset:1,
        updates:[{id:"percent",live_feedback:true,valid:true,value:io.value??62}]});
      if (io.hold) await io.hold(options.signal);
      return {ok:true,json:async()=>page};
    }
    throw Error(path);
  };
  run(`editor.activePane = "${pane}"; editor.editorStarted = true; window.clearTimeout = clearTimeout;
    editor.settings={ha:{enabled:true}};
    editor.layout={pages:[{id:"p", widgets:[{id:"g",type:"graph",graph_days:7,rect:{w:220,h:160},
        binding:{source:"knx",roles:{number_feedback:"percent"}}}]}]};
    editor.selectedPageId="p"; editor.selectedWidgetId="g";
    renderCanvas = () => {};
    bindKnxWidgetPicker();
  `);
  const refresh=()=>run("knxSettings.refresh()");
  const toggle=enabled=>{node("knxEnabled").checked=enabled;return node("knxEnabled").fire("change");};
  return {run,node,paths,io,refresh,toggle};
}

test("two editors retire KNX picker and watches on disable, preserve bindings and accept only new-session feedback", async () => {
  const state=server(), a=browser(state,"settings"), b=browser(state,"layout");
  await a.refresh();await b.refresh();
  a.node("knxConfig").value="unsaved registry draft";a.node("knxConfig").fire("input");
  const layout=b.run("JSON.stringify(editor.layout)");
  await b.node("knxInspectorChoose").onclick();
  const apply=b.node("knxTileApply").onclick;
  assert.equal(typeof apply,"function");assert.equal(b.node("knxTileApply").disabled,false);
  assert.equal(b.run("knxWidgetPreviewKey(selectedWidget())"),"knx:graph:percent");
  let release,signal;
  b.io.hold=s=>{signal=s;return new Promise(r=>{release=r;});};
  const pending=b.run("refreshKnxWidgetPreview()");
  await a.toggle(false);await b.refresh();
  assert.equal(signal.aborted,true);
  assert.equal(b.node("addTileKnxOption").disabled,true);
  assert.equal(b.node("knxInspectorChoose").disabled,true);
  assert.equal(b.node("knxInspectorNotice").hidden,false);
  assert.match(b.node("knxInspectorCurrent").textContent,/percent/);
  assert.equal(b.run("knxPickerTarget"),null);
  release();await pending;b.io.hold=null;
  const start=b.paths.length;
  await b.node("knxInspectorChoose").onclick();
  b.node("addTileSource").value="knx";await b.node("addTileSource").onchange();
  apply();await b.refresh();await b.run("pollKnxPreview()");await b.run("refreshKnxWidgetPreview()");
  assert.deepEqual(b.paths.slice(start),["/api/knx"]);
  assert.equal(b.run("knxRegistry.size"),0);
  assert.equal(b.run("previewSourceState(knxWidgetPreviewKey(selectedWidget()))"),"unavailable");
  await a.toggle(true);state.state="waiting_for_network";await b.refresh();
  assert.equal(b.node("addTileKnxOption").disabled,false);
  assert.equal(b.node("knxInspectorChoose").disabled,false);
  await b.node("knxInspectorChoose").onclick();
  assert.equal(b.run("knxRoutingActive"),false);
  apply();assert.ok(b.run("knxPickerTarget"));
  // The disconnected transport does not prevent offline editing. A second window
  // can also miss an entire off/on cycle while a directory request is pending.
  b.io.hold=s=>{signal=s;return new Promise(r=>{release=r;});};
  const late=b.node("knxTileReload").onclick();
  await a.toggle(false);await a.toggle(true);await b.refresh();
  assert.equal(signal.aborted,true);release();await late;b.io.hold=null;
  assert.equal(b.run("knxRegistry.size"),0);
  b.io.value=0;await b.run("pollKnxPreview()");await b.run("pollKnxPreview()");
  assert.equal(b.run("knxRegistry.get('percent').value"),0);
  assert.equal(a.node("knxConfig").value,"unsaved registry draft");
  assert.equal(b.run("JSON.stringify(editor.layout)"),layout);
  assert.ok(!b.paths.includes("/api/knx/config")&&!b.paths.includes("/api/knx/command"));
});

test("HA and KNX can be selected independently; disabled KNX hints cover seven languages", async () => {
  const state=server(), settings=browser(state,"settings"), b=browser(state,"layout");
  await settings.refresh();
  for (const ha of [true,false]) for (const knx of [true,false]) {
    await settings.toggle(knx);await b.refresh();
    b.run(`editor.settings.ha.enabled=${ha};showWidgetSource(haEnabled()?"ha":"local")`);
    assert.equal(b.node("addTileHaOption").disabled,!ha);
    assert.equal(b.node("addTileKnxOption").disabled,!knx);
    assert.equal(b.node("addTileLocalOption").hidden,ha);
    assert.equal(b.node("addTileKnxNotice").hidden,knx);
  }
  for (const lang of ["en","de","es","fr","pl","zh-cn","zh-tw"])
    assert.match(b.run("WEB_I18N_BUILTIN")[lang]["knx.source_disabled"],/KNXnet\/IP/);
});

test("returning from Layout uses the latest KNX status on the first Settings click", async () => {
  const state = server(), a = browser(state, "settings"), b = browser(state, "settings");
  await a.refresh();
  await b.refresh();
  assert.equal(b.node("knxEnabled").checked, true);
  b.run('editor.activePane = "layout"');
  const start = b.paths.length;
  await a.toggle(false);
  await b.refresh();
  assert.deepEqual(b.paths.slice(start), ["/api/knx"]);
  assert.equal(b.run("knxEnabled()"), false);
  b.run('editor.activePane = "settings"');
  assert.equal(b.node("knxSave").disabled, false);
  assert.equal(b.node("knxImport").disabled, false);
  const checkbox = b.node("knxEnabled");
  assert.equal(checkbox.disabled, false);
  assert.equal(checkbox.checked, false);
  await b.toggle(!checkbox.checked);
  assert.equal(state.enabled, true);
  await a.refresh();
  assert.equal(a.node("knxEnabled").checked, true);
});

test("first Settings visit shows the confirmed KNX switch during registry load", async () => {
  const b = browser(server(), "layout");
  await b.refresh();
  const context = b.run("globalThis"), fetch = context.fetch;
  let release;
  context.fetch = async (url, options) => {
    if (url === "/api/knx/config") await new Promise(resolve => { release = resolve; });
    return fetch(url, options);
  };
  b.run('editor.activePane = "settings"');
  const loading = b.refresh();
  try {
    assert.equal(b.node("knxEnabled").checked, true);
    assert.equal(b.node("knxEnabled").disabled, false);
    assert.equal(b.node("knxSave").disabled, true);
  } finally {
    release();
    await loading;
  }
  assert.equal(b.node("knxSave").disabled, false);
});
