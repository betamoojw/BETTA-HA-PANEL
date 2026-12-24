/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * First-run Wi-Fi and Home Assistant setup and the shared network scanner.
 */
function setProvisioningVisible(visible) {
  if (el.provisioningRoot) {
    el.provisioningRoot.classList.toggle("hidden", !visible);
  }
  if (el.editorShell) {
    el.editorShell.classList.toggle("hidden", visible);
  }
  renderNetworkApply();
  syncNetworkStatusPoll();
}

function provisioningStageForSettings(settings) {
  const wifi = settings?.wifi || {};
  const haConfigured = Boolean(settings?.ha?.configured);
  const wifiRequired = Object.hasOwn(wifi, "provisioning_required") ? wifi.provisioning_required === true
    : wifi.setup_ap_active || (!wifi.configured && !settings?.network?.connected);
  if (wifiRequired) return "wifi";
  if (!haConfigured && !settings?.ha?.setup_complete) return "ha";
  return null;
}

function showProvisioningStage(stage, settings) {
  if (!stage) {
    editor.provisioningStage = null;
    setProvisioningVisible(false);
    return false;
  }

  editor.provisioningStage = stage;
  const wifi = settings?.wifi || {};
  const ha = settings?.ha || {};

  if (el.provisioningWifiPage) {
    el.provisioningWifiPage.classList.toggle("hidden", stage !== "wifi");
  }
  if (el.provisioningHaPage) {
    el.provisioningHaPage.classList.toggle("hidden", stage !== "ha");
  }
  if (el.bootErrorPage) el.bootErrorPage.classList.add("hidden");
  setProvisioningVisible(true);

  if (el.provWifiSsid) {
    el.provWifiSsid.value = wifi.ssid || "";
  }
  if (el.provWifiCountryCode) {
    // A configured panel keeps its country; a new one starts with the browser's region.
    el.provWifiCountryCode.value = (wifi.configured && normalizeCountryCode(wifi.country_code)) || browserCountryCode();
  }
  if (el.provWifiPassword) {
    el.provWifiPassword.value = "";
    el.provWifiPassword.type = "password";
  }
  if (el.provWifiShowPassword) {
    el.provWifiShowPassword.checked = false;
  }
  if (el.provHaUrl) {
    el.provHaUrl.value = ha.ws_url || "";
  }
  if (el.provHaToken) {
    el.provHaToken.value = "";
    el.provHaToken.type = "password";
  }
  if (el.provHaShowToken) {
    el.provHaShowToken.checked = false;
  }

  fillNetworkDraft(settings, "provisioning");
  syncWifiScanState(wifi);
  renderWifiScanResults("provisioning");

  setProvisioningInfo(
    stage,
    stage === "wifi"
      ? t(networkLegacyWifiAvailable() ? "provision.wifi.hint" : "network.ethernet_recovery")
      : t("provision.ha.hint")
  );
  return true;
}

function syncWifiScanState(wifi) {
  const supported = networkLegacyWifiAvailable() && wifi?.scan_supported !== false;
  const available = supported && wifi?.scan_available !== false;
  const changed = supported !== editor.wifiScanSupported || available !== editor.wifiScanAvailable;
  editor.wifiScanSupported = supported;
  editor.wifiScanAvailable = available;
  for (const scope of ["settings", "provisioning"]) {
    const ui = getWifiScanUi(scope);
    if (ui.scanButton) ui.scanButton.disabled = !available || editor.wifiScanInProgress;
    if (ui.resultsSelect) ui.resultsSelect.disabled = !supported || editor.wifiScanInProgress;
    if (changed) renderWifiScanResults(scope);
    if (!supported) setWifiScanInfo(t("network.scan_unsupported"), false, scope);
    else if (!available) setWifiScanInfo(t("network.scan_busy"), false, scope);
    else if (changed) setWifiScanInfo("", false, scope);
  }
}

// Picking an SSID permits roaming. Only the optional BSSID field pins the panel to a specific access point.
function renderWifiAccessPoints() {
  const list = el.settingsWifiAccessPoints;
  if (!list) return;
  const ssid = el.settingsWifiSsid.value.trim();
  const options = [];
  for (const item of editor.wifiScanItems) {
    if (item?.ssid !== ssid) continue;
    const bssid = normalizeBssid(item.bssid);
    if (!bssid) continue;
    const option = document.createElement("option");
    option.value = bssid;
    if (Number.isFinite(item.rssi)) option.label = item.rssi + " dBm";
    options.push(option);
  }
  list.replaceChildren(...options);
}

function renderWifiScanResults(scope = "settings") {
  const ui = getWifiScanUi(scope);
  const select = ui.resultsSelect;
  if (!select) return;

  if (scope === "settings") renderWifiAccessPoints();
  select.innerHTML = "";
  select.hidden = !editor.wifiScanSupported || (!editor.wifiScanHasRun && !editor.wifiScanInProgress);
  if (select.hidden) return;
  const items = scannedWifiNetworks(editor.wifiScanItems);
  const count = items.length;
  const placeholder = document.createElement("option");
  placeholder.value = "";
  placeholder.textContent = editor.wifiScanInProgress ? t("wifi.scan.option_scanning")
    : count ? t("wifi.scan.option_select", { count }) : t("wifi.scan.option_no_networks");
  select.appendChild(placeholder);
  if (editor.wifiScanInProgress || !count) return;

  const currentSsid = ui.ssidInput.value.trim();
  for (const net of items) {
    const rssiText = Number.isFinite(Number(net.rssi)) ? `${Math.round(Number(net.rssi))} dBm` : "n/a";
    const authmodeText = (typeof net.authmode === "string" && net.authmode.length) ? net.authmode : "unknown";
    const channelText = Number.isFinite(Number(net.channel)) ? `ch ${Math.round(Number(net.channel))}` : "ch ?";
    const details = [rssiText, authmodeText, channelText];
    if (net.connected === true) {
      details.push(t("wifi.scan.connected_tag", {}, "connected"));
    }

    const option = document.createElement("option");
    option.value = net.ssid;
    option.dataset.ssid = net.ssid;
    option.textContent = `${net.ssid} (${details.join(", ")})`;
    select.appendChild(option);
    option.selected = net.ssid === currentSsid;
  }
}

function scannedWifiNetworks(items) {
  const networks = new Map();
  for (const item of items) {
    if (!item || typeof item.ssid !== "string" || !item.ssid) continue;
    const previous = networks.get(item.ssid);
    const best = !previous || Number(item.rssi) > Number(previous.rssi) ? item : previous;
    networks.set(item.ssid, { ...best, connected: item.connected === true || previous?.connected === true });
  }
  return [...networks.values()];
}

async function scanWifiNetworks(scope = "settings") {
  const ui = getWifiScanUi(scope);
  if (!ui.scanButton) return;
  if (!editor.wifiScanSupported || !editor.wifiScanAvailable) {
    setWifiScanInfo(t(editor.wifiScanSupported ? "network.scan_busy" : "network.scan_unsupported"), false, scope);
    return;
  }
  if (editor.wifiScanInProgress) return;

  editor.wifiScanInProgress = true;
  ui.scanButton.disabled = true;
  renderWifiScanResults(scope);
  setWifiScanInfo("", false, scope);
  setStatus(t("status.wifi_scan_running"));

  const controller = new AbortController();
  const timeoutId = window.setTimeout(() => controller.abort(), 15000);
  try {
    const country = normalizeCountryCode(ui.countryInput?.value);
    const response = await fetch(country ? `/api/wifi/scan?country=${country}` : "/api/wifi/scan", {
      cache: "no-store",
      signal: controller.signal,
    });
    const data = await response.json().catch(() => null);
    if (!response.ok) throw new Error(data?.message || data?.error || `${response.status} ${response.statusText}`);
    if (!Array.isArray(data?.items)) throw new Error(t("common.request_failed"));
    editor.wifiScanItems = data.items;
    editor.wifiScanHasRun = true;
    setStatus(t("status.wifi_scan_complete", { count: scannedWifiNetworks(data.items).length }));
  } catch (err) {
    const detail = err?.name === "AbortError"
      ? t("status.wifi_scan_timeout")
      : (err?.message || t("common.unknown_error"));
    setWifiScanInfo(detail, true, scope);
    setStatus(t("status.wifi_scan_failed", { error: detail }), true);
  } finally {
    window.clearTimeout(timeoutId);
    editor.wifiScanInProgress = false;
    renderWifiScanResults(scope);
    syncWifiScanState(networkStatus.wifi);
  }
}

async function saveWifiProvisioning() {
  if (!userAccess.authenticated || !userIsAdmin() || networkApplyActive() || networkProvisioningSaving) return;
  clearNetworkFieldError("provisioning");
  const wifi = networkWifiValues("provisioning");
  const password = el.provWifiPassword?.value || "";
  const stationEnabled = networkStationEnabled("provisioning");
  const wired = networkSupported("ethernet_ipv4") && networkDrafts.provisioning.profiles.ethernet?.fields.enabled.checked;
  if (stationEnabled && !wifi.ssid && !wired) {
    setProvisioningInfo("wifi", t("provision.wifi.required_ssid"), true);
    return;
  }
  if (stationEnabled && wifi.ssid && !wifi.country_code) {
    setProvisioningInfo("wifi", t("provision.wifi.required_country"), true);
    return;
  }
  const network = networkProfilesPayload("provisioning");
  if (stationEnabled && wifi.ssid && (!networkEnhanced() || networkWifiChanged("provisioning", wifi) || password)) {
    network.wifi = { ...network.wifi, ...wifi, ...(password ? { password } : {}) };
  }
  if (!Object.keys(network).length) {
    setProvisioningInfo("wifi", t(wired && !wifi.ssid ? "network.ethernet_recovery" : "provision.wifi.hint"));
    return;
  }
  const payload = { ...network, reboot: !networkEnhanced() };
  if (editor.provisioningLanguage) {
    payload.ui = { language: editor.provisioningLanguage };
  }

  const generation = deviceCapabilityGeneration();
  networkProvisioningSaving = true;
  renderNetworkApply();
  setProvisioningInfo("wifi", t(networkEnhanced() ? "status.saving_settings" : "provision.saving_reboot"));
  try {
    const result = await putSettings(payload);
    if (!userAccess.authenticated || generation !== deviceCapabilityGeneration()) return;
    if (el.provWifiPassword?.value === password) el.provWifiPassword.value = "";
    const settle = networkDraftAfterSave("provisioning", payload);
    if (acceptNetworkSaveResult(result, settle)) {
      setProvisioningInfo("wifi", "");
    } else {
      settle(true);
      if (result?.rebooting === false) {
        setProvisioningInfo("wifi", t("status.settings_saved"));
        void advanceAfterNetworkProvisioning();
      } else {
        setProvisioningInfo("wifi", t("provision.saved_reboot"));
      }
    }
  } finally {
    networkProvisioningSaving = false;
    renderNetworkApply();
  }
}

async function saveHaProvisioning() {
  const wsUrl = el.provHaUrl?.value.trim() || "";
  const accessToken = el.provHaToken?.value.trim() || "";

  if (!wsUrl) {
    setProvisioningInfo("ha", t("provision.ha.required_url"), true);
    return;
  }
  if (!wsUrl.startsWith("ws://") && !wsUrl.startsWith("wss://")) {
    setProvisioningInfo("ha", t("provision.ha.invalid_url"), true);
    return;
  }
  if (!accessToken) {
    setProvisioningInfo("ha", t("provision.ha.required_token"), true);
    return;
  }

  const payload = {
    ha: {
      enabled: true,
      ws_url: wsUrl,
      access_token: accessToken,
    },
    reboot: true,
  };

  setProvisioningInfo("ha", t("provision.saving_reboot"));
  await putSettings(payload);
  setProvisioningInfo("ha", t("provision.saved_reboot"));
  return true;
}

async function skipHaProvisioning() {
  const result = await putSettings({ skip_ha_setup: true });
  if (result?.ok !== true || result.rebooting !== false) throw new Error(t("common.request_failed"));
  if (!userAccess.authenticated || !userIsAdmin()) return true;
  editor.settings.ha = { ...editor.settings.ha, setup_complete: true, enabled: false };
  renderHaSwitch();
  el.provHaUrl.value = "";
  el.provHaToken.value = "";
  el.provHaToken.type = "password";
  el.provHaShowToken.checked = false;
  await startEditor();
  return true;
}
