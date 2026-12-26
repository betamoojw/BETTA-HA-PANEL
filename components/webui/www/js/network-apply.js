/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 * Device-owned network trials. The browser only observes and requests confirmation or rollback.
 */
const networkApplyActiveStates = ["pending", "applying", "awaiting_confirmation", "rolling_back"];
const networkApplyTerminalStates = ["confirmed", "rolled_back", "failed"];
const networkWifiStatusFields = ["configured", "connected", "password_set", "connected_ssid", "connected_bssid", "connected_channel",
  "rssi_dbm", "scan_supported", "scan_available", "provisioning_required"];
let networkProvisioningSaving = false;
const networkStatus = {
  generation: -1, revision: 0, loaded: false, network: null, wifi: null, apply: null, deadline: null,
  timer: null, controller: null, panels: [], unreachable: false, busy: false, settle: null, notice: "",
  dismiss: false, rebooting: false, refreshing: false, cancelPending: false,
};

function networkApplyActive() {
  return networkApplyActiveStates.includes(networkStatus.apply?.state);
}

function networkAdmin() {
  return userAccess.authenticated && userIsAdmin() && !userAccess.local;
}

function stopNetworkStatusPoll() {
  clearTimeout(networkStatus.timer);
  networkStatus.timer = null;
  networkStatus.controller?.abort();
  networkStatus.controller = null;
}

function networkCapabilitiesChanged() {
  const generation = deviceCapabilityGeneration();
  if (!networkAdmin() || networkStatus.generation !== generation) {
    stopNetworkStatusPoll();
    Object.assign(networkStatus, { generation, revision: networkStatus.revision + 1, loaded: false, network: null,
      wifi: null, apply: null, deadline: null, unreachable: false, busy: false, settle: null, notice: "",
      dismiss: false, rebooting: false, refreshing: false, cancelPending: false });
  }
  syncNetworkFormVisibility();
  renderNetworkApply();
  syncNetworkStatusPoll();
}

function networkPollingNeeded() {
  const monitorCsi = editor.activeSettingsSection === "settingsWifiCsiSection" &&
    deviceCapability("hosted_c6") === true && wifiCsiSupported();
  return networkAdmin() && networkStatus.loaded && !document.hidden &&
    (networkApplyActive() || (networkEnhanced() && (editor.provisioningStage === "wifi" ||
      (editor.activePane === "settings" && (editor.activeSettingsSection === "settingsWifiSection" || monitorCsi)))));
}

function syncNetworkStatusPoll(delay = 0) {
  if (!networkPollingNeeded()) {
    stopNetworkStatusPoll();
  } else if (networkStatus.timer === null && !networkStatus.controller) {
    networkStatus.timer = setTimeout(() => {
      networkStatus.timer = null;
      void refreshNetworkStatus();
    }, delay);
  }
}

function networkReceiveSettings(settings, revision = networkStatus.revision) {
  networkStatus.loaded = true;
  if (revision === networkStatus.revision && !networkStatus.busy) {
    receiveNetworkStatus(settings.network, settings.wifi);
  } else if (!networkStatus.wifi) {
    networkStatus.wifi = networkFields(settings.wifi, networkWifiStatusFields);
  }
  syncNetworkStatusPoll();
}

function receiveNetworkStatus(network, wifi) {
  if (network) {
    networkStatus.revision++;
    networkStatus.network = network;
    if (network.apply) receiveNetworkApply(network.apply);
  }
  if (wifi) networkStatus.wifi = { ...networkStatus.wifi, ...networkFields(wifi, networkWifiStatusFields) };
  networkStatus.unreachable = false;
  renderNetworkStatus();
  syncNetworkFormVisibility();
  syncWifiScanState(networkStatus.wifi);
  renderNetworkApply();
}

async function refreshNetworkStatus() {
  if (!networkPollingNeeded() || networkStatus.controller || networkStatus.busy) return;
  const controller = new AbortController();
  const revision = networkStatus.revision;
  const csiRequest = ++wifiCsiRequest;
  const timeout = setTimeout(() => controller.abort(), 7000);
  networkStatus.controller = controller;
  try {
    const data = await apiGet("/api/settings?network_only=1", controller.signal);
    if (networkStatus.controller !== controller || controller.signal.aborted ||
        !networkAdmin() || revision !== networkStatus.revision) return;
    const wasConnected = networkStatus.network?.connected === true;
    const wasActive = networkApplyActive();
    receiveNetworkStatus(data.network, data.wifi || data.network?.wifi);
    if (wasActive && !networkApplyActive() && networkStatus.apply?.state === "confirmed") {
      void refreshAfterNetworkConfirmation();
    } else if (!networkApplyActive() && !wasConnected && data.network?.connected === true) {
      void advanceAfterNetworkProvisioning();
    }
    // Peer availability is live status. Keep the device identity, trials and form drafts intact.
    if (deviceCapability("hosted_c6") === true) updateWifiCsiAvailability(data.wifi_csi_available, csiRequest);
  } catch (_) {
    if (networkStatus.controller === controller && networkAdmin()) {
      networkStatus.unreachable = true;
      renderNetworkStatus();
      renderNetworkApply();
    }
  } finally {
    clearTimeout(timeout);
    if (networkStatus.controller === controller) {
      networkStatus.controller = null;
      syncNetworkStatusPoll(networkApplyActive() && networkRemainingSeconds() !== 0 ? 1500 : 4000);
    }
  }
}

function receiveNetworkApply(apply, rebooting = false) {
  const previous = networkStatus.apply;
  const active = networkApplyActive();
  if (apply.state !== previous?.state || (apply.confirmable === true && previous?.confirmable !== true)) networkStatus.notice = "";
  if (apply.state !== previous?.state) {
    networkStatus.dismiss = false;
    networkStatus.rebooting = rebooting;
  }
  networkStatus.apply = apply;
  if (!networkApplyActive()) networkStatus.cancelPending = false;
  if (Number.isFinite(apply.seconds_remaining)) {
    networkStatus.deadline = Date.now() + Math.max(0, apply.seconds_remaining) * 1000;
  } else if (!networkApplyActive()) {
    networkStatus.deadline = null;
  }
  if (active && !networkApplyActive() && networkStatus.settle) {
    const settle = networkStatus.settle;
    networkStatus.settle = null;
    settle(apply.state === "confirmed");
  }
}

function acceptNetworkSaveResult(result, settle) {
  if (!result?.network_apply || !networkAdmin()) return false;
  stopNetworkStatusPoll();
  networkStatus.revision++;
  networkStatus.loaded = true;
  networkStatus.notice = "";
  networkStatus.cancelPending = false;
  networkStatus.dismiss = false;
  networkStatus.unreachable = false;
  receiveNetworkApply(result.network_apply, result.rebooting === true);
  if (networkApplyActive()) networkStatus.settle = settle || null;
  else settle?.(result.network_apply.state === "confirmed");
  renderNetworkApply();
  syncNetworkStatusPoll();
  return true;
}

function networkRemainingSeconds() {
  return networkStatus.deadline === null ? null : Math.max(0, Math.ceil((networkStatus.deadline - Date.now()) / 1000));
}

function networkCanConfirm() {
  return !networkStatus.cancelPending && !networkStatus.unreachable && networkStatus.apply?.state === "awaiting_confirmation" &&
    networkStatus.apply.confirmable === true && networkRemainingSeconds() !== 0;
}

function networkCanCancel() {
  return !networkStatus.cancelPending && !networkStatus.unreachable && networkApplyActive() && networkStatus.apply.state !== "rolling_back";
}

function renderNetworkApply() {
  const apply = networkStatus.apply;
  const active = networkApplyActive();
  const allowed = networkAdmin();
  const visible = allowed && (active || networkApplyTerminalStates.includes(apply?.state)) && !networkStatus.dismiss;
  const provisioning = Boolean(editor.provisioningStage);
  for (const panel of networkStatus.panels) {
    const { root, title, deadline, hint, links, recovery, error, confirm, cancel, dismiss } = panel;
    root.hidden = !visible || panel.provisioning !== provisioning;
    if (root.hidden) continue;
    const key = networkStatus.rebooting && apply.state === "confirmed" ? "confirmed_reboot" : apply.state;
    const checking = networkStatus.cancelPending && apply.state !== "rolling_back";
    const heading = checking ? t("network.cancel_checking") : t(`network.apply_${key}`);
    if (title.textContent !== heading) title.textContent = heading;
    const seconds = active && !networkStatus.cancelPending ? networkRemainingSeconds() : null;
    deadline.textContent = seconds !== null ? t("network.seconds_remaining", { seconds }) : "";
    hint.textContent = active && !checking && apply.state !== "rolling_back" && !networkCanConfirm()
      ? t("network.reconnect_hint") : "";
    const reported = Array.isArray(apply.reconnect) ? apply.reconnect : [];
    const addresses = active ? [...new Set(reported.map(networkDisplayIp).filter(Boolean))] : [];
    const signature = addresses.join(",");
    if (links.dataset.addresses !== signature) {
      links.dataset.addresses = signature;
      links.replaceChildren(...addresses.map(ip => {
        const link = document.createElement("a");
        link.href = `http://${ip}/`;
        link.target = "_blank";
        link.rel = "noopener noreferrer";
        link.textContent = ip;
        return link;
      }));
    }
    const ap = networkStatus.network?.ap;
    const apIp = networkDisplayIp(ap?.ip);
    recovery.textContent = active && ap?.active === true && apIp && ap.ssid
      ? t("network.ap_recovery", { ssid: ap.ssid, ip: apIp }) : "";
    const detail = [networkStatus.notice ? t(networkStatus.notice) : "",
      active && networkStatus.unreachable ? t("network.apply_unreachable") : "",
      networkDiagnosticError(apply.error)].filter(Boolean).join(" · ");
    if (error.textContent !== detail) error.textContent = detail;
    confirm.hidden = apply.state !== "awaiting_confirmation";
    confirm.disabled = networkStatus.busy || !networkCanConfirm();
    cancel.hidden = !active || apply.state === "rolling_back";
    cancel.disabled = networkStatus.busy || !networkCanCancel();
    dismiss.hidden = active;
  }
  const blocked = allowed && active;
  for (const node of [el.saveSettingsBtn, el.stackedSaveBtn, networkNode("settingsBackupRestore"), networkNode("settingsNetworkReset")]) {
    if (node) node.disabled = blocked;
  }
  if (el.provWifiSaveBtn) {
    el.provWifiSaveBtn.hidden = !networkLegacyWifiAvailable() && !networkSupported("ethernet_ipv4");
    el.provWifiSaveBtn.disabled = blocked || networkProvisioningSaving;
  }
}

async function requestNetworkApplyAction(confirm) {
  if (!networkAdmin() || networkStatus.busy || !(confirm ? networkCanConfirm() : networkCanCancel())) return;
  const generation = deviceCapabilityGeneration();
  stopNetworkStatusPoll();
  networkStatus.revision++;
  networkStatus.busy = true;
  // Losing the reply does not mean the panel missed the cancel. Only poll until a terminal state.
  if (!confirm) networkStatus.cancelPending = true;
  networkStatus.notice = "";
  renderNetworkApply();
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 8000);
  try {
    const result = await putSettings(confirm ? { network_confirm: true } : { network_cancel: true }, controller.signal);
    if (!networkAdmin() || generation !== deviceCapabilityGeneration()) return;
    if (result?.network_apply) {
      stopNetworkStatusPoll();
      networkStatus.revision++;
      receiveNetworkApply(result.network_apply, result.rebooting === true);
    }
    if (confirm && networkStatus.apply?.state === "confirmed") void refreshAfterNetworkConfirmation();
  } catch (error) {
    if (!networkAdmin() || generation !== deviceCapabilityGeneration()) return;
    if (error.networkApply) {
      stopNetworkStatusPoll();
      networkStatus.revision++;
      receiveNetworkApply(error.networkApply);
    }
    if (networkApplyActive() && (confirm || (error.status && error.status !== 409))) {
      networkStatus.notice = error.status === 409 ? "network.not_ready" : "common.request_failed";
    }
  } finally {
    clearTimeout(timeout);
    if (generation === deviceCapabilityGeneration()) {
      networkStatus.busy = false;
      renderNetworkApply();
      await refreshNetworkStatus();
    }
  }
}

function refreshAfterNetworkConfirmation() {
  if (networkStatus.rebooting) return;
  if (editor.provisioningStage === "wifi") return advanceAfterNetworkProvisioning();
  if (editor.provisioningStage || settingsHaveDraft() || networkStatus.refreshing) return;
  const snapshot = settingsFormSnapshot();
  const revision = networkDraftRevision;
  const safe = () => revision === networkDraftRevision && !settingsHaveDraft() &&
    settingsFormSnapshot() === snapshot && !networkApplyActive();
  return refreshConfirmedNetworkDraft(safe);
}

async function refreshConfirmedNetworkDraft(safe) {
  const generation = deviceCapabilityGeneration();
  const revision = networkStatus.revision;
  const csiRequest = ++wifiCsiRequest;
  networkStatus.refreshing = true;
  try {
    const result = await apiGet("/api/settings");
    if (!networkAdmin() || generation !== deviceCapabilityGeneration() || !safe() || !editor.settings) return;
    editor.settings.wifi = result.wifi;
    editor.settings.ethernet = result.ethernet;
    editor.settings.mdns_hostname = result.mdns_hostname;
    if (result.wifi_csi) {
      preserveNewerWifiCsiStatus(result, csiRequest);
      editor.settings.wifi_csi = result.wifi_csi;
      editor.settings.wifi_csi_status = result.wifi_csi_status;
      editor.settings.wifi_csi_available = result.wifi_csi_available;
      fillWifiCsi(result.wifi_csi);
      renderWifiCsiStatus();
    } else if (deviceCapability("hosted_c6") === true) {
      updateWifiCsiAvailability(false, csiRequest);
    }
    fillSettingsNetworkForm(result);
    resetSettingsDirty();
    networkReceiveSettings(result, revision);
  } catch (_) { /* The next explicit reload can update the saved values. */ }
  finally { if (generation === deviceCapabilityGeneration()) networkStatus.refreshing = false; }
}

async function advanceAfterNetworkProvisioning() {
  if (editor.provisioningStage !== "wifi" || networkStatus.rebooting || networkStatus.refreshing ||
      !networkAdmin() || networkProvisioningDraftDirty()) return;
  const generation = deviceCapabilityGeneration();
  networkStatus.refreshing = true;
  try {
    const settings = await loadSettings(true);
    if (!settings || generation !== deviceCapabilityGeneration() || editor.provisioningStage !== "wifi" ||
        networkApplyActive() || networkProvisioningDraftDirty()) return;
    const stage = provisioningStageForSettings(settings);
    if (stage === "ha") showProvisioningStage(stage, settings);
    else if (!stage) await startEditor();
  } finally {
    if (generation === deviceCapabilityGeneration()) networkStatus.refreshing = false;
  }
}

function bindNetworkApply() {
  const template = networkNode("networkApplyTemplate");
  for (const [id, provisioning] of [["settingsNetworkApply", false], ["provisioningNetworkApply", true]]) {
    const root = networkNode(id);
    if (!root || !template?.content) continue;
    root.append(template.content.cloneNode(true));
    const part = key => root.querySelector(`[data-network-${key}]`);
    const panel = { root, provisioning, title: root.querySelector(".network-apply-title"), deadline: part("deadline"),
      hint: part("reconnect-hint"), links: part("reconnect-links"), recovery: part("recovery-hint"), error: part("action-error"),
      confirm: part("confirm"), cancel: part("cancel"), dismiss: part("dismiss") };
    panel.confirm.onclick = () => requestNetworkApplyAction(true);
    panel.cancel.onclick = () => requestNetworkApplyAction(false);
    panel.dismiss.onclick = () => { networkStatus.dismiss = true; renderNetworkApply(); };
    networkStatus.panels.push(panel);
  }
  document.addEventListener("visibilitychange", () => syncNetworkStatusPoll());
  window.addEventListener("online", () => syncNetworkStatusPoll());
}
