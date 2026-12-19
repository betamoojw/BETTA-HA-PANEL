/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 * Device-scoped discovery. Optional controls stay hidden until firmware reports support.
 */
let capabilityMode = "pending", capabilityIdentity = "", capabilityGeneration = 0;
let capabilityManifest = {}, legacyFeatures = {}, remoteEligible = false;
let versionRequest = 0, versionController = null;

function deviceCapabilityGeneration() { return capabilityGeneration; }
function deviceCapabilitiesLegacy() { return capabilityMode === "legacy"; }
function deviceCapability(key) {
  const value = (deviceCapabilitiesLegacy() ? legacyFeatures : capabilityManifest.features)?.[key];
  return typeof value === "boolean" ? value : null;
}
function deviceCapabilityLimit(key) {
  const value = capabilityManifest.limits?.[key];
  if (Number.isSafeInteger(value) && value >= 0) return value;
  if (deviceCapabilitiesLegacy() && key === "relay_count" && deviceCapability("local_relay")) return 2;
  return 0;
}
function deviceCapabilityDefault(key) {
  if (deviceCapabilitiesLegacy()) {
    // These are the defaults in runtime_settings_set_defaults on pre-manifest builds.
    if (key === "auto_rotation") return editor.appProject === "betta-ha-panel-tab5";
    return ["betta-ha-panel-jc", "betta-ha-panel-jc-v2"].includes(editor.appProject);
  }
  return capabilityManifest.defaults?.[key] === true;
}
function remoteWorkspaceAvailable() {
  return userAccess.authenticated && userCanEdit() && deviceCapability("remote_display") === true && remoteEligible;
}
function legacyHardwareFeatures(hardware) {
  return {sound: hardware?.sound_supported, rotation: hardware?.rotation_supported,
    auto_rotation: hardware?.auto_rotation_supported};
}
function setLegacyDeviceCapabilities(features) {
  if (!deviceCapabilitiesLegacy()) return;
  let changed = false;
  for (const [key, value] of Object.entries(features)) {
    if (typeof value !== "boolean" || value === legacyFeatures[key]) continue;
    legacyFeatures[key] = value;
    changed = true;
  }
  if (changed) applyCapabilityVisibility();
}
function acceptDeviceVersion(payload) {
  const manifest = payload?.capabilities;
  const mode = manifest === undefined && (payload?.project || payload?.version) ? "legacy"
    : manifest?.schema_version === 1 && manifest.features && typeof manifest.features === "object" &&
      !Array.isArray(manifest.features) ? "manifest" : "unknown";
  const identity = JSON.stringify([mode, payload?.project, payload?.version, payload?.git_commit,
    payload?.build_date, payload?.build_time, manifest]);
  if (identity !== capabilityIdentity) {
    capabilityIdentity = identity;
    capabilityGeneration++;
    legacyFeatures = {};
  }
  capabilityMode = mode;
  capabilityManifest = mode === "manifest" ? manifest : {};
  remoteEligible = (payload?.remote_display_supported ?? payload?.remote_display) === true;
  if (mode === "legacy") {
    // api_version.c added camera only on sensing builds. A failed sensor still has a camera object.
    const ambient = !!payload.camera;
    const io = /^betta-ha-panel-86-v[13]$/.test(payload.project || "");
    Object.assign(legacyFeatures, {ambient_camera:ambient, auto_brightness:ambient, presence_detection:ambient,
      local_relay:io, rs485:io, remote_display:remoteEligible, remote_touch:remoteEligible,
      hosted_c6:!!payload.c6_memory});
  }
  applyCapabilityVisibility();
}
function invalidateDeviceCapabilities() {
  ++versionRequest;
  versionController?.abort();
  settingsVersionPoll?.abort();
  acceptDeviceVersion(null);
}
function syncCapabilityModules() {
  window.RemoteDisplay?.capabilitiesChanged?.();
  window.xiaozhiCapabilitiesChanged?.();
  cameraEditor.capabilitiesChanged?.();
}
function applyCapabilityVisibility() {
  for (const node of document.querySelectorAll("[data-requires-capability]")) {
    node.hidden = !node.dataset.requiresCapability.split(" ").some(key => deviceCapability(key) === true);
  }
  const retry = document.getElementById("deviceCapabilityRetry");
  if (retry) retry.hidden = capabilityMode !== "unknown" || !userAccess.authenticated;
  document.getElementById("remoteTabBtn")?.classList.toggle("hidden", !remoteWorkspaceAvailable());
  document.querySelector(".mode-tabs")?.classList.toggle("has-remote", remoteWorkspaceAvailable());
  if (editor.activePane === "remote" && !remoteWorkspaceAvailable()) setActivePane("layout");
  if (el.settingsNavButtons) {
    syncSettingsNavigation();
    if (activeSettingsNavItem()?.sectionId !== editor.activeSettingsSection)
      setActiveSettingsSection(editor.activeSettingsSection);
  }
  renderBoardIo();
  if (deviceCapability("hosted_c6") !== true) renderC6MemoryStatus(null);
  updateRotationFields();
  syncDisplayFields();
  if (deviceCapability("presence_detection") !== true || !userAccess.authenticated) stopCameraTest();
  syncCapabilityModules();
  networkCapabilitiesChanged();
}

// Match writable fields in api_settings.c. Keep unrecognized fields portable across editor releases.
const hardwareSettingFeatures = {
  rotation: "rotation", auto_rotation: "auto_rotation", auto_brightness: "auto_brightness",
  presence_wake: "presence_detection", night_presence_wake: "presence_detection", presence_sensitivity: "presence_detection",
  sound_enabled: "sound", sound_volume: "sound", sound_night_mute: "sound",
};
function hardwareForDevice(hardware, skipped = [], archive = false) {
  const result = {...hardware};
  for (const key of ["rotation_supported", "auto_rotation_supported", "sound_supported"]) delete result[key];
  for (const [field, feature] of Object.entries(hardwareSettingFeatures)) {
    const support = deviceCapability(feature);
    if (Object.hasOwn(result, field) && support !== true && !(archive && support === null)) {
      delete result[field];
      skipped.push("hardware." + field);
    }
  }
  return result;
}
