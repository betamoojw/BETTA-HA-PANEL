/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
// Saved camera configuration is separate from Display automation and layout.
const cameraEditor = (() => {
  const node = id => document.getElementById(id);
  const tr = key => t(`cam.${key}`);
  const clone = value => JSON.parse(JSON.stringify(value));
  let draft, saved, defaults, supported = false, motionSupported = false;
  let generation, active = false, statusTimer, statusController;
  const requests = new Set();
  let busy = false, loaded = false, dirty = false, polling = false;
  let previewUntil = 0, previewId = "local", previewController, previewUrl, previewTimer, previewDeadline;
  let previewSession = 0;
  let outputRotation = 0, previewRotation = 0;
  const angle = value => [0,90,180,270].includes(Number(value)) ? Number(value) : 0;
  function rotateZone(z, rotation) {
    if(rotation===90)return {x:100-z.y-z.h,y:z.x,w:z.h,h:z.w};
    if(rotation===180)return {x:100-z.x-z.w,y:100-z.y-z.h,w:z.w,h:z.h};
    if(rotation===270)return {x:z.y,y:100-z.x-z.w,w:z.h,h:z.w};
    return {...z};
  }
  function resolutionLabels() {
    const choices=node("cam_resolution");if(!choices)return;
    const sizes=outputRotation%180?[[640,800],[320,400]]:[[800,640],[400,320]];
    [...choices.children].forEach((option,i)=>{option.textContent=sizes[i].join(" × ");});
  }
  const numbers = {
    image: [["brightness",-128,127],["contrast",0,255],["saturation",0,255],["hue",0,360],
      ["wb_red",25,400],["wb_blue",25,400],["sharpen",25,300],["denoise",25,200],
      ["tone_shadows",-100,100],["tone_highlights",-100,100]],
    motion: [["threshold",1,64],["min_area",0,100],["min_duration_ms",0,1000],
      ["cooldown_ms",0,30000],["start_delay_ms",0,10000]],
  };
  function message(key, detail="") {
    const status=node("camMessage");
    if(key&&!detail)status.dataset.i18nKey=key;
    else delete status.dataset.i18nKey;
    status.textContent=(key?t(key):"")+detail;
  }
  function changed() { dirty = true; message("cam.unsaved"); }
  function element(tag, text, parent, className) {
    const e = document.createElement(tag); if (text !== undefined) e.textContent = text;
    if (className) e.className = className; if (parent) parent.appendChild(e); return e;
  }
  function localized(tag, key, parent, className) {
    const e=element(tag,tr(key),parent,className);e.dataset.i18nKey="cam."+key;return e;
  }
  function button(parent, key, fn) {
    const b=localized("button",key,parent,"btn small");b.type="button";b.addEventListener("click",fn);return b;
  }
  function field(parent, key, value, change, options={}) {
    const label=element("label",undefined,parent,options.type==="checkbox"?"row":"cam-field");
    const title=localized("span",key,label);
    const input=element(options.choices?"select":"input",undefined,label);
    input.id=options.id || "cam_"+key;
    if(options.choices) for(const [v,name] of options.choices){
      const o=name===undefined?localized("option",v,input):element("option",name,input);o.value=String(v);
    }
    else input.type=options.type || "number";
    if(options.min!==undefined)input.min=String(options.min);
    if(options.max!==undefined)input.max=String(options.max);
    if(options.maxLength)input.maxLength=options.maxLength;
    if(input.type==="checkbox")input.checked=!!value;
    else input.value=value===undefined?"":String(value);
    label.htmlFor=input.id;title.id=input.id+"Label";
    input.addEventListener(input.type==="checkbox"||options.choices?"change":"input",()=>{
      const v=input.type==="checkbox"?input.checked:input.type==="number"?Number(input.value):input.value;
      change(v);changed();visibility();
    });return input;
  }
  async function request(url, method="GET", body) {
    const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),12000);
    requests.add(controller);
    if(url==="/api/camera/status")statusController=controller;
    try {
      const r=await fetch(url,{method,cache:"no-store",signal:controller.signal,
        ...(method==="POST"||method==="PUT"?{headers:{"Content-Type":"application/json"}}:{}),
        ...(body===undefined?{}:{body:JSON.stringify(body)})});
      if(!r.ok)throw new Error((await r.text()).slice(0,200));
      const data=await r.json();
      if(controller.signal.aborted)throw new Error(tr("failed"));
      return data;
    } finally {clearTimeout(timeout);requests.delete(controller);if(statusController===controller)statusController=null;}
  }
  function visibility() {
    for(const input of node("settingsCameraSection").querySelectorAll("input, select, button"))input.disabled=busy;
    if(supported && draft) {
      node("camOutputFields").hidden=!draft.local.enabled;
      node("camImageFields").hidden=!draft.local.enabled;
    }
    if(motionSupported && draft)node("camMotionFields").hidden=!draft.local.motion.enabled;
    node("camPrivacy").hidden=node("camPreview").hidden=node("camLocalTile").hidden=!supported;
    node("camMotionTest").hidden=!motionSupported;
    node("camLocalTile").onclick=supported?addLocalTile:null;
    node("camPreview").onclick=supported?previewLocal:null;
    node("camMotionTest").onclick=motionSupported?testMotion:null;
    node("camPreviewHeading").hidden=!motionSupported&&!supported;
    node("camStatus").hidden=node("camZoneStatus").hidden=!motionSupported&&!supported;
    node("camLocalTile").disabled=!supported||busy||dirty||!loaded;
    node("camStreamAddress").hidden=!supported||!draft?.local.enabled||!draft.local.stream_enabled;
    node("camPreview").disabled=busy||dirty||!saved?.local.enabled||!supported;
    node("camPreviewStop").disabled=!previewUntil;
    node("camMotionTest").disabled=busy||!motionSupported;
    node("camSave").disabled=busy||!loaded;
    node("camReload").disabled=busy;
    node("camReset").disabled=busy||!loaded;
    if(previewUntil&&previewId==="local"&&(!supported||!draft?.local.enabled))stopPreview();
  }
  function renderZones() {
    const root=node("camZones");root.replaceChildren();
    draft.local.motion.zones.forEach((z,i)=>{
      const row=element("div",undefined,root,"cam-zone-row");element("strong",String(i+1),row);
      for(const key of ["x","y","w","h"])field(row,key,z[key],v=>{z[key]=v;drawZones();},
        {id:`cam_zone_${i}_${key}`,min:key==="w"||key==="h"?1:0,max:100});
      button(row,"remove",()=>{draft.local.motion.zones.splice(i,1);changed();renderZones();});
    });
    if(draft.local.motion.zones.length<4)button(root,"add_zone",()=>{
      draft.local.motion.zones.push({x:0,y:0,w:100,h:100});changed();renderZones();
    });drawZones();
  }
  function drawZones() {
    const layer=node("camZoneOverlay");layer.replaceChildren();
    if(!motionSupported||!draft?.local.motion.enabled||previewId!=="local")return;
    draft.local.motion.zones.forEach((zone,i)=>{
      const z=rotateZone(zone,previewRotation);
      const box=element("div",String(i+1),layer,"cam-zone-box");
      Object.assign(box.style,{left:z.x+"%",top:z.y+"%",width:z.w+"%",height:z.h+"%"});
    });
  }
  function addTile(id,name) {
    if(!visible()||busy||!loaded||!sourceSupported(id))return;
    if(!haEnabled()&&usesHa(id)){message("settings.ha.disabled");return;}
    if(dirty){message("cam.save_first");return;}
    const widget=addWidget("camera_tile",{entityId:"",title:name,cameraSource:id});
    if(widget){setActivePane("layout");message("cam.layout_save");}
  }
  function renderSources() {
    const root=node("camSources");root.replaceChildren();
    draft.sources.forEach((s,i)=>{
      const row=element("div",undefined,root,"cam-source");
      const heading=element("h4",s.name,row);
      if(!s.name){localized("span","source",heading);element("span"," "+(i+1),heading);}
      const form=element("div",undefined,row,"cam-grid");
      const base={id:"cam_source_"+i};
      for(const [key,max] of [["id",23],["name",63]])field(form,key,s[key],v=>{s[key]=v;},{type:"text",maxLength:max,id:base.id+"_"+key});
      field(form,"source",s.source,v=>{s.source=v;renderSources();},{id:base.id+"_source",choices:[["ha"],["http"]]});
      field(form,"source_enabled",s.enabled,v=>{s.enabled=v;},{type:"checkbox",id:base.id+"_enabled"});
      field(form,"refresh_ms",s.refresh_ms,v=>{s.refresh_ms=v;},{min:1000,max:3600000,id:base.id+"_refresh"});
      const details=element("div",undefined,row,"cam-grid");
      const fields=s.source==="ha"?[["entity_id",127]]:[["snapshot_url",383],["username",63],["password",95]];
      for(const [key,max] of fields){
        const input=field(details,key,s[key],v=>{s[key]=v;},{type:key==="password"?"password":"text",maxLength:max,id:base.id+"_"+key});
        if(key==="password")input.autocomplete="new-password";
      }
      if(s.source==="http"&&s.password_set)localized("p","password_saved",row,"meta");
      const actions=element("div",undefined,row,"row");
      button(actions,"preview",()=>{if(dirty)message("cam.save_first");else startPreview(s.id);});
      button(actions,"add_tile",()=>addTile(s.id,s.name));
      button(actions,"remove",()=>{draft.sources.splice(i,1);changed();renderSources();});
    });
    if(draft.sources.length<4)button(root,"add_source",()=>{
      let n=1;while(draft.sources.some(s=>s.id==="camera"+n))n++;
      draft.sources.push({id:"camera"+n,name:"",source:"http",snapshot_url:"",entity_id:"",username:"",enabled:false,refresh_ms:10000});
      changed();renderSources();
    });
  }
  function renderOutput(root) {
    field(root,"enabled",draft.local.enabled,v=>{draft.local.enabled=v;},{type:"checkbox",id:"cam_enabled"});
    const out=element("div",undefined,root,"cam-grid");out.id="camOutputFields";
    field(out,"stream_enabled",draft.local.stream_enabled,v=>{draft.local.stream_enabled=v;},{type:"checkbox"});
    field(out,"resolution",draft.local.resolution,v=>{draft.local.resolution=Number(v);},{choices:[[0,"800 × 640"],[1,"400 × 320"]]});
    resolutionLabels();localized("p","rotation_hint",out,"hint");
    field(out,"jpeg_quality",draft.local.jpeg_quality,v=>{draft.local.jpeg_quality=v;},{min:10,max:95});
    for(const key of ["hflip","vflip"])field(out,key,draft.local[key],v=>{draft.local[key]=v;},{type:"checkbox"});
    const image=element("details",undefined,root);image.id="camImageFields";localized("summary","image",image);
    const imageGrid=element("div",undefined,image,"cam-grid");
    for(const [key,min,max] of numbers.image)field(imageGrid,key,draft.local.image[key],v=>{draft.local.image[key]=v;},{min,max});
  }
  function renderMotion(root) {
    localized("h3","motion",root);
    field(root,"motion_enabled",draft.local.motion.enabled,v=>{draft.local.motion.enabled=v;drawZones();},{type:"checkbox",id:"cam_motion_enabled"});
    const motion=element("div",undefined,root);motion.id="camMotionFields";
    localized("p","motion_hint",motion,"meta");
    const motionGrid=element("div",undefined,motion,"cam-grid");
    for(const [key,min,max] of numbers.motion)field(motionGrid,key,draft.local.motion[key],v=>{draft.local.motion[key]=v;},{min,max});
    field(motion,"ignore_lighting",draft.local.motion.ignore_lighting,v=>{draft.local.motion.ignore_lighting=v;},{type:"checkbox"});
    localized("p","zones_hint",motion,"meta");
    element("div",undefined,motion).id="camZones";
    renderZones();
  }
  function render() {
    const root=node("camForm");root.replaceChildren();
    if(supported)renderOutput(root);
    if(motionSupported)renderMotion(root);
    renderSources();visibility();
  }
  function forWrite(config) {
    const body={sources:config.sources};
    if(config.local) {
      const {motion,...output}=config.local;
      if(deviceCapability("local_camera")===true)body.local=output;
      if(deviceCapability("ambient_camera")===true&&motion)body.local={...body.local,motion};
    }
    return body;
  }
  function accept(data) {
    setLegacyDeviceCapabilities({local_camera:data.supported,ambient_camera:data.motion_supported});
    supported=deviceCapability("local_camera")===true;
    motionSupported=deviceCapability("ambient_camera")===true;
    defaults=data.defaults;
    outputRotation=angle(data.rotation_degrees);
    saved={local:clone(data.local),sources:clone(data.sources)};draft=clone(saved);
    loaded=true;dirty=false;render();
  }
  function validate() {
    const bad=[...node("settingsCameraSection").querySelectorAll("input")].find(input=>!input.checkValidity());
    if(bad){bad.reportValidity();throw new Error(tr("invalid"));}
    if(motionSupported&&draft.local.motion.zones.some(z=>z.x+z.w>100||z.y+z.h>100))throw new Error(tr("invalid_zone"));
  }
  async function action(fn) {
    if(busy||!visible())return;busy=true;visibility();
    const started=generation;
    try{await fn();}catch(e){if(started===generation)message("cam.failed",": "+e.message);}
    finally{if(started===generation){busy=false;visibility();}}
  }
  function stopPreview() {
    previewSession++;previewUntil=0;clearTimeout(previewTimer);clearTimeout(previewDeadline);previewController?.abort();previewController=null;
    const img=node("camPreviewImage");img.removeAttribute("src");img.hidden=true;
    if(previewUrl)URL.revokeObjectURL(previewUrl);previewUrl=null;
    node("camPreviewFrame").hidden=node("camPreviewStop").hidden=node("camPreviewStop").disabled=true;
  }
  async function previewTick() {
    if(!previewUntil||Date.now()>=previewUntil||!visible()){stopPreview();return;}
    const session=previewSession;
    const controller=new AbortController();previewController=controller;
    const timeout=setTimeout(()=>controller.abort(),7000);
    try{
      const r=await fetch("/api/camera/snapshot?id="+encodeURIComponent(previewId),{cache:"no-store",signal:controller.signal});
      if(!r.ok)throw new Error((await r.text()).slice(0,160));
      const blob=await r.blob();
      if(controller.signal.aborted||session!==previewSession||!previewUntil||Date.now()>=previewUntil)return;
      if(previewUrl)URL.revokeObjectURL(previewUrl);previewUrl=URL.createObjectURL(blob);
      previewRotation=previewId==="local"?angle(r.headers?.get?.("X-Camera-Rotation")):0;
      if(previewId==="local")node("camPreviewFrame").style.aspectRatio=previewRotation%180?"4 / 5":"5 / 4";
      node("camPreviewImage").src=previewUrl;node("camPreviewImage").hidden=false;drawZones();
    }catch(e){if(!controller.signal.aborted)message("cam.failed",": "+e.message);}
    finally{clearTimeout(timeout);if(previewController===controller)previewController=null;}
    if(previewUntil&&session===previewSession)previewTimer=setTimeout(previewTick,500);
  }
  function startPreview(id="local") {
    if(!visible()||!loaded||!sourceSupported(id)||(id==="local"&&!saved?.local.enabled))return;
    if(!haEnabled()&&usesHa(id)){message("settings.ha.disabled");return;}
    if(busy||dirty){message("cam.save_first");return;}
    stopPreview();previewId=id;previewUntil=Date.now()+30000;
    node("camPreviewFrame").hidden=node("camPreviewStop").hidden=node("camPreviewStop").disabled=false;
    previewDeadline=setTimeout(stopPreview,30000);previewTick();
  }
  function addLocalTile(){addTile("local",tr("local"));}
  function previewLocal(){startPreview();}
  function testMotion(){
    if(deviceCapability("ambient_camera")===true)return action(()=>request("/api/camera/test","POST"));
  }
  function visible(){
    const section=node("settingsCameraSection");
    return !document.hidden&&userAccess.authenticated&&userIsAdmin()&&section&&!section.classList.contains("hidden")&&
      !node("settingsPane")?.classList.contains("hidden")&&(!section.checkVisibility||section.checkVisibility());
  }
  async function poll() {
    if(!visible()){if(previewUntil)stopPreview();return;}
    if(busy||polling)return;polling=true;
    const started=generation;
    try{
      if(!loaded){const data=await request("/api/camera/config");if(busy||started!==generation||!visible())return;accept(data);}
      if(!supported&&!motionSupported)return;
      const s=await request("/api/camera/status");
      outputRotation=angle(s.rotation_degrees);resolutionLabels();
      node("camStatus").textContent=(s.local_only?tr("local_simulation")+" · ":"")+tr(s.failed?"failed":s.ready?"ready":"waiting")+
        " · "+tr("level")+": "+(s.valid?s.level:"—")+" · "+tr("changed")+": "+(s.valid?s.changed_pct+"%":"—")+
        " · "+tr("triggers")+": "+s.trigger_count+(s.ignored_lighting?" · "+tr("ignored_lighting"):"")+
        (s.test_active?" · "+tr("test_remaining")+": "+s.test_remaining_s+"s":"");
      node("camZoneStatus").textContent=(s.zones||[]).map((z,i)=>`${i+1}: ${z.level} / ${z.changed_pct}%`).join(" · ");
    }catch(e){if(started===generation&&visible())message("cam.failed",": "+e.message);}
    finally{if(started===generation){polling=false;visibility();}}
  }
  function capabilitiesChanged() {
    if(!node("camSave")||!node("settingsCameraSection"))return;
    const nextGeneration=deviceCapabilityGeneration();
    if(generation!==nextGeneration) {
      for(const controller of requests)controller.abort();
      stopPreview();
      generation=nextGeneration;active=loaded=dirty=busy=polling=false;draft=saved=defaults=null;
      node("camForm").replaceChildren();node("camSources").replaceChildren();message("");
    }
    const output=deviceCapability("local_camera")===true, motion=deviceCapability("ambient_camera")===true;
    if(output!==supported||motion!==motionSupported) {
      supported=output;motionSupported=motion;
      if(draft)render();
    }
    const open=visible(), needsStatus=open&&(supported||motionSupported);
    if(!needsStatus){clearInterval(statusTimer);statusTimer=null;statusController?.abort();}
    else if(statusTimer==null)statusTimer=setInterval(poll,1500);
    const entering=!active&&open;active=open;
    if(!open&&previewUntil)stopPreview();
    visibility();
    if(entering)void poll();
  }
  function bind() {
    if(!node("camSave"))return;
    node("camSave").addEventListener("click",()=>action(async()=>{if(!loaded)return;validate();stopPreview();accept(await request("/api/camera/config","PUT",forWrite(draft)));message("cam.saved");}));
    node("camReload").addEventListener("click",()=>action(async()=>{
      if(dirty&&!window.confirm(tr("discard")))return;stopPreview();accept(await request("/api/camera/config"));message("");
    }));
    node("camReset").addEventListener("click",()=>{if(!defaults||busy)return;stopPreview();draft=clone(defaults);changed();render();});
    node("camPreviewStop").addEventListener("click",stopPreview);
    node("camPreviewImage").addEventListener("load",()=>{
      const img=node("camPreviewImage");
      if(img.naturalWidth&&img.naturalHeight)node("camPreviewFrame").style.aspectRatio=img.naturalWidth+" / "+img.naturalHeight;
    });
    node("camStreamAddress").textContent=location.origin+"/api/camera/stream";
    document.addEventListener("visibilitychange",capabilitiesChanged);
    window.addEventListener("pagehide",stopPreview);
    const overlay=node("camZoneOverlay");let start;
    overlay.addEventListener("pointerdown",e=>{
      if(busy||!motionSupported||!previewUntil||!draft?.local.motion.enabled||previewId!=="local"||draft.local.motion.zones.length>=4)return;
      const r=overlay.getBoundingClientRect();start={rotation:previewRotation,x:Math.max(0,Math.min(99,Math.round((e.clientX-r.left)*100/r.width))),y:Math.max(0,Math.min(99,Math.round((e.clientY-r.top)*100/r.height)))};
      overlay.setPointerCapture(e.pointerId);
    });
    overlay.addEventListener("pointerup",e=>{
      if(!start)return;
      if(!motionSupported||!draft||!previewUntil||start.rotation!==previewRotation){start=null;return;}
      const r=overlay.getBoundingClientRect();
      const x=Math.max(0,Math.min(100,Math.round((e.clientX-r.left)*100/r.width))),y=Math.max(0,Math.min(100,Math.round((e.clientY-r.top)*100/r.height)));
      const z={x:Math.min(start.x,x),y:Math.min(start.y,y),w:Math.abs(x-start.x),h:Math.abs(y-start.y)};start=null;
      if(z.w&&z.h){draft.local.motion.zones.push(rotateZone(z,(360-previewRotation)%360));changed();renderZones();}
    });
    overlay.addEventListener("pointercancel",()=>{start=null;});
  }
  bind();
  function usesHa(id) { return id!=="local" && !!saved?.sources?.some(s=>s.id===id&&s.source==="ha"); }
  function stopHaPreview() { if(previewUntil&&usesHa(previewId))stopPreview(); }
  function sourceSupported(id) { return id!=="local"||deviceCapability("local_camera")===true; }
  return {poll,stopPreview,request,usesHa,stopHaPreview,forWrite,capabilitiesChanged,sourceSupported};
})();
