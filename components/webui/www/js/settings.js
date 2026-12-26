/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * Load and render settings, track drafts and credentials, validate and save the form.
 */
// A reboot or Wi-Fi drop can interrupt /api/settings. Retry before showing a boot error.
// Opening provisioning on a failed read could overwrite working credentials.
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
  fillWifiCsi(settings.wifi_csi);
  renderWifiCsiStatus();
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
  if (el.settingsSonosAlarmVisible) {
    el.settingsSonosAlarmVisible.checked = editor.settings.topbar?.sonos_alarm_visible === true;
    el.settingsSonosAlarmWake.checked = editor.settings.topbar?.sonos_alarm_wake !== false;
    refreshSonosAlarmOptions(editor.settings.topbar?.sonos_alarm_entity || "", editor.settings.topbar?.sonos_alarm_player || "");
  }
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

// Discovery can temporarily hide fields and change the capability generation.
// Neither losing nor recovering the manifest is permission to discard a draft.
async function refreshSettingsForDevice(reopen = false) {
  const revision = networkDraftReadRevision();
  if (!userAccess.authenticated || revision === null || networkApplyActive()) return;
  const generation = deviceCapabilityGeneration();
  const hadDraft = settingsHaveDraft();
  await loadAppVersion();
  if (!userAccess.authenticated) return;
  const changed = generation !== deviceCapabilityGeneration();
  if (!reopen && !changed) return;
  if (!hadDraft && !settingsHaveDraft() && revision === networkDraftReadRevision()) {
    await loadSettings(true);
  } else if (changed && editor.settings && networkEnhanced()) {
    // Resume status-only polling without refilling the form.
    networkStatus.loaded = true;
    updateSettingsDirty();
    syncNetworkStatusPoll();
  }
}

async function loadSettings(silent = false, signal) {
  const generation = deviceCapabilityGeneration();
  const networkRevision = networkStatus.revision;
  const csiRequest = ++wifiCsiRequest;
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
    // Publish a new baseline only when the matching form can render in the same turn.
    await loadI18nLanguage(settings.ui?.language || DEFAULT_UI_LANGUAGE, true, signal);
    if (!userAccess.authenticated || generation !== deviceCapabilityGeneration()) return null;
    if (haRequest < haAccess.applied || haAccess.saving || staleDraft()) return editor.settings;
    if (typeof settings.ha?.enabled !== "boolean" && typeof settings.time?.ha_enabled === "boolean") {
      settings.ha = { ...settings.ha, enabled: settings.time.ha_enabled, epoch: settings.time.ha_epoch };
    }
    const previous = editor.settings?.ha;
    if (userIsAdmin() && hardwareEdit && hardwareEdit !== settledEdit && hardwareEdit.generation === generation) {
      settings.hardware = { ...settings.hardware, ...hardwareEdit.values };
    }
    preserveNewerWifiCsiStatus(settings, csiRequest);
    editor.settings = settings;
    networkReceiveSettings(settings, networkRevision);
    haAccess.applied = haRequest;
    haStateChanged(previous);
    receiveTimezoneClock(settings.time, clockRequest);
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

function parseJsonMaybe(text) {
  if (!text) return null;
  try {
    return JSON.parse(text);
  } catch (_) {
    return null;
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

// Only fields that wait for Save contribute to the dirty flag and the leave-page warning.
function settingsSaveFields() {
  const station = networkStationEnabled("settings")
    ? [el.settingsWifiSsid, el.settingsWifiPassword, el.settingsWifiCountryCode, el.settingsWifiBssid] : [];
  return [...station,
    ...networkFormFields(),
    ...wifiCsiSaveFields(),
    el.settingsSonosAlarmVisible, el.settingsSonosAlarmEntity, el.settingsSonosAlarmPlayer, el.settingsSonosAlarmWake,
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
  if (editor.settingsDirty) return true;
  // A save without a manifest skips CSI. Protect that delta even after discovery
  // recovers, excluding visible edits already submitted in a pending trial.
  const csiSubmitted = networkStatus.settle && wifiCsiStationEnabled();
  if (editor.settings?.wifi_csi && !csiSubmitted && wifiCsiDraft()) return true;
  return networkSupported("wifi_ipv4") && !networkStationEnabled("settings") &&
    (networkWifiChanged("settings") || !!el.settingsWifiPassword.value);
}

function wifiCsiSaveDeferred() {
  return capabilityMode === "unknown" && !!editor.settings?.wifi_csi && !!wifiCsiDraft();
}

function updateSettingsDirty() {
  editor.settingsDirty = editor.settingsBaseline !== undefined &&
    (settingsFormSnapshot() !== editor.settingsBaseline || wifiCsiSaveDeferred());
  if (el.saveSettingsBtn) el.saveSettingsBtn.classList.toggle("unsaved-highlight", editor.settingsDirty);
}

let settingsBaselineInputs = [];

function resetSettingsDirty() {
  settingsBaselineInputs = settingsSaveFields();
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
  const sonosAlarm = readSonosAlarmSettings();
  if (sonosAlarm.sonos_alarm_visible && (!sonosAlarm.sonos_alarm_entity || !sonosAlarm.sonos_alarm_player)) {
    setStatus(t("settings.sonos_alarm.required"), true);
    return;
  }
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
    ...wifiCsiPayload(),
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
      ...sonosAlarm,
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

  const before = editor.settingsBaseline;
  const skippedCsi = wifiCsiSaveDeferred();
  const inputs = settingsSaveFields();
  // A missing manifest hides CSI and the enhanced network controls. Retain
  // their last saved values so undo and Save both work after rediscovery.
  const retained = skippedCsi && settingsBaselineInputs.length ? JSON.parse(before) : null;
  const fields = (retained ? settingsBaselineInputs : inputs).map((input, index) =>
    [input, retained && !inputs.includes(input) ? retained[index] : settingsFieldValue(input)]);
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
          if (payload.wifi_csi) confirmWifiCsi(stored, payload.wifi_csi);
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
          if (!retained) settingsBaselineInputs = inputs;
        }
        updateSettingsDirty();
      }
      settleDraft(confirmed);
    };
    const reportSave = key => {
      if (!skippedCsi) return setStatus(t(key));
      const notice = key === "status.settings_saved" ? "" : t(key) + " ";
      setStatus(notice + t("settings.csi.save_pending"), true);
    };
    if (acceptNetworkSaveResult(result, settled)) {
      syncNetworkFormVisibility();
      renderNetworkDraftInfo();
      reportSave(`network.apply_${result.network_apply.state}`);
    } else {
      settled(true);
      reportSave(result?.rebooting === false ? "status.settings_saved" : "status.settings_saved_reboot");
    }
  } finally {
    settingsSaving = false;
  }
}
