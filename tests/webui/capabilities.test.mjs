// SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
import test from "node:test";
import assert from "node:assert/strict";
import { loadEditor } from "./load_editor.mjs";
import { boundEditor } from "./bound_editor.mjs";

test("Waveshare S3 type shows the detected PCB family, independently of silicon and OTA identity", async () => {
  const {run} = loadEditor();
  run(`el.boardLabel = {}; el.boardLabelValue = {}; loadOtaStatus = () => {};
    globalThis.versionInfo = {project:"betta-ha-panel-s3-ws4", board:"Waveshare ESP32-S3-Touch-LCD-4",
      silicon:{chip_revision_text:"v0.2"}};
    apiGet = async () => versionInfo;`);
  for (const revision of ["V1", "V2/V3", "V4", undefined]) {
    run(`versionInfo.board_revision = ${JSON.stringify(revision)}`);
    await run("loadAppVersion()");
    const suffix = revision ? " " + revision : "";
    assert.equal(run("el.boardLabel.hidden"), false);
    assert.equal(run("el.boardLabelValue.textContent"), '4" (Waveshare S3)' + suffix);
    assert.equal(run("el.boardLabel.title"), "Waveshare ESP32-S3-Touch-LCD-4" + suffix);
    assert.equal(run("editor.appProject"), "betta-ha-panel-s3-ws4");
  }
  run('versionInfo = {project:"betta-ha-panel", board:"Waveshare LCD-4B"}');
  await run("loadAppVersion()");
  assert.equal(run("el.boardLabelValue.textContent"), '4" (Waveshare)');
  run("apiGet = async () => { throw new Error('offline'); }");
  await run("loadAppVersion()");
  assert.equal(run("el.boardLabel.hidden"), true);
  assert.equal(run("el.boardLabel.title"), "");
});

test("late version responses, logout and unsupported schemas cannot re-enable optional hardware", async () => {
  const {run} = loadEditor();
  run(`globalThis.pending = [];
    apiGet = () => new Promise(resolve => pending.push(resolve));
    loadOtaStatus = () => {};
    globalThis.older = loadAppVersion();
    globalThis.newer = loadAppVersion();
    pending[1]({project:"unknown-board", capabilities:{schema_version:1, features:{sound:false, local_camera:false}}});`);
  await run("newer");
  run('pending[0]({project:"old",capabilities:{schema_version:1,features:{sound:true,local_camera:true}}})');
  await run("older");
  assert.equal(run('deviceCapability("sound")'), false);
  assert.equal(run('editor.appProject'), "unknown-board");
  for (const manifest of [null, {schema_version:2, features:{sound:true}}, {schema_version:1,features:[]}]) {
    run(`acceptDeviceVersion({project:"betta-ha-panel-86-v1",capabilities:${JSON.stringify(manifest)}});
      setLegacyDeviceCapabilities({sound:true});`);
    assert.equal(run('deviceCapability("sound")'), null);
    assert.equal(run('deviceCapability("local_relay")'), null);
  }
  run('globalThis.afterLogout = loadAppVersion(); userAccess.authenticated = false; invalidateDeviceCapabilities(); pending[2]({project:"late",capabilities:{schema_version:1,features:{sound:true}}})');
  await run("afterLogout");
  assert.equal(run('deviceCapability("sound")'), null);
});

test("version discovery failure leaves shared settings accessible, and retry restores optional navigation", async () => {
  const {run} = loadEditor();
  run(`const retry = {hidden:true}; document.getElementById = id => id === "deviceCapabilityRetry" ? retry : null;
    loadOtaStatus = () => {}; apiGet = async () => { throw new SyntaxError("invalid JSON"); };`);
  await run("loadAppVersion()");
  assert.equal(run("retry.hidden"), false);
  assert.equal(run('activeSettingsNavItem("settingsCameraSection").sectionId'), "settingsCameraSection");
  assert.equal(run('activeSettingsNavItem("settingsSoundSection").sectionId'), "settingsDeviceSection");
  run('apiGet = async () => ({version:"new",capabilities:{schema_version:1,features:{sound:true}}})');
  await run("loadAppVersion()");
  assert.equal(run("retry.hidden"), true);
  assert.equal(run('activeSettingsNavItem("settingsSoundSection").sectionId'), "settingsSoundSection");
});

const displayFields = ["auto_brightness", "presence_wake", "night_presence_wake", "presence_sensitivity"];
for (const [variant, sound, ambient, automaticRotation, voice, io] of [
  ["panel4",true,false,false,false,false], ["panel86-v1",true,false,false,true,true],
  ["panel86-v3",true,false,false,true,true], ["panel10",false,true,false,true,false],
  ["paneljc",false,true,false,false,false], ["paneljc-v2",false,true,false,false,false],
  ["tab5",true,true,true,false,false], ["panels3",false,false,false,false,false],
  ["panels3-ws4",false,false,false,false,false],
]) {
  test(`${variant} serializes slider changes and the Save button with the advertised features`, async () => {
    const run = boundEditor();
    const features = {sound, auto_brightness:ambient, presence_detection:ambient, auto_rotation:automaticRotation,
      rotation:true, voice_assistant:voice, local_relay:io, rs485:io};
    run(`globalThis.actions = [];
      acceptDeviceVersion({project:"synthetic",capabilities:{schema_version:1,features:${JSON.stringify(features)},limits:{relay_count:${io ? 2 : 0}}}});
      globalThis.timer = null; setTimeout = callback => { timer=callback; return 1; };
      fetch = async (url,opts) => { actions.push({url, method:opts.method, body:JSON.parse(opts.body)});
        return {ok:true, json:async () => ({ok:true,rebooting:false})}; };
      realHardwareBinder();
      el.settingsWifiCountryCode.value="US";
      el.settingsHardwareActiveBrightness.value="51";
      el.settingsHardwarePresenceSensitivity.value="7";
      el.settingsHardwareAutoBrightness.checked=false;
      el.settingsHardwarePresenceWake.checked=false;
      el.settingsHardwareActiveBrightness.dispatchEvent(new Event("input"));`);
    await run("timer()");
    await run("el.saveSettingsBtn.onclick()");
    const requests = JSON.parse(run("JSON.stringify(actions)"));
    assert.deepEqual(requests.map(r => [r.url,r.method,r.body.reboot]), [
      ["/api/settings","PUT",false], ["/api/settings","PUT","auto"]]);
    for (const {body:{hardware}} of requests) {
      assert.equal(hardware.active_brightness, 51);
      for (const key of displayFields) assert.equal(Object.hasOwn(hardware,key), ambient, key);
      if (ambient) {
        assert.equal(hardware.presence_wake, false);
        assert.equal(hardware.presence_sensitivity, 7);
      }
      for (const key of ["sound_volume","sound_night_mute","sound_enabled"])
        assert.equal(Object.hasOwn(hardware,key),sound,key);
      assert.equal(Object.hasOwn(hardware,"auto_rotation"),automaticRotation);
    }
    assert.equal(run('deviceCapabilityLimit("relay_count")'), io ? 2 : 0);
    assert.equal(run('activeSettingsNavItem("settingsXiaozhiSection").sectionId === "settingsXiaozhiSection"'), voice);
    run("userAccess.role = 'installer'; applyCapabilityVisibility()");
    assert.equal(run('activeSettingsNavItem("settingsXiaozhiSection").sectionId'), "settingsThemeSection");
  });
}

test("navigation and controls are hidden on loss of support and a visible section replaces the active one", () => {
  const {run} = loadEditor();
  run(`globalThis.button = {dataset:{settingsSection:"settingsSoundSection"}, classList:{toggle(){}},setAttribute(){}};
    globalThis.group = {dataset:{requiresCapability:"auto_brightness presence_detection"}};
    document.querySelectorAll = s => s==="[data-requires-capability]" ? [group] : [];
    el.settingsNavButtons=[button];
    acceptDeviceVersion({capabilities:{schema_version:1,features:{sound:true,presence_detection:true}}});
    setActiveSettingsSection("settingsSoundSection");`);
  assert.equal(run("button.hidden || group.hidden"), false);
  run("acceptDeviceVersion({capabilities:{schema_version:1,features:{sound:false,presence_detection:false}}})");
  assert.equal(run("button.hidden && group.hidden"), true);
  assert.equal(run("editor.activeSettingsSection"), "settingsDeviceSection");
});
