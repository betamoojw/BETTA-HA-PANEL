// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723
import assert from "node:assert/strict";
import { test } from "node:test";
import { boundEditor } from "./bound_editor.mjs";

const dhcp = { enabled: true, mode: "dhcp", address: "", netmask: "", gateway: "", dns1: "", dns2: "" };
const fullFeatures = { wifi: true, wifi_ipv4: true, ethernet_ipv4: true, wifi_ap: true };
const saved = {
  wifi: { configured: true, ssid: "synthetic", country_code: "US", ipv4: dhcp, ap: { policy: "auto", password_set: true } },
  ethernet: { ipv4: dhcp },
  ha: { setup_complete: true },
  network: { connected: false, interface: "none" },
};

function setup(features = fullFeatures, initial = saved, schema = 1) {
  const run = boundEditor({ bind: false });
  const htmlModel = {};
  function node(id, type = "text", scope = "settings") {
    const listeners = {};
    return {
      id, type, value: "", checked: false, hidden: false, disabled: false, dataset: {}, attrs: {}, style: {}, children: [],
      classList: { add() {}, remove() {}, toggle() {}, contains() { return false; } },
      append(...children) { this.children.push(...children); },
      appendChild(child) { this.children.push(child); },
      replaceChildren(...children) { this.children = children; },
      setAttribute(name, value) { this.attrs[name] = value; },
      removeAttribute(name) { delete this.attrs[name]; },
      focus() { this.focused = true; },
      closest(selector) { return selector === "#provisioningWifiPage" && scope === "provisioning" ? this : null; },
      addEventListener(kind, handler) { (listeners[kind] ||= []).push(handler); },
      fire(kind, target = this) { for (const handler of listeners[kind] || []) handler({ target }); },
    };
  }
  for (const scope of ["settings", "provisioning"]) {
    for (const suffix of ["Wifi", "Ethernet", "Apply"]) {
      const id = `${scope}Network${suffix}`;
      const root = htmlModel[id] = node(id, "text", scope);
      const fields = suffix === "Apply" ? [] : Object.keys(dhcp).map(key => {
        const field = node(key, key === "enabled" ? "checkbox" : "text", scope);
        field.dataset.networkField = key;
        return field;
      });
      const children = {};
      root.querySelectorAll = selector => selector === "[data-network-field]" ? fields : [];
      root.querySelector = selector => children[selector] ||= node(selector, "text", scope);
      root.edit = (key, value) => {
        const input = fields.find(item => item.id === key);
        input[input.type === "checkbox" ? "checked" : "value"] = value;
        root.fire(input.type === "checkbox" || key === "mode" ? "change" : "input", input);
      };
    }
  }
  for (const id of ["networkProfileTemplate", "networkApplyTemplate"]) htmlModel[id] = { content: { cloneNode: () => ({}) } };
  for (const id of ["settingsNetworkApPolicy", "settingsNetworkApPassword", "settingsNetworkApClearPassword",
    "settingsNetworkApError", "settingsNetworkApPasswordInfo", "settingsNetworkApInfo", "settingsEthernetInfo",
    "settingsNetworkOverview", "settingsNetworkDraftInfo", "settingsNetworkWifiGroup", "settingsNetworkEthernetGroup",
    "settingsNetworkApGroup", "settingsNetworkReset", "settingsWifiCredentials", "provWifiCredentials",
    "provWifiStationFields", "provisioningNetworkApPolicy", "settingsBackupMsg", "settingsBackupFile", "settingsBackupRestore"]) {
    htmlModel[id] = node(id, id.endsWith("ClearPassword") ? "checkbox" : "text");
  }
  const requests = [];
  let respond = (_path, options) => {
    if (options.method === "PUT") return { ok: true, json: async () => ({ ok: true, rebooting: false }) };
    throw new Error("Unexpected GET");
  };
  let now = 0, nextTimer = 0;
  const timers = new Map();
  Object.assign(run("globalThis"), {
    settingsFixture: structuredClone(initial),
    temporaryNodes: htmlModel,
    fetch: async (path, options) => {
      requests.push({ path, body: options.body ? JSON.parse(options.body) : null });
      return respond(path, options);
    },
    setTimeout: (fn, delay) => { const id = ++nextTimer; timers.set(id, { fn, delay }); return id; },
    clearTimeout: id => timers.delete(id),
    currentTime: () => now,
  });
  run(`
    const documentGet = document.getElementById;
    document.getElementById = id => temporaryNodes[id] || documentGet(id);
    const createNode = document.createElement;
    document.createElement = tag => ({ ...createNode(tag), textContent:"" });
    document.body = { dataset: {}, classList: { add() {}, remove() {}, toggle() {} } };
    initInspectorLayout = () => {};
    Date.now = () => globalThis.currentTime();
    el.settingsTranslationInfo.classList.contains = () => false;
    for (const key of ["provWifiScanResults", "settingsWifiScanResults", "settingsLanguage", "settingsTimezone"])
      el[key].appendChild = () => {};
    editor.i18nMap = WEB_I18N_BUILTIN.en;
    acceptDeviceVersion({ version: "synthetic", capabilities: { schema_version: ${schema}, features: ${JSON.stringify(features)} } });
    bindUi();
    loadI18nLanguage = async () => {};
    editor.settings = settingsFixture;
    networkReceiveSettings(settingsFixture);
    renderSettings();
    resetSettingsDirty();
  `);
  run("window").confirm = () => true;
  return {
    run, html: htmlModel,
    response(handler) { respond = handler; },
    requests, timers, tick(milliseconds) { now += milliseconds; },
    payloads: () => requests.filter(r => r.path === "/api/settings" && r.body).map(r => r.body),
    save: () => run("el.saveSettingsBtn.onclick()"),
    poll: () => run("refreshNetworkStatus()"),
    field(scope, iface, key) { return run(`networkDrafts.${scope}.profiles.${iface}.fields.${key}`); },
  };
}

test("independent IPv4 edits are partial, retained when disabled or switched to DHCP, and loaded back", async () => {
  const s = setup();
  const wifi = s.html.settingsNetworkWifi, eth = s.html.settingsNetworkEthernet;
  wifi.edit("mode", "static");
  wifi.edit("address", "192.0.2.10");
  wifi.edit("netmask", "255.255.255.0");
  wifi.edit("dns1", "203.0.113.53");
  eth.edit("mode", "static");
  eth.edit("address", "192.0.2.11");
  eth.edit("netmask", "255.255.255.0");
  eth.edit("enabled", false);
  assert.equal(eth.querySelector("[data-network-addressing]").hidden, true);
  assert.equal(s.field("settings", "ethernet", "address").value, "192.0.2.11");
  assert.equal(s.run("editor.settingsDirty"), true);
  await s.save();
  const [payload] = s.payloads();
  assert.deepEqual(payload.wifi, { ipv4: { mode: "static", address: "192.0.2.10", netmask: "255.255.255.0", dns1: "203.0.113.53" } });
  assert.deepEqual(payload.ethernet.ipv4, { enabled: false, mode: "static", address: "192.0.2.11", netmask: "255.255.255.0" });
  assert.equal(s.run("editor.settingsDirty"), false);

  const reloaded = setup(fullFeatures, { ...saved, wifi: { ...saved.wifi, ipv4: { ...dhcp, ...payload.wifi.ipv4 } },
    ethernet: { ipv4: { ...dhcp, ...payload.ethernet.ipv4 } } });
  reloaded.html.settingsNetworkEthernet.edit("enabled", true);
  reloaded.html.settingsNetworkWifi.edit("mode", "dhcp");
  assert.equal(reloaded.html.settingsNetworkEthernet.querySelector("[data-network-addressing]").hidden, false);
  assert.equal(reloaded.html.settingsNetworkWifi.querySelector("[data-network-static]").hidden, true);
  assert.equal(reloaded.field("settings", "wifi", "dns1").value, "203.0.113.53");
  await reloaded.save();
  assert.deepEqual(reloaded.payloads()[0].ethernet, { ipv4: { enabled: true } });
  assert.deepEqual(reloaded.payloads()[0].wifi, { ipv4: { mode: "dhcp" } });
});

test("unsupported or unknown settings are not sent; an explicit Wi-Fi opt-out keeps Ethernet usable", async () => {
  for (const [features, schema] of [[{ wifi_ipv4: "true", ethernet_ipv4: false, wifi_ap: false }, 1], [fullFeatures, 2]]) {
    const s = setup(features, saved, schema);
    s.html.settingsNetworkWifi.edit("enabled", false);
    s.html.settingsNetworkEthernet.edit("enabled", false);
    s.html.settingsNetworkApPassword.value = "synthetic-new-pass";
    await s.save();
    assert.equal(s.payloads()[0].wifi.ssid, "synthetic");
    assert.equal(s.payloads()[0].wifi.ipv4, undefined);
    assert.equal(s.payloads()[0].wifi.ap, undefined);
    assert.equal(s.payloads()[0].ethernet, undefined);
  }
  const wired = setup({ wifi: false, ethernet_ipv4: true });
  wired.html.settingsNetworkEthernet.edit("enabled", false);
  await wired.save();
  assert.equal(wired.html.settingsWifiCredentials.hidden, true);
  assert.equal(wired.payloads()[0].wifi, undefined);
  assert.deepEqual(wired.payloads()[0].ethernet.ipv4, { enabled: false });
});

test("validation uses current active fields, allows independent DNS, and focuses backend field errors", async () => {
  const s = setup();
  const wifi = s.html.settingsNetworkWifi;
  const requestError = wifi.querySelector("[data-network-field-error]");
  wifi.edit("mode", "static");
  wifi.edit("netmask", "255.0.255.0");
  await s.save();
  assert.equal(s.payloads().length, 0);
  assert.match(requestError.textContent, /contiguous subnet mask/);
  wifi.edit("netmask", "255.255.255.0");
  wifi.edit("address", "192.0.2.255");
  await s.save();
  assert.match(requestError.textContent, /usable host/);
  wifi.edit("address", "192.0.2.55");
  wifi.edit("gateway", "192.0.3.1");
  await s.save();
  assert.match(requestError.textContent, /same subnet/);
  wifi.edit("gateway", "");
  wifi.edit("dns2", "198.51.100.53");
  s.response(() => ({ ok: false, status: 400, text: async () => JSON.stringify({
    ok: false, field: "wifi.ipv4.address", error: "other_validation_code", message: "This address is reserved by the panel.",
  }) }));
  await s.save();
  assert.equal(s.payloads().length, 1);
  assert.equal(s.payloads()[0].wifi.ipv4.dns2, "198.51.100.53");
  assert.match(requestError.textContent, /IPv4 address.*reserved by the panel/);
  const address = s.field("settings", "wifi", "address");
  assert.equal(address.attrs["aria-invalid"], "true");
  assert.equal(address.focused, true);
  assert.equal(address.value, "192.0.2.55");
  wifi.edit("address", "192.0.2.56");
  assert.equal(requestError.hidden, true);
  assert.equal(address.attrs["aria-invalid"], undefined);
});

test("AP preference changes omit stored secrets, replace explicitly, and reset to generated credentials", async () => {
  const s = setup();
  const policy = s.html.settingsNetworkApPolicy, password = s.html.settingsNetworkApPassword;
  policy.value = "always";
  policy.fire("input");
  await s.save();
  assert.deepEqual(s.payloads()[0].wifi.ap, { policy: "always" });
  password.value = "really-not-ASCII-🎈";
  await s.save();
  assert.equal(s.payloads().length, 1);
  assert.match(s.html.settingsNetworkApError.textContent, /printable ASCII/);
  password.value = "synthetic-ap-pass";
  await s.save();
  assert.deepEqual(s.payloads()[1].wifi.ap, { password: "synthetic-ap-pass" });
  assert.equal(password.value, "");
  s.html.settingsNetworkReset.fire("click");
  await s.save();
  assert.deepEqual(s.payloads()[2].wifi.ap, { policy: "auto", clear_password: true });
  assert.match(s.html.settingsNetworkApPasswordInfo.textContent, /generated passphrase/);
});

test("status-only polling hides stale addresses, preserves typed fields, and distinguishes temporary scan limits", async () => {
  const s = setup(fullFeatures, { ...saved, wifi: { ...saved.wifi, scan_supported: true, scan_available: false } });
  s.run(`editor.activePane = "settings"; editor.activeSettingsSection = "settingsWifiSection"`);
  s.html.settingsNetworkWifi.edit("mode", "static");
  s.html.settingsNetworkWifi.edit("address", "198.51.100.10");
  assert.equal(s.run("el.scanWifiBtn.disabled"), true);
  assert.match(s.run("el.settingsWifiScanInfo.textContent"), /temporarily/);
  s.response((path, options) => {
    assert.equal(path, "/api/settings?network_only=1");
    assert.equal(options.cache, "no-store");
    return { ok: true, json: async () => ({
      wifi: { scan_available: true, ip: "192.0.2.12" },
      network: { connected: false, interface: "ethernet", ip: "192.0.2.77",
        wifi: { state: "failed", error: "Controller unavailable" },
        ethernet: { enabled: true, state: "disconnected", ip: "192.0.2.77", link_up: false, has_ip: false },
        ap: { state: "active", active: true, policy: "always", ssid: "Setup", ip: "192.0.2.1", channel: 6, clients: 2 } },
    }) };
  });
  await s.poll();
  assert.equal(s.field("settings", "wifi", "address").value, "198.51.100.10");
  assert.equal(s.run("editor.settingsDirty"), true);
  assert.equal(s.run("el.scanWifiBtn.disabled"), false);
  assert.match(s.run("el.settingsWifiInfo.textContent"), /Controller unavailable/);
  assert.match(s.html.settingsEthernetInfo.textContent, /Disconnected.*Link down/);
  assert.doesNotMatch(s.html.settingsEthernetInfo.textContent, /192\.0\.2\.77/);
  assert.match(s.html.settingsNetworkOverview.textContent, /No active upstream/);
  assert.match(s.html.settingsNetworkApInfo.textContent, /Setup.*192\.0\.2\.1.*Connected clients: 2/);
  s.run("editor.activePane = 'layout'; syncNetworkStatusPoll()");
  await s.poll();
  assert.equal(s.requests.length, 1);
});

test("a trial uses device confirmation, filters reconnect links, and resolves pending on rollback", async () => {
  const s = setup();
  const panel = s.html.settingsNetworkApply;
  const part = key => panel.querySelector(`[data-network-${key}]`);
  s.html.settingsNetworkWifi.edit("enabled", false);
  let action = { state: "pending", seconds_remaining: 180, reconnect: ["192.0.2.20", "192.0.2.20", "javascript:alert(1)"] };
  s.response((path, options) => {
    if (options.method === "PUT") {
      const payload = JSON.parse(options.body);
      if (payload.network_confirm) return { ok: false, status: 409, text: async () => JSON.stringify({ ok: false }) };
      if (payload.network_cancel) action = { state: "rolling_back" };
      return { ok: true, json: async () => ({ ok: true, rebooting: false, network_apply: action }) };
    }
    return { ok: true, json: async () => ({ network: { connected: false, apply: action } }) };
  });
  await s.save();
  assert.equal(panel.hidden, false);
  assert.equal(s.run("el.saveSettingsBtn.disabled"), true);
  assert.equal(s.run("editor.settingsDirty"), false);
  assert.equal(s.html.settingsNetworkDraftInfo.hidden, true);
  assert.equal(part("confirm").hidden, true);
  assert.match(part("deadline").textContent, /180 s/);
  assert.deepEqual(part("reconnect-links").children.map(link => link.href), ["http://192.0.2.20/"]);
  assert.match(part("reconnect-hint").textContent, /DHCP.*router/);
  s.tick(3000);
  s.run("renderNetworkApply()");
  assert.match(part("deadline").textContent, /177 s/);

  action = { ...action, state: "awaiting_confirmation", seconds_remaining: 176, confirmable: false };
  await s.poll();
  assert.equal(part("confirm").disabled, true);
  action.confirmable = true;
  await s.poll();
  await part("confirm").onclick();
  assert.deepEqual(s.payloads()[1], { network_confirm: true });
  assert.match(part("action-error").textContent, /not ready/);
  await part("cancel").onclick();
  assert.deepEqual(s.payloads()[2], { network_cancel: true });
  assert.match(panel.querySelector(".network-apply-title").textContent, /restoring/);
  assert.equal(part("confirm").hidden, true);
  s.html.settingsNetworkEthernet.edit("enabled", false);
  action = { state: "rolled_back", seconds_remaining: 0 };
  await s.poll();
  assert.match(panel.querySelector(".network-apply-title").textContent, /restored/);
  assert.equal(s.run("el.saveSettingsBtn.disabled"), false);
  assert.equal(s.field("settings", "wifi", "enabled").checked, false);
  assert.equal(s.field("settings", "ethernet", "enabled").checked, false);
  assert.equal(s.run("editor.settingsDirty"), true);
});

function liveTrial() {
  const apply = { state: "awaiting_confirmation", seconds_remaining: 174, confirmable: true,
    reconnect: ["192.0.2.146", "192.0.2.147"] };
  const network = { connected: true, interface: "ethernet", ip: apply.reconnect[0],
    ethernet: { enabled: true, state: "static_ready", ip: apply.reconnect[0], has_ip: true },
    wifi: { state: "dhcp_ready", ip: apply.reconnect[1], has_ip: true }, apply };
  const s = setup(fullFeatures, { ...saved, network });
  s.run("editor.activePane = 'settings'; editor.activeSettingsSection = 'settingsWifiSection'");
  const root = s.html.settingsNetworkApply;
  const part = key => root.querySelector(`[data-network-${key}]`);
  const status = (state, error = "ESP_OK") => ({ ok: true, json: async () => ({ network: { ...network,
    ethernet: { ...network.ethernet, state: state === "rolled_back" ? "dhcp_ready" : "static_ready" },
    apply: { ...apply, state, error, confirmable: state === "awaiting_confirmation" } } }) });
  return { ...s, part, status, title: () => root.querySelector(".network-apply-title").textContent };
}

test("lost cancel reply locks both actions through status recovery and never replays the PUT", async () => {
  const s = liveTrial();
  const cancel = s.part("cancel"), confirm = s.part("confirm");
  let loseReply, finishPoll;
  s.response((_path, options) => new Promise((resolve, reject) => {
    if (options.method === "PUT") loseReply = reject;
    else finishPoll = resolve;
  }));
  const action = cancel.onclick();
  await cancel.onclick();
  await confirm.onclick();
  assert.deepEqual(s.payloads(), [{ network_cancel: true }]);
  s.tick(3871); // An independent observer already saw DHCP return on COM27.
  s.tick(7000 - 3871);
  loseReply(new TypeError("Read timeout"));
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(typeof finishPoll, "function");
  assert.match(s.title(), /Checking whether/);
  assert.equal(s.part("action-error").textContent, "");
  assert.equal(cancel.disabled, true);
  assert.equal(confirm.disabled, true);
  await cancel.onclick();
  await confirm.onclick();
  finishPoll(s.status("rolled_back"));
  await action;
  assert.match(s.title(), /restored/);
  assert.equal(s.part("action-error").textContent, "");
  assert.equal(s.run("el.saveSettingsBtn.disabled"), false);
  assert.deepEqual(s.payloads(), [{ network_cancel: true }]);
});

test("an aborted cancel uses GET only across an outage, stale responses and automatic rollback", async () => {
  const s = liveTrial();
  const cancel = s.part("cancel");
  let oldResponse, putSignal;
  s.response(() => new Promise(resolve => { oldResponse = resolve; }));
  const oldPoll = s.poll();
  const revision = s.run("networkStatus.revision");
  s.response((_path, options) => {
    if (options.method !== "PUT") throw new TypeError("Link down");
    putSignal = options.signal;
    return new Promise((_, reject) => putSignal.addEventListener("abort", () => reject(putSignal.reason)));
  });
  const operation = cancel.onclick();
  s.tick(8000);
  [...s.timers.values()].find(t => t.delay === 8000).fn();
  await operation;
  assert.equal(putSignal.aborted, true);
  assert.match(s.part("action-error").textContent, /cannot reach/);
  assert.ok([...s.timers.values()].some(t => t.delay === 1500));
  oldResponse(s.status("confirmed"));
  await oldPoll;
  s.run(`networkReceiveSettings({network:{apply:{state:"idle"}}}, ${revision})`);
  assert.match(s.title(), /Checking whether/);
  s.response(() => s.status("awaiting_confirmation"));
  await s.poll();
  await cancel.onclick();
  await s.part("confirm").onclick();
  assert.equal(cancel.disabled, true);
  assert.deepEqual(s.payloads(), [{ network_cancel: true }]);
  s.response(() => s.status("rolling_back"));
  await s.poll();
  assert.match(s.title(), /restoring/);
  s.response(() => s.status("rolled_back", "ESP_ERR_TIMEOUT"));
  await s.poll();
  assert.match(s.title(), /restored/);
  assert.equal(s.part("action-error").textContent, "ESP_ERR_TIMEOUT");
  assert.equal(s.run("el.saveSettingsBtn.disabled"), false);
  assert.equal(s.requests.filter(r => !r.body).every(r => r.path === "/api/settings?network_only=1"), true);
  s.run('acceptNetworkSaveResult({ network_apply: { state: "pending", seconds_remaining: 180 } })');
  assert.equal(cancel.disabled, false);
});

test("a competing confirmation wins without a second cancellation or a stale error", async () => {
  const s = liveTrial();
  s.response((_path, options) => options.method === "PUT"
    ? { ok: false, status: 409, text: async () => JSON.stringify({ ok: false }) }
    : s.status("confirmed"));
  await s.part("cancel").onclick();
  assert.match(s.title(), /kept/);
  assert.equal(s.part("action-error").textContent, "");
  assert.equal(s.part("cancel").hidden, true);
  assert.deepEqual(s.payloads(), [{ network_cancel: true }]);
});

test("an error carrying the completed rollback is authoritative even if a later GET fails", async () => {
  const s = liveTrial();
  s.response((_path, options) => {
    if (options.method !== "PUT") throw new TypeError("Offline");
    return { ok: false, status: 409, text: async () => JSON.stringify({
      ok: false, network_apply: { state: "rolled_back", error: "ESP_OK" },
    }) };
  });
  await s.part("cancel").onclick();
  assert.match(s.title(), /restored/);
  assert.equal(s.part("action-error").textContent, "");
  assert.equal(s.part("cancel").hidden, true);
});

test("an active AP does not force provisioning, but fresh setup can apply Ethernet and confirm after reconnect", async () => {
  const s = setup();
  assert.equal(s.run(`provisioningStageForSettings({wifi:{provisioning_required:false, setup_ap_active:true}, ha:{setup_complete:true}})`), null);
  assert.equal(s.run(`provisioningStageForSettings({wifi:{provisioning_required:true}, ha:{setup_complete:true}})`), "wifi");
  assert.equal(s.run(`provisioningStageForSettings({wifi:{setup_ap_active:true}, ha:{setup_complete:true}})`), "wifi");
  assert.equal(s.run(`navigator.languages = ["zh-Hant-HK", "en"]; browserSetupLanguage()`), "zh-tw");
  s.run("showProvisioningStage('wifi', { wifi: { provisioning_required: true } })");
  s.html.provisioningNetworkEthernet.edit("mode", "static");
  s.html.provisioningNetworkEthernet.edit("netmask", "255.255.255.0");
  s.html.provisioningNetworkEthernet.edit("address", "203.0.113.9");
  s.response(() => ({ ok: true, json: async () => ({ ok: true, rebooting: false, network_apply: { state: "pending", seconds_remaining: 180 } }) }));
  await s.run("el.provWifiSaveBtn.onclick()");
  assert.equal(s.payloads()[0].wifi, undefined);
  assert.equal(s.payloads()[0].reboot, false);
  assert.equal(s.payloads()[0].ethernet.ipv4.address, "203.0.113.9");
  assert.equal(s.html.provisioningNetworkApply.hidden, false);

  const reopened = setup(fullFeatures, { ...saved, wifi: { provisioning_required: true },
    network: { connected: true, interface: "ethernet", apply: { state: "awaiting_confirmation", confirmable: true, seconds_remaining: 60 } } });
  reopened.run("showProvisioningStage('wifi', settingsFixture); globalThis.started = false; startEditor = async () => { started = true; }");
  reopened.response((_path, options) => ({ ok: true, json: async () =>
    options.method === "PUT" ? { ok: true, rebooting: false, network_apply: { state: "confirmed" } }
      : { ...saved, wifi: { provisioning_required: false }, network: { connected: true, apply: { state: "confirmed" } } } }));
  await reopened.html.provisioningNetworkApply.querySelector("[data-network-confirm]").onclick();
  await new Promise(resolve => setImmediate(resolve));
  assert.deepEqual(reopened.payloads(), [{ network_confirm: true }]);
  assert.equal(reopened.run("started"), true);
});

test("first setup can keep the management AP without supplying upstream Wi-Fi credentials", async () => {
  const s = setup({ wifi: true, wifi_ipv4: true, wifi_ap: true, ethernet_ipv4: false });
  s.run("showProvisioningStage('wifi', { wifi: { provisioning_required: true } })");
  s.html.provisioningNetworkApPolicy.value = "always";
  s.html.provisioningNetworkApPolicy.fire("change");
  s.response(() => ({ ok: true, json: async () => ({ ok: true, rebooting: false, network_apply: { state: "pending", seconds_remaining: 180 } }) }));
  await s.run("el.provWifiSaveBtn.onclick()");
  assert.deepEqual(s.payloads(), [{ wifi: { ap: { policy: "always" } }, reboot: false }]);
  assert.equal(s.html.provisioningNetworkApply.hidden, false);
});

test("a late poll after logout cannot expose trial details or issue another request", async () => {
  const s = setup();
  s.run(`editor.activePane = "settings"; editor.activeSettingsSection = "settingsWifiSection"`);
  let finish, signal;
  s.response((_path, options) => {
    signal = options.signal;
    return new Promise(resolve => { finish = resolve; });
  });
  const polling = s.poll();
  s.run("userAccess.authenticated = false; invalidateDeviceCapabilities()");
  assert.equal(signal.aborted, true);
  finish({ ok: true, json: async () => ({ network: { apply: { state: "awaiting_confirmation", confirmable: true } } }) });
  await polling;
  await s.html.settingsNetworkApply.querySelector("[data-network-confirm]").onclick();
  assert.equal(s.html.settingsNetworkApply.hidden, true);
  assert.equal(s.requests.length, 1);
});

test("backup sanitizes secrets and legacy restore omits unsupported network sections and reports them", async () => {
  const s = setup();
  const publicSettings = s.run(`settingsForBackup({
      wifi: {ssid:"demo",password:"station-secret",password_set:true,ipv4:{mode:"static",has_ip:true},
        ap:{policy:"always",password:"ap-secret",password_set:true,active:true}},
      ethernet:{ipv4:{enabled:false,mode:"dhcp",ip:"192.0.2.1"}},network:{apply:{state:"pending"}}})`);
  const backup = JSON.parse(JSON.stringify(publicSettings));
  assert.deepEqual(backup.wifi.ipv4, { mode: "static" });
  assert.deepEqual(backup.wifi.ap, { policy: "always" });
  assert.deepEqual(backup.ethernet, { ipv4: { enabled: false, mode: "dhcp" } });
  assert.doesNotMatch(JSON.stringify(backup), /secret|password|has_ip|pending/);

  for (const [features, expected] of [
    [{wifi: true}, {ssid:"demo",country_code:"DE",bssid:null}],
    [{wifi: true, wifi_ap: true, wifi_ipv4: true}, {ssid:"demo",country_code:"DE",bssid:null,ipv4:{mode:"static"},ap:{policy:"always"}}],
  ]) {
    const d = setup(features);
    const document = { format: "betta-panel-backup", settings: { ...backup, network_confirm: true,
      wifi: { ...backup.wifi, password: "station-secret", ap: { ...backup.wifi.ap, clear_password: true, password_set: false } } },
    layout: { pages: [] } };
    d.html.settingsBackupFile.files = [{ text: async () => JSON.stringify(document) }];
    d.response(path => ({ ok: true, json: async () => path === "/api/settings" && features.wifi_ap
      ? { ok: true, rebooting: false, network_apply: { state: "pending", seconds_remaining: 180 } } : { ok: true } }));
    await d.run("restoreBackup()");
    const [payload] = d.payloads();
    assert.deepEqual(payload.wifi, expected);
    assert.equal(payload.ethernet, undefined);
    assert.equal(payload.network_confirm, undefined);
    assert.match(d.html.settingsBackupMsg.textContent, /ethernet\.ipv4/);
    assert.equal(d.html.settingsBackupMsg.textContent.includes("wifi.ap"), !features.wifi_ap);
    if (features.wifi_ap) assert.match(d.html.settingsBackupMsg.textContent, /Confirm the network changes/);
  }
});
