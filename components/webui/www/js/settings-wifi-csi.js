/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 * Wi-Fi CSI uses the station draft and the normal settings Save action.
 */
const wifiCsiDefaults = { enabled: false, night_wake: false, sensitivity: 5, hold_seconds: 30 };
const wifiCsiKeys = Object.keys(wifiCsiDefaults);

function wifiCsiSupported() {
  return deviceCapability("wifi_csi") === true && networkSupported("wifi_ipv4") &&
    deviceCapability("wifi") === true && deviceCapability("local_camera") === false &&
    deviceCapability("ambient_camera") === false;
}

// The station draft controls whether preferences can be saved. A radio
// coming and going must never change the shape of the settings baseline.
function wifiCsiStationEnabled() {
  return wifiCsiSupported() && (networkDrafts.settings.profiles.wifi?.fields.enabled.checked ??
    editor.settings?.wifi?.ipv4?.enabled) === true;
}

function wifiCsiConfigured() {
  // A hosted image needs the complete saved profile before we can present
  // or submit an edit. Never substitute defaults for a missing radio reply.
  return wifiCsiStationEnabled() && (deviceCapability("hosted_c6") !== true ||
    wifiCsiKeys.every(key => Object.hasOwn(editor.settings?.wifi_csi || {}, key)));
}

function wifiCsiAvailable() {
  if (!wifiCsiConfigured()) return false;
  const settings = editor.settings;
  if (typeof settings?.wifi_csi_available === "boolean") return settings.wifi_csi_available;
  // Older native builds have no readiness flag. Older hosted builds only
  // supplied telemetry while the peer was present.
  return deviceCapability("hosted_c6") !== true || !!settings?.wifi_csi_status;
}

// Order requests by when they start, independent of HTTP and translation delays.
let wifiCsiRequest = 0, wifiCsiStatusRevision = 0, wifiCsiLeaseRevision = 0;

function sameWifiCsiProfile(a, b) {
  return wifiCsiKeys.every(key => a?.[key] === b?.[key]);
}

// A manual refresh or lease change can finish while a full settings read waits
// for translations. The rest of the form still belongs to that settings read.
function preserveNewerWifiCsiStatus(settings, request) {
  if (!userIsAdmin()) return;
  if (request > wifiCsiStatusRevision) {
    wifiCsiStatusRevision = request;
    if (request >= wifiCsiLeaseRevision || settings.wifi_csi_available === editor.settings?.wifi_csi_available) return;
  }
  if (!editor.settings) return;
  settings.wifi_csi_available = editor.settings.wifi_csi_available;
  if (sameWifiCsiProfile(settings.wifi_csi, editor.settings.wifi_csi))
    settings.wifi_csi_status = editor.settings.wifi_csi_status;
  else if (settings.wifi_csi_available === false) delete settings.wifi_csi_status;
}

function updateWifiCsiAvailability(available, request) {
  if (request < wifiCsiStatusRevision || request < wifiCsiLeaseRevision ||
      !editor.settings || !wifiCsiSupported() || typeof available !== "boolean") return;
  // An unchanged poll confirms the lease but supplies no reading. A pending
  // measurement from the same lease can still populate the diagnostics.
  wifiCsiLeaseRevision = request;
  if (editor.settings.wifi_csi_available === available) return;
  wifiCsiStatusRevision = request;
  editor.settings.wifi_csi_available = available;
  if (!available) {
    delete editor.settings.wifi_csi_status;
    renderWifiCsiStatus();
  }
  syncSettingsNavigation();
  if (!available && editor.activeSettingsSection === "settingsWifiCsiSection")
    setActiveSettingsSection("settingsWifiSection");
}

function wifiCsiSaveFields() {
  return wifiCsiStationEnabled() ? [el.settingsWifiCsiEnabled, el.settingsWifiCsiNight,
    el.settingsWifiCsiSensitivity, el.settingsWifiCsiHold] : [];
}

function syncWifiCsiFields() {
  el.settingsWifiCsiFields.hidden = !el.settingsWifiCsiEnabled.checked;
  el.settingsWifiCsiSensitivityValue.textContent = el.settingsWifiCsiSensitivity.value;
  el.settingsWifiCsiHoldValue.textContent = el.settingsWifiCsiHold.value;
}

function fillWifiCsi(values) {
  if (!el.settingsWifiCsiEnabled) return;
  const csi = { ...wifiCsiDefaults, ...values };
  el.settingsWifiCsiEnabled.checked = csi.enabled === true;
  el.settingsWifiCsiNight.checked = csi.night_wake === true;
  el.settingsWifiCsiSensitivity.value = String(csi.sensitivity);
  el.settingsWifiCsiHold.value = String(csi.hold_seconds);
  syncWifiCsiFields();
}

// A disabled station hides the form but must not discard edits on confirmation.
function wifiCsiDraft() {
  if (!el.settingsWifiCsiEnabled) return null;
  const values = {
    enabled: el.settingsWifiCsiEnabled.checked,
    night_wake: el.settingsWifiCsiNight.checked,
    sensitivity: Number(el.settingsWifiCsiSensitivity.value),
    hold_seconds: Number(el.settingsWifiCsiHold.value),
  };
  // A different client may have changed any untouched option since the last render.
  const delta = networkDelta({ ...wifiCsiDefaults, ...editor.settings?.wifi_csi }, values);
  return Object.keys(delta).length ? delta : null;
}

function wifiCsiPayload() {
  const draft = wifiCsiConfigured() && wifiCsiDraft();
  return draft ? { wifi_csi: draft } : {};
}

function sanitizeWifiCsiRestore(settings, skipped) {
  delete settings.wifi_csi_status;
  delete settings.wifi_csi_available;
  if (!Object.hasOwn(settings, "wifi_csi")) return;
  const station = settings.wifi?.ipv4?.enabled ?? editor.settings?.wifi?.ipv4?.enabled;
  if (station !== true || !wifiCsiSupported()) {
    skipped.push("wifi_csi");
    delete settings.wifi_csi;
    return;
  }
  const csi = settings.wifi_csi;
  // Reject invalid values before any layout or device settings are restored.
  const validInt = (value, min, max) => Number.isInteger(value) && value >= min && value <= max;
  if (!csi || typeof csi !== "object" || Array.isArray(csi) ||
      ("enabled" in csi && typeof csi.enabled !== "boolean") ||
      ("night_wake" in csi && typeof csi.night_wake !== "boolean") ||
      ("sensitivity" in csi && !validInt(csi.sensitivity, 1, 10)) ||
      ("hold_seconds" in csi && !validInt(csi.hold_seconds, 5, 300))) {
    throw new Error(t("settings.backup.invalid"));
  }
  settings.wifi_csi = networkFields(csi, wifiCsiKeys);
}

// These optional counters belong to the same snapshot as the motion score.
// Opening the details never starts a timer or sends a request.
function renderWifiCsiDiagnostics(status) {
  const details = el.settingsWifiCsiDiagnostics, list = el.settingsWifiCsiMetrics;
  if (!details || !list) return;
  const rows = [];
  if (status && !status.local_only && userAccess.authenticated && userIsAdmin() && wifiCsiAvailable()) {
    const locale = Object.hasOwn(WEB_I18N_BUILTIN, editor.i18nLanguage) ? editor.i18nLanguage : "en";
    const number = new Intl.NumberFormat(locale);
    for (const field of ["valid_frames", "sample_rate_hz", "last_sample_age_ms", "samples_rejected",
      "samples_dropped", "gap_resets", "source_switches", "calibration_resets", "probe_sent", "probe_replies"]) {
      const value = status[field];
      const age = field === "last_sample_age_ms", rate = field === "sample_rate_hz";
      if (age && value === -1) {
        rows.push(t("settings.csi.last_sample_age_ms"), t("settings.csi.no_sample"));
      } else if ((rate ? Number.isFinite(value) : Number.isSafeInteger(value)) && value >= 0) {
        rows.push(t(`settings.csi.${field}`), number.format(value) + (rate ? " Hz" : age ? " ms" : ""));
      }
    }
  }
  details.hidden = !rows.length;
  list.replaceChildren(...rows.map((text, index) => {
    const cell = document.createElement(index % 2 ? "dd" : "dt");
    cell.textContent = text;
    return cell;
  }));
}

function renderWifiCsiStatus() {
  if (!el.settingsWifiCsiStatus) return;
  const status = editor.settings?.wifi_csi_status;
  renderWifiCsiDiagnostics(status);
  if (status?.refresh_failed) {
    el.settingsWifiCsiStatus.textContent = t("common.request_failed");
    return;
  }
  if (status?.local_only) {
    el.settingsWifiCsiStatus.textContent = t("settings.csi.simulation");
    return;
  }
  const state = status?.state;
  const known = ["off", "waiting", "calibrating", "idle", "motion", "present", "error"];
  let text = known.includes(state) ? t(`settings.csi.${state}`) : t("settings.csi.no_reading");
  if (state === "calibrating" && Number.isInteger(status.calibration_samples) &&
      status.calibration_samples >= 0 && status.calibration_samples <= 24)
    text += ` · ${status.calibration_samples}/24`;
  if (["idle", "motion", "present"].includes(state) &&
      Number.isInteger(status.score) && Number.isInteger(status.threshold)) {
    text += " · " + t("settings.csi.score", { score: status.score, threshold: status.threshold });
  }
  el.settingsWifiCsiStatus.textContent = text;
}

// One requested snapshot. Do not call loadSettings(), which would discard unsaved edits.
async function refreshWifiCsiStatus() {
  const button = el.settingsWifiCsiRefresh;
  const settings = editor.settings;
  if (!userAccess.authenticated || !userIsAdmin() || !settings || !wifiCsiAvailable() || button.disabled) return;
  const generation = deviceCapabilityGeneration();
  const saved = settings.wifi_csi;
  // Reserve the reading now so an older lease poll cannot hide the section
  // while this request waits. A newer profile, read or lease change still wins.
  const request = ++wifiCsiRequest;
  wifiCsiStatusRevision = request;
  const current = () => userAccess.authenticated && userIsAdmin() && generation === deviceCapabilityGeneration() &&
    request === wifiCsiStatusRevision && editor.settings && sameWifiCsiProfile(saved, editor.settings.wifi_csi) &&
    wifiCsiAvailable();
  button.disabled = true;
  let status;
  try {
    const result = await withBootTimeout(signal => apiGet("/api/settings", signal));
    if (!current()) return;
    if (!result) throw new Error(t("common.request_failed"));
    if (deviceCapability("hosted_c6") === true) {
      const available = result.wifi_csi_available ?? !!result.wifi_csi_status;
      updateWifiCsiAvailability(available, request);
      if (!available || !wifiCsiAvailable()) return;
    }
    status = result.wifi_csi_status;
  } catch (_) {
    if (!current()) return;
    // Keep legacy hosted readiness and let translations render the same failure.
    status = { refresh_failed: true };
  } finally {
    button.disabled = false;
  }
  editor.settings.wifi_csi_status = status;
  renderWifiCsiStatus();
}

function confirmWifiCsi(settings, values) {
  wifiCsiStatusRevision = ++wifiCsiRequest;
  // On older hosted replies a valid reading was the only evidence of readiness.
  if (deviceCapability("hosted_c6") === true && settings.wifi_csi_status && settings.wifi_csi_available === undefined)
    settings.wifi_csi_available = true;
  settings.wifi_csi = { ...wifiCsiDefaults, ...settings.wifi_csi, ...values };
  if (!settings.wifi_csi_status?.local_only)
    settings.wifi_csi_status = settings.wifi_csi.enabled ? null : { state: "off" };
  renderWifiCsiStatus();
}

function bindWifiCsi() {
  if (!el.settingsWifiCsiEnabled) return;
  el.settingsWifiCsiEnabled.addEventListener("change", syncWifiCsiFields);
  for (const input of [el.settingsWifiCsiSensitivity, el.settingsWifiCsiHold])
    input.addEventListener("input", syncWifiCsiFields);
  el.settingsWifiCsiReset.onclick = () => {
    fillWifiCsi(wifiCsiDefaults);
    updateSettingsDirty();
  };
  el.settingsWifiCsiRefresh.onclick = refreshWifiCsiStatus;
}
