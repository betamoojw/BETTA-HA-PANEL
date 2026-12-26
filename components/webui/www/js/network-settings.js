/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 * Network settings drafts, validation, status and portable configuration.
 */
const networkProfileFeatures = { wifi: "wifi_ipv4", ethernet: "ethernet_ipv4" };
const networkIpFields = ["address", "netmask", "gateway", "dns1", "dns2"];
const networkProfileFields = ["enabled", "mode", ...networkIpFields];
const networkApInputs = { policy: "settingsNetworkApPolicy", password: "settingsNetworkApPassword",
  clear_password: "settingsNetworkApClearPassword" };
const networkWifiInputs = { ssid: "WifiSsid", country_code: "WifiCountryCode", bssid: "WifiBssid", password: "WifiPassword" };
const networkDrafts = { settings: { profiles: {} }, provisioning: { profiles: {} } };
const networkNode = id => document.getElementById(id);
const networkSupported = feature => !deviceCapabilitiesLegacy() && deviceCapability(feature) === true;
const networkEnhanced = () => [...Object.values(networkProfileFeatures), "wifi_ap"].some(networkSupported);
const networkLegacyWifiAvailable = () => deviceCapability("wifi") !== false;
const networkMdnsSupported = () => networkAdmin() && typeof networkDrafts.settings.mdns === "string";

function networkHostname(name) {
  if (typeof name !== "string" || (name && !/^[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?$/.test(name)))
    throw networkFieldError("mdns_hostname", "invalid_hostname");
  return name.toLowerCase();
}

// Status polls do not edit the form. A reset can leave the same field values,
// and Save can clear the dirty flag before a previous settings read returns.
let networkDraftRevision = 0;

function networkDraftReadRevision() {
  return settingsSaving || networkStatus.settle ? null : networkDraftRevision;
}

function networkProfileDefaults() {
  return { enabled: true, mode: "dhcp", ...Object.fromEntries(networkIpFields.map(key => [key, ""])) };
}

function networkFields(object, fields) {
  return Object.fromEntries(fields.filter(key => object && Object.hasOwn(object, key)).map(key => [key, object[key]]));
}

function networkDelta(before, after) {
  return Object.fromEntries(Object.entries(after).filter(([key, value]) => before?.[key] !== value));
}

function networkWifiValues(scope) {
  const prefix = scope === "settings" ? "settings" : "prov";
  return {
    ssid: el[prefix + "WifiSsid"]?.value.trim() || "",
    country_code: normalizeCountryCode(el[prefix + "WifiCountryCode"]?.value),
    bssid: normalizeBssid(el[prefix + "WifiBssid"]?.value) || null,
  };
}

function networkWifiChanged(scope, values = networkWifiValues(scope)) {
  return Object.keys(networkDelta(networkDrafts[scope].wifi, values)).length > 0;
}

function networkStationEnabled(scope) {
  return networkLegacyWifiAvailable() && (!networkSupported("wifi_ipv4") ||
    networkDrafts[scope].profiles.wifi?.fields.enabled.checked !== false);
}

function networkUplinkHint(iface) {
  if (!networkLegacyWifiAvailable()) return "network.no_management_path";
  if (!networkSupported("ethernet_ipv4")) return "network.wifi_required";
  return iface === "wifi" ? "network.ethernet_required" : "network.uplink_required";
}

function networkManagementError(station, ssid, wired) {
  if (!networkEnhanced() || (networkSupported("ethernet_ipv4") && wired) || (station && ssid)) return null;
  const field = station ? "wifi.ssid" :
    networkSupported("ethernet_ipv4") ? "ethernet.ipv4.enabled" : "wifi.ipv4.enabled";
  return networkFieldError(field, "no_management_path");
}

function networkDraftManagementError(scope) {
  return networkManagementError(networkStationEnabled(scope), networkWifiValues(scope).ssid,
    networkDrafts[scope].profiles.ethernet?.fields.enabled.checked);
}

function bindNetworkProfiles(scope) {
  const template = networkNode("networkProfileTemplate");
  for (const iface of Object.keys(networkProfileFeatures)) {
    const root = networkNode(scope + "Network" + (iface === "wifi" ? "Wifi" : "Ethernet"));
    if (!root || !template?.content) continue;
    root.append(template.content.cloneNode(true));
    const fields = Object.fromEntries([...root.querySelectorAll("[data-network-field]")].map(node =>
      [node.dataset.networkField, node]));
    const error = root.querySelector("[data-network-field-error]");
    error.id = root.id + "Error";
    for (const field of Object.values(fields)) field.setAttribute("aria-describedby", error.id);
    const hint = root.querySelector("[data-network-uplink-hint]");
    hint.id = root.id + "Hint";
    fields.enabled.setAttribute("aria-describedby", hint.id + " " + error.id);
    networkDrafts[scope].profiles[iface] = { root, fields, error, hint, saved: networkProfileDefaults() };
    root.addEventListener("input", networkDraftChanged);
    root.addEventListener("change", networkDraftChanged);
  }
}

function setNetworkProfile(form, profile) {
  const values = { ...networkProfileDefaults(), ...profile };
  for (const [key, field] of Object.entries(form.fields)) {
    if (key === "enabled") field.checked = values.enabled !== false;
    else field.value = key === "mode" ? (values.mode === "static" ? "static" : "dhcp") : values[key] || "";
  }
}

function readNetworkProfile(form) {
  return Object.fromEntries(Object.entries(form.fields).map(([key, field]) =>
    [key, key === "enabled" ? field.checked : (field.value || "").trim()]));
}

function fillNetworkDraft(settings, scope = "settings") {
  const draft = networkDrafts[scope];
  for (const [iface, form] of Object.entries(draft.profiles)) {
    setNetworkProfile(form, settings?.[iface]?.ipv4);
    form.saved = readNetworkProfile(form);
  }
  draft.wifi = networkWifiValues(scope);
  const ap = settings?.wifi?.ap;
  draft.apPolicy = ap?.policy === "always" ? "always" : "auto";
  const policy = networkNode(scope + "NetworkApPolicy");
  if (policy) policy.value = draft.apPolicy;
  if (scope === "settings") {
    draft.mdns = settings?.mdns_hostname;
    const hostname = networkNode("settingsMdnsHostname");
    if (hostname) hostname.value = draft.mdns || "";
    draft.apPasswordSet = ap?.password_set === true;
    const password = networkNode(networkApInputs.password), clear = networkNode(networkApInputs.clear_password);
    if (password) password.value = "";
    if (clear) clear.checked = false;
  }
  clearNetworkFieldError(scope);
  syncNetworkFormVisibility();
  renderNetworkDraftInfo();
}

function fillSettingsNetworkForm(settings) {
  const wifi = settings.wifi || {};
  el.settingsWifiSsid.value = wifi.ssid || "";
  if (el.settingsWifiCountryCode) el.settingsWifiCountryCode.value = normalizeCountryCode(wifi.country_code) || "DE";
  if (el.settingsWifiBssid) el.settingsWifiBssid.value = normalizeBssid(wifi.bssid || "");
  el.settingsWifiPassword.value = "";
  if (el.settingsWifiPassword._secret) {
    el.settingsWifiPassword._secret.editing = false;
    renderSecretField(el.settingsWifiPassword);
  }
  fillNetworkDraft(settings);
}

function networkFormFields() {
  const inputs = [];
  if (networkMdnsSupported()) inputs.push(networkNode("settingsMdnsHostname"));
  for (const [iface, form] of Object.entries(networkDrafts.settings.profiles)) {
    if (networkSupported(networkProfileFeatures[iface])) inputs.push(...Object.values(form.fields));
  }
  if (networkSupported("wifi_ap")) inputs.push(...Object.values(networkApInputs).map(networkNode).filter(Boolean));
  return inputs;
}

function resetNetworkDraft() {
  if (!networkEnhanced() || networkApplyActive()) return;
  const draft = networkDrafts.settings;
  for (const [iface, form] of Object.entries(draft.profiles)) {
    if (networkSupported(networkProfileFeatures[iface])) setNetworkProfile(form);
  }
  if (networkSupported("wifi_ap")) {
    networkNode(networkApInputs.policy).value = "auto";
    networkNode(networkApInputs.password).value = "";
    networkNode(networkApInputs.clear_password).checked = draft.apPasswordSet;
  }
  networkDraftChanged(null, true);
}

function networkProfilesPayload(scope, validate = true) {
  const payload = {};
  const active = {};
  const draft = networkDrafts[scope];
  for (const [iface, form] of Object.entries(draft.profiles)) {
    if (!networkSupported(networkProfileFeatures[iface])) continue;
    const profile = readNetworkProfile(form);
    const delta = networkDelta(form.saved, profile);
    if (profile.enabled && profile.mode === "static") active[iface] = profile;
    if (!Object.keys(delta).length) continue;
    if (validate) validateNetworkProfile(iface, profile, delta);
    payload[iface] = { ipv4: delta };
  }
  if (validate && (payload.wifi || payload.ethernet) && active.wifi?.address &&
      active.wifi.address === active.ethernet?.address) {
    throw networkFieldError(`${payload.ethernet ? "ethernet" : "wifi"}.ipv4.address`, "duplicate_address");
  }
  if (networkSupported("wifi_ap")) {
    const policy = networkNode(scope + "NetworkApPolicy")?.value;
    const password = scope === "settings" && networkNode(networkApInputs.password)?.value;
    const clear = scope === "settings" && networkNode(networkApInputs.clear_password)?.checked === true;
    const ap = {};
    if (policy && policy !== draft.apPolicy) ap.policy = policy;
    if (clear) ap.clear_password = true;
    else if (password) {
      if (validate && (password.length < 8 || password.length > 63 || /[^\x20-\x7e]/.test(password)))
        throw networkFieldError("wifi.ap.password", "invalid_password");
      ap.password = password;
    }
    if (Object.keys(ap).length) (payload.wifi ||= {}).ap = ap;
  }
  if (validate && (payload.wifi || payload.ethernet || networkStationDraftDirty(scope))) {
    const error = networkDraftManagementError(scope);
    if (error) throw error;
  }
  return payload;
}

function networkDraftAfterSave(scope, payload) {
  const draft = networkDrafts[scope];
  const previousWifi = draft.wifi;
  const previousPolicy = draft.apPolicy;
  const wifi = { ...previousWifi, ...networkFields(payload.wifi, ["ssid", "country_code", "bssid"]) };
  const profiles = Object.keys(networkProfileFeatures).map(iface => [draft.profiles[iface], payload[iface]?.ipv4])
    .filter(([form, ipv4]) => form && ipv4)
    .map(([form, ipv4]) => [form, form.saved, { ...form.saved, ...ipv4 }]);
  const apPolicy = payload.wifi?.ap?.policy;
  const apPasswordSet = payload.wifi?.ap?.clear_password === true ? false : payload.wifi?.ap?.password ? true : undefined;
  draft.wifi = wifi;
  for (const [form, , submitted] of profiles) form.saved = submitted;
  if (apPolicy) draft.apPolicy = apPolicy;
  return confirmed => {
    if (confirmed) {
      // Hidden drafts can defer the next settings read. Partial backup restores
      // need the confirmed uplinks even when that read has been skipped.
      if (scope === "settings" && editor.settings) {
        for (const iface of Object.keys(networkProfileFeatures)) {
          const ipv4 = payload[iface]?.ipv4;
          if (ipv4) {
            const saved = editor.settings[iface] ??= {};
            saved.ipv4 = { ...saved.ipv4, ...ipv4 };
          }
        }
      }
      if (payload.mdns_hostname !== undefined) {
        draft.mdns = payload.mdns_hostname;
        editor.settings.mdns_hostname = draft.mdns;
      }
      if (apPasswordSet !== undefined) draft.apPasswordSet = apPasswordSet;
    } else {
      if (draft.wifi === wifi) {
        draft.wifi = previousWifi;
        if (apPolicy) draft.apPolicy = previousPolicy;
      }
      for (const [form, previous, submitted] of profiles) {
        if (form.saved === submitted) form.saved = previous;
      }
    }
    syncNetworkFormVisibility();
    renderNetworkDraftInfo();
  };
}

function networkParseIpv4(text) {
  if (typeof text !== "string" || text !== text.trim() ||
      !/^(?:0|[1-9][0-9]{0,2})(?:\.(?:0|[1-9][0-9]{0,2})){3}$/.test(text)) return null;
  const octets = text.split(".").map(Number);
  return octets.some(octet => octet > 255) ? null : octets.reduce((ip, octet) => ip * 256 + octet, 0);
}

function networkUnicast(ip) {
  const first = ip >>> 24;
  return first !== 0 && first !== 127 && first < 224;
}

function networkHost(ip, mask) {
  const host = (ip & ~mask) >>> 0;
  return networkUnicast(ip) && host !== 0 && host !== (~mask >>> 0);
}

function networkAddressValid(key, text) {
  if (!text) return true;
  const ip = networkParseIpv4(text);
  if (key !== "netmask") return networkUnicast(ip);
  const hosts = ~ip >>> 0;
  return ip && hosts >= 3 && (hosts & (hosts + 1)) === 0;
}

function validateNetworkProfile(iface, profile, delta) {
  const active = profile.enabled && profile.mode === "static";
  const fail = (field, code) => { throw networkFieldError(`${iface}.ipv4.${field}`, code); };
  const mask = networkParseIpv4(profile.netmask);
  if (active && !mask) fail("netmask", "invalid_netmask");
  for (const key of networkIpFields) {
    if ((active || Object.hasOwn(delta, key)) && !networkAddressValid(key, profile[key]))
      fail(key, key === "netmask" ? "invalid_netmask" : "invalid_ipv4");
  }
  const ip = networkParseIpv4(profile.address);
  const gateway = networkParseIpv4(profile.gateway);
  if (active && !networkHost(ip, mask)) fail("address", "invalid_host");
  if (active && gateway && (!networkHost(gateway, mask) || gateway === ip || ((gateway ^ ip) & mask)))
    fail("gateway", "invalid_gateway");
  if (active) {
    for (const key of ["dns1", "dns2"]) {
      const dns = networkParseIpv4(profile[key]);
      if (dns && !((dns ^ ip) & mask) && !networkHost(dns, mask)) fail(key, "invalid_host");
    }
  }
}

function networkFieldError(field, code, message) {
  return Object.assign(new Error(message || code), { field, code, detail: message });
}

function networkFieldLabel(field) {
  const [iface, group, key] = field.split(".");
  if (iface === "wifi" && !group) return t("network.wifi_station");
  if (iface === "wifi" && Object.hasOwn(networkWifiInputs, group)) return t(`settings.wifi.${group}`);
  if (iface === "wifi" && group === "ap") {
    return t({ policy: "network.ap_policy", password: "network.ap_new_password",
      clear_password: "network.ap_clear_password" }[key] || "network.ap");
  }
  if (Object.hasOwn(networkProfileFeatures, iface) && (group === "ipv4" || !group)) {
    const heading = t(`network.${iface}_ipv4`);
    return networkProfileFields.includes(key) ? `${heading}: ${t(`network.${key}`)}` : heading;
  }
  return "";
}

function networkFieldErrorText(error) {
  if (error?.field === "mdns_hostname") return t("network.invalid_hostname");
  const label = networkFieldLabel(error?.field || "");
  if (!label) return "";
  const localized = ["invalid_ipv4", "invalid_netmask", "invalid_host", "invalid_gateway", "duplicate_address", "ap_subnet_conflict",
    "invalid_mode"];
  const legacy = { invalid_country: "settings.language.invalid_country", invalid_bssid: "settings.language.invalid_bssid" };
  const key = error.code === "invalid_password" ? (error.field === "wifi.ap.password" ? "network.invalid_password" : "network.invalid_station_password")
    : error.code === "no_management_path" ? (error.field === "wifi.ssid" ? "provision.wifi.required_ssid" : networkUplinkHint(error.field.split(".")[0]))
    : Object.hasOwn(legacy, error.code) ? legacy[error.code]
    : error.code === "unsupported" ? "network.state_unsupported"
    : localized.includes(error.code) ? "network." + error.code : null;
  const detail = key ? t(key) : !error.field.endsWith(".password") && typeof error.detail === "string" && error.detail
    ? error.detail : t("network.invalid_field");
  return `${label} — ${detail}`;
}

function networkFieldTarget(scope, path) {
  if (path === "mdns_hostname") return [networkNode("settingsMdnsHostname"), networkNode("settingsMdnsError")];
  const [iface, group, key] = path.split(".");
  const form = networkDrafts[scope].profiles[iface];
  if (group === "ipv4" && form) return [form.fields[key], form.error];
  if (scope === "settings" && iface === "wifi" && group === "ap") {
    return [networkNode(networkApInputs[key]), networkNode("settingsNetworkApError")];
  }
  if (iface === "wifi" && group === "ap") return [networkNode("provisioningNetworkApPolicy"), el.provWifiInfo];
  const prefix = scope === "settings" ? "settings" : "prov";
  return [el[prefix + networkWifiInputs[group]], scope === "settings" ? networkNode("settingsWifiCredentialError") : el.provWifiInfo];
}

function clearNetworkFieldError(scope) {
  const draft = networkDrafts[scope];
  if (!draft.fieldError) return;
  const [field, message] = draft.fieldError;
  field?.removeAttribute?.("aria-invalid");
  if (message && message !== el.provWifiInfo) message.hidden = true;
  if (message === el.provWifiInfo) setProvisioningInfo("wifi", "");
  draft.fieldError = null;
}

function showNetworkFieldError(error, scope = "settings") {
  const text = networkFieldErrorText(error);
  if (!text) return "";
  clearNetworkFieldError(scope);
  const [field, message] = networkFieldTarget(scope, error.field);
  if (message) {
    message.textContent = text;
    message.hidden = false;
  }
  networkDrafts[scope].fieldError = [field, message];
  if (scope === "settings" && editor.activePane === "settings" && editor.activeSettingsSection !== "settingsWifiSection")
    setActiveSettingsSection("settingsWifiSection");
  const details = field?.closest?.("details");
  if (details) details.open = true;
  field?.setAttribute?.("aria-invalid", "true");
  field?.focus?.();
  return text;
}

function syncNetworkFormVisibility() {
  const hidden = (id, value) => { const node = networkNode(id); if (node) node.hidden = value; };
  const wifi = networkLegacyWifiAvailable();
  const ethernet = networkSupported("ethernet_ipv4");
  const ap = networkSupported("wifi_ap");
  hidden("settingsNetworkWifiGroup", !wifi && !networkSupported("wifi_ipv4"));
  hidden("settingsNetworkEthernetGroup", !ethernet && !networkStatus.network?.ethernet?.enabled);
  hidden("settingsNetworkApGroup", !ap);
  hidden("settingsMdnsGroup", !networkMdnsSupported());
  hidden("settingsNetworkReset", !networkEnhanced());
  hidden("provWifiCredentials", !wifi);
  hidden("provisioningEthernetHint", !wifi || !ethernet);
  for (const [scope, draft] of Object.entries(networkDrafts)) {
    const station = networkStationEnabled(scope) && networkWifiValues(scope).ssid;
    const wired = ethernet && draft.profiles.ethernet?.fields.enabled.checked;
    for (const [iface, { root, fields, hint }] of Object.entries(draft.profiles)) {
      // Leave unchecked legacy profiles operable so the owner can restore an uplink.
      const other = iface === "wifi" ? wired : station;
      fields.enabled.disabled = fields.enabled.checked && !other;
      const needsRecovery = !station && !wired && iface === "wifi";
      hint.hidden = !fields.enabled.disabled && !needsRecovery;
      if (needsRecovery && ethernet) {
        hint.textContent = t(fields.enabled.checked ? "provision.wifi.required_ssid" : "network.no_management_path");
      } else if (fields.enabled.disabled) hint.textContent = t(networkUplinkHint(iface));
      root.querySelector("[data-network-addressing]").hidden = !fields.enabled.checked;
      root.querySelector("[data-network-static]").hidden = fields.mode.value !== "static";
    }
  }
  hidden("settingsWifiCredentials", !wifi || (networkSupported("wifi_ipv4") &&
    networkDrafts.settings.profiles.wifi?.fields.enabled.checked === false));
  hidden("provWifiStationFields", networkSupported("wifi_ipv4") &&
    networkDrafts.provisioning.profiles.wifi?.fields.enabled.checked === false);
  if (el.settingsNavButtons?.length && deviceCapability("wifi_csi") === true) {
    syncSettingsNavigation();
    if (editor.activeSettingsSection === "settingsWifiCsiSection" && !wifiCsiAvailable())
      setActiveSettingsSection("settingsWifiSection");
  }
  const clear = networkNode(networkApInputs.clear_password);
  const password = networkNode(networkApInputs.password);
  if (password) password.disabled = clear?.checked === true;
  const info = networkNode("settingsNetworkApPasswordInfo");
  const custom = networkDrafts.settings.apPasswordSet;
  hidden("settingsNetworkApClearRow", !custom);
  if (info) info.textContent = t(!custom ? "network.ap_generated" :
    clear?.checked ? "network.ap_replace" : "network.ap_custom");
  const provisionEnhanced = networkEnhanced();
  if (el.provWifiSaveBtn) el.provWifiSaveBtn.textContent = t(provisionEnhanced ? "network.apply" : "common.save_reboot");
  setTextById("provWifiTitle", wifi ? "provision.wifi.title" : "settings.nav.network");
  setTextById("provWifiSubtitle", wifi ? "provision.wifi.subtitle" : "network.ethernet_recovery");
}

function networkStationDraftDirty(scope) {
  const password = scope === "settings" ? el.settingsWifiPassword : el.provWifiPassword;
  return networkStationEnabled(scope) && (networkWifiChanged(scope) || Boolean(password?.value));
}

function renderNetworkDraftInfo(reset = false) {
  const info = networkNode("settingsNetworkDraftInfo");
  if (!info) return;
  const changed = Object.keys(networkProfilesPayload("settings", false)).length > 0;
  const station = networkStationDraftDirty("settings");
  info.hidden = !networkEnhanced() || !(reset || changed || station) || (networkApplyActive() && !editor.settingsDirty);
  info.dataset.i18nKey = reset && changed ? "network.reset_pending" :
    reset && !station ? "network.reset_default" : "network.unsaved";
  info.textContent = t(info.dataset.i18nKey);
}

function networkProvisioningDraftDirty() {
  return Object.keys(networkProfilesPayload("provisioning", false)).length > 0 || networkStationDraftDirty("provisioning");
}

function networkDraftChanged(event, reset = false) {
  const target = event?.target;
  const scope = target?.closest?.("#provisioningWifiPage") ? "provisioning" : "settings";
  clearNetworkFieldError(scope);
  const profiles = networkDrafts[scope].profiles;
  const iface = Object.keys(profiles).find(name => profiles[name].fields.enabled === target);
  if (iface && !target.checked && networkDraftManagementError(scope)) {
    target.checked = true;
    showNetworkFieldError(networkFieldError(iface + ".ipv4.enabled", "no_management_path"), scope);
  }
  if (target && event.type !== "input") {
    for (const {fields, saved} of Object.values(profiles)) {
      if (target !== fields.enabled && target !== fields.mode) continue;
      if (fields.enabled.checked && fields.mode.value === "static") continue;
      // Keep valid static entries. A malformed draft must not block Save from a hidden field.
      for (const key of networkIpFields) {
        if (!networkAddressValid(key, fields[key].value.trim())) fields[key].value = saved[key];
      }
    }
  }
  syncNetworkFormVisibility();
  if (scope === "settings") {
    networkDraftRevision++;
    updateSettingsDirty();
  }
  renderNetworkDraftInfo(reset);
}

function bindNetworkSettings() {
  bindNetworkProfiles("settings");
  bindNetworkProfiles("provisioning");
  networkNode("settingsNetworkReset")?.addEventListener("click", resetNetworkDraft);
  networkNode("settingsMdnsHostname")?.addEventListener("input", networkDraftChanged);
  networkNode("settingsWifiCredentials")?.addEventListener("input", networkDraftChanged);
  networkNode("settingsWifiCredentials")?.addEventListener("change", networkDraftChanged);
  networkNode("provWifiStationFields")?.addEventListener("input", networkDraftChanged);
  networkNode("provWifiStationFields")?.addEventListener("change", networkDraftChanged);
  for (const scope of ["settings", "provisioning"])
    networkNode(scope + "NetworkApPolicy")?.addEventListener("change", networkDraftChanged);
  for (const input of Object.values(networkApInputs).map(networkNode)) input?.addEventListener("input", networkDraftChanged);
}

function networkConnectionReady(status) {
  return status?.state ? ["static_ready", "dhcp_ready"].includes(status.state) && status.link_up !== false && status.has_ip !== false
    : status?.connected === true;
}

function networkDisplayIp(value) {
  return networkUnicast(networkParseIpv4(value)) ? value : "";
}

function networkDiagnosticError(error) {
  return typeof error === "string" && error !== "ESP_OK" ? error : "";
}

function renderNetworkInterface(iface) {
  const wifi = iface === "wifi";
  const info = networkStatus.network?.[iface] || {};
  const station = networkStatus.wifi || {};
  const summary = wifi ? el.settingsWifiInfo : networkNode("settingsEthernetInfo");
  const details = networkNode(wifi ? "settingsWifiDetails" : "settingsEthernetDetails");
  if (!summary) return;

  const ready = networkConnectionReady(info);
  const linked = wifi && (info.link_up ?? (info.state ? ready : station.connected));
  const parts = [];
  if (["unsupported", "disabled", "initializing", "disconnected", "awaiting_address",
    "dhcp_ready", "static_ready", "failed"].includes(info.state)) parts.push(t(`network.state_${info.state}`));
  else if (wifi && typeof station.connected === "boolean") {
    parts.push(`${t("settings.info.connected")}: ${t(station.connected ? "common.yes" : "common.no")}`);
  }
  if (linked) {
    parts.push(info.ssid || station.connected_ssid);
    if (Number.isFinite(station.rssi_dbm)) parts.push(`${station.rssi_dbm} dBm`);
  }
  if (ready) parts.push(networkDisplayIp(info.ip));
  parts.push(networkDiagnosticError(info.error));
  summary.textContent = parts.filter(Boolean).join(" · ") || t("network.status_unavailable");

  if (!details) return;
  const rows = [];
  function add(label, value) {
    if (value && value !== "0.0.0.0") rows.push(label, String(value));
  }
  if (typeof info.link_up === "boolean") add(t("network.interface"), t(info.link_up ? "network.link_up" : "network.link_down"));
  if (!ready && ["dhcp", "static"].includes(info.mode)) add(t("network.mode"), t(`network.${info.mode}`));
  if (ready) {
    add(t("network.netmask"), info.netmask);
    add(t("network.gateway_status"), info.gateway);
    add("DNS 1", info.dns1);
    add("DNS 2", info.dns2);
  }
  add("MAC", info.mac);
  if (linked) {
    add("BSSID", normalizeBssid(station.connected_bssid || ""));
    if (station.connected_channel > 0) add(t("settings.info.channel"), station.connected_channel);
  }
  if (wifi) {
    const yesNo = value => typeof value === "boolean" ? t(value ? "common.yes" : "common.no") : "";
    add(t("settings.info.configured"), yesNo(station.configured));
    add(t("settings.info.password_stored"), yesNo(station.password_set));
  }
  // Preserve a selection while the user copies an address between polls.
  if (details.children.length === rows.length && rows.every((value, i) => details.children[i].textContent === value)) return;
  details.replaceChildren(...rows.map((value, i) => {
    const cell = document.createElement(i % 2 ? "dd" : "dt");
    cell.textContent = value;
    return cell;
  }));
}

function renderNetworkStatus() {
  const network = networkStatus.network;
  const candidate = network?.interface;
  const selected = network?.connected === true && ["ethernet", "wifi"].includes(candidate) &&
    (!network[candidate]?.state || networkConnectionReady(network[candidate])) ? candidate : "";
  const ip = selected ? networkDisplayIp(network.ip) : "";
  const overview = networkNode("settingsNetworkOverview");
  if (overview) overview.textContent = [
    networkStatus.unreachable ? t("network.status_unreachable") : "",
    selected ? t("network.upstream", { interface: selected === "ethernet" ? t("network.ethernet") : t("network.wifi_station") })
      + (ip ? ` (${ip})` : "") : t(network ? "network.no_upstream" : "network.status_unavailable"),
  ].filter(Boolean).join(" · ");
  const ap = network?.ap;
  const apInfo = networkNode("settingsNetworkApInfo");
  if (apInfo) apInfo.textContent = ap ? [
    ["unsupported", "inactive", "active", "failed"].includes(ap.state) ? t(`network.state_${ap.state}`) : "",
    ...(ap.active === true ? [ap.ssid ? `${t("settings.wifi.ssid")}: ${ap.ssid}` : "",
      networkDisplayIp(ap.ip) ? `${t("network.address")}: ${ap.ip}` : "",
      ap.channel > 0 ? `${t("settings.info.channel")}: ${ap.channel}` : "",
      Number.isInteger(ap.clients) ? t("network.ap_clients", { count: ap.clients }) : ""] : []),
    networkDiagnosticError(ap.error),
  ].filter(Boolean).join(" · ") : t("network.status_unavailable");
  renderNetworkInterface("ethernet");
  renderNetworkInterface("wifi");
}

function networkConfigForBackup(settings) {
  const result = {};
  for (const [iface, feature] of Object.entries(networkProfileFeatures)) {
    const profile = settings[iface]?.ipv4;
    if (profile && deviceCapability(feature) !== false) result[iface] = { ipv4: networkFields(profile, networkProfileFields) };
  }
  const policy = settings.wifi?.ap?.policy;
  if (["auto", "always"].includes(policy) && deviceCapability("wifi_ap") !== false) (result.wifi ||= {}).ap = { policy };
  return result;
}

function sanitizeNetworkRestore(settings, skipped) {
  if (Object.hasOwn(settings, "mdns_hostname")) {
    if (networkMdnsSupported()) settings.mdns_hostname = networkHostname(settings.mdns_hostname);
    else {
      skipped.push("mdns_hostname");
      delete settings.mdns_hostname;
    }
  }
  const wifi = networkFields(settings.wifi, ["ssid", "country_code", "bssid"]);
  let ethernet;
  if (!networkLegacyWifiAvailable()) {
    for (const key of Object.keys(wifi)) {
      skipped.push(`wifi.${key}`);
      delete wifi[key];
    }
  }
  delete settings.network;
  delete settings.network_apply;
  delete settings.network_confirm;
  delete settings.network_cancel;
  for (const [iface, group, feature, keys] of [
    ...Object.entries(networkProfileFeatures).map(([iface, feature]) => [iface, "ipv4", feature, networkProfileFields]),
    ["wifi", "ap", "wifi_ap", ["policy"]],
  ]) {
    const values = settings[iface]?.[group];
    if (values === undefined) continue;
    if (!networkSupported(feature)) {
      skipped.push(`${iface}.${group}`);
    } else {
      if (!values || typeof values !== "object" || Array.isArray(values))
        throw networkFieldError(`${iface}.${group}`, "invalid_type");
      const fields = networkFields(values, keys);
      if (Object.hasOwn(fields, "enabled") && typeof fields.enabled !== "boolean")
        throw networkFieldError(`${iface}.${group}.enabled`, "invalid_type");
      if (!Object.keys(fields).length) continue;
      if (iface === "wifi") wifi[group] = fields;
      else ethernet = { [group]: fields };
    }
  }
  if (ethernet) settings.ethernet = ethernet;
  else delete settings.ethernet;
  if (Object.keys(wifi).length) settings.wifi = wifi;
  else delete settings.wifi;
  // Check the filtered backup against saved profiles before any layout or registry write.
  if (settings.wifi || settings.ethernet) {
    const saved = editor.settings || {};
    const station = networkLegacyWifiAvailable() && (wifi.ipv4?.enabled ?? saved.wifi?.ipv4?.enabled ?? true);
    const ssid = Object.hasOwn(wifi, "ssid") ? wifi.ssid : saved.wifi?.ssid;
    const error = networkManagementError(station, typeof ssid === "string" && ssid.trim(),
      ethernet?.ipv4?.enabled ?? saved.ethernet?.ipv4?.enabled ?? true);
    if (error) throw error;
  }
}
