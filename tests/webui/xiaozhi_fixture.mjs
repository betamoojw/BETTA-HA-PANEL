// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';

const source = fs.readFileSync(new URL('../../components/webui/www/js/xiaozhi.js', import.meta.url), 'utf8');
export function setup(saved = {}, overrides = {}) {
  const model = {supported:true, enabled:false, paired:false, volume:50, duplex_enabled:true, state:'disabled', code:'', text:'', wake_config_revision:0,
    dialog_epoch:197,dialog_seq:1,dialog_end_seq:0,dialog_active:!!(saved.conversation||saved.listening||saved.speaking),
    dialog_voice_opened:!!saved.wake_enabled,silence_remaining_ms:30000,dialog_end_reason:'',...saved};
  const nodes = new Map(), events = {}, requests = [], intervals = new Map();
  function node(id) {
    if (!nodes.has(id)) nodes.set(id, {listeners:{}, attrs:{}, style:{}, children:[], appendChild(child){this.children.push(child);}, replaceChildren(){this.children=[];}, getAttribute(k){return this.attrs[k];}, setAttribute(k,v){this.attrs[k]=v;}, removeAttribute(k){delete this.attrs[k];}, classList:{contains:()=>false}, addEventListener(type, cb, options){this.listeners[type]=cb;options?.signal.addEventListener('abort',()=>{delete this.listeners[type];});}});
    return nodes.get(id);
  }
  const document = {getElementById:node, createElement:()=>({style:{}}), hidden:false, addEventListener:(type, cb)=>events[type]=cb};
  const context = {document, window:{addEventListener:(type, cb)=>events[type]=cb},
    AbortController, setTimeout, clearTimeout, userAccess:{authenticated:true}, userIsAdmin:()=>true,
    setInterval:(cb,ms)=>{intervals.set(ms,cb);return ms;}, clearInterval:ms=>intervals.delete(ms),
    deviceCapability:()=>true, deviceCapabilityGeneration:()=>1, deviceCapabilitiesLegacy:()=>false,
    t:key=>key, apiGet:async()=>({...model}),
    fetch:async(url, options)=>{
      assert.equal(url, '/api/xiaozhi');
      const body = JSON.parse(options.body); requests.push(body);
      if (body.action==='enable') model.enabled=true;
      if (body.action==='disable') model.enabled=false;
      if (['disable','reset','disconnect'].includes(body.action) || (body.action==='dismiss'&&body.value===model.dialog_seq&&body.epoch===model.dialog_epoch)) {
        model.dialog_active=false;model.dialog_end_seq=model.dialog_seq;model.dialog_end_reason='manual';
        model.conversation=model.listening=model.speaking=false;
        if (body.action==='dismiss'&&['connection_error','audio_or_connection_error'].includes(model.state)) model.state='ready';
      }
      if (body.action==='start'&&!model.dialog_active) {model.dialog_active=true;model.dialog_seq++;model.dialog_end_reason='';}
      if (body.action==='dialog_turn'&&!model.dialog_active&&body.value===model.dialog_seq&&body.epoch===model.dialog_epoch) {
        model.dialog_active=true;model.dialog_seq=(model.dialog_seq+1)>>>0;model.dialog_voice_opened=false;model.dialog_end_reason='';
      }
      if (body.action==='volume') model.volume=body.value;
      if (body.action==='wake_config') {model.wake_word=body.value.word;model.wake_phrase=body.value.phrase;model.wake_config_revision++;model.wake_config_failed=false;}
      if (body.action==='wake') model.wake_enabled=!!body.value;
      if (body.action==='duplex') model.duplex_enabled=!!body.value;
      if (body.action==='timeout') model.dialog_timeout=body.value;
      if (body.action==='emoji') model.emoji_style=body.value;
      if (body.action==='reset') {model.enabled=false;model.volume=50;model.wake_enabled=false;model.duplex_enabled=true;model.dialog_timeout=30;model.emoji_style=0;model.wake_word=0;model.wake_phrase='ni hao xiao zhi';}
      return {ok:true};
    }};
  Object.assign(context, overrides);
  node('xiaozhiFont').hidden=true;
  node('xiaozhiFontUpload').disabled=true;
  vm.runInNewContext(source, context);
  context.window.xiaozhiCapabilitiesChanged();
  async function fire(id, type, extra={}) {
    const target=node(id); await target.listeners[type]?.({target,type,preventDefault(){},...extra});
    await Promise.resolve();
  }
  return {model,node,events,requests,intervals,changed:context.window.xiaozhiCapabilitiesChanged,
    poll:async()=>{await intervals.get(1000)?.();await intervals.get(200)?.();},tick:ms=>intervals.get(ms)?.(),fire,document};
}
