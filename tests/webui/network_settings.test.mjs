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
      fire(kind, target = this) { for (const handler of listeners[kind] || []) handler({ target, type: kind }); },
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
    "settingsNetworkApError", "settingsNetworkApClearRow", "settingsNetworkApPasswordInfo", "settingsNetworkApInfo", "settingsEthernetInfo",
    "settingsWifiDetails", "settingsEthernetDetails", "settingsMdnsHostname", "settingsMdnsError", "settingsMdnsGroup",
    "settingsNetworkOverview", "settingsNetworkDraftInfo", "settingsNetworkWifiGroup", "settingsNetworkEthernetGroup",
    "settingsNetworkApGroup", "settingsNetworkReset", "settingsWifiCredentials", "provWifiCredentials",
    "provWifiStationFields", "provisioningNetworkApPolicy",
    "settingsBackupMsg", "settingsBackupFile", "settingsBackupRestore"]) {
    htmlModel[id] = node(id, id.endsWith("ClearPassword") ? "checkbox" : "text", id.startsWith("prov") ? "provisioning" : "settings");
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

test("mDNS shows the panel's editable default and preserves a deliberate blank after reload", async () => {
  const s = setup(fullFeatures, { ...saved, mdns_hostname: "betta-00a1b2" });
  const field = s.html.settingsMdnsHostname;
  assert.equal(field.value, "betta-00a1b2");
  assert.equal(field.disabled, false);
  await s.save();
  assert.equal(s.payloads()[0].mdns_hostname, undefined);
  field.value = "";
  field.fire("input");
  await s.save();
  assert.equal(s.payloads()[1].mdns_hostname, "");
  const reload = setup(fullFeatures, { ...saved, mdns_hostname: s.payloads()[1].mdns_hostname });
  assert.equal(reload.html.settingsMdnsHostname.value, "");
  assert.equal(reload.run("settingsForBackup(editor.settings).mdns_hostname"), "");
});

test("mDNS name saves and reloads on Wi-Fi and dual-network boards, with blank disabling it", async () => {
  for (const features of [fullFeatures, {wifi: true, wifi_ipv4: true, wifi_ap: true}]) {
    const s = setup(features, { ...saved, mdns_hostname: "" });
    assert.equal(s.html.settingsMdnsGroup.hidden, false);
    const field = s.html.settingsMdnsHostname;
    assert.equal(field.value, "");
    field.value = "Betta-55A9A8";
    field.fire("input");
    assert.equal(s.run("editor.settingsDirty"), true);
    assert.equal(s.html.settingsNetworkDraftInfo.hidden, true); // No 180-second address trial.
    await s.save();
    const [payload] = s.payloads();
    assert.equal(payload.mdns_hostname, "betta-55a9a8");
    assert.equal(payload.wifi, undefined);
    assert.equal(payload.ethernet, undefined);
    assert.equal(payload.reboot, "auto");
    assert.equal(field.value, payload.mdns_hostname);
    assert.equal(s.run("editor.settingsDirty"), false);
    await s.save();
    assert.equal(s.payloads()[1].mdns_hostname, undefined);
    const reload = setup(features, { ...saved, mdns_hostname: payload.mdns_hostname });
    reload.html.settingsNetworkReset.fire("click");
    assert.equal(reload.html.settingsMdnsHostname.value, "betta-55a9a8");
    field.value = "";
    field.fire("input");
    await s.save();
    assert.equal(s.payloads()[2].mdns_hostname, "");
    assert.equal(s.run("editor.settings.mdns_hostname"), "");
  }
});

test("mDNS validates one label before settings or backup writes and skips unsupported panels", async () => {
  const s = setup(fullFeatures, { ...saved, mdns_hostname: "room" });
  const field = s.html.settingsMdnsHostname;
  for (const name of ["-edge", "edge-", "bad name", "a.local", "http://a", "_", "墙", "a".repeat(64)]) {
    field.value = name;
    field.fire("input");
    await s.save();
    assert.equal(field.attrs["aria-invalid"], "true");
    assert.equal(s.html.settingsMdnsError.hidden, false);
    assert.equal(s.requests.length, 0);
  }
  for (const name of ["a", "a".repeat(63)]) {
    field.value = name;
    field.fire("input");
    await s.save();
    assert.equal(s.html.settingsMdnsError.hidden, true);
    assert.equal(s.payloads().at(-1).mdns_hostname, name);
    assert.equal(s.run("settingsForBackup(editor.settings).mdns_hostname"), name);
  }
  assert.throws(() => s.run('sanitizeNetworkRestore({ mdns_hostname: "http://panel" }, [])'), /invalid_hostname/);
  const legacy = setup();
  assert.equal(legacy.html.settingsMdnsGroup.hidden, true);
  assert.equal(legacy.run("settingsForBackup(editor.settings).mdns_hostname"), undefined);
  legacy.run('const skipped = [], restore = {mdns_hostname: "panel"}; sanitizeNetworkRestore(restore, skipped)');
  assert.equal(legacy.run("restore.mdns_hostname"), undefined);
  assert.equal(legacy.run("skipped[0]"), "mdns_hostname");
  legacy.html.settingsMdnsHostname.value = "unsupported";
  await legacy.save();
  assert.equal(legacy.payloads()[0].mdns_hostname, undefined);
  s.run('userAccess.role = "viewer"; syncNetworkFormVisibility()');
  assert.equal(s.html.settingsMdnsGroup.hidden, true);
});

test("a late settings read and a rolled-back network trial preserve the mDNS draft", async () => {
  const s = setup(fullFeatures, { ...saved, mdns_hostname: "before" });
  const read = reopenNetwork(s, "settings");
  await new Promise(resolve => setImmediate(resolve));
  const field = s.html.settingsMdnsHostname;
  field.value = "after";
  field.fire("input");
  s.run("releaseRead()");
  await read;
  assert.equal(field.value, "after");
  s.html.settingsNetworkApPolicy.value = "always";
  s.html.settingsNetworkApPolicy.fire("change");
  s.response(() => ({ ok: true, json: async () => ({ network_apply: { state: "pending" } }) }));
  await s.save();
  s.run("receiveNetworkStatus({ apply: { state: 'rolled_back' } })");
  assert.equal(s.run("editor.settings.mdns_hostname"), "before");
  assert.equal(field.value, "after");
  await s.save();
  assert.equal(s.payloads()[1].mdns_hostname, "after");
  s.run("receiveNetworkStatus({ apply: { state: 'confirmed' } })");
  assert.equal(s.run("editor.settings.mdns_hostname"), "after");
});

test("a network trial confirmed in another window keeps the new mDNS name across renders", async () => {
  for (const name of ["new-name", ""]) {
    const network = { connected: true, apply: { state: "awaiting_confirmation", confirmable: true } };
    const s = setup(fullFeatures, { ...saved, network, mdns_hostname: "old-name" });
    const confirmed = { connected: true, apply: { state: "confirmed" } };
    s.response(path => ({ ok: true, json: async () => path === "/api/settings"
      ? { ...saved, network: confirmed, mdns_hostname: name } : { network: confirmed } }));
    await s.poll();
    await new Promise(resolve => setImmediate(resolve));
    assert.equal(s.html.settingsMdnsHostname.value, name);
    s.run("renderSettings()");
    assert.equal(s.html.settingsMdnsHostname.value, name);
    assert.equal(s.run("settingsFormSnapshot() === editor.settingsBaseline"), true);
    assert.deepEqual(s.payloads(), []);
  }
});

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
  assert.equal(wired.field("settings", "ethernet", "enabled").checked, true);
  assert.match(wired.html.settingsNetworkEthernet.querySelector("[data-network-field-error]").textContent, /at least one network/);
  await wired.save();
  assert.equal(wired.html.settingsWifiCredentials.hidden, true);
  assert.equal(wired.payloads()[0].wifi, undefined);
  assert.equal(wired.payloads()[0].ethernet, undefined);
});

test("dual boards lock the last uplink in either order regardless of AP policy, including first setup", async () => {
  for (const scope of ["settings", "provisioning"]) for (const last of ["Wifi", "Ethernet"]) {
    const s = setup();
    if (scope === "provisioning") s.run("showProvisioningStage('wifi', settingsFixture)");
    const edit = (name, enabled) => s.html[scope + "Network" + name].edit("enabled", enabled);
    const policy = s.html[scope + "NetworkApPolicy"];
    const first = last === "Wifi" ? "Ethernet" : "Wifi";
    const field = s.field(scope, last.toLowerCase(), "enabled");
    const hint = s.html[scope + "Network" + last].querySelector("[data-network-uplink-hint]");
    assert.equal(field.disabled, false);
    edit(first, false);
    assert.equal(field.disabled, true);
    assert.equal(hint.hidden, false);
    assert.match(hint.textContent, last === "Wifi" ? /turn off Wi-Fi.*enable Ethernet/ : /turn off Ethernet.*Wi-Fi.*SSID/);
    for (const mode of ["auto", "always"]) {
      policy.value = mode;
      policy.fire("change");
      edit(last, false); // A synthetic event bypasses the browser's disabled checkbox.
      assert.equal(field.checked, true);
      assert.equal(field.disabled, true);
      assert.equal(policy.value, mode);
    }
    edit(first, true);
    assert.equal(field.disabled, false);
    assert.equal(hint.hidden, true);
    edit(first, false);
    assert.deepEqual(s.requests, []);
    if (scope === "settings") await s.save();
    else await s.run("el.provWifiSaveBtn.onclick()");
    const [payload] = s.payloads();
    assert.equal(payload[first.toLowerCase()].ipv4.enabled, false);
    assert.equal(payload[last.toLowerCase()]?.ipv4, undefined);
    assert.deepEqual(payload.wifi.ap, { policy: "always" });
  }
});

test("Wi-Fi-only boards keep Wi-Fi enabled while allowing SSID, IP and AP changes", async () => {
  const features = { wifi: true, wifi_ipv4: true, wifi_ap: true, ethernet_ipv4: false };
  const initial = { wifi: saved.wifi, ha: saved.ha };
  for (const scope of ["settings", "provisioning"]) {
    const s = setup(features, initial);
    if (scope === "provisioning") s.run("showProvisioningStage('wifi', settingsFixture)");
    const form = s.html[scope + "NetworkWifi"];
    const field = s.field(scope, "wifi", "enabled");
    assert.equal(field.disabled, true);
    assert.equal(field.checked, true);
    assert.match(form.querySelector("[data-network-uplink-hint]").textContent, /Wi-Fi only/);
    const policy = s.html[scope + "NetworkApPolicy"];
    policy.value = "always";
    policy.fire("change");
    assert.equal(field.disabled, true);
    form.edit("enabled", false);
    assert.equal(field.checked, true);
    field.checked = false;
    const save = () => scope === "settings" ? s.save() : s.run("el.provWifiSaveBtn.onclick()");
    await save();
    assert.equal(s.requests.length, 0);
    form.edit("enabled", true);
    form.edit("mode", "static");
    form.edit("address", "192.0.2.10");
    form.edit("netmask", "255.255.255.0");
    s.run(scope === "settings" ? "el.settingsWifiSsid.value = 'replacement'" : "el.provWifiSsid.value = 'replacement'");
    await save();
    const [payload] = s.payloads();
    assert.equal(payload.ethernet, undefined);
    assert.equal(payload.wifi.ipv4.enabled, undefined);
    assert.equal(payload.wifi.ssid, "replacement");
    assert.equal(payload.wifi.ipv4.address, "192.0.2.10");
    assert.equal(payload.wifi.ap.policy, "always");
    const reload = setup(features, { wifi: { ...initial.wifi, ...payload.wifi, ipv4: { ...dhcp, ...payload.wifi.ipv4 } } });
    assert.equal(reload.field("settings", "wifi", "enabled").disabled, true);
    assert.equal(reload.field("settings", "wifi", "enabled").checked, true);
    assert.equal(reload.field("settings", "wifi", "address").value, "192.0.2.10");
  }
});

test("a legacy AP-only profile can re-enable an uplink without implicit writes", async () => {
  const off = { ...dhcp, enabled: false };
  for (const wired of [true, false]) {
    const s = setup({ ...fullFeatures, ethernet_ipv4: wired }, {
      ...saved, wifi: { ...saved.wifi, ipv4: off, ap: { policy: "always" } }, ethernet: { ipv4: off },
    });
    const field = s.field("settings", "wifi", "enabled");
    assert.equal(field.checked, false);
    assert.equal(field.disabled, false);
    assert.equal(s.html.settingsWifiCredentials.hidden, true);
    assert.deepEqual(s.requests, []);
    s.html.settingsNetworkWifi.edit("enabled", true);
    assert.equal(field.disabled, true);
    assert.equal(s.html.settingsWifiCredentials.hidden, false);
    await s.save();
    assert.deepEqual(s.payloads()[0].wifi, { ipv4: { enabled: true } });
  }
});

test("Ethernet can be disabled only once Wi-Fi has an SSID, including a scan selection", async () => {
  const initial = { ...saved, wifi: { ...saved.wifi, ssid: "", configured: false, ap: { policy: "always" } } };
  for (const scope of ["settings", "provisioning"]) {
    const s = setup(fullFeatures, initial);
    if (scope === "provisioning") s.run("showProvisioningStage('wifi', settingsFixture)");
    const field = s.field(scope, "ethernet", "enabled");
    const station = scope === "settings" ? s.html.settingsWifiCredentials : s.html.provWifiStationFields;
    const prefix = scope === "settings" ? "settings" : "prov";
    const save = () => scope === "settings" ? s.save() : s.run("el.provWifiSaveBtn.onclick()");
    assert.equal(field.disabled, true);
    field.checked = false;
    await save();
    assert.equal(s.requests.length, 0);
    field.checked = true;
    const scan = s.run("el." + prefix + "WifiScanResults");
    scan.selectedOptions = [{ dataset: { ssid: "fixture" } }];
    scan.onchange();
    station.fire("change", station);
    assert.equal(field.disabled, false);
    s.run("el." + prefix + "WifiSsid.value = '  '");
    station.fire("input", station);
    assert.equal(field.disabled, true);
    scan.onchange();
    station.fire("change", station);
    s.html[scope + "NetworkEthernet"].edit("enabled", false);
    await save();
    assert.equal(s.payloads()[0].wifi.ssid, "fixture");
    assert.equal(s.payloads()[0].ethernet.ipv4.enabled, false);
  }
});

test("hidden station edits never erase or replace saved credentials in settings or first setup", async () => {
  for (const scope of ["settings", "provisioning"]) {
    const s = setup();
    if (scope === "provisioning") s.run("showProvisioningStage('wifi', settingsFixture)");
    const prefix = scope === "settings" ? "settings" : "prov";
    s.run(`el.${prefix}WifiSsid.value = "${scope === "settings" ? "" : "draft"}";
      el.${prefix}WifiPassword.value = "draft-only"; el.${prefix}WifiCountryCode.value = "";`);
    s.html[scope + "NetworkWifi"].edit("enabled", false);
    if (scope === "settings") await s.save();
    else await s.run("el.provWifiSaveBtn.onclick()");
    assert.deepEqual(s.payloads()[0].wifi, { ipv4: { enabled: false } });
  }
});

test("a dormant malformed IPv4 draft cannot hide a blocking validation error", async () => {
  const s = setup(fullFeatures, { ...saved, ethernet: { ipv4: { ...dhcp, mode: "static",
    address: "192.0.2.2", netmask: "255.255.255.0" } } });
  const eth = s.html.settingsNetworkEthernet;
  eth.edit("address", "192.0.2.");
  eth.edit("netmask", "255.0.255.0");
  eth.edit("dns2", "192.0.2.1");
  eth.edit("mode", "dhcp");
  assert.equal(s.field("settings", "ethernet", "address").value, "192.0.2.2");
  assert.equal(s.field("settings", "ethernet", "netmask").value, "255.255.255.0");
  await s.save();
  assert.deepEqual(s.payloads()[0].ethernet.ipv4, { mode: "dhcp", dns2: "192.0.2.1" });
});

test("restore checks management access after capability filtering before any writes", async () => {
  for (const features of [fullFeatures, { wifi: true, wifi_ipv4: true, wifi_ap: true }]) {
    const s = setup(features);
    const settings = { wifi: { ipv4: { enabled: false }, ap: { policy: "always" } },
      ethernet: { ipv4: { enabled: !features.ethernet_ipv4 } } };
    const backup = { format: "betta-panel-backup", layout: { pages: [] }, settings };
    s.html.settingsBackupFile.files = [{ text: async () => JSON.stringify(backup) }];
    await s.run("restoreBackup()");
    assert.match(s.html.settingsBackupMsg.textContent, features.ethernet_ipv4 ? /turn off Ethernet.*Wi-Fi.*SSID/ : /Wi-Fi only/);
    assert.deepEqual(s.requests, []);
  }
  for (const wifi of [{ ssid: null }, { ssid: " " }, { ipv4: { enabled: "false" } }]) {
    const s = setup();
    const settings = { wifi, ethernet: { ipv4: { enabled: false } } };
    const backup = { format: "betta-panel-backup", layout: { pages: [] }, settings };
    s.html.settingsBackupFile.files = [{ text: async () => JSON.stringify(backup) }];
    await s.run("restoreBackup()");
    assert.match(s.html.settingsBackupMsg.textContent, /SSID|Wi-Fi IPv4/);
    assert.deepEqual(s.requests, []);
  }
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
  assert.equal(s.html.settingsNetworkApClearRow.hidden, false);
  s.html.settingsNetworkReset.fire("click");
  await s.save();
  assert.deepEqual(s.payloads()[2].wifi.ap, { policy: "auto", clear_password: true });
  assert.match(s.html.settingsNetworkApPasswordInfo.textContent, /generated passphrase/);
  assert.equal(s.html.settingsNetworkApClearRow.hidden, true);
});

test("reset gives feedback at DHCP defaults and leaves station credentials alone", () => {
  const initial = { ...saved, wifi: { ...saved.wifi, ap: { policy: "auto", password_set: false } } };
  const s = setup(fullFeatures, initial);
  const { settingsNetworkReset: reset, settingsNetworkDraftInfo: info } = s.html;
  reset.fire("click");
  assert.equal(info.hidden, false);
  assert.match(info.textContent, /Already at defaults/);
  assert.equal(s.run("editor.settingsDirty"), false);
  s.html.settingsNetworkWifi.edit("enabled", false);
  s.html.settingsNetworkEthernet.edit("mode", "static");
  s.html.settingsNetworkEthernet.edit("address", "198.51.100.44");
  s.html.settingsNetworkApPolicy.value = "always";
  s.html.settingsNetworkApPassword.value = "discard-this-draft";
  reset.fire("click");
  assert.equal(s.run("editor.settingsDirty"), false);
  assert.equal(s.html.settingsNetworkApPolicy.value, "auto");
  assert.equal(s.html.settingsNetworkApPassword.value, "");
  assert.equal(s.html.settingsNetworkApClearPassword.checked, false);
  assert.equal(s.run("JSON.stringify(networkProfilesPayload('settings'))"), "{}");
  const credentials = `[el.settingsWifiSsid, el.settingsWifiPassword, el.settingsWifiCountryCode, el.settingsWifiBssid]`;
  s.run(`${credentials}.forEach((field, i) => field.value = ["new-station", "station-draft", "DE", "02:00:00:00:00:01"][i])`);
  reset.fire("click");
  assert.deepEqual([...s.run(`${credentials}.map(field => field.value)`)], ["new-station", "station-draft", "DE", "02:00:00:00:00:01"]);
  assert.equal(s.run("editor.settingsDirty"), true);
  assert.deepEqual(s.requests, []);
});

function reopenNetwork(s, delay) {
  s.run(`
    setActivePane = pane => { editor.activePane = pane; };
    const holdNetworkRead = new Promise(resolve => { globalThis.releaseRead = resolve; });
    loadAppVersion = async () => ${delay === "version" ? "holdNetworkRead" : "undefined"};
    apiGet = async () => {
      const old = JSON.parse(JSON.stringify(settingsFixture));
      ${delay === "settings" ? "await holdNetworkRead;" : ""}
      return old;
    };
    loadI18nLanguage = async () => ${delay === "language" ? "holdNetworkRead" : "undefined"};
  `);
  return s.run("el.settingsTabBtn.onclick()");
}

test("returning to Settings keeps collapsed network and service drafts until an explicit reload", async () => {
  const s = setup();
  s.html.settingsNetworkApPolicy.value = "always";
  s.html.settingsNetworkApPolicy.fire("change");
  s.run(`el.settingsHaToken.value = "token-draft";
         el.settingsMqttEnabled.checked = true;
         el.settingsMqttHost.value = "draft.test";
         el.settingsMqttConnection.open = false;
         updateSettingsDirty();`);
  await reopenNetwork(s, "none");
  assert.equal(s.run("el.settingsHaToken.value"), "token-draft");
  assert.equal(s.run("el.settingsMqttHost.value"), "draft.test");
  assert.equal(s.run("el.settingsMqttConnection.open"), false);
  assert.equal(s.html.settingsNetworkApPolicy.value, "always");
  assert.equal(s.run("editor.settingsDirty"), true);
  await s.run("loadSettings()");
  assert.equal(s.run("el.settingsHaToken.value"), "");
  assert.equal(s.run("editor.settingsDirty"), false);
});

test("typing a service draft while Settings opens survives version, settings and language responses", async () => {
  for (const delay of ["version", "settings", "language"]) {
    const s = setup();
    const read = reopenNetwork(s, delay);
    await new Promise(resolve => setImmediate(resolve));
    s.run(`el.settingsHaUrl.value = "wss://new.test";
           el.settingsMqttPassword.value = "mqtt-draft";
           updateSettingsDirty(); releaseRead();`);
    await read;
    assert.equal(s.run("el.settingsHaUrl.value"), "wss://new.test", delay);
    assert.equal(s.run("el.settingsMqttPassword.value"), "mqtt-draft", delay);
    assert.equal(s.run("editor.settingsDirty"), true, delay);
  }
});

test("changing language translates settings without refilling credentials or expanding closed sections", async () => {
  const s = setup();
  s.run(`el.settingsWifiPassword.value = "station-draft";
         el.settingsHaToken.value = "token-draft";
         el.settingsMqttPassword.value = "mqtt-draft";
         el.settingsHaConnection.open = false;
         el.settingsLanguage.value = "de"; updateSettingsDirty();`);
  await s.run("el.settingsLanguage.onchange()");
  assert.equal(s.run("el.settingsHaConnection.open"), false);
  await s.save();
  const [payload] = s.payloads();
  assert.equal(payload.wifi.password, "station-draft");
  assert.equal(payload.ha.access_token, "token-draft");
  assert.equal(payload.mqtt.password, "mqtt-draft");
});

test("invalid or changed service endpoints reveal the field to fix and send nothing", async () => {
  const s = setup(fullFeatures, {...saved, ha:{ws_url:"ws://ha.test",access_token_set:true},
    mqtt:{broker_host:"broker.test",password_set:true}});
  for (const [id, value, section] of [["HaUrl","bad-url","Ha"],["HaUrl","wss://other.test","Ha"],
    ["MqttHost","new.test","Mqtt"]]) {
    s.run(`el.settingsHaUrl.value = "ws://ha.test";
      el.settings${id}.value = "${value}";
      el.settings${section}Connection.open = false;`);
    await s.save();
    assert.equal(s.run(`el.settings${section}Connection.open`), true, value);
    assert.equal(s.payloads().length, 0);
  }
});

test("saving a new MQTT connection clears the draft status and does not reuse the password", async () => {
  const s = setup(fullFeatures, {...saved, mqtt:{enabled:false}});
  s.run(`el.settingsMqttEnabled.checked = true;
    el.settingsMqttEnabled.dispatchEvent(new Event("change"));
    el.settingsMqttHost.value = "broker.test";
    el.settingsMqttPassword.value = "new-draft"; updateSettingsDirty();`);
  await s.save();
  assert.notEqual(s.run("el.settingsMqttInfo.textContent"), s.run('t("layout.status.unsaved_badge")'));
  assert.equal(s.run("el.settingsMqttPassword.value"), "");
  assert.equal(s.run("editor.settingsDirty"), false);
  s.run('el.settingsMqttHost.value = "second.test"');
  await s.save();
  assert.equal(s.payloads().length, 1);
});

test("hidden Wi-Fi drafts survive a confirmed Ethernet-only trial and reopening Settings", async () => {
  const s = setup();
  s.run('el.settingsWifiSsid.value = "next"; el.settingsWifiPassword.value = "not-submitted";');
  s.html.settingsNetworkWifi.edit("enabled", false);
  s.response(() => ({ ok: true, json: async () => ({ network_apply: { state: "pending" } }) }));
  await s.save();
  assert.deepEqual(s.payloads()[0].wifi, { ipv4: { enabled: false } });
  s.run(`settingsFixture.wifi.ipv4.enabled = false;
         receiveNetworkStatus({ apply: { state: "confirmed" } });
         apiGet = async () => settingsFixture;`);
  await s.run("refreshAfterNetworkConfirmation()");
  await reopenNetwork(s, "none");
  s.html.settingsNetworkWifi.edit("enabled", true);
  assert.equal(s.run("el.settingsWifiSsid.value"), "next");
  assert.equal(s.run("el.settingsWifiPassword.value"), "not-submitted");
  await s.save();
  assert.equal(s.payloads()[1].wifi.password, "not-submitted");
});

test("a network rollback keeps service drafts and confirmation only consumes submitted credentials", async () => {
  const s = setup();
  s.html.settingsNetworkApPolicy.value = "always";
  s.html.settingsNetworkApPolicy.fire("change");
  s.run(`el.settingsHaUrl.value = "wss://next.test";
         el.settingsHaToken.value = "service-draft";
         el.settingsMqttPassword.value = "first"; updateSettingsDirty();`);
  s.response(() => ({ ok: true, json: async () => ({ network_apply: { state: "pending" } }) }));
  await s.save();
  s.run("receiveNetworkStatus({ apply: { state: 'rolled_back' } })");
  assert.equal(s.run("el.settingsHaToken.value"), "service-draft");
  assert.equal(s.run("el.settingsMqttPassword.value"), "first");
  assert.equal(s.run("editor.settingsDirty"), true);
  await s.save();
  s.run(`el.settingsMqttPassword.value = "second"; updateSettingsDirty();
         receiveNetworkStatus({ apply: { state: "confirmed" } });`);
  assert.equal(s.run("el.settingsHaToken.value"), "");
  assert.equal(s.run("editor.settings.ha.access_token_set"), true);
  assert.equal(s.run("el.settingsMqttPassword.value"), "second");
  assert.equal(s.run("editor.settingsDirty"), true);
  await s.save();
  assert.equal(s.payloads()[2].ha.access_token, undefined);
  assert.equal(s.payloads()[2].mqtt.password, "second");
});

test("reopening settings cannot undo Reset during version, settings or translation loading", async () => {
  for (const delay of ["version", "settings", "language"]) {
    const s = setup(fullFeatures, { ...saved, ethernet: { ipv4: { ...dhcp, enabled: false } } });
    const read = reopenNetwork(s, delay);
    await new Promise(resolve => setImmediate(resolve));
    s.html.settingsNetworkReset.fire("click");
    s.run("releaseRead()");
    await read;
    assert.equal(s.field("settings", "ethernet", "enabled").checked, true, delay);
    assert.equal(s.html.settingsNetworkApClearPassword.checked, true, delay);
    assert.equal(s.run("editor.settingsDirty"), true, delay);
    assert.equal(s.run("el.settingsWifiSsid.value"), "synthetic");
    assert.deepEqual(s.payloads(), []);
    s.html.settingsNetworkWifi.edit("enabled", false);
    assert.equal(s.field("settings", "ethernet", "enabled").disabled, true);
  }
});

test("a delayed settings response preserves rapid station edits and single-uplink protection", async () => {
  const s = setup({ ...fullFeatures, ethernet_ipv4: false });
  const read = reopenNetwork(s, "settings");
  await new Promise(resolve => setImmediate(resolve));
  for (const ssid of ["draft", "new-station"]) {
    s.run(`el.settingsWifiSsid.value = "${ssid}"; el.settingsWifiPassword.value = "station-draft";`);
    s.html.settingsWifiCredentials.fire("input");
  }
  s.html.settingsNetworkReset.fire("click");
  s.html.settingsNetworkApPolicy.value = "always";
  s.html.settingsNetworkApPolicy.fire("change");
  s.run("releaseRead()");
  await read;
  assert.equal(s.field("settings", "wifi", "enabled").checked, true);
  assert.equal(s.field("settings", "wifi", "enabled").disabled, true);
  assert.equal(s.html.settingsNetworkApPolicy.value, "always");
  assert.equal(s.run("el.settingsWifiPassword.value"), "station-draft");
  await s.save();
  const [payload] = s.payloads();
  assert.equal(payload.wifi.ssid, "new-station");
  assert.equal(payload.wifi.password, "station-draft");
  assert.equal(payload.ethernet, undefined);
});

test("immediate Save survives an older read even after the draft becomes clean, then reloads", async () => {
  const s = setup(fullFeatures, { ...saved, ethernet: { ipv4: { ...dhcp, enabled: false } } });
  const read = reopenNetwork(s, "settings");
  await new Promise(resolve => setImmediate(resolve));
  s.html.settingsNetworkReset.fire("click");
  s.response(() => ({ ok: true, json: async () => ({ network_apply: { state: "pending", seconds_remaining: 180 } }) }));
  await s.save();
  assert.equal(s.payloads().length, 1);
  assert.deepEqual(s.payloads()[0].wifi, { ap: { clear_password: true } });
  assert.deepEqual(s.payloads()[0].ethernet, { ipv4: { enabled: true } });
  assert.equal(s.run("editor.settingsDirty"), false);
  s.run("releaseRead()");
  await read;
  assert.equal(s.field("settings", "ethernet", "enabled").checked, true);
  assert.equal(s.html.settingsNetworkApClearPassword.checked, true);
  s.run(`
    settingsFixture.ethernet.ipv4.enabled = true;
    settingsFixture.wifi.ap.password_set = false;
    receiveNetworkStatus({ apply: { state: "confirmed" } });
  `);
  await new Promise(resolve => setImmediate(resolve));
  assert.ok(await s.run("loadSettings()"), s.run("editor.settingsLoadError"));
  assert.equal(s.field("settings", "ethernet", "enabled").checked, true);
  assert.equal(s.html.settingsNetworkApClearPassword.checked, false);
  assert.equal(s.run("el.settingsWifiSsid.value"), "synthetic");
  assert.equal(s.run("editor.settingsDirty"), false);
  assert.equal(s.payloads().length, 1);
});

test("a late confirmation refresh cannot consume Reset at saved defaults", async () => {
  const s = setup(fullFeatures, { ...saved, wifi: { ...saved.wifi, ap: { policy: "auto", password_set: false } } });
  s.run("apiGet = () => new Promise(resolve => { globalThis.finishRefresh = () => resolve(settingsFixture); })");
  const refresh = s.run("refreshAfterNetworkConfirmation()");
  s.html.settingsNetworkReset.fire("click");
  assert.equal(s.run("editor.settingsDirty"), false);
  s.run("finishRefresh()");
  await refresh;
  assert.match(s.html.settingsNetworkDraftInfo.textContent, /Already at defaults/);
  assert.equal(s.html.settingsNetworkDraftInfo.hidden, false);
  assert.deepEqual(s.payloads(), []);
});

test("an AP-only reset stays dirty after rollback and a new typed password can override it", async () => {
  const s = setup({ wifi: true, wifi_ipv4: true, wifi_ap: true });
  const { settingsNetworkReset: reset, settingsNetworkApClearPassword: clear, settingsNetworkApPassword: password } = s.html;
  reset.fire("click");
  s.response(() => ({ ok: true, json: async () => ({ network_apply: { state: "pending", seconds_remaining: 180 } }) }));
  await s.save();
  assert.deepEqual(s.payloads()[0].wifi, { ap: { clear_password: true } });
  assert.equal(s.payloads()[0].ethernet, undefined);
  s.run("receiveNetworkStatus({ apply: { state: 'rolled_back' } })");
  assert.equal(s.run("editor.settingsDirty"), true);
  assert.equal(s.html.settingsNetworkDraftInfo.hidden, false);
  assert.equal(clear.checked, true);
  await s.save();
  assert.deepEqual(s.payloads()[1].wifi, { ap: { clear_password: true } });
  clear.checked = false;
  clear.fire("input");
  password.value = "new-draft-after-save";
  password.fire("input");
  s.run("receiveNetworkStatus({ apply: { state: 'confirmed' } })");
  assert.equal(s.run("editor.settingsDirty"), true);
  assert.equal(password.value, "new-draft-after-save");
  await s.save();
  assert.deepEqual(s.payloads()[2].wifi, { ap: { password: "new-draft-after-save" } });
  assert.equal(password.value, "");
});

test("reset keeps the generated AP passphrase choice across rollback and timeout until confirmed", async () => {
  for (const cancel of [true, false]) {
    const initial = { ...saved, wifi: { ...saved.wifi, ap: { policy: "always", password_set: true } },
      ethernet: { ipv4: { ...dhcp, enabled: false, mode: "static", address: "192.0.2.42", netmask: "255.255.255.0", dns1: "192.0.2.1" } } };
    const s = setup(fullFeatures, initial);
    const { settingsNetworkReset: reset, settingsNetworkDraftInfo: info, settingsNetworkApClearPassword: clear } = s.html;
    let apply;
    s.response((_path, options) => {
      if (options.method !== "PUT") return { ok: true, json: async () => ({ network: { apply } }) };
      apply = JSON.parse(options.body).network_cancel ? { state: "rolling_back" } : { state: "pending", seconds_remaining: 180 };
      return { ok: true, json: async () => ({ ok: true, network_apply: apply }) };
    });
    reset.fire("click");
    assert.match(info.textContent, /Defaults selected.*3 minutes.*roll back/);
    assert.match(s.html.settingsNetworkApPasswordInfo.textContent, /replace.*generated/);
    assert.equal(s.requests.length, 0);
    await s.save();
    assert.deepEqual(s.payloads()[0].wifi, { ap: { policy: "auto", clear_password: true } });
    assert.deepEqual(s.payloads()[0].ethernet.ipv4, { enabled: true, mode: "dhcp", address: "", netmask: "", dns1: "" });
    assert.equal(reset.disabled, true);
    assert.equal(info.hidden, true);
    assert.equal(s.run("editor.settingsDirty"), false);
    if (cancel) await s.html.settingsNetworkApply.querySelector("[data-network-cancel]").onclick();
    else s.tick(180000);
    apply = { state: "rolled_back", error: cancel ? "ESP_OK" : "ESP_ERR_TIMEOUT" };
    await s.poll();
    assert.equal(reset.disabled, false);
    assert.equal(clear.checked, true);
    assert.equal(s.run("editor.settingsDirty"), true);
    assert.equal(s.payloads().length, cancel ? 2 : 1);
    await s.save();
    assert.deepEqual(s.payloads().at(-1).wifi, s.payloads()[0].wifi);
    assert.deepEqual(s.payloads().at(-1).ethernet, s.payloads()[0].ethernet);
    s.run("receiveNetworkStatus({ apply: { state: 'confirmed' } })");
    assert.equal(clear.checked, false);
    assert.equal(s.html.settingsNetworkApPassword.disabled, false);
    assert.equal(s.run("editor.settingsDirty"), false);
    assert.equal(s.run("JSON.stringify(networkProfilesPayload('settings'))"), "{}");
    assert.match(s.html.settingsNetworkApPasswordInfo.textContent, /panel.*generated passphrase/);
  }
});

test("connection summaries keep live status visible and clear address details when the link drops", () => {
  const s = setup();
  const details = s.html.settingsWifiDetails;
  const summary = s.run("el.settingsWifiInfo");
  const rows = () => details.children.map(item => String(item.textContent));
  s.run(`receiveNetworkStatus({ connected: true, interface: "wifi", ip: "192.0.2.5",
    wifi: { state: "dhcp_ready", link_up: true, ip: "192.0.2.5", netmask: "255.255.255.0",
      gateway: "192.0.2.1", dns1: "192.0.2.2", dns2: "0.0.0.0", mac: "02:00:00:00:00:01" } },
    { connected: true, connected_ssid: "Studio", connected_bssid: "02:00:00:00:00:02",
      connected_channel: 6, rssi_dbm: -52, password_set: true })`);
  assert.match(summary.textContent, /Ready.*Studio.*-52 dBm.*192\.0\.2\.5/);
  assert.doesNotMatch(summary.textContent, /MAC|DNS|Channel|Password|Gateway/);
  for (const value of ["255.255.255.0", "192.0.2.1", "192.0.2.2", "02:00:00:00:00:01", "02:00:00:00:00:02", "6"])
    assert.ok(rows().includes(value), value);
  assert.ok(!rows().includes("0.0.0.0"));
  const firstRow = details.children[0];
  s.run("renderNetworkStatus()");
  assert.equal(details.children[0], firstRow);
  s.run(`receiveNetworkStatus({ connected: false,
    wifi: { ...networkStatus.network.wifi, state: "disconnected", link_up: false } })`);
  assert.equal(summary.textContent, "Disconnected");
  assert.doesNotMatch(rows().join(" "), /192\.0|255\.255|BSSID|Channel/);
  assert.ok(rows().includes("02:00:00:00:00:01"));
});

test("setup and settings distinguish failed, empty and successful Wi-Fi scans without idle help", async () => {
  for (const scope of ["settings", "provisioning"]) {
    const s = setup();
    if (scope === "provisioning") s.run("showProvisioningStage('wifi', settingsFixture)");
    const ui = s.run(`getWifiScanUi("${scope}")`);
    const select = ui.resultsSelect;
    const options = [];
    select.appendChild = option => options.push(option);
    s.run("window.clearTimeout = clearTimeout");
    assert.equal(select.hidden, true);
    s.response(() => ({ ok: false, json: async () => ({ message: "Scan failed" }) }));
    await ui.scanButton.onclick();
    assert.equal(select.hidden, true);
    assert.equal(ui.info.textContent, "Scan failed");
    assert.equal(ui.info.hidden, false);
    s.response(() => ({ ok: true, json: async () => ({ items: [] }) }));
    const scanning = ui.scanButton.onclick();
    assert.match(options.at(-1).textContent, /Scanning/);
    await scanning;
    assert.equal(select.hidden, false);
    assert.match(options.at(-1).textContent, /No networks found/);
    assert.equal(ui.info.hidden, true);
    ui.countryInput.value = "AT";
    s.response(() => ({ ok: true, json: async () => ({ items: [
      { ssid: "Studio", bssid: "02:00:00:00:00:01", rssi: -72, connected: true },
      { ssid: "Studio", bssid: "02:00:00:00:00:02", rssi: -42 },
      { ssid: "" }
    ] }) }));
    options.length = 0;
    await ui.scanButton.onclick();
    assert.equal(s.requests.at(-1).path, "/api/wifi/scan?country=AT");
    assert.equal(options.filter(option => option.dataset.ssid).length, 1);
    assert.match(options.at(-1).textContent, /Studio .*?-42 dBm.*connected/);
    select.selectedOptions = [options.at(-1)];
    select.onchange();
    assert.equal(ui.ssidInput.value, "Studio");
    if (scope === "settings") assert.equal(s.run("el.settingsWifiBssid.value"), "", "choosing an SSID permits roaming");
    assert.equal(ui.info.hidden, true);
  }
});

test("refreshing scan labels keeps the chosen access point and a new SSID drops the old BSSID", async () => {
  const s = setup();
  const scan = s.run("el.settingsWifiScanResults");
  s.run(`editor.wifiScanHasRun = true;
    editor.wifiScanItems = [
      { ssid: "Studio", bssid: "02:00:00:00:00:01" },
      { ssid: "Studio", bssid: "02:00:00:00:00:02" },
      { ssid: "Guest" }
    ];`);
  scan.selectedOptions = [{ dataset: { ssid: "Studio" } }];
  scan.onchange();
  const choices = s.run("el.settingsWifiAccessPoints.children");
  assert.deepEqual(Array.from(choices, option => option.value), ["02:00:00:00:00:01", "02:00:00:00:00:02"]);
  s.run("el.settingsWifiBssid.value = el.settingsWifiAccessPoints.children[1].value; el.settingsWifiBssid.oninput()");
  s.run("editor.i18nMap = WEB_I18N_BUILTIN.de; renderWifiScanResults()");
  scan.onchange();
  assert.equal(s.run("el.settingsWifiBssid.value"), "02:00:00:00:00:02");
  scan.selectedOptions = [{ dataset: s.run("editor.wifiScanItems[2]") }];
  scan.onchange();
  assert.equal(s.run("el.settingsWifiBssid.value"), "");
  await s.save();
  assert.equal(s.payloads()[0].wifi.ssid, "Guest");
  assert.equal(s.payloads()[0].wifi.bssid, null);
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
  assert.equal(s.html.settingsEthernetInfo.textContent, "Disconnected");
  assert.ok(s.html.settingsEthernetDetails.children.some(row => row.textContent === "Link down"));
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
  assert.match(part("reconnect-hint").textContent, /DHCP.*router/);
  action.confirmable = true;
  await s.poll();
  assert.equal(part("reconnect-hint").textContent, "");
  await part("confirm").onclick();
  assert.deepEqual(s.payloads()[1], { network_confirm: true });
  assert.match(part("action-error").textContent, /not ready/);
  await part("cancel").onclick();
  assert.deepEqual(s.payloads()[2], { network_cancel: true });
  assert.match(panel.querySelector(".network-apply-title").textContent, /restoring/);
  assert.equal(part("confirm").hidden, true);
  s.html.settingsNetworkApPolicy.value = "always";
  s.html.settingsNetworkApPolicy.fire("change");
  s.html.settingsNetworkEthernet.edit("enabled", false);
  action = { state: "rolled_back", seconds_remaining: 0 };
  await s.poll();
  assert.match(panel.querySelector(".network-apply-title").textContent, /restored/);
  assert.equal(s.run("el.saveSettingsBtn.disabled"), false);
  assert.equal(s.field("settings", "wifi", "enabled").checked, false);
  assert.equal(s.field("settings", "ethernet", "enabled").checked, true);
  assert.equal(s.field("settings", "ethernet", "enabled").disabled, true);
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

test("an always-on access point cannot bypass Wi-Fi setup on a Wi-Fi-only board", async () => {
  const s = setup({ wifi: true, wifi_ipv4: true, wifi_ap: true, ethernet_ipv4: false });
  s.run("showProvisioningStage('wifi', { wifi: { provisioning_required: true } })");
  s.html.provisioningNetworkApPolicy.value = "always";
  s.html.provisioningNetworkApPolicy.fire("change");
  await s.run("el.provWifiSaveBtn.onclick()");
  assert.deepEqual(s.requests, []);
  assert.match(s.run("el.provWifiInfo.textContent"), /SSID/);
  assert.equal(s.html.provisioningNetworkApply.hidden, true);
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
