// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
import {test} from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {setup} from './xiaozhi_fixture.mjs';
import {loadEditor} from './load_editor.mjs';
import {createHash, webcrypto} from 'node:crypto';
import {gunzipSync, gzipSync} from 'node:zlib';

test('all seven languages guide installation from GitHub Releases and explain the raw font fallback', () => {
  const catalogs = loadEditor().run('WEB_I18N_BUILTIN');
  const html = fs.readFileSync(new URL('../../components/webui/www/index.html', import.meta.url), 'utf8');
  assert.ok(html.includes('data-i18n-key="xiaozhi.font_file">' + catalogs.en['xiaozhi.font_file'] + '</label>'));
  for (const key of ['xiaozhi.font_limited', 'xiaozhi.font_ready']) {
    assert.ok(html.includes('>' + catalogs.en[key] + '</span>'), key);
  }
  assert.ok(html.includes('<a href="https://github.com/betamoojw/BETTA-HA-PANEL/releases" target="_blank" rel="noopener noreferrer">GitHub Releases'));
  assert.equal(Object.keys(catalogs).length, 7);
  for (const [language, strings] of Object.entries(catalogs)) {
    assert.match(strings['xiaozhi.font_file'], /GitHub Releases.*\bchinese-font\.zip\b.*noto_cjk_reply\.ttf\.gz/s, language);
    assert.ok(strings['xiaozhi.font_file'].includes(strings['xiaozhi.font_install']), language);
    assert.match(strings['xiaozhi.font_unpack'], /noto_cjk_reply\.ttf\.gz.*noto_cjk_reply\.ttf(?!\.gz)/s, language);
    for (const [key, text] of Object.entries(strings)) {
      if (key.startsWith('xiaozhi.font_')) assert.doesNotMatch(text, /main\/ui|小智|xiaozhi|LittleFS/i, language + ' ' + key);
    }
  }
});

test('font readiness is independent of pairing and enablement, hidden on unsupported or older firmware', async()=>{
  for (const [supported, ready] of [[false,false], [true,undefined], [true,false], [true,true]]) {
    const s = setup({supported, reply_font_ready:ready, paired:true});
    await s.poll();
    assert.equal(s.node('xiaozhiFontInstall').hidden, !(supported && ready === false));
    assert.equal(s.node('xiaozhiFontReady').hidden, !(supported && ready === true));
    assert.equal(s.node('xiaozhiFields').hidden, true);
    assert.deepEqual(s.requests, []);
  }
});
for (const name of ['noto_cjk_reply.ttf', 'noto_cjk_reply.ttf.gz']) test(`install ${name} in ordered chunks and wait for verification`, async()=>{
  const dir = new URL('../../main/ui/fonts/', import.meta.url);
  const {bytes,sha256} = JSON.parse(fs.readFileSync(new URL('cjk_reply_manifest.json',dir)));
  const packed = fs.readFileSync(new URL('noto_cjk_reply.ttf.gz',dir));
  const gzip = name.endsWith('.gz');
  const file = new Blob([gzip ? packed : gunzipSync(packed)]);
  const hash = createHash('sha256'), calls = [];
  let received = 0;
  const s = setup({reply_font_ready:false, paired:true}, {
    DecompressionStream:gzip ? DecompressionStream : undefined, crypto:webcrypto,
    setTimeout:(fn,ms) => ms === 150 ? queueMicrotask(fn) : setTimeout(fn,ms),
    fetch:async(path,options)=>{
      calls.push(path);
      if (options.method === 'PUT') {
        assert.equal(options.headers['Content-Type'], 'application/octet-stream');
        assert.equal(options.headers['X-Font-Offset'], String(received));
        assert.equal(options.body.length, Math.min(32768, bytes - received));
        received += options.body.length;
        hash.update(options.body);
        if (received === bytes) s.model.reply_font_ready = hash.digest('hex') === sha256;
      }
      return {ok:true,json:async()=>({bytes,sha256,received,ready:s.model.reply_font_ready})};
    }
  });
  await s.poll();
  if (!gzip) {
    s.node('xiaozhiFontFile').files = [Object.assign(new Blob([packed]), {name:'noto_cjk_reply.ttf.gz'})];
    await s.fire('xiaozhiFontFile','change');
    await s.fire('xiaozhiFontUpload','click');
    assert.equal(s.node('xiaozhiFontProgress').textContent, 'xiaozhi.font_unpack');
    assert.equal(received, 0);
    calls.length = 0;
  }
  s.node('xiaozhiFontFile').files = [Object.assign(file, {name})];
  await s.fire('xiaozhiFontFile','change');
  assert.equal(calls.length, 0); // Selecting a file cannot cause a persistent write.
  const upload = s.fire('xiaozhiFontUpload','click');
  await s.fire('xiaozhiFontUpload','click');
  await upload;
  assert.equal(calls.length, 1 + Math.ceil(bytes/32768));
  assert.ok(calls.every(path=>path === '/api/xiaozhi/font'));
  assert.equal(s.node('xiaozhiFontReady').hidden,false);
  await s.poll();
  assert.equal(s.node('xiaozhiFontInstall').hidden,true);
  assert.equal(s.model.enabled,false);
  assert.equal(s.model.paired,true);
});
test('bad font, low storage, interrupted or unverified install allow retry without reporting success',async()=>{
  const raw = new Uint8Array([0,1,0,0,42]);
  const meta = {ready:false, bytes:raw.length, sha256:createHash('sha256').update(raw).digest('hex')};
  let writes = 0, state = 'full';
  const s = setup({reply_font_ready:false}, {
    fetch:async(_url,options)=>{
      if (!options.method) return {ok:true,json:async()=>meta};
      writes++;
      if (state === 'full') return {ok:false,status:507};
      if (state === 'interrupted') throw new Error('offline');
      return {ok:true,json:async()=>({...meta,
        received:state === 'wrong offset' ? 0 : raw.length, ready:state !== 'unverified'})};
    }
  });
  await s.poll();
  s.node('xiaozhiFontFile').files = [new Blob(['short'])];
  const upload = ()=>s.fire('xiaozhiFontUpload','click');
  await upload();
  assert.equal(writes,0);
  s.node('xiaozhiFontFile').files = [new Blob([raw])];
  for (state of ['full', 'interrupted', 'unverified', 'wrong offset']) {
    await upload();
    assert.equal(s.node('xiaozhiFontProgress').textContent, state === 'full' ? 'xiaozhi.font_space' : 'xiaozhi.font_failed');
    assert.equal(s.node('xiaozhiFontReady').hidden,true);
    assert.equal(s.node('xiaozhiFontUpload').disabled,false);
  }
  state = 'verified'; await upload();
  assert.equal(writes,5);
  assert.equal(s.node('xiaozhiFontReady').hidden,false);
});
test('oversize inflation, truncated gzip and mismatched SHA-256 never start a font upload',async()=>{
  const raw = new Uint8Array(1024);
  raw[1] = 1;
  const meta = {ready:false,bytes:raw.length,sha256:createHash('sha256').update(raw).digest('hex')};
  let writes = 0;
  const s = setup({reply_font_ready:false}, {
    DecompressionStream, crypto:webcrypto,
    fetch:async(_path,options)=>{
      if (options.method) writes++;
      return {ok:true,json:async()=>meta};
    }
  });
  await s.poll();
  const oversized = gzipSync(new Uint8Array(1025));
  const truncated = gzipSync(raw).subarray(0, -4);
  raw[4] = 1;
  for (const data of [oversized, truncated, gzipSync(raw)]) {
    s.node('xiaozhiFontFile').files = [Object.assign(new Blob([data]), {name:'font.ttf.gz'})];
    await s.fire('xiaozhiFontUpload','click');
    assert.equal(s.node('xiaozhiFontProgress').textContent,'xiaozhi.font_failed');
    assert.equal(s.node('xiaozhiFontUpload').disabled,false);
  }
  assert.equal(writes,0);
});
test('a late poll cannot undo verification or reinstall a font published from another tab', async()=>{
  let stale, finish, requests = 0;
  const s = setup({reply_font_ready:false}, {
    apiGet:async()=>stale ?? {...s.model},
    fetch:async(path,opts)=>{
      requests++;
      assert.equal(path,'/api/xiaozhi/font');
      assert.equal(opts.method,undefined);
      return {ok:true,json:async()=>({ready:true,bytes:1,sha256:'a'.repeat(64)})};
    }
  });
  await s.poll();
  stale = new Promise(resolve=>{finish=resolve;});
  const delayed = s.tick(1000);
  s.node('xiaozhiFontFile').files = [new Blob(['unused'])];
  await s.fire('xiaozhiFontUpload','click');
  finish({...s.model});
  await delayed;
  await s.fire('xiaozhiFontUpload','click');
  assert.equal(requests,1);
  assert.equal(s.node('xiaozhiFontReady').hidden,false);
  assert.equal(s.node('xiaozhiFontInstall').hidden,true);
});

const absent = {ready:false, can_remove:true, bytes:10178080, sha256:'a'.repeat(64),
  present:false, stored_bytes:0, partial:false, pending_bytes:0, free_bytes:16908288};
const installed = {...absent, ready:true, present:true, stored_bytes:absent.bytes};
const partial = {...absent, partial:true, pending_bytes:12, free_bytes:null};
const invalid = {...partial, present:true, stored_bytes:42};

function manager(meta, overrides = {}) {
  const device = {meta, afterDelete:absent, confirmed:false, requests:[], prompts:[]};
  const view = setup({reply_font_ready:meta.ready,paired:true}, {
    t:(key,vars)=>vars ? JSON.stringify(vars) : key,
    window:{addEventListener(){}, confirm(message){device.prompts.push(message); return device.confirmed;}},
    fetch:async(path,opts)=>{
      assert.equal(path,'/api/xiaozhi/font');
      device.requests.push(opts);
      if (opts.method === 'DELETE') {
        if (!device.afterDelete) return {ok:false,status:409};
        device.meta = device.afterDelete;
        view.model.reply_font_ready = device.meta.ready;
      }
      return {ok:true, json:async()=>({...device.meta})};
    },
    ...overrides
  });
  const open = async()=>{
    await view.poll();
    view.node('xiaozhiFont').open = true;
    await view.fire('xiaozhiFont','toggle');
  };
  const remove = ()=>view.fire('xiaozhiFontRemove','click');
  return {...view,device,open,remove};
}

test('font management requires an authenticated administrator and legacy firmware cannot delete',async()=>{
  for (const opts of [{userIsAdmin:()=>false},{userAccess:{authenticated:false}}]) {
    const s = manager(partial, opts);
    await s.open();
    s.node('xiaozhiFontFile').files = [new Blob(['demo'])];
    await s.fire('xiaozhiFontFile','change');
    await s.fire('xiaozhiFontUpload','click');
    await s.remove();
    assert.equal(s.node('xiaozhiFont').hidden,true);
    assert.equal(s.node('xiaozhiFontUpload').disabled,true);
    assert.equal(s.device.requests.length,0);
  }
  const s = manager({...installed, can_remove:undefined});
  await s.open();
  assert.equal(s.node('xiaozhiFontRemove').hidden,true);
  await s.remove();
  assert.equal(s.device.requests.length,1);
  assert.deepEqual(s.device.prompts,[]);
});

test('storage and file states refresh on demand; confirmed deletion carries identity and state',async()=>{
  for (const [state,meta] of Object.entries({installed,partial,invalid})) {
    const s = manager(meta);
    await s.open();
    assert.equal(s.node('xiaozhiFontInstall').hidden,state !== 'partial');
    if (state !== 'installed') assert.equal(s.node('xiaozhiFontNote').textContent,'xiaozhi.font_'+state);
    const space = JSON.parse(s.node('xiaozhiFontSpace').textContent);
    assert.equal(space.size,'9.71');
    assert.equal(space.bytes,meta.stored_bytes + meta.pending_bytes);
    assert.equal(space.free,meta.free_bytes === null ? '—' : '16.13');
    await s.poll(); await s.poll();
    await s.remove(); // Decline confirmation.
    assert.equal(s.device.requests.length,1);
    assert.deepEqual(s.device.prompts,['xiaozhi.font_confirm']);
    await s.fire('xiaozhiFontRefresh','click');
    s.device.confirmed = true;
    const removing = s.remove();
    await s.remove();
    await removing;
    assert.deepEqual(s.device.requests.map(r=>r.method || 'GET'), ['GET','GET','GET','DELETE']);
    const req = s.device.requests.at(-1);
    assert.equal(req.body,undefined);
    assert.equal(req.headers['X-Font-State'],state);
    assert.equal(req.headers['X-Font-SHA256'],meta.sha256);
    assert.equal(s.node('xiaozhiFontRemove').hidden,true);
    assert.equal(s.node('xiaozhiFontInstall').hidden,false);
    assert.equal(JSON.parse(s.node('xiaozhiFontSpace').textContent).bytes,0);
    assert.equal(s.node('xiaozhiFontProgress').textContent,'xiaozhi.font_removed');
    assert.equal(s.model.paired,true);
    assert.equal(s.model.enabled,false);
  }
});

test('fresh metadata prevents stale cleanup after another install or upload advances',async()=>{
  for (const changed of [installed, {...partial,pending_bytes:24}, {...partial,sha256:'b'.repeat(64)}]) {
    const s = manager(partial);
    await s.open();
    s.device.confirmed = true;
    s.device.meta = changed;
    await s.remove();
    assert.ok(s.device.requests.every(r=>!r.method));
    assert.equal(s.node('xiaozhiFontProgress').textContent,'xiaozhi.font_recheck');
    assert.equal(s.node('xiaozhiFontReady').hidden,!changed.ready);
  }
});

test('failed and incomplete removals recheck the file and never retry DELETE automatically',async()=>{
  for (const result of [null,partial]) {
    const s = manager(installed);
    await s.open();
    s.device.confirmed = true;
    s.device.afterDelete = result;
    await s.remove();
    assert.deepEqual(s.device.requests.map(r=>r.method || 'GET'), ['GET','GET','DELETE','GET']);
    assert.equal(s.node('xiaozhiFontProgress').textContent,'xiaozhi.font_recheck');
    assert.equal(s.node('xiaozhiFontRemove').disabled,false);
  }
});
