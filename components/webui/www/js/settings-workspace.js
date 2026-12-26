/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * Settings navigation, section visibility and the browser theme.
 */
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
  return userSettingsSections().filter(item => item.requiresCapability === "wifi_csi" ? wifiCsiAvailable()
    : !item.requiresCapability || deviceCapability(item.requiresCapability) === true);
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
  if (item.sectionId === "settingsTopbarSection" && editor.activePane === "settings" &&
      el.settingsSonosAlarmVisible?.checked && sonosAlarmDiscovery.status === "idle") {
    void discoverSonosAlarmOptions();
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
  el.layoutTabBtn.setAttribute("aria-selected", String(showLayout));
  el.settingsTabBtn.setAttribute("aria-selected", String(showSettings));
  document.getElementById("remoteTabBtn")?.setAttribute("aria-selected", String(showRemote));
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

function applySectionCollapseState() {
  setSectionCollapsed("pages", editor.sectionCollapsed.pages);
  setSectionCollapsed("widgets", editor.sectionCollapsed.widgets);
  setSectionCollapsed("inspector", editor.sectionCollapsed.inspector);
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
