// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
import assert from "node:assert/strict";
import { test } from "node:test";
import { boundEditor } from "./bound_editor.mjs";

test("Wi-Fi setup leaves theme requests until the editor opens", async () => {
  const reset = {};
  const run = boundEditor({bind: false, elements: {settingsThemeResetBtn: reset}});
  run(`
    globalThis.steps = [];
    for (const name of ["bindUi", "setStatus", "setProvisioningVisible", "setActivePane",
        "loadLayout", "loadEntities", "refreshStates", "loadEnergyPreview"]) globalThis[name] = () => {};
    window.setInterval = () => {};
    themeLoadAndRender = async () => steps.push("themes");
    loadOtaStatus = async () => steps.push("ota");
    loadAppVersion = async () => steps.push("version");
    loadSettingsForBootstrap = async () => ({wifi: {provisioning_required: true, configured: true}});
    showProvisioningStage = stage => steps.push(stage);
  `);
  await run("bootstrap()");
  assert.equal(typeof reset.onclick, "function");
  assert.deepEqual([...run("steps")], ["version", "wifi"]);
  await run("startEditor()");
  await run("startEditor()");
  assert.deepEqual([...run("steps")], ["version", "wifi", "themes", "ota"]);
});

test("hidden device details do not keep reading /api/version under Wi-Fi setup", async () => {
  const run = boundEditor({bind: false, elements: {settingsDeviceSection: {offsetParent: null}}});
  run(`
    globalThis.reads = [];
    globalThis.fetch = async path => { reads.push(path); return {ok:false}; };
  `);
  await run("refreshDeviceStatus()");
  assert.equal(run("reads.length"), 0);
  await run("el.settingsDeviceSection.offsetParent = {}; refreshDeviceStatus()");
  assert.deepEqual([...run("reads")], ["/api/version"]);
});

test("a lost session response offers reload without entering setup or signing in", async () => {
  const run = boundEditor({bind: false, elements: {userLoginForm: {}, userLogin: {}}});
  run(`
    globalThis.steps = [];
    for (const fn of ["userTranslate", "userInstallFetch", "usersBind", "licenseWarningStart"])
      globalThis[fn] = () => {};
    userAccess = {authenticated: false};
    document.body = {dataset:{}};
    setTimeout = fn => { Promise.resolve().then(fn); return fn; };
    clearTimeout = () => {};
    globalThis.fetch = (url, {signal}) => new Promise((_, reject) => {
      steps.push(url);
      signal.addEventListener("abort", () => reject(new Error("aborted")));
    });
    showBootError = () => steps.push("reload");
    userShowLogin = () => steps.push("login");
    bootstrap = () => steps.push("editor");
  `);
  await run("userBootstrap()");
  assert.equal(run("userAccess.authenticated"), false);
  assert.deepEqual([...run("steps")], ["/api/auth/session", "reload"]);

  run(`
    steps.length = 0;
    setTimeout = () => 0;
    userShowLogin = message => steps.push(message);
    globalThis.fetch = async () => ({status: 503, ok: false, json: async () => ({})});
  `);
  await run("userBootstrap()");
  assert.equal(run("userAccess.authenticated"), false);
  assert.deepEqual([...run("steps")], [run('t("users.unavailable")')]);
});

test("a lost translation response leaves the Wi-Fi form in the built-in language", async () => {
  const run = boundEditor({bind: false});
  run(`
    editor.languageCatalog = [{code:"en"}];
    for (const fn of ["applyWebTranslations", "themePopulateSelect", "themeRenderColorGrid", "themeSyncEditFields",
        "themeRenderPreview", "renderLanguageOptions"]) globalThis[fn] = () => {};
    globalThis.fetch = (url, {signal}) => new Promise((_, reject) => {
      globalThis.requestSignal = signal;
      signal.addEventListener("abort", () => reject(new Error("aborted")));
    });
    setTimeout = fn => { globalThis.cancel = fn; return fn; };
    clearTimeout = () => {};
  `);
  const pending = run('withBootTimeout(signal => loadI18nLanguage("zh-cn", false, signal))');
  run("cancel()");
  await pending;
  assert.equal(run("requestSignal.aborted"), true);
  assert.equal(run("editor.i18nLanguage"), "zh-cn");
  assert.equal(run('editor.i18nMap["boot_error.title"] === WEB_I18N_BUILTIN["zh-cn"]["boot_error.title"]'), true);
});

test("a stalled setup settings read is aborted before the next attempt", async () => {
  const run = boundEditor({bind: false});
  run(`
    globalThis.attempts = 0;
    globalThis.timers = new Map();
    setTimeout = (fn, ms) => { timers.set(fn, ms); return fn; };
    clearTimeout = handle => timers.delete(handle);
    for (const name of ["renderSettings", "resetSettingsDirty", "renderRestoreNotice", "loadI18nLanguage",
        "networkReceiveSettings", "receiveTimezoneClock", "haStateChanged"]) globalThis[name] = () => {};
    globalThis.fetch = async (url, {signal}) => {
      if (url !== "/api/settings") throw new Error(url);
      ++attempts;
      if (attempts === 1) return new Promise((resolve, reject) => {
        globalThis.firstSignal = signal;
        signal?.addEventListener("abort", () => reject(new Error("aborted")));
      });
      return {ok: true, json: async () => ({wifi: {provisioning_required: true}})};
    };
    globalThis.fireNext = () => {
      const [fn] = timers.keys();
      timers.delete(fn);
      fn();
    };
  `);
  const pending = run("loadSettingsForBootstrap()");
  assert.equal(run("firstSignal.aborted"), false);
  assert.deepEqual([...run("timers.values()")], [10000]);
  run("fireNext()");
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(run("firstSignal.aborted"), true);
  run("fireNext()");
  assert.equal((await pending).wifi.provisioning_required, true);
  assert.equal(run("attempts"), 2);
  assert.equal(run("timers.size"), 0);
});
