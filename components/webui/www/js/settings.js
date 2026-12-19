/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * Settings pages: Wi-Fi, OTA, device status, alerts, backup, security, saving
 *
 * Part of the web editor: classic scripts loaded in the order of index.html, sharing one global scope
 * (see docs/editor-source.md).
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

// A failed read of /api/settings says nothing about the configuration: right after a reboot (an OTA
// update with the editor still open) or during a short Wi-Fi drop it simply fails, and treating that
// as "no Wi-Fi configured" used to show the Wi-Fi provisioning form on a fully configured panel,
// inviting the user to overwrite working settings. Retry for a few seconds, then say what happened.
const SETTINGS_BOOT_RETRY_DELAYS_MS = [1000, 1500, 2000, 2500, 3000];

async function withBootTimeout(read) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 10000);
  try {
    return await read(controller.signal);
  } catch (error) {
    if (controller.signal.aborted) return null;
    throw error;
  } finally {
    clearTimeout(timeout);
  }
}

async function loadSettingsForBootstrap() {
  for (const delay of [0, ...SETTINGS_BOOT_RETRY_DELAYS_MS]) {
    if (delay) await new Promise(resolve => setTimeout(resolve, delay));
    const settings = await withBootTimeout(signal => loadSettings(true, signal));
    if (settings) return settings;
  }
  return null;
}

function showBootError() {
  // The UI language is a panel setting, which is exactly what could not be read: use the browser's
  // language from the built-in tables, without another request to the unreachable panel.
  editor.i18nMap = { ...(WEB_I18N_BUILTIN.en || {}), ...(WEB_I18N_BUILTIN[browserSetupLanguage()] || {}) };
  if (el.provisioningWifiPage) el.provisioningWifiPage.classList.add("hidden");
  if (el.provisioningHaPage) el.provisioningHaPage.classList.add("hidden");
  if (el.bootErrorTitle) el.bootErrorTitle.textContent = t("boot_error.title");
  if (el.bootErrorText) el.bootErrorText.textContent = t("boot_error.text");
  if (el.bootErrorDetail) el.bootErrorDetail.textContent = editor.settingsLoadError || "";
  if (el.bootErrorRetryBtn) {
    el.bootErrorRetryBtn.textContent = t("boot_error.retry");
    el.bootErrorRetryBtn.onclick = () => window.location.reload();
  }
  if (el.bootErrorPage) el.bootErrorPage.classList.remove("hidden");
  setProvisioningVisible(true);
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
    el.provWifiCountryCode.value = normalizeCountryCode(wifi.country_code) || "US";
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

// Every top-level heading of a settings section and the content after it becomes its own box.
function wrapSettingsBoxes(section) {
  const groups = [];
  let current = null;
  for (const child of Array.from(section.children)) {
    if (child.tagName === "H2" || !current) {
      current = document.createElement("div");
      current.className = "settings-box";
      groups.push(current);
    }
    current.appendChild(child);
  }
  section.replaceChildren(...groups);
}

function setupSettingsWorkspace() {
  if (el.settingsContentPane || !el.settingsPane) return;

  const workspaceBody = document.querySelector(".workspace-body");
  el.canvasWrap = el.canvasWrap || document.querySelector(".canvas-wrap");
  el.actionsPanel = el.actionsPanel || document.querySelector("aside.actions-panel");
  if (!workspaceBody || !el.canvasWrap) return;

  const contentPane = document.createElement("div");
  contentPane.id = "settingsContentPane";
  contentPane.className = "settings-content hidden";
  workspaceBody.insertBefore(contentPane, el.canvasWrap);

  const navSection = document.createElement("section");
  navSection.className = "settings-nav-section";

  const navHeading = document.createElement("h2");
  navHeading.id = "settingsNavHeading";
  navHeading.textContent = t("tabs.settings");
  navSection.appendChild(navHeading);

  const nav = document.createElement("div");
  nav.id = "settingsNav";
  nav.className = "settings-nav";
  const actionsHeading = document.getElementById("settingsActionsHeading");
  const actionsSection = actionsHeading?.closest("section") || null;

  let lastNavGroup = null;
  for (const item of SETTINGS_NAV_ITEMS) {
    const heading = document.getElementById(item.headingId);
    const section = heading?.closest("section");
    if (!section) continue;

    section.id = item.sectionId;
    if (!section.classList.contains("display-settings")) wrapSettingsBoxes(section);
    section.classList.add("settings-content-section", "hidden");
    contentPane.appendChild(section);
    if (item.group && item.group !== lastNavGroup) {
      lastNavGroup = item.group;
      const groupLabel = document.createElement("div");
      groupLabel.className = "settings-nav-group";
      groupLabel.dataset.i18nKey = item.group;
      groupLabel.textContent = t(item.group);
      nav.appendChild(groupLabel);
    }

    const button = document.createElement("button");
    button.type = "button";
    button.className = "settings-nav-btn";
    button.dataset.settingsSection = item.sectionId;
    button.dataset.i18nKey = item.labelKey;
    button.textContent = t(item.labelKey);
    nav.appendChild(button);
  }

  navSection.appendChild(nav);
  if (actionsSection) {
    actionsSection.id = "settingsSidebarActions";
    actionsSection.classList.add("settings-sidebar-actions", "panel-section");
    actionsHeading.classList.add("hidden");
    el.settingsPane.replaceChildren(navSection);
    // Save / reload live in the right column, next to the settings, so they need no scrolling.
    if (el.actionsPanel) {
      el.actionsPanel.appendChild(actionsSection);
    } else {
      el.settingsPane.appendChild(actionsSection);
    }
  } else {
    el.settingsPane.replaceChildren(navSection);
  }
  el.settingsContentPane = contentPane;
  el.settingsNavButtons = Array.from(nav.querySelectorAll(".settings-nav-btn"));
  el.settingsContentSections = Array.from(contentPane.querySelectorAll(".settings-content-section"));
  syncSettingsNavigation();
  setActiveSettingsSection(editor.activeSettingsSection);
}

function visibleSettingsItems() {
  return userSettingsSections().filter(item => !item.requiresCapability || deviceCapability(item.requiresCapability) === true);
}

function syncSettingsNavigation() {
  const items = visibleSettingsItems();
  for (const button of el.settingsNavButtons || [])
    button.hidden = !items.some(item => item.sectionId === button.dataset.settingsSection);
  for (const label of document.querySelectorAll(".settings-nav-group"))
    label.hidden = !items.some(item => item.group === label.dataset.i18nKey);
}

function applySettingsNavTranslations() {
  setTextById("settingsNavHeading", "tabs.settings");
  for (const button of el.settingsNavButtons || []) {
    const key = button.dataset.i18nKey;
    if (key) {
      button.textContent = t(key);
    }
  }
  for (const label of document.querySelectorAll(".settings-nav-group")) {
    const key = label.dataset.i18nKey;
    if (key) {
      label.textContent = t(key);
    }
  }
  if (editor.activePane === "settings") {
    setActiveSettingsSection(editor.activeSettingsSection);
  }
}

function activeSettingsNavItem(sectionId = editor.activeSettingsSection) {
  const items = visibleSettingsItems();
  return items.find((item) => item.sectionId === sectionId) || items[0];
}

// Per-tab navigation survives reloads without changing the device's configuration.
function rememberEditorLocation() {
  if (!editor.workspaceNavigationReady) return;
  try {
    window.sessionStorage.setItem("betta-editor-location", JSON.stringify({
      pane: editor.activePane, section: editor.activeSettingsSection,
    }));
  } catch (_) {}
}

function setActiveSettingsSection(sectionId) {
  setupSettingsWorkspace();
  const item = activeSettingsNavItem(sectionId);
  if (!item) return;

  editor.activeSettingsSection = item.sectionId;
  if (item.sectionId !== "settingsHardwareSection") stopCameraTest();
  licenseSetVisible(editor.activePane === "settings" && item.sectionId === "settingsLicenseSection");
  if (item.sectionId === "settingsUsersSection" && typeof usersLoad === "function") void usersLoad();
  const hint = document.getElementById("settingsActionsHint");
  if (hint) {
    hint.dataset.i18nKey = item.sectionId === "settingsHaSection" ? "settings.ha.save_hint" : "settings.actions.hint";
    hint.textContent = t(hint.dataset.i18nKey);
  }
  // Sections with dedicated actions must not save unrelated settings.
  if (el.stackedSaveBtn) el.stackedSaveBtn.classList.toggle("hidden",
    editor.activePane !== "settings" || !userIsAdmin() || ["settingsKnxSection","settingsXiaozhiSection","settingsCameraSection","settingsUsersSection","settingsLicenseSection"].includes(item.sectionId));
  const sidebarActions = document.getElementById("settingsSidebarActions");
  if (sidebarActions) sidebarActions.hidden = !userIsAdmin() || ["settingsUsersSection", "settingsLicenseSection"].includes(item.sectionId);
  if (item.sectionId === "settingsAlertsSection") {
    renderAlertList(); // the draft survives leaving and returning; a reloaded layout replaces it
  }
  for (const section of el.settingsContentSections || []) {
    section.classList.toggle("hidden", section.id !== item.sectionId);
  }
  for (const button of el.settingsNavButtons || []) {
    const active = button.dataset.settingsSection === item.sectionId;
    button.classList.toggle("active", active);
    button.setAttribute("aria-current", active ? "page" : "false");
  }
  if (editor.activePane === "settings" && el.canvasTitle) {
    el.canvasTitle.textContent = t(item.labelKey);
  }
  syncCapabilityModules();
  syncNetworkStatusPoll();
  rememberEditorLocation();
}

function setActivePane(pane) {
  setupSettingsWorkspace();
  if (!editor.workspaceNavigationReady) {
    // Restore the section once. An explicit tab click takes precedence over the
    // remembered pane. Reloading a previously open mirror requires a fresh click.
    let saved;
    try { saved = JSON.parse(window.sessionStorage.getItem("betta-editor-location")); } catch (_) {}
    editor.activeSettingsSection = activeSettingsNavItem(saved?.section || "settingsDeviceSection").sectionId;
    pane ??= saved?.pane === "settings" ? "settings" : "layout";
    editor.workspaceNavigationReady = true;
  }
  editor.activePane = pane === "remote" && remoteWorkspaceAvailable() ? "remote" : pane === "settings" ? "settings" : "layout";
  const showLayout = editor.activePane === "layout";
  const showSettings = editor.activePane === "settings";
  const showRemote = editor.activePane === "remote";
  window.RemoteDisplay?.setVisible(showRemote);
  document.querySelectorAll(".layout-toolbar-only").forEach(node => node.classList.toggle("hidden", !showLayout));
  if (el.stackedSaveBtn) el.stackedSaveBtn.classList.toggle("hidden", !showSettings);
  if (typeof closeAllDropdowns === "function") closeAllDropdowns();
  const textSizes = document.getElementById("layoutTextSizeDetails");
  if (textSizes) textSizes.open = false;
  renderHaDiagnosticsBanner();
  el.layoutPane.classList.toggle("hidden", !showLayout);
  el.settingsPane.classList.toggle("hidden", !showSettings);
  if (el.settingsContentPane) {
    el.settingsContentPane.classList.toggle("hidden", !showSettings);
  }
  if (el.canvasWrap) {
    el.canvasWrap.classList.toggle("hidden", !showLayout);
  }
  if (el.actionsPanel) {
    // The right column serves both modes: the layout inspector or the settings actions.
    el.actionsPanel.classList.toggle("hidden", showRemote);
    for (const child of el.actionsPanel.children) {
      const settingsOnly = child.id === "settingsSidebarActions";
      child.classList.toggle("hidden", settingsOnly ? showLayout : !showLayout);
    }
    // The toggle above shows both the page card and the widget Inspector; only one of them belongs to the selection.
    if (showLayout && typeof updateInspectorPanels === "function") updateInspectorPanels();
  }
  el.layoutTabBtn.classList.toggle("active", showLayout);
  el.settingsTabBtn.classList.toggle("active", showSettings);
  if (!showSettings) {
    syncCapabilityModules();
    syncNetworkStatusPoll();
    stopCameraTest();
    licenseSetVisible(false);
    clearOtaStatusPoll();
    if (showLayout) renderCanvas();
    if (showRemote && el.canvasTitle) el.canvasTitle.textContent = document.getElementById("remoteTabBtn").textContent;
  } else if (editor.ota.status?.running || editor.ota.status?.rebooting) {
    setActiveSettingsSection(editor.activeSettingsSection);
    scheduleOtaStatusPoll();
  } else {
    setActiveSettingsSection(editor.activeSettingsSection);
  }
  rememberEditorLocation();
}

function setSectionCollapsed(sectionKey, collapsed) {
  if (sectionKey === "inspector") {
    editor.sectionCollapsed.inspector = false;
    el.inspectorSection?.classList.remove("collapsed");
    return;
  }
  const map = {
    pages: { section: el.pagesSection, toggle: el.togglePagesSection, headingKey: "layout.pages.heading" },
    widgets: { section: el.widgetsSection, toggle: el.toggleWidgetsSection, headingKey: "layout.widgets.heading" },
  };
  const entry = map[sectionKey];
  if (!entry || !entry.section || !entry.toggle) return;

  const nextCollapsed = Boolean(collapsed);
  editor.sectionCollapsed[sectionKey] = nextCollapsed;
  entry.section.classList.toggle("collapsed", nextCollapsed);
  entry.toggle.textContent = nextCollapsed ? "+" : "-";
  entry.toggle.setAttribute("aria-expanded", nextCollapsed ? "false" : "true");
  // The visible label is just "+"/"-"; a screen reader needs to know which section this collapses
  // and its current effect, not only its expanded state.
  const label = t(nextCollapsed ? "layout.section.expand" : "layout.section.collapse", { section: t(entry.headingKey) });
  entry.toggle.setAttribute("aria-label", label);
  entry.toggle.title = label;
}

function toggleSection(sectionKey) {
  setSectionCollapsed(sectionKey, !editor.sectionCollapsed[sectionKey]);
}

// One scale: night <= dimmed <= active. The slider that was moved pulls the others along.
function enforceBrightnessOrder(changed) {
  const active = el.settingsHardwareActiveBrightness;
  const dim = el.settingsHardwareDimBrightness;
  const night = el.settingsHardwareNightBrightness;
  if (!active || !dim || !night) return;
  let a = Number(active.value);
  let d = Number(dim.value);
  let n = Number(night.value);
  if (changed === "active") {
    if (d > a) d = a;
    if (n > d) n = d;
  } else if (changed === "dim") {
    if (d > a) d = a;
    if (n > d) n = d;
  } else if (n > d) {
    n = d;
  }
  setPercentSlider(dim, el.settingsHardwareDimBrightnessValue, d);
  setPercentSlider(night, el.settingsHardwareNightBrightnessValue, n, 0);
}

// Device and Display poll the same endpoint. A slow body can span several timer ticks.
let settingsVersionPoll = null;
async function pollSettingsVersion() {
  if (document.hidden || !userAccess.authenticated || (settingsVersionPoll && !settingsVersionPoll.signal.aborted)) return;
  const controller = new AbortController();
  settingsVersionPoll = controller;
  const timeout = setTimeout(() => controller.abort(), 15000);
  try {
    const info = await apiGet("/api/version", controller.signal);
    if (!controller.signal.aborted) return info;
  } catch (error) {
    if (!controller.signal.aborted) throw error;
  } finally {
    clearTimeout(timeout);
    if (settingsVersionPoll === controller) settingsVersionPoll = null;
  }
}

// "Now: 12 % (dimmed, room light 20 %)" from /api/version, while the settings page is on screen.
async function refreshBrightnessNow() {
  const box = document.getElementById("settingsBrightnessNow");
  if (!box || box.offsetParent === null) return;
  try {
    const info = await pollSettingsVersion();
    if (!info) return;
    const d = info.display;
    const status = el.settingsCameraBrightnessStatus;
    if (status) status.textContent = deviceCapability("auto_brightness") === true && el.settingsHardwareAutoBrightness?.checked &&
      typeof d?.room_light_percent === "number" ? t("settings.camera.brightness_status", {percent:d.room_light_percent}) : "";
    if (!d || typeof d.brightness_percent !== "number" || d.brightness_percent < 0) {
      box.textContent = "";
      return;
    }
    const state = ["night", "dimmed", "weather", "pages", "off", "test"].includes(d.state) ? d.state : "active";
    const parts = [t(`settings.hardware.now_${state}`)];
    if (typeof d.room_light_percent === "number" && d.room_light_percent < 100) {
      parts.push(t("settings.hardware.now_room", { percent: d.room_light_percent }));
    }
    box.textContent = `${t("settings.hardware.now", { percent: d.brightness_percent })} (${parts.join(", ")})`;
  } catch (error) {
    box.textContent = "";
  }
}

// "Test now (30s)": forces presence sampling even with the display active (POST
// /api/camera/test) and polls /api/version for a live "presence detected" readout while it
// runs, since ambient_camera.c otherwise only samples once the display is already dimmed.
let cameraTestTimer = null;
let cameraTestController = null;
let cameraTestDeadline = null, cameraTestPoll = null;
function stopCameraTest(message) {
  cameraTestController?.abort();
  cameraTestController = null;
  cameraTestPoll = null;
  clearTimeout(cameraTestDeadline);
  if (cameraTestTimer) {
    clearInterval(cameraTestTimer);
    cameraTestTimer = null;
  }
  if (el.settingsCameraTestStatus) {
    el.settingsCameraTestStatus.textContent = message || "";
  }
}
async function pollCameraTest() {
  const signal = cameraTestController?.signal;
  if (!signal || cameraTestPoll === signal) return;
  cameraTestPoll = signal;
  try {
    const response = await fetch("/api/version", { cache: "no-store", signal });
    const info = await response.json();
    if (signal.aborted) return;
    const cam = info && info.camera;
    if (!cam || cam.failed) {
      stopCameraTest(t("settings.camera.test_failed"));
      return;
    }
    if (!cam.test_active) {
      stopCameraTest("");
      return;
    }
    if (cam.ready === false || cam.motion_valid === false) {
      if (el.settingsCameraTestStatus) {
        el.settingsCameraTestStatus.textContent = t("settings.camera.test_running", { seconds: cam.test_remaining_s });
      }
      return;
    }
    const key = cam.presence_detected ? "settings.camera.presence_detected" : "settings.camera.presence_not_detected";
    if (el.settingsCameraTestStatus) {
      el.settingsCameraTestStatus.textContent =
        `${t(key, { percent: cam.presence_motion_pct, threshold: cam.presence_threshold_pct })} -- ` +
        t("settings.camera.test_running", { seconds: cam.test_remaining_s });
    }
  } catch (error) {
    /* keep the last status showing; the next tick either recovers or the test times out server-side */
  } finally {
    if (cameraTestPoll === signal) cameraTestPoll = null;
  }
}
async function startCameraTest() {
  if (!userAccess.authenticated || !userIsAdmin() || deviceCapability("presence_detection") !== true || cameraTestController) return;
  const controller = new AbortController();
  cameraTestController = controller;
  cameraTestDeadline = setTimeout(() => stopCameraTest(t("settings.camera.test_failed")), 35000);
  try {
    const response = await fetch("/api/camera/test", {
      method: "POST",
      signal: controller.signal,
      headers: { "Content-Type": "application/json" },
    });
    if (!response.ok) throw new Error("request failed");
  } catch (error) {
    if (!controller.signal.aborted) stopCameraTest(t("settings.camera.test_failed"));
    return;
  }
  if (controller.signal.aborted) return;
  cameraTestTimer = setInterval(pollCameraTest, 1500);
  await pollCameraTest();
}

function setPercentSlider(input, output, value, min = 1) {
  const percent = clamp(Number(value), min, 100);
  if (input) {
    input.value = String(percent);
  }
  if (output) {
    output.textContent = `${percent}%`;
  }
  return percent;
}

function normalizeTopbarSlot(value) {
  const slot = typeof value === "string" ? value : "";
  return ["", "none", "date", "weather", "stock"].includes(slot) ? (slot === "none" ? "" : slot) : "";
}

// The left items as the form shows them; an item repeated in a later box is dropped (each is shown once).
function topbarLeftSlotsFromForm() {
  const slots = [
    normalizeTopbarSlot(el.settingsTopbarSlot1?.value ?? "date"),
    normalizeTopbarSlot(el.settingsTopbarSlot2?.value ?? ""),
    normalizeTopbarSlot(el.settingsTopbarSlot3?.value ?? ""),
  ];
  return slots.map((slot, i) => (slot !== "" && slots.slice(0, i).includes(slot) ? "" : slot));
}

function deriveTopbarSettings(settings) {
  const topbar = settings.topbar || {};
  const slots = Array.isArray(topbar.left_slots) ? topbar.left_slots : [];
  return {
    slot1: normalizeTopbarSlot(slots[0] ?? "date"),
    slot2: normalizeTopbarSlot(slots[1] ?? ""),
    slot3: normalizeTopbarSlot(slots[2] ?? ""),
    weatherEntity: topbar.weather_entity_id || "",
    stockEntity: topbar.stock_entity_id || "",
  };
}

function applySectionCollapseState() {
  setSectionCollapsed("pages", editor.sectionCollapsed.pages);
  setSectionCollapsed("widgets", editor.sectionCollapsed.widgets);
  setSectionCollapsed("inspector", editor.sectionCollapsed.inspector);
}

// The saved panel text size into the layout actions (the legacy control ID remains for binding compatibility).
function applyTextStepToForm(ui) {
  if (!el.settingsUiTextStep) return;
  el.settingsUiTextStep.value = String(normalizeTextStep(ui ? ui.text_step : 0));
  updateTextStepInfo();
}

function renderMqttInfo() {
  if (!el.settingsMqttInfo) return;
  const mqtt = editor.settings?.mqtt;
  el.settingsMqttInfo.textContent = el.settingsMqttEnabled.checked === !!mqtt?.enabled
    ? serviceStatus(mqtt, "mqtt") : t("layout.status.unsaved_badge");
}

function renderSettings() {
  const settings = editor.settings || {};
  const wifi = settings.wifi || {};
  const ha = settings.ha || {};
  const mqtt = settings.mqtt || {};
  const topbar = deriveTopbarSettings(settings);
  const hardware = settings.hardware || {};
  const time = settings.time || {};
  const ui = settings.ui || {};

  fillSettingsNetworkForm(settings);
  el.settingsHaUrl.value = ha.ws_url || "";
  el.settingsHaToken.value = "";
  if (el.settingsHaRestEnabled) {
    el.settingsHaRestEnabled.checked = ha.rest_enabled === true;
  }
  if (el.settingsMqttEnabled) {
    el.settingsMqttEnabled.checked = mqtt.enabled === true;
  }
  if (el.settingsMqttHost) {
    el.settingsMqttHost.value = mqtt.broker_host || "";
  }
  if (el.settingsMqttPort) {
    el.settingsMqttPort.value = mqtt.broker_port ? String(mqtt.broker_port) : "";
  }
  if (el.settingsMqttTls) {
    el.settingsMqttTls.checked = mqtt.tls_enabled === true;
  }
  if (el.settingsMqttUsername) {
    el.settingsMqttUsername.value = mqtt.username || "";
  }
  if (el.settingsMqttPassword) {
    el.settingsMqttPassword.value = "";
  }
  renderSecretFields();
  if (el.settingsMqttTopicPrefix) {
    el.settingsMqttTopicPrefix.value = mqtt.topic_prefix || "";
  }
  if (el.settingsDeviceRoom) {
    el.settingsDeviceRoom.value = (editor.settings.device && editor.settings.device.room) || "";
  }
  renderDeviceId();
  if (el.settingsMqttDeviceName) {
    el.settingsMqttDeviceName.value = mqtt.device_name || "";
  }
  if (el.settingsTopbarSlot1) {
    el.settingsTopbarSlot1.value = topbar.slot1;
  }
  if (el.settingsTopbarSlot2) {
    el.settingsTopbarSlot2.value = topbar.slot2;
  }
  if (el.settingsTopbarSlot3) {
    el.settingsTopbarSlot3.value = topbar.slot3;
  }
  // Only the 1280 px boards have room for a third item left of the clock.
  if (el.settingsTopbarSlot3Wrap) {
    el.settingsTopbarSlot3Wrap.hidden = !(editor.appScreenW >= 1000);
  }
  if (el.settingsTopbarWeatherEntity) {
    el.settingsTopbarWeatherEntity.value = topbar.weatherEntity;
  }
  if (el.settingsTopbarStockEntity) el.settingsTopbarStockEntity.value = topbar.stockEntity;
  setPercentSlider(
    el.settingsHardwareActiveBrightness,
    el.settingsHardwareActiveBrightnessValue,
    hardware.active_brightness ?? 100,
  );
  setPercentSlider(
    el.settingsHardwareDimBrightness,
    el.settingsHardwareDimBrightnessValue,
    hardware.dim_brightness ?? 50,
  );
  setPercentSlider(
    el.settingsHardwareNightBrightness,
    el.settingsHardwareNightBrightnessValue,
    hardware.night_brightness_percent ?? 1,
    0,
  );
  if (el.settingsHardwareDimTimeout) {
    el.settingsHardwareDimTimeout.value = String(clamp(Number(hardware.dim_timeout_seconds ?? 300), 5, 3600));
  }
  if (el.settingsSaverMode) el.settingsSaverMode.value = ["disabled", "clock", "off", "weather", "pages"].includes(hardware.saver_mode)
    ? hardware.saver_mode : "disabled";
  fillClockSettings(hardware.clock);
  if (el.settingsSaverTimeout) el.settingsSaverTimeout.value = String(clamp(Number(hardware.saver_timeout_minutes ?? 10), 1, 120));
  if (el.settingsSaverWeatherMinutes) el.settingsSaverWeatherMinutes.value = String(clamp(Number(hardware.saver_weather_minutes ?? 30), 1, 120));
  if (el.settingsSaverPagesMinutes) el.settingsSaverPagesMinutes.value = String(clamp(Number(hardware.saver_pages_minutes ?? 30), 1, 120));
  if (el.settingsSaverPageInterval) el.settingsSaverPageInterval.value = String(clamp(Number(hardware.saver_page_interval_minutes ?? 5), 1, 30));
  if (el.settingsSaverPageWake) el.settingsSaverPageWake.value = hardware.saver_page_wake_home === false ? "stay" : "home";
  setPercentSlider(el.settingsSaverWeatherBrightness, el.settingsSaverWeatherBrightnessValue,
    hardware.saver_weather_brightness_percent ?? 5);
  if (el.settingsSaverWeatherEntity) el.settingsSaverWeatherEntity.value = hardware.saver_weather_entity_id || "";
  refreshInspectorEntityRows();
  if (el.settingsSaverPixelRefresh) el.settingsSaverPixelRefresh.checked = hardware.saver_pixel_refresh !== false;
  syncSaverFields();
  if (el.settingsSoundEnabled) el.settingsSoundEnabled.checked = hardware.sound_enabled === true;
  if (el.settingsSoundNightMute) el.settingsSoundNightMute.checked = hardware.sound_night_mute !== false;
  setPercentSlider(el.settingsSoundVolume, el.settingsSoundVolumeValue, hardware.sound_volume ?? DEFAULT_SOUND_VOLUME, 0);
  setLegacyDeviceCapabilities(legacyHardwareFeatures(hardware));
  if (el.settingsSoundStatus) el.settingsSoundStatus.textContent = "";
  if (el.settingsHardwareNightEnabled) el.settingsHardwareNightEnabled.checked = hardware.night_enabled !== false;
  if (el.settingsHardwareAutoRotation) el.settingsHardwareAutoRotation.checked = hardware.auto_rotation === true;
  if (el.settingsHardwareRotation) el.settingsHardwareRotation.value = String(hardware.rotation || 0);
  updateRotationFields();
  if (el.settingsHardwareAutoBrightness) el.settingsHardwareAutoBrightness.checked = hardware.auto_brightness === true;
  if (el.settingsHardwarePresenceWake) el.settingsHardwarePresenceWake.checked = hardware.presence_wake === true;
  if (el.settingsHardwareNightPresenceWake) {
    el.settingsHardwareNightPresenceWake.checked = hardware.night_presence_wake === true;
  }
  if (el.settingsHardwarePresenceSensitivity) {
    const sens = clamp(Number(hardware.presence_sensitivity ?? 5), 1, 10);
    el.settingsHardwarePresenceSensitivity.value = String(sens);
    if (el.settingsHardwarePresenceSensitivityValue) el.settingsHardwarePresenceSensitivityValue.textContent = String(sens);
  }
  if (el.settingsHardwareNightStart) el.settingsHardwareNightStart.value = hardware.night_start || "22:00";
  if (el.settingsHardwareNightEnd) el.settingsHardwareNightEnd.value = hardware.night_end || "06:00";
  syncDisplayFields();
  el.settingsNtpServer.value = time.ntp_server || "";
  renderTimezoneSettings(time);
  if (el.settingsLanguage) {
    el.settingsLanguage.value = normalizeUiLanguage(ui.language);
  }
  fillPageAnimationSettings(ui);
  if (el.settingsUiStyle) {
    const style = normalizeUiStyle(ui.style);
    el.settingsUiStyle.value = style;
    applyUiStyleAttribute(style);
    updateStyleInfo();
  }
  applyTextStepToForm(ui);
  renderLanguageOptions();

  renderNetworkStatus();
  renderHaSwitch();

  if (el.settingsHaConnection) el.settingsHaConnection.open = haEnabled();
  if (el.settingsMqttConnection) el.settingsMqttConnection.open = mqtt.enabled === true;
  renderMqttInfo();
  editor.mqttCommandTopic = typeof mqtt.command_topic === "string" ? mqtt.command_topic : "";
  renderMqttAdvancedExample();

  syncWifiScanState(networkStatus.wifi || wifi);
  renderOtaStatus(editor.ota.status);
  if (editor.ota.latestUrl) {
    applyLatestOtaUrl(editor.ota.latestUrl);
  }
  renderOtaUpdateCheck();
  renderWifiScanResults();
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

function renderWifiScanResults(scope = "settings") {
  const ui = getWifiScanUi(scope);
  const select = ui.resultsSelect;
  if (!select) return;

  const currentBssid = normalizeBssid(scope === "settings" ? el.settingsWifiBssid?.value : select.value);
  select.innerHTML = "";
  select.hidden = !editor.wifiScanSupported || (!editor.wifiScanHasRun && !editor.wifiScanInProgress);
  if (select.hidden) return;
  const items = editor.wifiScanItems;
  const count = items.length;
  const placeholder = document.createElement("option");
  placeholder.value = "";
  placeholder.textContent = editor.wifiScanInProgress ? t("wifi.scan.option_scanning")
    : count ? t("wifi.scan.option_select", { count }) : t("wifi.scan.option_no_networks");
  select.appendChild(placeholder);
  if (editor.wifiScanInProgress || !count) return;

  const currentSsid = ui.ssidInput.value.trim();
  let firstMatchingSsidValue = "";
  for (let idx = 0; idx < items.length; idx++) {
    const net = items[idx];
    if (!net || typeof net.ssid !== "string" || !net.ssid.length) continue;

    const bssid = normalizeBssid(net.bssid || "");
    const rssiText = Number.isFinite(Number(net.rssi)) ? `${Math.round(Number(net.rssi))} dBm` : "n/a";
    const authmodeText = (typeof net.authmode === "string" && net.authmode.length) ? net.authmode : "unknown";
    const channelText = Number.isFinite(Number(net.channel)) ? `ch ${Math.round(Number(net.channel))}` : "ch ?";
    const details = [rssiText, authmodeText, channelText];
    if (bssid) {
      details.push(bssid);
    }
    if (net.connected === true) {
      details.push(t("wifi.scan.connected_tag", {}, "connected"));
    }

    const option = document.createElement("option");
    option.value = bssid || `${net.ssid}#${idx}`;
    option.dataset.ssid = net.ssid;
    option.dataset.bssid = bssid;
    option.textContent = `${net.ssid} (${details.join(", ")})`;
    select.appendChild(option);

    if (!firstMatchingSsidValue && net.ssid === currentSsid && (!currentBssid || bssid === currentBssid)) {
      firstMatchingSsidValue = option.value;
    }
  }

  if (firstMatchingSsidValue) {
    select.value = firstMatchingSsidValue;
  }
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
    const response = await fetch("/api/wifi/scan", {
      cache: "no-store",
      signal: controller.signal,
    });
    const data = await response.json().catch(() => null);
    if (!response.ok) throw new Error(data?.message || data?.error || `${response.status} ${response.statusText}`);
    if (!Array.isArray(data?.items)) throw new Error(t("common.request_failed"));
    editor.wifiScanItems = data.items;
    editor.wifiScanHasRun = true;
    setStatus(t("status.wifi_scan_complete", { count: editor.wifiScanItems.length }));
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

async function loadSettings(silent = false, signal) {
  const generation = deviceCapabilityGeneration();
  const networkRevision = networkStatus.revision;
  const draft = networkDraftReadRevision();
  const form = settingsFormSnapshot();
  const staleDraft = () => draft === null || draft !== networkDraftReadRevision() || form !== settingsFormSnapshot();
  // Only a read started after the latest write settled can replace its hardware values.
  const settledEdit = hardwareEdit?.pending ? null : hardwareEdit;
  if (!silent) {
    setStatus(t("status.loading_settings"));
  }
  try {
    const clockRequest = ++timezonePicker.requestId;
    const haRequest = ++haAccess.request;
    const settings = await apiGet("/api/settings", signal);
    if (!settings.time && !userIsAdmin()) {
      // Limited accounts receive clock status through the existing read-only endpoint.
      settings.time = await apiGet("/api/settings?time_only=1", signal).catch(() => ({}));
    }
    if (!userAccess.authenticated || generation !== deviceCapabilityGeneration()) return null;
    if (haRequest < haAccess.applied || haAccess.saving || staleDraft()) return editor.settings;
    if (typeof settings.ha?.enabled !== "boolean" && typeof settings.time?.ha_enabled === "boolean") {
      settings.ha = { ...settings.ha, enabled: settings.time.ha_enabled, epoch: settings.time.ha_epoch };
    }
    const previous = editor.settings?.ha;
    if (userIsAdmin() && hardwareEdit && hardwareEdit !== settledEdit && hardwareEdit.generation === generation) {
      settings.hardware = { ...settings.hardware, ...hardwareEdit.values };
    }
    editor.settings = settings;
    networkReceiveSettings(settings, networkRevision);
    haAccess.applied = haRequest;
    haStateChanged(previous);
    receiveTimezoneClock(settings.time, clockRequest);
    await loadI18nLanguage(editor.settings?.ui?.language || DEFAULT_UI_LANGUAGE, true, signal);
    if (!userAccess.authenticated || generation !== deviceCapabilityGeneration()) return null;
    if (staleDraft()) return editor.settings;
    renderSettings();
    resetSettingsDirty();
    renderRestoreNotice();
    if (!silent) {
      setStatus(t("status.settings_loaded"));
    }
    return editor.settings;
  } catch (err) {
    editor.settingsLoadError = String(err.message || err);
    if (!silent) {
      setStatus(t("status.settings_load_failed", { error: t("common.request_failed") }), true);
    }
    return null;
  }
}

function formatBytes(bytes) {
  const n = Number(bytes);
  if (!Number.isFinite(n) || n < 0) return "n/a";
  if (n === 0) return "0 B";
  const units = ["B", "KB", "MB"];
  let value = n;
  let unitIndex = 0;
  while (value >= 1024 && unitIndex < units.length - 1) {
    value /= 1024;
    unitIndex += 1;
  }
  const decimals = unitIndex === 0 || value >= 100 ? 0 : 1;
  return `${value.toFixed(decimals)} ${units[unitIndex]}`;
}

function parseJsonMaybe(text) {
  if (!text) return null;
  try {
    return JSON.parse(text);
  } catch (_) {
    return null;
  }
}

function otaProgressVars(status) {
  const written = Math.max(0, Number(status?.written) || 0);
  const total = Math.max(0, Number(status?.total) || 0);
  const rawProgress = Number(status?.progress);
  const progress = total > 0
    ? Math.min(100, Math.max(0, Number.isFinite(rawProgress) ? rawProgress : (written * 100) / total))
    : 0;
  return {
    progress: total > 0 ? String(Math.round(progress)) : "--",
    written: formatBytes(written),
    total: total > 0 ? formatBytes(total) : "n/a",
  };
}

function clearOtaStatusPoll() {
  if (editor.ota.pollTimerId) {
    window.clearTimeout(editor.ota.pollTimerId);
    editor.ota.pollTimerId = null;
  }
}

function scheduleOtaStatusPoll() {
  clearOtaStatusPoll();
  if (editor.activePane !== "settings") return;
  editor.ota.pollTimerId = window.setTimeout(() => {
    void loadOtaStatus(true);
  }, OTA_STATUS_POLL_MS);
}

function setOtaInfo(text, isError = false) {
  if (!el.settingsOtaInfo) return;
  el.settingsOtaInfo.textContent = text;
  el.settingsOtaInfo.classList.toggle("error", isError);
}

function setOtaProgress(percent) {
  if (!el.settingsOtaProgressBar) return;
  const n = Number(percent);
  const clamped = Number.isFinite(n) ? Math.min(100, Math.max(0, n)) : 0;
  el.settingsOtaProgressBar.style.width = `${clamped}%`;
  el.settingsOtaProgressBar.parentElement?.classList.toggle("hidden", clamped <= 0); // the bar only shows while an update runs
}

function setOtaControlsDisabled(disabled) {
  const busy = Boolean(disabled);
  if (el.startOtaUrlBtn) {
    el.startOtaUrlBtn.disabled = busy;
  }
  if (el.uploadOtaBtn) {
    el.uploadOtaBtn.disabled = busy;
  }
  if (el.settingsOtaUrl) {
    el.settingsOtaUrl.disabled = busy;
  }
  if (el.settingsOtaFile) {
    el.settingsOtaFile.disabled = busy;
  }
  if (el.settingsOtaAllowCapabilityChange) {
    el.settingsOtaAllowCapabilityChange.disabled = busy;
  }
}

function consumeOtaCapabilityConfirmation() {
  const box = el.settingsOtaAllowCapabilityChange;
  if (!box?.checked || box.disabled) return false;
  box.checked = false;
  return true;
}

/* Classify existing API diagnostics at the presentation boundary. Keep the API's
 * original error in editor.ota.status for diagnostics and older clients. */
function otaLocalizedError(error) {
  const text = String(error?.message || error || "");
  let reason = "network";
  if (text.includes("OTA capability confirmation required:")) reason = "capability";
  else if (/sha.?256|digest|verif/i.test(text)) reason = "integrity";
  else if (/allocate|memory|start OTA task/i.test(text)) reason = "memory";
  else if (/larger|partition|too large/i.test(text)) reason = "space";
  else if (/image|project name|chip|revision|header|incomplete/i.test(text)) reason = "image";
  else if (/write|boot partition/i.test(text)) reason = "write";
  else if (/already|busy|progress/i.test(text)) reason = "busy";
  return t(`settings.ota.failure.${reason}`);
}

function renderOtaStatus(status) {
  if (!el.settingsOtaInfo) return;

  const hasStatus = status && typeof status === "object";
  if (!hasStatus) {
    setOtaProgress(0);
    setOtaControlsDisabled(editor.ota.uploadInProgress);
    return;
  }

  const vars = otaProgressVars(status);
  const state = typeof status.state === "string" ? status.state : "idle";
  const running = Boolean(status.running);
  const rebooting = Boolean(status.rebooting);
  const progress = Number(vars.progress);
  setOtaProgress(Number.isFinite(progress) ? progress : 0);

  let text = "";
  let isError = false;
  if (state === "error") {
    text = t("settings.ota.error", { error: otaLocalizedError(status.error) });
    isError = true;
  } else if (rebooting) {
    text = t("settings.ota.rebooting");
  } else if (state === "success") {
    text = t("settings.ota.success");
  } else if (running && state === "url") {
    text = t("settings.ota.downloading", vars);
  } else if (running && state === "upload") {
    text = t("settings.ota.uploading", vars);
  } else if (running) {
    text = t("settings.ota.running", vars);
  } else {
    text = t("settings.ota.idle", {
      running: status.running_partition || "n/a",
      next: status.next_partition || "n/a",
      size: status.slot_size ? formatBytes(status.slot_size) : "n/a",
    });
  }

  const imageInfo = [
    status.project_name || "",
    status.version || "",
  ].filter(Boolean).join(" ");
  if (imageInfo) {
    text += `\n${imageInfo}`;
  }
  const targetPartition = status.partition || (running ? status.next_partition : "");
  if (targetPartition) {
    text += `\n${t("settings.ota.target_slot", { partition: targetPartition })}`;
  }

  setOtaInfo(text, isError);
  setOtaControlsDisabled(editor.ota.uploadInProgress || running || rebooting);
}

async function loadOtaStatus(silent = false) {
  if (!silent && el.settingsOtaInfo) {
    setOtaInfo(t("settings.ota.checking"));
  }
  try {
    const status = await apiGet("/api/ota/status");
    editor.ota.status = status;
    renderOtaStatus(status);
    applyUpdateStatus(status);
    if (status?.running || status?.rebooting) {
      scheduleOtaStatusPoll();
    } else {
      clearOtaStatusPoll();
    }
    return status;
  } catch (err) {
    const wasRebooting = Boolean(editor.ota.status?.rebooting);
    setOtaInfo(
      wasRebooting ? t("settings.ota.rebooting") : t("settings.ota.request_failed", { error: otaLocalizedError(err) }),
      !wasRebooting
    );
    if (!wasRebooting) {
      clearOtaStatusPoll();
    }
    return null;
  }
}

async function startOtaFromUrl() {
  const url = el.settingsOtaUrl?.value.trim() || "";
  if (!url) {
    setOtaInfo(t("settings.ota.no_url"), true);
    return;
  }

  const headers = { "Content-Type": "application/json" };
  if (consumeOtaCapabilityConfirmation()) headers["X-Betta-Allow-Capability-Change"] = "1";
  clearOtaStatusPoll();
  setOtaProgress(0);
  setOtaControlsDisabled(true);
  setOtaInfo(t("settings.ota.starting_url"));

  try {
    const response = await fetch("/api/ota/url", {
      method: "POST",
      headers,
      body: JSON.stringify({ url }),
    });
    const body = await response.text();
    const payload = parseJsonMaybe(body) || {};
    if (!response.ok || payload.ok === false) {
      throw new Error(payload.error || `${response.status} ${response.statusText}`);
    }
    editor.ota.status = payload;
    renderOtaStatus(payload);
    if (payload.running || payload.rebooting) {
      scheduleOtaStatusPoll();
    }
  } catch (err) {
    setOtaInfo(t("settings.ota.request_failed", { error: otaLocalizedError(err) }), true);
    setOtaControlsDisabled(false);
  }
}

async function uploadOtaFile() {
  const file = el.settingsOtaFile?.files?.[0];
  if (!file) {
    setOtaInfo(t("settings.ota.no_file"), true);
    return;
  }

  const allowCapabilityChange = consumeOtaCapabilityConfirmation();
  clearOtaStatusPoll();
  editor.ota.uploadInProgress = true;
  setOtaProgress(0);
  setOtaControlsDisabled(true);
  setOtaInfo(t("settings.ota.upload_progress", {
    progress: "0",
    written: "0 B",
    total: formatBytes(file.size),
  }));

  try {
    const payload = await new Promise((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      xhr.open("POST", "/api/ota/upload");
      xhr.setRequestHeader("Content-Type", "application/octet-stream");
      xhr.setRequestHeader("X-Betta-Request", "1");
      if (allowCapabilityChange) xhr.setRequestHeader("X-Betta-Allow-Capability-Change", "1");
      xhr.upload.onprogress = (event) => {
        if (!event.lengthComputable) return;
        const progress = Math.min(100, Math.max(0, (event.loaded * 100) / event.total));
        setOtaProgress(progress);
        setOtaInfo(t("settings.ota.upload_progress", {
          progress: String(Math.round(progress)),
          written: formatBytes(event.loaded),
          total: formatBytes(event.total),
        }));
      };
      xhr.onload = () => {
        if (xhr.status === 401) userShowLogin(t("users.expired"));
        const data = parseJsonMaybe(xhr.responseText) || {};
        if (xhr.status < 200 || xhr.status >= 300 || data.ok === false) {
          reject(new Error(data.error || `${xhr.status} ${xhr.statusText}`));
          return;
        }
        resolve(data);
      };
      xhr.onerror = () => reject(new Error(t("common.unknown_error")));
      xhr.onabort = () => reject(new Error("aborted"));
      xhr.send(file);
    });

    editor.ota.status = payload;
    renderOtaStatus(payload);
    if (el.settingsOtaFile) {
      el.settingsOtaFile.value = "";
    }
    if (payload?.running || payload?.rebooting) {
      scheduleOtaStatusPoll();
    }
  } catch (err) {
    setOtaInfo(t("settings.ota.request_failed", { error: otaLocalizedError(err) }), true);
    setOtaProgress(0);
  } finally {
    editor.ota.uploadInProgress = false;
    setOtaControlsDisabled(Boolean(editor.ota.status?.running || editor.ota.status?.rebooting));
  }
}

const STATUS_POLL_MS = 3000;
let statusTimer = null;

function formatKb(bytes) {
  if (!Number.isFinite(bytes) || bytes < 0) return "-";
  return `${Math.round(Number(bytes) / 1024)} KB`;
}

// Free-memory bar color: green with headroom, amber getting tight, red close to what this session's
// own investigation found actually starves the SDIO transport and the Room Import discovery gate
// (docs/development.md, "Memory and heap" -- int_largest pinned around 31 KB when things started dropping).
function memBarColor(freePercent) {
  if (freePercent < 15) return "#f85149";
  if (freePercent < 35) return "#d29922";
  return "#3fb950";
}

function updateMemBar(fillId, total, free) {
  const fill = document.getElementById(fillId);
  if (!fill) return;
  if (!(total > 0) || !Number.isFinite(free)) { fill.style.width = "0%"; return; }
  const pct = Math.max(0, Math.min(100, (free / total) * 100));
  fill.style.width = `${pct}%`;
  fill.style.backgroundColor = memBarColor(pct);
}

function chipFirmwareLabel(silicon) {
  const min = silicon.image_min_revision;
  const max = silicon.image_max_revision;
  if (!Number.isInteger(min) || !Number.isInteger(max) || min < 0 || max < min) {
    return t("settings.status.chip_firmware_unknown");
  }
  if (min === 100 && max === 199) return t("settings.status.chip_firmware_pre_v3");
  if (min === 300 && max === 399) return "v3.x";
  const rev = (n) => `v${Math.floor(n / 100)}.${n % 100}`;
  if (min > 300 && min <= 399 && max === 399) {
    return t("settings.status.chip_firmware_v3_from", { min: rev(min) });
  }
  return t("settings.status.chip_firmware_range", { min: rev(min), max: rev(max) });
}

// /api/version contains a cached C6 report: this renderer never schedules a radio RPC.
function renderC6MemoryStatus(info) {
  const set = (id, value) => {
    const node = document.getElementById(id);
    if (node) node.textContent = value;
  };
  const mem = info?.c6_memory;
  const bytes = (n) => Number.isFinite(n) && n >= 0 ? formatKb(n) : "--";
  const age = (n) => Number.isFinite(n) && n >= 0
    ? t("settings.status.c6_age", { seconds: Math.floor(n / 1000) }) : "--";
  const states = ["fresh", "stale", "collecting", "unavailable", "unsupported"];
  const state = states.includes(mem?.state) ? mem.state : "unavailable";
  // A co-processor image without the memory monitor (esp_hosted 3.x prebuilt) never reports: show nothing instead of a row that stays empty.
  const unsupported = state === "unsupported" || deviceCapability("hosted_c6") !== true;
  for (const id of ["settingsStatusC6Label", "settingsStatusC6Row"]) {
    const node = document.getElementById(id);
    if (node) node.hidden = unsupported;
  }
  if (unsupported) return;
  const status = t(`settings.status.c6_${state}`);
  const hasSample = mem?.available === true;
  set("settingsStatusC6", hasSample
    ? t("settings.status.c6_values", {
      free: bytes(mem.free_heap_bytes), min: bytes(mem.min_free_heap_bytes),
      largest: bytes(mem.internal_largest_block_bytes), age: age(mem.sample_age_ms), status,
    }) : status);
  set("settingsStatusC6Dma", t("settings.status.c6_dma", {
    free: bytes(hasSample ? mem.dma_free_bytes : null),
    largest: bytes(hasSample ? mem.dma_largest_block_bytes : null),
  }));
  const error = document.getElementById("settingsStatusC6Error");
  if (error) {
    error.hidden = !Number.isInteger(mem?.last_error_code) || mem.last_error_code === 0;
    error.textContent = error.hidden ? "" : t("settings.status.c6_error", { code: mem.last_error_code });
  }
  const incident = info?.wifi_diag?.c6_last_incident;
  set("settingsStatusC6Incident", incident
    ? t("settings.status.c6_incident", {
      free: bytes(incident.free_heap_bytes), age: age(incident.sample_age_ms),
      boot: t(incident.same_host_boot === true ? "settings.status.c6_this_boot" : "settings.status.c6_earlier_boot"),
    }) + (["net_watchdog", "http_watchdog"].includes(incident.restart_cause) ? ` ${t(`settings.status.c6_restart_${incident.restart_cause}`)}` : "")
    : t("settings.status.c6_no_incident"));
}

async function refreshDeviceStatus(fresh = false) {
  if (fresh) settingsVersionPoll?.abort();
  const pane = document.getElementById("settingsDeviceSection");
  if (!pane || pane.offsetParent === null) return;
  try {
    const info = await pollSettingsVersion();
    if (!info) return;
    renderC6MemoryStatus(info);
    const mem = info.memory || {};
    const cpu = info.cpu || {};
    const set = (id, text) => {
      const node = document.getElementById(id);
      if (node) node.textContent = text;
    };
    if (Array.isArray(cpu.load_percent)) set("settingsStatusCpu", cpu.load_percent.map((v) => `${v} %`).join(" / "));
    const ramKnown = Number.isFinite(mem.free_heap_internal) && mem.internal_total > 0;
    set("settingsStatusRam", ramKnown ? `${t("settings.status.free", { value: formatKb(mem.free_heap_internal) })}, ${t("settings.status.lowest", { value: formatKb(mem.min_free_heap_internal) })}, ${t("settings.status.of_total", { value: formatKb(mem.internal_total) })}` : "-");
    updateMemBar("settingsStatusRamBarFill", mem.internal_total, mem.free_heap_internal);
    const ramMinMarker = document.getElementById("settingsStatusRamBarMin");
    if (ramMinMarker) ramMinMarker.hidden = !ramKnown || !Number.isFinite(mem.min_free_heap_internal);
    if (ramMinMarker && !ramMinMarker.hidden) {
      const minPct = Math.max(0, Math.min(100, (mem.min_free_heap_internal / mem.internal_total) * 100));
      ramMinMarker.style.left = `${minPct}%`;
      ramMinMarker.title = t("settings.status.lowest", { value: formatKb(mem.min_free_heap_internal) });
    }
    if (mem.psram_total > 0 && Number.isFinite(mem.free_psram)) {
      set("settingsStatusPsram", `${t("settings.status.free", { value: formatKb(mem.free_psram) })}, ${t("settings.status.of_total", { value: formatKb(mem.psram_total) })}`);
      updateMemBar("settingsStatusPsramBarFill", mem.psram_total, mem.free_psram);
    } else { set("settingsStatusPsram", "-"); updateMemBar("settingsStatusPsramBarFill", 0, 0); }
    if (typeof info.reset_reason === "string") {
      const key = `settings.status.rr.${info.reset_reason}`;
      const text = t(key);
      set("settingsStatusReset", text === key ? info.reset_reason : text);
    }
    if (Number.isFinite(info.uptime_s)) {
      const s = Math.floor(info.uptime_s);
      set("settingsStatusUptime", `${Math.floor(s / 86400)} d ${Math.floor((s % 86400) / 3600)} h ${Math.floor((s % 3600) / 60)} min`);
    }
    const silicon = info.silicon;
    if (silicon && Number.isFinite(silicon.chip_revision)) {
      const rev = (n) => `v${Math.floor(n / 100)}.${n % 100}`;
      set("settingsStatusChip", t("settings.status.chip_value", {
        chip: silicon.chip_revision_text || rev(silicon.chip_revision),
        firmware: chipFirmwareLabel(silicon),
      }));
    }
    const boot = info.bootloader;
    if (boot && boot.built !== undefined) {
      set("settingsStatusBootloader", t(boot.rollback ? "settings.status.bootloader_ok" : "settings.status.bootloader_old"));
    } else {
      set("settingsStatusBootloader", t("settings.status.bootloader_unknown"));
    }
    const dump = info.coredump;
    renderCrashBanner(dump);
    if (el.coredumpUnsupportedHint) {
      // No coredump object at all (a failed status read) is shown like an unsupported one.
      const unsupported = !dump || dump.supported === false;
      el.coredumpUnsupportedHint.hidden = !unsupported;
      if (unsupported) {
        el.coredumpUnsupportedHint.textContent = t("settings.status.coredump_unsupported");
      }
    }
  } catch (_) {}
}

const REBOOT_LABEL_KEYS = {
  "settings restart": "settings.reboot.label.settings",
  "firmware update": "settings.reboot.label.ota",
  "factory reset": "settings.reboot.label.factory_reset",
  "coprocessor update": "settings.reboot.label.c6_update",
  "network watchdog": "settings.reboot.label.net_watchdog",
  "HTTP watchdog": "settings.reboot.label.http_watchdog",
  "panic": "settings.reboot.label.panic",
  "task watchdog": "settings.reboot.label.task_wdt",
  "interrupt watchdog": "settings.reboot.label.int_wdt",
  "watchdog": "settings.reboot.label.wdt",
  "power-on": "settings.reboot.label.power_on",
  "brownout": "settings.reboot.label.brownout",
  "software restart (untagged)": "settings.reboot.label.sw_untagged",
  "software restart": "settings.reboot.label.sw",
};

function formatRebootDuration(seconds) {
  const s = Math.max(0, Math.floor(seconds));
  if (s < 90) return `${s} s`;
  if (s < 5400) return `${Math.round(s / 60)} min`;
  if (s < 172800) return `${(s / 3600).toFixed(1)} h`;
  return `${(s / 86400).toFixed(1)} d`;
}

async function loadRebootHistory() {
  const box = document.getElementById("settingsRebootList");
  if (!box) return;
  try {
    const response = await fetch("/api/reboot-log", { cache: "no-store" });
    if (!response.ok) throw new Error(String(response.status));
    const data = await response.json();
    const entries = Array.isArray(data.entries) ? data.entries : [];
    box.textContent = "";
    if (!entries.length) {
      box.textContent = t("settings.reboot.empty");
      return;
    }
    for (const entry of entries) {
      const key = REBOOT_LABEL_KEYS[entry.label];
      const label = key && t(key) !== key ? t(key) : entry.label;
      // the wall time of the previous run's last refresh is when it ended; without a clock, name the boot instead
      const when = entry.previous_wall_epoch > 0
        ? panelCivilText(panelCivilTime(entry.previous_wall_epoch * 1000), { seconds: true })
        : t("settings.reboot.boot", { n: entry.seq });
      const line = document.createElement("div");
      line.textContent = entry.previous_run_known
        ? t("settings.reboot.line", { when, label, ran: formatRebootDuration(entry.previous_uptime_s), ram: formatKb(entry.min_free_internal) })
        : t("settings.reboot.line_unknown", { when, label });
      box.appendChild(line);
    }
  } catch (_) {
    box.textContent = t("settings.reboot.empty");
  }
}

async function loadDeviceLog() {
  const view = document.getElementById("settingsLogText");
  if (!view) return "";
  try {
    const response = await fetch("/api/log", { cache: "no-store" });
    const text = response.ok ? await response.text() : `HTTP ${response.status}`;
    view.textContent = text;
    view.scrollTop = view.scrollHeight;
    return text;
  } catch (err) {
    view.textContent = localizedRequestError(err);
    return "";
  }
}

// After restoring a backup the secrets are missing: keep reminding until they are set again.
const RESTORE_NOTICE_KEY = "betta-restore-notice";

function renderRestoreNotice() {
  const banner = document.getElementById("restoreNoticeBanner");
  if (!banner) return;
  const pending = storageGet(RESTORE_NOTICE_KEY) === "1";
  const s = editor.settings;
  if (!pending || !s) {
    banner.hidden = true;
    return;
  }
  const missing = [];
  if (s.wifi && s.wifi.password_set === false) missing.push("settings.restore_notice.wifi");
  if (s.ha && s.ha.access_token_set === false) missing.push("settings.restore_notice.token");
  if (s.mqtt && s.mqtt.enabled && s.mqtt.password_set === false) missing.push("settings.restore_notice.mqtt");
  if (!missing.length) {
    storageRemove(RESTORE_NOTICE_KEY);
    banner.hidden = true;
    return;
  }
  setTextById("restoreNoticeTitle", "settings.restore_notice.title");
  setTextById("restoreNoticeHint", "settings.restore_notice.hint");
  const list = document.getElementById("restoreNoticeList");
  if (list) {
    list.replaceChildren();
    for (const key of missing) {
      const li = document.createElement("li");
      li.textContent = t(key);
      list.appendChild(li);
    }
  }
  banner.hidden = false;
}

// ---- Alerts (doorbell): saved in the layout as "alerts" ----
const MAX_ALERTS = 4;
let alertDraft = null; // working copy of the alert list, kept until the layout is saved or reloaded
let alertDraftLayout = null;

function currentAlerts() {
  if (alertDraft === null || alertDraftLayout !== editor.layout) {
    alertDraftLayout = editor.layout;
    alertDraft = (Array.isArray(editor.layout?.alerts) ? editor.layout.alerts : []).map((alert) => ({ ...alert }));
  }
  return alertDraft;
}

function openAlertEntityPicker(input, domain, titleKey, titleFallback) {
  if (!input) return;
  openLightEntityPicker(`alert_${domain}`, {
    inspectorTarget: { input, domain, titleKey, titleFallback },
    configOverride: entityPickerConfigForDomain(domain, titleKey, titleFallback),
  });
}

function renderAlertList() {
  const box = document.getElementById("settingsAlertsList");
  if (!box) return;
  const alerts = currentAlerts();
  box.replaceChildren();
  alerts.forEach((alert, index) => {
    const card = document.createElement("div");
    card.className = "settings-box alert-fields";
    const field = (labelKey, key, placeholder, type = "text") => {
      const label = document.createElement("label");
      const span = document.createElement("span");
      span.textContent = t(labelKey);
      const input = document.createElement("input");
      input.type = type;
      input.value = alert[key] ?? "";
      input.placeholder = placeholder || "";
      input.addEventListener("input", () => { alert[key] = type === "number" ? Number(input.value || 0) : input.value; });
      input.addEventListener("change", () => { alert[key] = type === "number" ? Number(input.value || 0) : input.value.trim(); });
      label.append(span, input);
      return { label, input };
    };
    const withSearch = (built, domain, titleKey, fallback) => {
      const row = document.createElement("div");
      row.className = "entity-input-row";
      const btn = document.createElement("button");
      btn.type = "button";
      btn.className = "btn small entity-picker-btn";
      btn.textContent = t("settings.alerts.search");
      btn.addEventListener("click", () => openAlertEntityPicker(built.input, domain, titleKey, fallback));
      built.input.addEventListener("change", () => { /* value copied by the field's own listener */ });
      built.label.replaceChildren(built.label.firstChild, row);
      row.append(built.input, btn);
      return built.label;
    };
    const entity = field("settings.alerts.entity", "entity_id", "event.doorbell_ding");
    const title = field("settings.alerts.title", "title", t("settings.alerts.default_title"));
    const message = field("settings.alerts.message", "message", t("settings.alerts.default_message"));
    message.label.className = "alert-message-field";
    const timeout = field("settings.alerts.timeout", "timeout_sec", "30", "number");
    const action = field("settings.alerts.action", "action_entity_id", "button.door_open");
    const actionLabel = field("settings.alerts.action_label", "action_label", t("settings.alerts.default_action"));
    const camera = field("settings.alerts.camera", "camera_entity_id", "camera.front_door");
    const soundLabel = document.createElement("label");
    const soundTitle = document.createElement("span");
    soundTitle.textContent = t("settings.sound.heading");
    const sound = document.createElement("select");
    for (const [value, key] of [["none", "none"], ["chime", "chime"], ["notify", "notify"]]) {
      const option = document.createElement("option"); option.value = value;
      option.textContent = t(`settings.sound.${key}`); sound.appendChild(option);
    }
    sound.value = alert.sound || "none";
    sound.addEventListener("change", () => { alert.sound = sound.value; });
    soundLabel.append(soundTitle, sound);
    // The picker writes into the input and fires "change": keep the draft in step.
    const syncAfterPicker = (built, key) => built.input.addEventListener("change", () => { alert[key] = built.input.value.trim(); });
    syncAfterPicker(entity, "entity_id");
    syncAfterPicker(action, "action_entity_id");
    syncAfterPicker(camera, "camera_entity_id");
    const remove = document.createElement("button");
    remove.type = "button";
    remove.className = "btn small danger";
    remove.textContent = t("settings.alerts.remove");
    remove.addEventListener("click", () => {
      alerts.splice(index, 1);
      renderAlertList();
    });
    card.append(
      withSearch(entity, "event", "entity_picker.title_doorbell", "Choose an event"),
      title.label, message.label, timeout.label, soundLabel,
      withSearch(action, "button", "settings.alerts.action", "Button entity"),
      actionLabel.label,
      withSearch(camera, "camera", "settings.alerts.camera", "Camera"),
      remove,
    );
    box.appendChild(card);
  });
}

function bindAlerts() {
  const add = document.getElementById("settingsAlertsAdd");
  const save = document.getElementById("settingsAlertsSave");
  const msg = document.getElementById("settingsAlertsMsg");
  if (add) {
    add.addEventListener("click", () => {
      const alerts = currentAlerts();
      if (alerts.length >= MAX_ALERTS) {
        if (msg) msg.textContent = t("settings.alerts.limit");
        return;
      }
      alerts.push({ entity_id: "", sound: "chime", title: t("settings.alerts.default_title"), message: t("settings.alerts.default_message"), timeout_sec: 30, action_entity_id: "", action_label: "" });
      renderAlertList();
    });
  }
  if (save) {
    save.addEventListener("click", async () => {
      try {
        const cleaned = currentAlerts()
          .filter((alert) => (alert.entity_id || "").trim())
          .map((alert) => {
            const out = { entity_id: alert.entity_id.trim(), title: (alert.title || "").trim(), message: (alert.message || "").trim(), timeout_sec: Math.max(0, Math.round(Number(alert.timeout_sec) || 0)) };
            if (["chime", "notify"].includes(alert.sound)) out.sound = alert.sound;
            if ((alert.camera_entity_id || "").trim()) out.camera_entity_id = alert.camera_entity_id.trim();
            if ((alert.action_entity_id || "").trim()) {
              out.action_entity_id = alert.action_entity_id.trim();
              if ((alert.action_label || "").trim()) out.action_label = alert.action_label.trim();
            }
            return out;
          });
        if (cleaned.length) editor.layout.alerts = cleaned;
        else delete editor.layout.alerts;
        alertDraft = null;
        await saveLayout();
        renderAlertList();
        if (msg) msg.textContent = t("settings.alerts.saved");
      } catch (err) {
        if (msg) msg.textContent = t("settings.alerts.failed") + localizedRequestError(err);
      }
    });
  }
}

// ---- Backup: layout plus settings (without secrets), themes and translations in one file ----
async function backupGet(path) {
  const response = await fetch(path, { cache: "no-store" });
  if (!response.ok) throw new Error(`${path}: ${response.status}`);
  return response.json();
}

function settingsForBackup(s) {
  const network = networkConfigForBackup(s);
  const wifi = {
    ...(networkLegacyWifiAvailable() ? { ssid: s.wifi?.ssid || "", country_code: s.wifi?.country_code || "DE", bssid: s.wifi?.bssid || null } : {}),
    ...network.wifi,
  };
  return {
    ...(Object.keys(wifi).length ? { wifi } : {}),
    ...networkFields(s, ["mdns_hostname"]),
    ...(network.ethernet ? { ethernet: network.ethernet } : {}),
    ha: { ws_url: s.ha?.ws_url || "", rest_enabled: !!s.ha?.rest_enabled,
      ...(typeof s.ha?.enabled === "boolean" ? { enabled: s.ha.enabled } : {}) },
    mqtt: {
      enabled: !!s.mqtt?.enabled,
      broker_host: s.mqtt?.broker_host || "",
      broker_port: s.mqtt?.broker_port || 1883,
      tls_enabled: !!s.mqtt?.tls_enabled,
      username: s.mqtt?.username || "",
      topic_prefix: s.mqtt?.topic_prefix || "betta_ha_panel",
      device_name: s.mqtt?.device_name || "",
    },
    device: { room: s.device?.room || "" },
    topbar: {
      left_slots: s.topbar?.left_slots || ["date", ""],
      weather_entity_id: s.topbar?.weather_entity_id || null,
      stock_entity_id: s.topbar?.stock_entity_id || null,
    },
    hardware: hardwareForDevice(s.hardware, [], true),
    time: { ntp_server: s.time?.ntp_server || "", timezone: s.time?.timezone || "" },
    ui: { language: s.ui?.language || "de", style: s.ui?.style || UI_STYLE_DEFAULT, text_step: normalizeTextStep(s.ui?.text_step), page_animations: s.ui?.page_animations !== false },
    // Absent on a board without update support; restoring such a backup leaves the panel's own values.
    ...(s.ota ? { ota: { update_check: !!s.ota.update_check, include_prereleases: !!s.ota.include_prereleases, auto_install: !!s.ota.auto_install } } : {}),
  };
}

async function downloadBackup() {
  const msg = document.getElementById("settingsBackupMsg");
  try {
    if (msg) msg.textContent = t("settings.backup.creating");
    const rawLayout = await backupGet("/api/layout");
    const settings = await backupGet("/api/settings");
    setLegacyDeviceCapabilities(legacyHardwareFeatures(settings.hardware));
    const themeList = await backupGet("/api/themes");
    const customThemes = [];
    for (const theme of (themeList.themes || []).filter((item) => !item.builtin)) {
      customThemes.push(await backupGet(`/api/themes/get?id=${encodeURIComponent(theme.id)}`));
    }
    const languageList = await backupGet("/api/i18n/languages");
    const customLanguages = {};
    for (const lang of (languageList.languages || []).filter((item) => item.custom)) {
      customLanguages[lang.code] = await backupGet(`/api/i18n/custom?lang=${encodeURIComponent(lang.code)}`);
    }
    const cameras = await backupGet("/api/camera/config");
    setLegacyDeviceCapabilities({local_camera:cameras.supported, ambient_camera:cameras.motion_supported});
    const backup = {
      format: "betta-panel-backup",
      version: 1,
      created: new Date().toISOString(),
      device: { id: settings.device?.id || "", room: settings.device?.room || "" },
      layout: rawLayout.layout || rawLayout,
      settings: settingsForBackup(settings),
      themes: { active_id: themeList.active_id || "", custom: customThemes },
      languages: { custom: customLanguages },
      knx: { configuration: await backupGet("/api/knx/config"), enabled: !!(await backupGet("/api/knx")).enabled },
      cameras: capabilityMode === "unknown" ? {local:cameras.local,sources:cameras.sources} : cameraEditor.forWrite(cameras),
    };
    const blob = new Blob([JSON.stringify(backup, null, 2)], { type: "application/json" });
    const link = document.createElement("a");
    link.href = URL.createObjectURL(blob);
    const day = new Date().toISOString().slice(0, 10);
    link.download = `betta-backup-${backup.device.id || "panel"}-${day}.json`;
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 2000);
    if (msg) msg.textContent = t("settings.backup.created");
  } catch (err) {
    if (msg) msg.textContent = t("settings.backup.failed") + localizedRequestError(err);
  }
}

async function backupSend(path, method, body) {
  const response = await fetch(path, { method, headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) });
  if (!response.ok) {
    let detail = await response.text();
    try {
      const json = JSON.parse(detail);
      detail = (json.errors || []).join(", ") || json.error || detail;
    } catch (_) {}
    if (path === "/api/knx/config" && response.status === 400 &&
        typeof detail === "string" && detail.trim() === "Too many KNX communication objects") {
      throw new Error("knx.object_limit");
    }
    throw new Error(`${path}: ${detail}`);
  }
}

// A rollback may have left a valid, dormant local tile on the destination. The layout API
// accepts those IDs, but rejects new built-in-camera bindings on an unsupported build.
async function filterRestoreCameraTiles(layout, skipped) {
  if (deviceCapability("local_camera") === true) return;
  const local = widget => widget?.type === "camera_tile" && widget.camera_source === "local";
  const pages = layout.pages || [];
  if (!pages.some(page => page.widgets?.some(local))) return;
  const current = await backupGet("/api/layout");
  const keep = new Set((current.layout || current).pages.flatMap(page => (page.widgets || []).filter(local).map(w => w.id)));
  for (const page of pages) {
    if (!page.widgets) continue;
    page.widgets = page.widgets.filter(widget => {
      if (!local(widget) || keep.has(widget.id)) return true;
      skipped.push(`layout.${page.id}.${widget.id}`);
      return false;
    });
  }
}

async function restoreBackup() {
  const msg = document.getElementById("settingsBackupMsg");
  const input = document.getElementById("settingsBackupFile");
  try {
    if (!userAccess.authenticated || !userIsAdmin() || networkApplyActive()) return;
    if (!input || !input.files || !input.files[0]) {
      if (msg) msg.textContent = t("settings.backup.no_file");
      return;
    }
    const backup = JSON.parse(await input.files[0].text());
    const ha = backup?.settings?.ha;
    if (!backup || backup.format !== "betta-panel-backup" || !backup.layout || !backup.settings ||
        (ha !== undefined && (!ha || Array.isArray(ha) || typeof ha !== "object" ||
          ("enabled" in ha && typeof ha.enabled !== "boolean")))) {
      if (msg) msg.textContent = t("settings.backup.invalid");
      return;
    }
    const objects = backup.knx?.configuration?.comObjects;
    if (Array.isArray(objects) && objects.length > KNX_MAX_OBJECTS) throw new Error("knx.object_limit");
    if (backup.cameras && (!Array.isArray(backup.cameras.sources) ||
        (backup.cameras.local !== undefined && (!backup.cameras.local || typeof backup.cameras.local !== "object" ||
          Array.isArray(backup.cameras.local))))) throw new Error("Invalid camera backup");
    if (deviceCapabilitiesLegacy() && deviceCapability("local_camera") === null) {
      const destination = await backupGet("/api/camera/config");
      setLegacyDeviceCapabilities({local_camera:destination.supported, ambient_camera:destination.motion_supported});
    }
    const generation = deviceCapabilityGeneration();
    const skipped = [];
    await filterRestoreCameraTiles(backup.layout, skipped);
    const settings = {...backup.settings, reboot:true};
    if (settings.hardware) settings.hardware = hardwareForDevice(settings.hardware, skipped);
    sanitizeNetworkRestore(settings, skipped);
    const cameras = backup.cameras && cameraEditor.forWrite(backup.cameras);
    for (const field of Object.keys(backup.cameras?.local || {}))
      if (!Object.hasOwn(cameras.local || {}, field)) skipped.push("cameras.local." + field);
    const report = skipped.length ? "\n" + t("settings.backup.skipped", {fields:skipped.join(", ")}) : "";
    if (!window.confirm(t("settings.backup.confirm") + report)) return;
    if (msg) msg.textContent = t("settings.backup.restoring");
    normalizeLayoutWidgets(backup.layout);
    // Older backups omit KNX. Let the panel reject an invalid registry before any other write.
    if (backup.knx) {
      if (!backup.knx.configuration || typeof backup.knx.enabled !== "boolean") throw new Error("Invalid KNX backup");
      // Installing the registry on a running service can start reads before the next PUT disables it.
      if (!backup.knx.enabled && backup.knx.configuration.initial_sync?.enabled === true &&
          Array.isArray(objects) && objects.some(o => o?.initial_read === true) &&
          (await backupGet("/api/knx"))?.enabled !== false) {
        if (msg) msg.textContent = t("knx.restore_disable");
        return;
      }
      await backupSend("/api/knx/config", "PUT", backup.knx.configuration);
      await backupSend("/api/knx", "PUT", {enabled: backup.knx.enabled});
    }
    for (const [code, texts] of Object.entries(backup.languages?.custom || {})) {
      await backupSend(`/api/i18n/custom?lang=${encodeURIComponent(code)}`, "PUT", texts);
    }
    for (const theme of backup.themes?.custom || []) {
      await backupSend("/api/themes/custom", "PUT", theme);
    }
    if (backup.themes?.active_id) {
      await backupSend("/api/themes/active", "PUT", { id: backup.themes.active_id });
    }
    if (generation !== deviceCapabilityGeneration()) throw new Error(t("settings.capabilities.retry"));
    if (cameras) await backupSend("/api/camera/config", "PUT", cameras);
    await backupSend("/api/layout", "PUT", backup.layout);
    if (generation !== deviceCapabilityGeneration()) throw new Error(t("settings.capabilities.retry"));
    const result = await putSettings(settings);
    if (generation !== deviceCapabilityGeneration() || !userAccess.authenticated) return;
    const settled = confirmed => {
      if (confirmed) storageSet(RESTORE_NOTICE_KEY, "1");
      if (msg) msg.textContent = t(confirmed ? "settings.backup.restored" : "network.backup_not_kept") + report;
    };
    if (acceptNetworkSaveResult(result, settled)) {
      if (networkApplyActive() && msg) msg.textContent = t("network.backup_pending") + report;
    } else settled(true);
  } catch (err) {
    if (msg) {
      msg.textContent = err?.message === "knx.object_limit"
        ? t("knx.object_limit", {max: KNX_MAX_OBJECTS})
        : t("settings.backup.failed") + (networkFieldErrorText(err) || localizedRequestError(err));
    }
  }
}

function bindBackup() {
  bindAlerts();
  const down = document.getElementById("settingsBackupDownload");
  if (down) down.addEventListener("click", downloadBackup);
  const restore = document.getElementById("settingsBackupRestore");
  if (restore) restore.addEventListener("click", restoreBackup);
}

function bindFactoryReset() {
  bindBackup();
  const btn = document.getElementById("settingsFactoryBtn");
  const msg = document.getElementById("settingsFactoryMsg");
  if (!btn) return;
  btn.addEventListener("click", async () => {
    if (!window.confirm(t("settings.factory.confirm"))) return;
    btn.disabled = true;
    try {
      const response = await fetch("/api/factory-reset", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ confirm: "RESET" }),
      });
      if (!response.ok) throw new Error(await response.text());
      if (msg) msg.textContent = t("settings.factory.done");
    } catch (err) {
      btn.disabled = false;
      if (msg) msg.textContent = t("settings.factory.failed") + localizedRequestError(err);
    }
  });
}

// Restarts the panel without changing anything. It answers again after about 20 s; the page waits for that and refreshes the status.
function bindRestartPanel() {
  const btn = document.getElementById("settingsRestartBtn");
  const msg = document.getElementById("settingsRestartMsg");
  if (!btn) return;
  btn.addEventListener("click", async () => {
    btn.disabled = true;
    if (msg) msg.textContent = t("settings.restart.working");
    try {
      const response = await fetch("/api/restart", { method: "POST", headers: { "Content-Type": "application/json" } });
      if (!response.ok) throw new Error(await response.text());
    } catch (err) {
      btn.disabled = false;
      if (msg) msg.textContent = t("settings.restart.failed") + localizedRequestError(err);
      return;
    }
    const startedAt = Date.now();
    await new Promise((resolve) => setTimeout(resolve, 4000)); // the panel goes down first
    while (Date.now() - startedAt < 90000) {
      try {
        const response = await fetch("/api/version", { cache: "no-store" });
        if (response.ok) break;
      } catch (_) {
        // still restarting
      }
      await new Promise((resolve) => setTimeout(resolve, 2000));
    }
    btn.disabled = false;
    if (msg) msg.textContent = t("settings.restart.done");
    refreshDeviceStatus(true);
  });
}

function bindStatusControls() {
  bindFactoryReset();
  bindRestartPanel();
  if (!statusTimer) {
    statusTimer = setInterval(refreshDeviceStatus, STATUS_POLL_MS);
    refreshDeviceStatus();
  }
  const rebootDetails = document.getElementById("settingsRebootDetails");
  if (rebootDetails) rebootDetails.addEventListener("toggle", () => { if (rebootDetails.open) loadRebootHistory(); });
  const details = document.getElementById("settingsLogDetails");
  if (details) details.addEventListener("toggle", () => { if (details.open) loadDeviceLog(); });
  const refresh = document.getElementById("settingsLogRefresh");
  if (refresh) refresh.addEventListener("click", loadDeviceLog);
  const download = document.getElementById("settingsLogDownload");
  if (download) {
    download.addEventListener("click", async () => {
      const text = await loadDeviceLog();
      const link = document.createElement("a");
      link.href = URL.createObjectURL(new Blob([text], { type: "text/plain" }));
      link.download = "betta-panel-log.txt";
      link.click();
      setTimeout(() => URL.revokeObjectURL(link.href), 2000);
    });
  }
}

async function putSettings(payload, signal) {
  const response = await fetch("/api/settings", {
    signal,
    method: "PUT",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(payload),
  });
  let data, text;
  if (!response.ok && typeof response.text === "function") {
    text = await response.text();
    data = parseJsonMaybe(text);
  } else {
    try { data = await response.json(); } catch (_) {}
  }
  if (!response.ok || data?.ok === false) {
    throw Object.assign(new Error(data?.message || data?.error || text || t("common.request_failed")), {
      status: response.status, field: typeof data?.field === "string" ? data.field : "",
      code: data?.error, detail: data?.message, networkApply: data?.network_apply || data?.network?.apply,
    });
  }
  return data || {};
}

// Unsaved settings. Display, appearance, language, time zone and the top bar are stored and applied as
// they change; network, Home Assistant, MQTT, the time server and the room wait for "Save".
// The Save button is highlighted while one of them
// differs from what the panel has stored, and leaving the editor asks first, like unsaved layout edits.
function settingsSaveFields() {
  const station = networkStationEnabled("settings")
    ? [el.settingsWifiSsid, el.settingsWifiPassword, el.settingsWifiCountryCode, el.settingsWifiBssid] : [];
  return [...station,
    ...networkFormFields(),
    el.settingsHaUrl, el.settingsHaToken, el.settingsHaRestEnabled, el.settingsMqttEnabled, el.settingsMqttHost,
    el.settingsMqttPort, el.settingsMqttTls, el.settingsMqttUsername, el.settingsMqttPassword,
    el.settingsMqttTopicPrefix, el.settingsMqttDeviceName, el.settingsDeviceRoom, el.settingsNtpServer].filter(Boolean);
}

function settingsFieldValue(input) {
  return input.type === "checkbox" ? input.checked : input.value;
}

function settingsFormSnapshot() {
  return JSON.stringify(settingsSaveFields().map(settingsFieldValue));
}

function settingsHaveDraft() {
  // Disabled Wi-Fi credentials stay local and are excluded from the save payload.
  return editor.settingsDirty || (networkSupported("wifi_ipv4") && !networkStationEnabled("settings") &&
    (networkWifiChanged("settings") || !!el.settingsWifiPassword.value));
}

function updateSettingsDirty() {
  editor.settingsDirty = editor.settingsBaseline !== undefined && settingsFormSnapshot() !== editor.settingsBaseline;
  if (el.saveSettingsBtn) el.saveSettingsBtn.classList.toggle("unsaved-highlight", editor.settingsDirty);
}

function resetSettingsDirty() {
  editor.settingsBaseline = settingsFormSnapshot();
  updateSettingsDirty();
}

// Stored secrets (Wi-Fi password, access token, MQTT password): a status row with a Change
// button instead of an empty field; typing a new value works as before.
function secretFlag(path) {
  return path.split(".").reduce((node, key) => (node && typeof node === "object" ? node[key] : undefined), editor.settings) === true;
}

function setupSecretField(input) {
  if (input._secret) return input._secret;
  const row = document.createElement("div");
  row.className = "secret-editing-row";
  input.parentNode.insertBefore(row, input);
  row.appendChild(input);
  const cancel = document.createElement("button");
  cancel.type = "button";
  cancel.className = "btn small";
  row.appendChild(cancel);
  const stored = document.createElement("div");
  stored.className = "secret-stored";
  const badge = document.createElement("span");
  badge.className = "secret-badge";
  const dots = document.createElement("span");
  dots.className = "secret-dots";
  dots.textContent = "\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022";
  const change = document.createElement("button");
  change.type = "button";
  change.className = "btn small";
  stored.append(badge, dots, change);
  row.parentNode.insertBefore(stored, row);
  const state = { row, stored, badge, change, cancel, editing: false };
  change.onclick = () => {
    state.editing = true;
    renderSecretField(input);
    input.focus();
  };
  cancel.onclick = () => {
    input.value = "";
    state.editing = false;
    renderSecretField(input);
    input.dispatchEvent(new Event("input", { bubbles: true }));
  };
  input._secret = state;
  return state;
}

function renderSecretField(input) {
  const state = setupSecretField(input);
  const isSet = secretFlag(input.dataset.secretFlag || "");
  const showStored = isSet && !state.editing && input.value === "";
  state.stored.hidden = !showStored;
  state.row.hidden = showStored;
  state.badge.textContent = `\uD83D\uDD12 ${t("secret.stored")}`;
  state.change.textContent = t("secret.change");
  state.cancel.textContent = t("secret.cancel");
  state.cancel.hidden = !isSet;
  input.placeholder = isSet ? t("secret.new_value") : "";
}

function renderSecretFields() {
  for (const input of document.querySelectorAll("[data-secret-flag]")) {
    input._secret && (input._secret.editing = false);
    renderSecretField(input);
  }
}

// Dark (default) or light editor theme, remembered in the browser.
function applyEditorTheme(theme) {
  const value = theme === "light" ? "light" : "dark";
  document.documentElement.dataset.theme = value;
  storageSet("betta-editor-theme", value);
  const button = document.getElementById("themeToggleBtn");
  if (button) {
    button.textContent = value === "light" ? "\u263E" : "\u2600";
    const label = t(value === "light" ? "theme.to_dark" : "theme.to_light");
    button.title = label;
    button.setAttribute("aria-label", label);
  }
}

function initEditorTheme() {
  applyEditorTheme(storageGet("betta-editor-theme") || "dark");
  const button = document.getElementById("themeToggleBtn");
  if (button) {
    button.onclick = () => applyEditorTheme(document.documentElement.dataset.theme === "light" ? "dark" : "light");
  }
}

// Same rule as device_identity.c: lowercase ASCII, umlauts as ae/oe/ue/ss, other
// characters as single underscores, at most 16 characters.
function deviceSlug(room) {
  const map = { "\u00e4": "ae", "\u00f6": "oe", "\u00fc": "ue", "\u00df": "ss", "\u00c4": "ae", "\u00d6": "oe", "\u00dc": "ue" };
  let out = "";
  let sep = false;
  for (const ch of room) {
    const rep = map[ch] || (/[A-Za-z0-9]/.test(ch) ? ch.toLowerCase() : null);
    if (rep === null) {
      sep = out.length > 0;
      continue;
    }
    if (sep) out += "_";
    sep = false;
    out += rep;
    if (out.length >= 16) break;
  }
  return out.slice(0, 16);
}

// Device id at the top left: from the room typed in Settings, else what the panel reports.
function renderBuildTime() {
  if (!el.buildTimeLabel) return;
  const built = [panelBuildDate(editor.appBuildDate), editor.appBuildTime].filter(Boolean).join(" ");
  const commit = editor.appGitCommit || "";
  const text = commit ? `${built} (${commit})` : built;
  if (el.buildTimeValue) el.buildTimeValue.textContent = text;
  el.buildTimeLabel.hidden = built.length === 0;
}

// A short hardware tag next to the device id: which physical panel this editor session is talking to
// (useful with several panels open in different tabs). editor.appProject names the variant uniquely;
// screen size alone does not, paneljc and panel10 both report 1280x800. The full board string (with the
// paneljc panel revision detail) is the tooltip.
const BOARD_SHORT_LABELS = {
  "betta-ha-panel": "4\" (Waveshare)",
  "betta-ha-panel-s3-ws4": "4\" (Waveshare S3)",
  "betta-ha-panel-86-v1": "4\" (ETH-2RO v1.x)",
  "betta-ha-panel-86-v3": "4\" (ETH-2RO v3.x)",
  "betta-ha-panel-10.1": "10.1\" (panel10)",
  "betta-ha-panel-jc": "10.1\" (JC8012P4A1)",
  "betta-ha-panel-jc-v2": "10.1\" (JC8012P4A1 V2)",
  "betta-ha-panel-tab5": "5\" (Tab5)",
};

let boardIoController = null, boardIoProfile = "";
function renderBoardIo() {
  const io = document.getElementById("panel86Io");
  if (!io) return;
  const relayCount = deviceCapability("local_relay") === true ? deviceCapabilityLimit("relay_count") : 0;
  const rs485 = deviceCapability("rs485") === true;
  io.hidden = !userAccess.authenticated || !userIsAdmin() || (!relayCount && !rs485);
  const profile = [capabilityGeneration, relayCount, rs485, io.hidden].join("/");
  if (profile !== boardIoProfile) {
    boardIoProfile = profile;
    io.open = false;
    boardIoController?.abort();
  }
  io.ontoggle = async () => {
    boardIoController?.abort();
    if (!io.open || io.hidden) return;
    const controller = new AbortController();
    boardIoController = controller;
    const form = io.querySelector(".form");
    try {
      const { openBoardIo } = await import("/board/panel86.js");
      if (!controller.signal.aborted) await openBoardIo(form, editor.i18nLanguage, relayCount, rs485, controller.signal);
    } catch (error) { if (!controller.signal.aborted) form.textContent = error.message; }
  };
}

function renderBoardLabel(revision) {
  if (!el.boardLabel) return;
  const short = BOARD_SHORT_LABELS[editor.appProject] || "";
  const suffix = typeof revision === "string" && revision ? " " + revision : "";
  if (el.boardLabelValue) el.boardLabelValue.textContent = short + suffix;
  el.boardLabel.title = (editor.appBoard || "") + suffix;
  el.boardLabel.hidden = short.length === 0;
}

function renderDeviceId() {
  renderBuildTime();
  if (!el.deviceIdLabel) return;
  const room = (el.settingsDeviceRoom?.value || "").trim();
  const slug = deviceSlug(room);
  const reported = editor.settings?.device?.id || "";
  const id = slug ? `betta_ha_panel_${slug}` : reported;
  if (el.deviceIdValue) el.deviceIdValue.textContent = id;
  el.deviceIdLabel.hidden = id.length === 0;
  el.deviceIdLabel.title = room ? room : id;
  const set = (id2, text) => {
    const node = document.getElementById(id2);
    if (node) node.textContent = text || "-";
  };
  set("settingsDeviceIdValue", id);
  set("settingsDeviceNameValue", room ? `BETTA ${room}` : (editor.settings?.device?.name || "BETTA HA Panel"));
}

// Brightness, night mode and the camera features apply on the panel without a
// reboot: send them on every change (debounced) with "reboot": false.
function syncSaverFields() {
  updateClockSettingsVisibility();
  const mode = el.settingsSaverMode?.value || "disabled";
  if (el.settingsSaverTiming) el.settingsSaverTiming.hidden = mode === "disabled" || mode === "clock";
  if (el.settingsSaverWeatherFields) el.settingsSaverWeatherFields.hidden = mode !== "weather";
  if (el.settingsSaverPagesFields) el.settingsSaverPagesFields.hidden = mode !== "pages";
  if (el.settingsSaverPixelRefreshRow) el.settingsSaverPixelRefreshRow.hidden = mode === "disabled";
  if (el.settingsSaverAdvanced) el.settingsSaverAdvanced.hidden = mode === "disabled";
  if (el.settingsSaverHint) el.settingsSaverHint.textContent = t(`settings.saver.hint_${mode}`);
}

// Hiding dependent controls keeps their saved values, so disabling and re-enabling
// a feature restores the user's schedule and calibration instead of resetting them.
function syncDisplayFields() {
  const night = el.settingsHardwareNightEnabled?.checked === true;
  if (el.settingsNightFields) el.settingsNightFields.hidden = !night;
  if (el.settingsPresenceFields) el.settingsPresenceFields.hidden = deviceCapability("presence_detection") !== true ||
    !el.settingsHardwarePresenceWake?.checked;
  if (el.settingsNightPresenceRow) el.settingsNightPresenceRow.hidden = !night;
  if (!el.settingsHardwareAutoBrightness?.checked && el.settingsCameraBrightnessStatus) {
    el.settingsCameraBrightnessStatus.textContent = "";
  }
}

function readSoundHardware() {
  return { sound_enabled: el.settingsSoundEnabled?.checked === true,
    sound_volume: clamp(Number(el.settingsSoundVolume?.value ?? DEFAULT_SOUND_VOLUME), 0, 100),
    sound_night_mute: el.settingsSoundNightMute?.checked !== false };
}

async function testChime() {
  if (!userAccess.authenticated || !userIsAdmin() || deviceCapability("sound") !== true || !el.settingsSoundTestBtn || el.settingsSoundTestBtn.disabled) return;
  el.settingsSoundTestBtn.disabled = true;
  try {
    const response = await fetch("/api/sound/test", { method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ volume: readSoundHardware().sound_volume }) });
    if (!response.ok) throw new Error("request failed");
    if (el.settingsSoundStatus) el.settingsSoundStatus.textContent = t("settings.sound.queued");
  } catch (_) {
    if (el.settingsSoundStatus) el.settingsSoundStatus.textContent = t("settings.sound.failed");
  } finally { el.settingsSoundTestBtn.disabled = false; }
}

function readSaverHardware() {
  return {
    saver_mode: el.settingsSaverMode?.value || "disabled",
    clock: readClockSettings(),
    saver_timeout_minutes: clamp(Number(el.settingsSaverTimeout?.value || 10), 1, 120),
    saver_weather_minutes: clamp(Number(el.settingsSaverWeatherMinutes?.value || 30), 1, 120),
    saver_pages_minutes: clamp(Number(el.settingsSaverPagesMinutes?.value || 30), 1, 120),
    saver_page_interval_minutes: clamp(Number(el.settingsSaverPageInterval?.value || 5), 1, 30),
    saver_page_wake_home: el.settingsSaverPageWake?.value !== "stay",
    saver_weather_brightness_percent: clamp(Number(el.settingsSaverWeatherBrightness?.value || 5), 1, 30),
    saver_weather_entity_id: el.settingsSaverWeatherEntity?.value.trim() || "",
    saver_pixel_refresh: el.settingsSaverPixelRefresh?.checked !== false,
  };
}

function readHardwareSettings() {
  const hardware = {
    active_brightness: clamp(Number(el.settingsHardwareActiveBrightness?.value || 100), 1, 100),
    dim_brightness: clamp(Number(el.settingsHardwareDimBrightness?.value || 50), 1, 100),
    dim_timeout_seconds: clamp(Number(el.settingsHardwareDimTimeout?.value || 300), 5, 3600),
    night_enabled: el.settingsHardwareNightEnabled ? el.settingsHardwareNightEnabled.checked : false,
    night_brightness_percent: clamp(Number(el.settingsHardwareNightBrightness?.value ?? 1), 0, 100),
    night_start: el.settingsHardwareNightStart?.value || "22:00",
    night_end: el.settingsHardwareNightEnd?.value || "06:00",
    ...readSaverHardware(),
  };
  const put = (key, control, value) => {
    if (control && deviceCapability(hardwareSettingFeatures[key]) === true) hardware[key] = value;
  };
  put("rotation", el.settingsHardwareRotation, Number(el.settingsHardwareRotation?.value || 0));
  put("auto_rotation", el.settingsHardwareAutoRotation, el.settingsHardwareAutoRotation?.checked === true);
  put("auto_brightness", el.settingsHardwareAutoBrightness, el.settingsHardwareAutoBrightness?.checked === true);
  put("presence_wake", el.settingsHardwarePresenceWake, el.settingsHardwarePresenceWake?.checked === true);
  put("night_presence_wake", el.settingsHardwareNightPresenceWake, el.settingsHardwareNightPresenceWake?.checked === true);
  put("presence_sensitivity", el.settingsHardwarePresenceSensitivity,
    clamp(Number(el.settingsHardwarePresenceSensitivity?.value || 5), 1, 10));
  const sound = readSoundHardware();
  put("sound_volume", el.settingsSoundVolume, sound.sound_volume);
  put("sound_enabled", el.settingsSoundEnabled, sound.sound_enabled);
  put("sound_night_mute", el.settingsSoundNightMute, sound.sound_night_mute);
  return hardware;
}

let hardwareLiveTimer = null;
let hardwareEdit = null;
let hardwareWrites = Promise.resolve();

function rememberHardwareEdit(values) {
  clearTimeout(hardwareLiveTimer);
  hardwareEdit = { values, generation: deviceCapabilityGeneration(), pending: true };
  // A settings read may already be awaiting translations before it renders the form.
  if (editor.settings) editor.settings.hardware = { ...editor.settings.hardware, ...values };
  return hardwareEdit;
}

function writeHardwareSettings(edit, fullSettings) {
  const send = async () => {
    if (!userAccess.authenticated || !userIsAdmin() || edit.generation !== deviceCapabilityGeneration()) {
      if (fullSettings) throw new Error(t("common.request_failed"));
      return;
    }
    if (!fullSettings && edit !== hardwareEdit) return;
    return putSettings(fullSettings || { hardware: edit.values, reboot: false });
  };
  // Explicit Save and debounced writes must reach the same endpoint in edit order.
  const write = hardwareWrites.then(send, send);
  hardwareWrites = write;
  return write.finally(() => { edit.pending = false; });
}

function pushHardwareLive(event) {
  const requirement = event?.target?.closest?.("[data-requires-capability]")?.dataset.requiresCapability;
  if (requirement && !requirement.split(" ").some(key => deviceCapability(key) === true)) return;
  if (!userAccess.authenticated || !userIsAdmin()) return;
  const edit = rememberHardwareEdit(readHardwareSettings());
  hardwareLiveTimer = setTimeout(async () => {
    try {
      await writeHardwareSettings(edit);
    } catch (error) {
      setStatus(t("status.settings_save_failed", { error: t("common.request_failed") }), true);
    }
  }, 300);
}

// Language, appearance and the top bar apply without a reboot.
let uiLiveTimer = null;
function pushUiLive() {
  clearTimeout(uiLiveTimer);
  uiLiveTimer = setTimeout(async () => {
    const leftSlots = topbarLeftSlotsFromForm();
    const weatherEntity = el.settingsTopbarWeatherEntity?.value.trim() || "";
    const stockEntity = el.settingsTopbarStockEntity?.value.trim() || "";
    const payload = {
      ui: {
        language: normalizeUiLanguage(el.settingsLanguage?.value),
        style: el.settingsUiStyle ? el.settingsUiStyle.value : UI_STYLE_DEFAULT,
        text_step: el.settingsUiTextStep ? normalizeTextStep(el.settingsUiTextStep.value) : 0,
        page_animations: el.settingsPageAnimations?.checked !== false,
      },
      topbar: { left_slots: leftSlots, weather_entity_id: weatherEntity || null, stock_entity_id: stockEntity || null },
      reboot: false,
    };
    try {
      await putSettings(payload);
    } catch (error) {
      setStatus(t("status.settings_save_failed", { error: t("common.request_failed") }), true);
    }
  }, 400);
}

function updateRotationFields() {
  if (el.settingsManualRotationRow) el.settingsManualRotationRow.hidden = deviceCapability("rotation") !== true ||
    (deviceCapability("auto_rotation") === true && el.settingsHardwareAutoRotation?.checked === true);
}

function bindHardwareLive() {
  el.settingsHardwareAutoRotation?.addEventListener("change", updateRotationFields);
  if (el.settingsTimezone) el.settingsTimezone.addEventListener("change", pushTimezoneLive);
  for (const input of [el.settingsUiStyle, el.settingsPageAnimations, el.settingsUiTextStep, el.settingsLanguage, el.settingsTopbarSlot1,
    el.settingsTopbarSlot2, el.settingsTopbarSlot3, el.settingsTopbarWeatherEntity, el.settingsTopbarStockEntity]) {
    if (input) input.addEventListener("change", pushUiLive);
  }
  if (el.settingsUiTextStep) el.settingsUiTextStep.addEventListener("change", () => {
    updateTextStepInfo();
    renderCanvas();
  });
  const inputs = [
    el.settingsSoundVolume,
    el.settingsHardwareActiveBrightness,
    el.settingsHardwareDimBrightness,
    el.settingsHardwareNightBrightness,
    el.settingsHardwarePresenceSensitivity,
    el.settingsSaverWeatherBrightness,
  ];
  for (const input of inputs) {
    if (input) input.addEventListener("input", pushHardwareLive);
  }
  bindClockSettings();
  const changes = [
    el.settingsSoundEnabled, el.settingsSoundNightMute,
    el.settingsHardwareDimTimeout,
    el.settingsHardwareAutoRotation, el.settingsHardwareRotation,
    el.settingsHardwareAutoBrightness,
    el.settingsHardwarePresenceWake,
    el.settingsHardwareNightPresenceWake,
    el.settingsHardwareNightEnabled,
    el.settingsHardwareNightStart,
    el.settingsHardwareNightEnd,
    el.settingsSaverMode,
    el.settingsSaverTimeout,
    el.settingsSaverWeatherMinutes,
    el.settingsSaverPagesMinutes,
    el.settingsSaverPageInterval,
    el.settingsSaverPageWake,
    el.settingsSaverWeatherEntity,
    el.settingsSaverPixelRefresh,
  ];
  for (const input of changes) {
    if (input) input.addEventListener("change", pushHardwareLive);
  }
  for (const input of [el.settingsHardwareNightEnabled, el.settingsHardwarePresenceWake, el.settingsHardwareAutoBrightness]) {
    if (input) input.addEventListener("change", syncDisplayFields);
  }
  if (el.settingsSoundTestBtn) el.settingsSoundTestBtn.addEventListener("click", testChime);
  if (el.settingsSoundVolume) el.settingsSoundVolume.addEventListener("input", () =>
    setPercentSlider(el.settingsSoundVolume, el.settingsSoundVolumeValue, el.settingsSoundVolume.value, 0));
  if (el.settingsSaverMode) el.settingsSaverMode.addEventListener("change", () => {
    if (el.settingsSaverMode.value === "weather" && !el.settingsSaverWeatherEntity?.value &&
        el.settingsTopbarWeatherEntity?.value) {
      el.settingsSaverWeatherEntity.value = el.settingsTopbarWeatherEntity.value;
    }
    syncSaverFields();
  });
  if (el.settingsSaverWeatherBrightness) el.settingsSaverWeatherBrightness.addEventListener("input", () =>
    setPercentSlider(el.settingsSaverWeatherBrightness, el.settingsSaverWeatherBrightnessValue,
      el.settingsSaverWeatherBrightness.value));
}

// The three "Reset to defaults" buttons: write the firmware's own defaults into the form fields and
// save through the same debounced push the fields already use on every normal edit, so this is not a
// second, separate save path to keep in sync. Values mirror runtime_settings_set_defaults() (settings/
// runtime_settings.c) and its APP_DISPLAY_* constants (app_config.h) exactly -- keep them matching if
// either changes.
function resetDisplayDefaults() {
  fillClockSettings();
  if (typeof stopBrightnessTest === "function" && (brightnessTestState.active || brightnessTestBusy)) {
    void stopBrightnessTest();
  }
  setPercentSlider(el.settingsHardwareActiveBrightness, el.settingsHardwareActiveBrightnessValue, 100);
  setPercentSlider(el.settingsHardwareDimBrightness, el.settingsHardwareDimBrightnessValue, 50);
  setPercentSlider(el.settingsHardwareNightBrightness, el.settingsHardwareNightBrightnessValue, 1, 0);
  if (el.settingsHardwareDimTimeout) el.settingsHardwareDimTimeout.value = "300";
  if (el.settingsSaverMode) el.settingsSaverMode.value = "disabled";
  if (el.settingsSaverTimeout) el.settingsSaverTimeout.value = "10";
  if (el.settingsSaverWeatherMinutes) el.settingsSaverWeatherMinutes.value = "30";
  if (el.settingsSaverPagesMinutes) el.settingsSaverPagesMinutes.value = "30";
  if (el.settingsSaverPageInterval) el.settingsSaverPageInterval.value = "5";
  if (el.settingsSaverPageWake) el.settingsSaverPageWake.value = "home";
  setPercentSlider(el.settingsSaverWeatherBrightness, el.settingsSaverWeatherBrightnessValue, 5);
  if (el.settingsSaverWeatherEntity) el.settingsSaverWeatherEntity.value = "";
  if (el.settingsSaverPixelRefresh) el.settingsSaverPixelRefresh.checked = true;
  syncSaverFields();
  if (el.settingsHardwareNightEnabled) el.settingsHardwareNightEnabled.checked = true;
  if (el.settingsHardwareNightStart) el.settingsHardwareNightStart.value = "22:00";
  if (el.settingsHardwareNightEnd) el.settingsHardwareNightEnd.value = "06:00";
  if (el.settingsHardwareAutoRotation) el.settingsHardwareAutoRotation.checked = deviceCapabilityDefault("auto_rotation");
  if (el.settingsHardwareRotation) el.settingsHardwareRotation.value = "0";
  updateRotationFields();
  if (el.settingsHardwareAutoBrightness) el.settingsHardwareAutoBrightness.checked = deviceCapabilityDefault("auto_brightness");
  if (el.settingsHardwarePresenceWake) el.settingsHardwarePresenceWake.checked = deviceCapabilityDefault("presence_wake");
  if (el.settingsHardwareNightPresenceWake) el.settingsHardwareNightPresenceWake.checked = false;
  if (el.settingsHardwarePresenceSensitivity) {
    el.settingsHardwarePresenceSensitivity.value = "5";
    if (el.settingsHardwarePresenceSensitivityValue) el.settingsHardwarePresenceSensitivityValue.textContent = "5";
  }
  syncDisplayFields();
  pushHardwareLive();
  setStatus(t("settings.reset.done"));
}

function fillPageAnimationSettings(ui = {}) {
  if (el.settingsPageAnimations) el.settingsPageAnimations.checked = ui.page_animations !== false;
}

function resetAppearanceDefaults() {
  if (el.settingsPageAnimations) el.settingsPageAnimations.checked = true;
  if (el.settingsUiStyle) {
    el.settingsUiStyle.value = UI_STYLE_DEFAULT;
    el.settingsUiStyle.dispatchEvent(new Event("change", { bubbles: true }));
  }
  setStatus(t("settings.reset.done"));
}

function resetTopbarDefaults() {
  if (el.settingsTopbarSlot1) el.settingsTopbarSlot1.value = "date";
  if (el.settingsTopbarSlot2) el.settingsTopbarSlot2.value = "";
  if (el.settingsTopbarSlot3) el.settingsTopbarSlot3.value = "";
  if (el.settingsTopbarWeatherEntity) el.settingsTopbarWeatherEntity.value = "";
  if (el.settingsTopbarStockEntity) el.settingsTopbarStockEntity.value = "";
  pushUiLive();
  setStatus(t("settings.reset.done"));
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

function showConnectionError(details, field, key) {
  if (editor.activePane === "settings") setActiveSettingsSection("settingsHaSection");
  details.open = true;
  const secret = field._secret;
  (secret?.row.hidden ? secret.change : field).focus();
  setStatus(t(key), true);
}

function confirmServiceSettings(stored, { ha, mqtt }) {
  const savedHa = stored.ha ??= {};
  const savedMqtt = stored.mqtt ??= {};
  if (ha.access_token) savedHa.access_token_set = true;
  savedHa.ws_url = ha.ws_url;
  savedHa.configured = !!(ha.ws_url && savedHa.access_token_set);
  if (mqtt.password) savedMqtt.password_set = true;
  if (savedMqtt.broker_host !== mqtt.broker_host || savedMqtt.enabled !== mqtt.enabled) savedMqtt.connected = false;
  savedMqtt.enabled = mqtt.enabled;
  savedMqtt.broker_host = mqtt.broker_host;
  savedMqtt.configured = mqtt.enabled && !!mqtt.broker_host;
  renderHaSwitch();
  renderMqttInfo();
}

let settingsSaving = false;
async function saveSettings() {
  if (!userAccess.authenticated || !userIsAdmin() || settingsSaving || networkApplyActive()) return;
  clearNetworkFieldError("settings");
  const wifi = networkWifiValues("settings");
  const wifiPassword = el.settingsWifiPassword.value || "";
  const wifiBssidRaw = el.settingsWifiBssid?.value || "";
  const writeWifi = networkStationEnabled("settings") && (!networkEnhanced() ||
    networkWifiChanged("settings", wifi) || wifiPassword || (wifiBssidRaw.trim() && !wifi.bssid));
  const haUrl = el.settingsHaUrl.value.trim();
  const haToken = el.settingsHaToken.value.trim();
  const haRestEnabled = Boolean(el.settingsHaRestEnabled?.checked);
  const mqttEnabled = Boolean(el.settingsMqttEnabled?.checked);
  const mqttHost = el.settingsMqttHost?.value.trim() || "";
  const mqttPort = clamp(Number(el.settingsMqttPort?.value || 1883), 1, 65535);
  const mqttTls = Boolean(el.settingsMqttTls?.checked);
  const mqttUsername = el.settingsMqttUsername?.value.trim() || "";
  const mqttPassword = el.settingsMqttPassword?.value || "";
  const mqttTopicPrefix = el.settingsMqttTopicPrefix?.value.trim() || "";
  const mqttDeviceName = el.settingsMqttDeviceName?.value.trim() || "";
  const topbarLeftSlots = topbarLeftSlotsFromForm();
  const weatherEntity = el.settingsTopbarWeatherEntity?.value.trim() || "";
  const stockEntity = el.settingsTopbarStockEntity?.value.trim() || "";
  const ntpServer = el.settingsNtpServer.value.trim();
  const language = normalizeUiLanguage(el.settingsLanguage?.value);

  if (writeWifi && !wifi.country_code) {
    setStatus(t("settings.language.invalid_country"), true);
    return;
  }
  if (writeWifi && wifiBssidRaw.trim().length > 0 && !wifi.bssid) {
    setStatus(t("settings.language.invalid_bssid"), true);
    return;
  }
  if (haUrl && !haUrl.startsWith("ws://") && !haUrl.startsWith("wss://")) {
    return showConnectionError(el.settingsHaConnection, el.settingsHaUrl, "settings.language.invalid_ha_url");
  }
  // The panel refuses to send a stored secret to a new address: type the token / password again with it.
  const stored = editor.settings || {};
  if (stored.ha?.access_token_set && haUrl !== (stored.ha.ws_url || "") && haToken.length === 0) {
    return showConnectionError(el.settingsHaConnection, el.settingsHaToken, "settings.ha.token_needed_for_url");
  }
  if (stored.mqtt?.password_set && mqttHost !== (stored.mqtt.broker_host || "") && mqttPassword.length === 0) {
    return showConnectionError(el.settingsMqttConnection, el.settingsMqttPassword, "settings.mqtt.password_needed_for_host");
  }

  const network = networkProfilesPayload("settings");
  if (networkMdnsSupported()) {
    const hostname = networkNode("settingsMdnsHostname");
    hostname.value = networkHostname(hostname.value);
    if (hostname.value !== networkDrafts.settings.mdns) network.mdns_hostname = hostname.value;
  }
  if (writeWifi) network.wifi = { ...network.wifi, ...wifi, ...(wifiPassword ? { password: wifiPassword } : {}) };
  const payload = {
    ...network,
    ha: {
      ws_url: haUrl,
      rest_enabled: haRestEnabled,
    },
    mqtt: {
      enabled: mqttEnabled,
      broker_host: mqttHost,
      broker_port: mqttPort,
      tls_enabled: mqttTls,
      username: mqttUsername,
      topic_prefix: mqttTopicPrefix,
      device_name: mqttDeviceName,
    },
    device: {
      room: el.settingsDeviceRoom?.value.trim() || "",
    },
    topbar: {
      left_slots: topbarLeftSlots,
      weather_entity_id: weatherEntity || null,
      stock_entity_id: stockEntity || null,
    },
    hardware: readHardwareSettings(),
    time: {
      ntp_server: ntpServer,
    },
    ui: {
      language,
      style: el.settingsUiStyle ? el.settingsUiStyle.value : UI_STYLE_DEFAULT,
      page_animations: el.settingsPageAnimations?.checked !== false,
    },
    reboot: "auto",
  };
  if (haToken.length > 0) {
    payload.ha.access_token = haToken;
  }
  if (mqttPassword.length > 0) {
    payload.mqtt.password = mqttPassword;
  }

  const fields = settingsSaveFields().map(input => [input, settingsFieldValue(input)]);
  const before = editor.settingsBaseline;
  const generation = deviceCapabilityGeneration();
  networkDraftRevision++;
  settingsSaving = true;
  setStatus(t("status.saving_settings"));
  try {
    const result = await writeHardwareSettings(rememberHardwareEdit(payload.hardware), payload);
    if (!userAccess.authenticated || generation !== deviceCapabilityGeneration()) return;
    const clearPasswords = new Set();
    if (payload.wifi?.password) clearPasswords.add(el.settingsWifiPassword);
    const ap = payload.wifi?.ap;
    if (ap?.password || ap?.clear_password) clearPasswords.add(networkNode(networkApInputs.password));
    const apReset = ap?.clear_password ? networkNode(networkApInputs.clear_password) : null;
    const apResetIndex = apReset ? fields.findIndex(([input]) => input === apReset) : -1;
    const values = fields.map(([input, value]) => {
      if (!clearPasswords.has(input)) return value;
      if (settingsFieldValue(input) === value) input.value = "";
      return "";
    });
    const submitted = JSON.stringify(values);
    editor.settingsBaseline = submitted;
    updateSettingsDirty();
    const settleDraft = networkDraftAfterSave("settings", payload);
    const settled = confirmed => {
      if (editor.settingsBaseline === submitted) {
        // Keep the non-secret choice in the draft on rollback. Only consume it on confirmation.
        if (!confirmed) editor.settingsBaseline = before;
        else {
          if (apResetIndex >= 0) {
            apReset.checked = false;
            values[apResetIndex] = false;
          }
          confirmServiceSettings(stored, payload);
          fields.forEach(([input, value], index) => {
            if (input !== el.settingsHaToken && input !== el.settingsMqttPassword) return;
            values[index] = "";
            if (input.value !== value || !value) return;
            input.value = "";
            if (input._secret) {
              input._secret.editing = false;
              renderSecretField(input);
            }
          });
          editor.settingsBaseline = JSON.stringify(values);
        }
        updateSettingsDirty();
      }
      settleDraft(confirmed);
    };
    if (acceptNetworkSaveResult(result, settled)) {
      syncNetworkFormVisibility();
      renderNetworkDraftInfo();
      setStatus(t(`network.apply_${result.network_apply.state}`));
    } else {
      settled(true);
      setStatus(t(result?.rebooting === false ? "status.settings_saved" : "status.settings_saved_reboot"));
    }
  } finally {
    settingsSaving = false;
  }
}
