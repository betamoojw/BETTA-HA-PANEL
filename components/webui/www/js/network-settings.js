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
    networkDrafts[scope].profiles[iface] = { root, fields, error, saved: networkProfileDefaults() };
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
  if (el.settingsWifiCountryCode) el.settingsWifiCountryCode.value = normalizeCountryCode(wifi.country_code) || "US";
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
  for (const [iface, form] of Object.entries(networkDrafts.settings.profiles)) {
    if (networkSupported(networkProfileFeatures[iface])) inputs.push(...Object.values(form.fields));
  }
  if (networkSupported("wifi_ap")) inputs.push(...Object.values(networkApInputs).map(networkNode).filter(Boolean));
  return inputs;
}

function resetNetworkDraft() {
  const draft = networkDrafts.settings;
  for (const [iface, form] of Object.entries(draft.profiles)) {
    if (networkSupported(networkProfileFeatures[iface])) setNetworkProfile(form);
  }
  if (networkSupported("wifi_ap")) {
    networkNode(networkApInputs.policy).value = "auto";
    networkNode(networkApInputs.password).value = "";
    networkNode(networkApInputs.clear_password).checked = draft.apPasswordSet;
  }
  networkDraftChanged();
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

function validateNetworkProfile(iface, profile, delta) {
  const active = profile.enabled && profile.mode === "static";
  const fail = (field, code) => { throw networkFieldError(`${iface}.ipv4.${field}`, code); };
  const mask = networkParseIpv4(profile.netmask);
  const hosts = ~mask >>> 0;
  const validMask = mask && hosts >= 3 && (hosts & (hosts + 1)) === 0;
  if ((active || (Object.hasOwn(delta, "netmask") && profile.netmask)) && !validMask)
    fail("netmask", "invalid_netmask");
  for (const key of ["address", "gateway", "dns1", "dns2"]) {
    if ((active || Object.hasOwn(delta, key)) && profile[key] && !networkUnicast(networkParseIpv4(profile[key])))
      fail(key, "invalid_ipv4");
  }
  const ip = networkParseIpv4(profile.address);
  const gateway = networkParseIpv4(profile.gateway);
  if (active && !networkHost(ip, mask)) fail("address", "invalid_host");
  if (active && gateway && (!networkHost(gateway, mask) || gateway === ip || ((gateway ^ ip) & mask)))
    fail("gateway", "invalid_gateway");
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
  const label = networkFieldLabel(error?.field || "");
  if (!label) return "";
  const localized = ["invalid_ipv4", "invalid_netmask", "invalid_host", "invalid_gateway", "duplicate_address", "ap_subnet_conflict",
    "no_management_path", "invalid_mode"];
  const legacy = { invalid_country: "settings.language.invalid_country", invalid_bssid: "settings.language.invalid_bssid" };
  const key = error.code === "invalid_password" ? (error.field === "wifi.ap.password" ? "network.invalid_password" : "network.invalid_station_password")
    : Object.hasOwn(legacy, error.code) ? legacy[error.code]
    : error.code === "unsupported" ? "network.state_unsupported"
    : localized.includes(error.code) ? "network." + error.code : null;
  const detail = key ? t(key) : !error.field.endsWith(".password") && typeof error.detail === "string" && error.detail
    ? error.detail : t("network.invalid_field");
  return `${label} — ${detail}`;
}

function networkFieldTarget(scope, path) {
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
  hidden("settingsNetworkTrialHint", !networkEnhanced());
  hidden("settingsNetworkReset", !networkEnhanced());
  hidden("provWifiCredentials", !wifi);
  hidden("provisioningEthernetHint", !wifi || !ethernet);
  for (const draft of Object.values(networkDrafts)) {
    for (const { root, fields } of Object.values(draft.profiles)) {
      root.querySelector("[data-network-addressing]").hidden = !fields.enabled.checked;
      root.querySelector("[data-network-static]").hidden = fields.mode.value !== "static";
    }
  }
  hidden("settingsWifiCredentials", !wifi || (networkSupported("wifi_ipv4") &&
    networkDrafts.settings.profiles.wifi?.fields.enabled.checked === false));
  hidden("provWifiStationFields", networkSupported("wifi_ipv4") &&
    networkDrafts.provisioning.profiles.wifi?.fields.enabled.checked === false);
  const clear = networkNode(networkApInputs.clear_password);
  const password = networkNode(networkApInputs.password);
  if (password) password.disabled = clear?.checked === true;
  const info = networkNode("settingsNetworkApPasswordInfo");
  if (info) info.textContent = t(networkDrafts.settings.apPasswordSet ? "network.ap_custom" : "network.ap_generated");
  const provisionEnhanced = networkEnhanced();
  if (el.provWifiSaveBtn) el.provWifiSaveBtn.textContent = t(provisionEnhanced ? "network.apply" : "common.save_reboot");
  setTextById("provWifiTitle", wifi ? "provision.wifi.title" : "settings.nav.network");
  setTextById("provWifiSubtitle", wifi ? "provision.wifi.subtitle" : "network.ethernet_recovery");
}

function renderNetworkDraftInfo() {
  const info = networkNode("settingsNetworkDraftInfo");
  if (info) info.hidden = !(networkEnhanced() && (Object.keys(networkProfilesPayload("settings", false)).length ||
    (networkLegacyWifiAvailable() && (networkWifiChanged("settings") || el.settingsWifiPassword?.value))));
}

function networkProvisioningDraftDirty() {
  return Object.keys(networkProfilesPayload("provisioning", false)).length > 0 ||
    (networkLegacyWifiAvailable() && (networkWifiChanged("provisioning") || Boolean(el.provWifiPassword?.value)));
}

function networkDraftChanged(event) {
  const scope = event?.target?.closest?.("#provisioningWifiPage") ? "provisioning" : "settings";
  clearNetworkFieldError(scope);
  syncNetworkFormVisibility();
  if (scope === "settings") updateSettingsDirty();
  renderNetworkDraftInfo();
}

function bindNetworkSettings() {
  bindNetworkProfiles("settings");
  bindNetworkProfiles("provisioning");
  networkNode("settingsNetworkReset")?.addEventListener("click", resetNetworkDraft);
  networkNode("settingsWifiCredentials")?.addEventListener("input", networkDraftChanged);
  networkNode("settingsWifiCredentials")?.addEventListener("change", networkDraftChanged);
  networkNode("provWifiCredentials")?.addEventListener("input", () => clearNetworkFieldError("provisioning"));
  networkNode("provisioningNetworkApPolicy")?.addEventListener("change", () => clearNetworkFieldError("provisioning"));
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

function networkInterfaceStatus(info) {
  if (!info) return "";
  const state = ["unsupported", "disabled", "initializing", "disconnected", "awaiting_address",
    "dhcp_ready", "static_ready", "failed"].includes(info.state) ? t(`network.state_${info.state}`) : "";
  const parts = [state];
  if (typeof info.link_up === "boolean") parts.push(t(info.link_up ? "network.link_up" : "network.link_down"));
  const ready = networkConnectionReady(info);
  if (!ready && ["dhcp", "static"].includes(info.mode)) parts.push(t(`network.${info.mode}`));
  if (ready) {
    for (const key of ["ip", "netmask", "gateway", "dns1", "dns2"]) {
      if (info[key] && info[key] !== "0.0.0.0") parts.push(`${t(`network.${key === "ip" ? "address" : key}`)}: ${info[key]}`);
    }
  }
  if (info.mac) parts.push(`MAC: ${info.mac}`);
  parts.push(networkDiagnosticError(info.error));
  return parts.filter(Boolean).join(" · ");
}

function renderNetworkStatus() {
  const network = networkStatus.network;
  const wifi = networkStatus.wifi || {};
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
    ["auto", "always"].includes(ap.policy) ? t(`network.ap_${ap.policy}`) : "",
    ...(ap.active === true ? [ap.ssid ? `${t("settings.wifi.ssid")}: ${ap.ssid}` : "",
      networkDisplayIp(ap.ip) ? `${t("network.address")}: ${ap.ip}` : "",
      ap.channel > 0 ? `${t("settings.info.channel")}: ${ap.channel}` : "",
      Number.isInteger(ap.clients) ? t("network.ap_clients", { count: ap.clients }) : ""] : []),
    networkDiagnosticError(ap.error),
  ].filter(Boolean).join(" · ") : t("network.status_unavailable");
  const wired = networkNode("settingsEthernetInfo");
  if (wired) wired.textContent = networkInterfaceStatus(network?.ethernet) || t("network.status_unavailable");
  if (el.settingsWifiInfo) {
    const linked = network?.wifi?.link_up ?? wifi.connected;
    el.settingsWifiInfo.textContent = [
      networkInterfaceStatus(network?.wifi),
      typeof wifi.configured === "boolean" ? `${t("settings.info.configured")}: ${t(wifi.configured ? "common.yes" : "common.no")}` : "",
      typeof wifi.connected === "boolean" && !network?.wifi?.state ? `${t("settings.info.connected")}: ${t(wifi.connected ? "common.yes" : "common.no")}` : "",
      typeof wifi.password_set === "boolean" ? `${t("settings.info.password_stored")}: ${t(wifi.password_set ? "common.yes" : "common.no")}` : "",
      linked ? network?.wifi?.ssid || wifi.connected_ssid || "" : "",
      linked && Number.isFinite(wifi.rssi_dbm) ? `${wifi.rssi_dbm} dBm` : "",
      linked ? normalizeBssid(wifi.connected_bssid || "") : "",
      linked && wifi.connected_channel > 0 ? `${t("settings.info.channel")}: ${wifi.connected_channel}` : "",
    ].filter(Boolean).join(" · ") || t("network.status_unavailable");
  }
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
      if (!Object.keys(fields).length) continue;
      if (iface === "wifi") wifi[group] = fields;
      else ethernet = { [group]: fields };
    }
  }
  if (ethernet) settings.ethernet = ethernet;
  else delete settings.ethernet;
  if (Object.keys(wifi).length) settings.wifi = wifi;
  else delete settings.wifi;
}
