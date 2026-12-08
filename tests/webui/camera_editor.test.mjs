// SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
import {test} from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import {loadEditor} from './load_editor.mjs';
const source=fs.readFileSync(new URL('../../components/webui/www/js/camera-editor.js',import.meta.url),'utf8');
const defaults={local:{enabled:false,stream_enabled:false,hflip:false,vflip:false,resolution:0,jpeg_quality:55,
  image:{brightness:0,contrast:128,saturation:128,hue:0,wb_red:100,wb_blue:100,sharpen:100,denoise:100,tone_shadows:0,tone_highlights:0},
  motion:{enabled:false,ignore_lighting:true,threshold:8,min_area:0,min_duration_ms:0,cooldown_ms:1000,start_delay_ms:2000,zones:[]}},sources:[]};
function setup(initial=defaults,overrides={}) {
  const nodes=new Map(), requests=[], timers=new Map(), tiles=[];
  let timerId=0,clock=0,rotation=0;
  const model=structuredClone(initial);
  function element(tag='div',id='') {
    let identity=id;
    const e={tag,type:'',value:'',checked:false,disabled:false,hidden:false,children:[],style:{},dataset:{},listeners:{},
      classList:{contains:()=>false},addEventListener(k,fn){this.listeners[k]=fn;},
      appendChild(child){this.children.push(child);},replaceChildren(){this.children=[];},
      removeAttribute(k){delete this[k];},checkValidity(){return this.type!=='number'||(Number.isInteger(+this.value)&&(!this.min||+this.value>=+this.min)&&(!this.max||+this.value<=+this.max));},
      getBoundingClientRect(){return {left:0,top:0,width:100,height:100};},setPointerCapture(){},
      reportValidity(){},querySelectorAll(selector){return this.children.flatMap(c=>[...(selector.split(',').map(s=>s.trim()).includes(c.tag)?[c]:[]),...c.querySelectorAll(selector)]);},
      get id(){return identity;},set id(v){identity=v;nodes.set(v,this);}};
    if(id)nodes.set(id,e);return e;
  }
  const node=id=>nodes.get(id)||element('div',id);
  node('settingsCameraSection').children.push(...['camForm','camSources'].map(node));
  const reply=()=>({supported:true,motion_supported:true,...structuredClone(model),defaults:structuredClone(defaults)});
  const fetch=async(url,options={})=>{
    requests.push({url,...options});
    if(url==='/api/camera/config'&&options.method==='PUT'){
      const patch=JSON.parse(options.body);
      if(patch.local)Object.assign(model.local,patch.local);
      if(patch.sources)model.sources=patch.sources;
    }
    return {ok:true,headers:{get:()=>String(rotation)},json:async()=>url==='/api/camera/config'?reply():{zones:[],trigger_count:0,rotation_degrees:rotation},blob:async()=>new Blob(['synthetic JPEG'])};
  };
  const context=vm.createContext({document:{getElementById:node,createElement:element,hidden:false,addEventListener(){}},
    window:{confirm:()=>true,addEventListener(){}},location:{origin:'http://local.test'},t:k=>k,
    setInterval:()=>1,clearInterval(){},setTimeout:(fn,ms)=>{timers.set(++timerId,{fn,at:clock+ms});return timerId;},clearTimeout:id=>timers.delete(id),
    userAccess:{authenticated:true},userIsAdmin:()=>true,deviceCapability:()=>true,setLegacyDeviceCapabilities(){},deviceCapabilityGeneration:()=>1,
    Date:{now:()=>clock},AbortController,Blob,URL:{createObjectURL:()=>'/synthetic-blob',revokeObjectURL(){}},fetch,
    haEnabled:()=>true,addWidget:(type,options)=>{tiles.push({type,options});return {};},setActivePane(){},...overrides});
  vm.runInContext(source,context);
  const camera=vm.runInContext('cameraEditor',context);
  return {node,model,requests,tiles,poll:camera.poll,changed:camera.capabilitiesChanged,camera,rotate:value=>rotation=value,
    fire:async(id,event,args={})=>(node(id).listeners[event]||node(id)['on'+event])?.({target:node(id),...args}),
    async set(id,value){const e=node(id);if(e.type==='checkbox')e.checked=value;else e.value=String(value);await this.fire(id,e.type==='checkbox'||e.tag==='select'?'change':'input');},
    async advance(ms){clock+=ms;for(const [id,t] of [...timers])if(t.at<=clock&&timers.delete(id))await t.fn();await new Promise(r=>setImmediate(r));},
    async button(root,key){const e=node(root).querySelectorAll('button').find(b=>b.textContent===`cam.${key}`);assert.ok(e);return e.listeners.click();}};
}
test('camera outputs default off; enable/save/disable/re-enable/reload retains image and motion values',async()=>{
  const s=setup();await s.poll();assert.equal(s.node('cam_enabled').checked,false);assert.equal(s.node('camOutputFields').hidden,true);
  await s.set('cam_enabled',true);await s.set('cam_jpeg_quality',72);await s.set('cam_motion_enabled',true);
  await s.set('cam_threshold',5);await s.set('cam_stream_enabled',true);await s.fire('camSave','click');
  assert.equal(s.model.local.jpeg_quality,72);assert.equal(s.model.local.motion.threshold,5);
  for(const value of [false,true]){await s.set('cam_enabled',value);await s.fire('camSave','click');assert.equal(s.node('camOutputFields').hidden,!value);}
  await s.fire('camReload','click');assert.equal(s.node('cam_jpeg_quality').value,'72');assert.equal(s.node('cam_stream_enabled').checked,true);
  assert.equal(s.requests.some(r=>r.url.includes('snapshot')),false);
});
test('motion zones use editing events and saved JSON; invalid rectangles cannot be saved',async()=>{
  const s=setup();await s.poll();await s.set('cam_motion_enabled',true);await s.button('camZones','add_zone');
  await s.set('cam_zone_0_w',30);await s.set('cam_zone_0_x',20);await s.fire('camSave','click');
  assert.deepEqual(s.model.local.motion.zones,[{x:20,y:0,w:30,h:100}]);
  await s.set('cam_zone_0_x',90);await s.fire('camSave','click');assert.equal(s.model.local.motion.zones[0].x,20);
  await s.fire('camReload','click');assert.equal(s.node('cam_zone_0_x').value,'20');
});
test('independent sources, omitted password, and source tile survive events and save',async()=>{
  const config=structuredClone(defaults);config.sources=[{id:'door',name:'Door',source:'http',enabled:true,refresh_ms:2000,snapshot_url:'http://camera.test/snapshot',username:'viewer',password_set:true}];
  const s=setup(config);await s.poll();await s.set('cam_source_0_name','Front door');await s.fire('camSave','click');
  assert.equal(s.model.sources[0].name,'Front door');assert.equal('password' in s.model.sources[0],false);
  await s.button('camSources','add_tile');assert.equal(s.tiles[0].options.cameraSource,'door');
  await s.set('cam_source_0_enabled',false);await s.fire('camSave','click');await s.fire('camReload','click');
  assert.equal(s.node('cam_source_0_enabled').checked,false);assert.equal(s.node('cam_source_0_snapshot_url').value,config.sources[0].snapshot_url);
});
test('a live language switch keeps the camera draft, selection and controls in place without requests', async () => {
  let camera;
  const walk = node => [node, ...node.children.flatMap(walk)];
  const editor = loadEditor({setupDocument(document) {
    document.querySelectorAll = selector => selector === '[data-i18n-key]' && camera
      ? [...walk(camera.node('settingsCameraSection')), camera.node('camMessage')].filter(n => n.dataset.i18nKey)
      : [];
  }});
  editor.run("editor.languageCatalog=[{code:'en'},{code:'de'}]; loadEffectiveTranslation=async()=>({});");
  const config = structuredClone(defaults);
  config.sources.push({id:'door',name:'Entry',source:'http',snapshot_url:'http://camera.test/',enabled:true,refresh_ms:1000});
  camera = setup(config, {t:editor.fn('t')});
  await camera.poll();
  await camera.set('cam_source_0_name','Side door');
  await camera.set('cam_source_0_snapshot_url','http://new.test/jpeg');
  const address = camera.node('cam_source_0_snapshot_url'), select = camera.node('cam_source_0_source');
  address.selectionStart=7; address.selectionEnd=10;
  const before = camera.requests.length;
  for (const lang of ['de','de','en']) {
    await editor.run(`loadI18nLanguage('${lang}')`);
    assert.equal(camera.node('cam_source_0_snapshot_urlLabel').textContent,editor.fn('t')('cam.snapshot_url'));
    assert.equal(camera.node('cam_enabledLabel').textContent,editor.fn('t')('cam.enabled'));
    assert.equal(camera.node('cam_motion_enabledLabel').textContent,editor.fn('t')('cam.motion_enabled'));
    assert.equal(select.children[0].textContent,editor.fn('t')('cam.ha'));
    assert.equal(camera.node('camMessage').textContent,editor.fn('t')('cam.unsaved'));
    assert.equal(camera.node('cam_source_0_name').value,'Side door');
    assert.equal(camera.node('cam_source_0_snapshot_url'),address);
    assert.deepEqual([address.value,address.selectionStart,address.selectionEnd],['http://new.test/jpeg',7,10]);
    assert.equal(camera.node('cam_source_0_source'),select);
    assert.equal(select.value,'http');
    assert.equal(camera.requests.length,before);
    assert.equal(camera.node('camLocalTile').disabled,true);
  }
  await camera.fire('camSave','click');
  assert.equal(camera.model.sources[0].name,'Side door');
  assert.equal(camera.model.sources[0].snapshot_url,'http://new.test/jpeg');
});

test('a camera-less panel saves an external source and reloads its actual layout binding',async()=>{
  const {run,fn}=loadEditor();
  // The settings page and editor use the real source form, addWidget, layout
  // validation, normalization, save and load. Only presentation and HTTP are stubbed.
  run(`
    editor.layout={version:1,pages:[{id:"p1",title:"Entry",widgets:[]}]};
    editor.selectedPageId="p1";
    globalThis.renderAll=globalThis.setStatus=globalThis.markDirty=globalThis.clearDirty=
      globalThis.loadHaDiagnostics=globalThis.applyCanvasGeometry=()=>{};
    window.setTimeout=()=>{};
    globalThis.Blob=class {constructor(parts){this.size=parts.join("").length;}};
    globalThis.layoutRequests=[];
    globalThis.fetch=async(path,options={})=>{
      layoutRequests.push({path,method:options.method||"GET"});
      if(path==="/api/layout" && options.method==="PUT")globalThis.persisted=options.body;
      return {ok:true,json:async()=>path==="/api/layout"?JSON.parse(persisted):{}};
    };
  `);
  const config=structuredClone(defaults);config.local.enabled=true;config.local.jpeg_quality=77;
  const s=setup(config,{deviceCapability:()=>false,addWidget:fn('addWidget')});
  await s.poll();await s.poll();
  assert.equal(s.node('camLocalTile').hidden,true);
  assert.equal(s.node('camPrivacy').hidden,true);
  for(const id of ['camLocalTile','camMotionTest','camPreview'])await s.fire(id,'click');
  assert.equal(run('editor.layout.pages[0].widgets.length'),0);
  assert.deepEqual(s.requests.map(r=>r.url),['/api/camera/config']);
  await s.button('camSources','add_source');
  await s.set('cam_source_0_id','gate');await s.set('cam_source_0_name','Gate camera');
  await s.set('cam_source_0_snapshot_url','https://camera.test/gate.jpg');
  await s.set('cam_source_0_enabled',true);
  await s.fire('camSave','click');await s.fire('camReload','click');
  const write=JSON.parse(s.requests.find(r=>r.method==='PUT').body);
  assert.deepEqual(Object.keys(write),['sources']);
  assert.equal(s.model.local.jpeg_quality,77);
  assert.equal(s.node('cam_source_0_snapshot_url').value,'https://camera.test/gate.jpg');
  await s.button('camSources','add_tile');
  await run('saveLayout()');
  run('editor.layout.pages[0].widgets=[]');
  assert.equal(await run('loadLayout()'),true);
  const w=run('editor.layout.pages[0].widgets[0]');
  assert.equal(w.type,'camera_tile');assert.equal(w.camera_source,'gate');
  assert.equal(w.camera_live,true);assert.equal(w.title,'Gate camera');assert.equal(w.entity_id,'');
  assert.deepEqual(Array.from(run('layoutRequests.filter(r=>r.path==="/api/layout").map(r=>r.method)')),['PUT','GET']);
  run(`selectedPage().widgets[0].camera_source="local";
    editor.layout.pages.push({id:"p2",title:"Room",widgets:[]});`);
  assert.equal(run('duplicateWidget(selectedPage().widgets[0].id)'),null);
  run('duplicatePage(selectedPage())');
  assert.equal(run('editor.layout.pages.length'),2);
  assert.throws(()=>run('transferWidget("p1",selectedPage().widgets[0].id,"p2","copy")'));
  assert.equal(run('transferWidget("p1",selectedPage().widgets[0].id,"p2","move").camera_source'),'local');
});

test('sensing-only firmware saves and tests motion independently of image output',async()=>{
  const s=setup(defaults,{deviceCapability:key=>key==='ambient_camera'});
  await s.poll();assert.equal(s.node('camMotionTest').hidden,false);assert.equal(s.node('camLocalTile').hidden,true);
  assert.ok(s.requests.some(r=>r.url==='/api/camera/status'));
  await s.fire('camLocalTile','click');await s.fire('camPreview','click');assert.equal(s.tiles.length,0);
  await s.set('cam_motion_enabled',true);await s.set('cam_threshold',13);await s.fire('camSave','click');
  const body=JSON.parse(s.requests.find(r=>r.method==='PUT').body);
  assert.deepEqual(Object.keys(body.local),['motion']);
  await s.fire('camMotionTest','click');
  assert.ok(s.requests.some(r=>r.url==='/api/camera/test'&&r.method==='POST'));
  assert.ok(s.requests.every(r=>!r.url.includes('/snapshot')));
});
test('HA off blocks proxy previews and new proxy tiles but preserves HTTP and local cameras',async()=>{
  for(const source of ['ha','http']){
    const config=structuredClone(defaults);config.local.enabled=true;
    config.sources=[{id:'door',name:'Door',source,enabled:true,refresh_ms:2000,entity_id:'camera.door',
      snapshot_url:'https://camera.test/snapshot'}];
    const s=setup(config,{haEnabled:()=>false});
    await s.poll();
    await s.button('camSources','preview');await s.advance(50);
    assert.equal(s.requests.some(r=>r.url.endsWith('id=door')),source==='http');
    await s.button('camSources','add_tile');
    assert.equal(s.tiles.length,source==='http'?1:0);
    await s.fire('camPreview','click');await s.advance(50);
    assert.ok(s.requests.some(r=>r.url.endsWith('id=local')));
  }
});
test('preview is explicit, stops at 30 seconds despite edits, and stops on disable',async()=>{
  const config=structuredClone(defaults);config.local.enabled=true;
  const s=setup(config);await s.poll();await s.fire('camPreview','click');await s.advance(100);
  assert.equal(s.node('camPreviewImage').hidden,false);
  await s.set('cam_jpeg_quality',70);await s.advance(29900);
  assert.equal(s.node('camPreviewImage').hidden,true);assert.equal(s.node('camPreviewStop').disabled,true);
  await s.fire('camSave','click');await s.fire('camPreview','click');await s.advance(100);
  await s.set('cam_enabled',false);assert.equal(s.node('camPreviewImage').hidden,true);
});
test('page reset is a draft, covers every camera control and never changes Display settings',async()=>{
  const config=structuredClone(defaults);config.local.enabled=true;config.local.image.brightness=25;
  const s=setup(config);await s.poll();await s.fire('camReset','click');assert.equal(s.model.local.enabled,true);
  await s.fire('camSave','click');assert.deepEqual(s.model,defaults);
  assert.ok(s.requests.every(r=>r.url.startsWith('/api/camera/')));
});
test('failed saves leave manual opt-in unsaved and preview unavailable',async()=>{
  const s=setup(defaults,{fetch:async(_u,o)=>o.method==='PUT'?{ok:false,text:async()=>'disk error'}:{ok:true,json:async()=>({supported:true,motion_supported:true,...structuredClone(defaults),defaults,zones:[]})}});
  await s.poll();await s.set('cam_enabled',true);await s.fire('camSave','click');
  assert.equal(s.node('cam_enabled').checked,true);assert.equal(s.node('camPreview').disabled,true);assert.match(s.node('camMessage').textContent,/disk error/);
});
test('motion test does not save the draft or turn image output on',async()=>{
  const s=setup();await s.poll();await s.fire('camMotionTest','click');
  assert.equal(s.requests.at(-1).method,'POST');assert.equal(s.requests.at(-1).body,undefined);assert.equal(s.model.local.enabled,false);
  // The device guard requires a non-simple media type even on an empty POST.
  assert.equal(s.requests.at(-1).headers['Content-Type'],'application/json');
});

test('preview follows frame rotation while stored motion zones stay anchored',async()=>{
  const config=structuredClone(defaults);config.local.enabled=true;config.local.motion.enabled=true;
  config.local.motion.zones=[{x:10,y:20,w:30,h:40}];
  const s=setup(config);await s.poll();
  const boxes=[[10,20,30,40],[40,10,40,30],[60,40,30,40],[20,60,40,30]];
  for(let turn=0;turn<4;turn++){
    s.rotate(turn*90);await s.poll();await s.fire('camPreview','click');await s.advance(100);
    const box=s.node('camZoneOverlay').children[0];
    assert.deepEqual(['left','top','width','height'].map(k=>box.style[k]),boxes[turn].map(v=>v+'%'));
    assert.equal(s.node('camPreviewFrame').style.aspectRatio,turn%2?'4 / 5':'5 / 4');
    assert.equal(s.node('cam_resolution').children[0].textContent,turn%2?'640 × 800':'800 × 640');
    await s.fire('camPreviewStop','click');
  }
  assert.deepEqual(s.model.local.motion.zones,config.local.motion.zones);
  s.rotate(90);await s.fire('camPreview','click');await s.advance(100);
  await s.fire('camZoneOverlay','pointerdown',{clientX:20,clientY:10,pointerId:1});
  await s.fire('camZoneOverlay','pointerup',{clientX:60,clientY:30,pointerId:1});
  await s.fire('camSave','click');
  assert.deepEqual(s.model.local.motion.zones[1],{x:10,y:40,w:20,h:40});
  await s.fire('camReload','click');
  assert.equal(s.node('cam_zone_1_x').value,'10');
});
