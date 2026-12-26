/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * Display, sound and top bar controls, live writes and resets.
 */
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

function readSonosAlarmSettings() {
  return {
    sonos_alarm_visible: el.settingsSonosAlarmVisible?.checked === true,
    sonos_alarm_wake: el.settingsSonosAlarmWake?.checked === true,
    sonos_alarm_entity: el.settingsSonosAlarmEntity?.value || null,
    sonos_alarm_player: el.settingsSonosAlarmPlayer?.value || null,
  };
}

const sonosAlarmDiscovery = { items: [], status: "idle" };

async function discoverSonosAlarmOptions() {
  if (sonosAlarmDiscovery.status === "searching") return;
  sonosAlarmDiscovery.status = "searching";
  refreshSonosAlarmOptions();
  try {
    for (let poll = 0; poll < 30; poll++) {
      const result = await apiGet("/api/ha/light_entities?domain=sonos_alarm" + (poll === 0 ? "&refresh=1" : ""));
      if (result.domain !== "sonos_alarm" || result.status === "disconnected") break;
      if (result.status === "ready") {
        sonosAlarmDiscovery.items = Array.isArray(result.items) ? result.items : [];
        sonosAlarmDiscovery.status = "ready";
        return;
      }
      await new Promise(resolve => setTimeout(resolve, 500));
    }
  } catch (_) {
    // The status below leaves the refresh button available.
  } finally {
    if (sonosAlarmDiscovery.status === "searching") sonosAlarmDiscovery.status = "failed";
    refreshSonosAlarmOptions();
  }
}

function refreshSonosAlarmOptions(entity = el.settingsSonosAlarmEntity?.value, player = el.settingsSonosAlarmPlayer?.value) {
  if (!el.settingsSonosAlarmFields) return;
  for (const node of document.querySelectorAll("#settingsSonosAlarm [data-i18n]")) {
    node.textContent = t(node.dataset.i18n);
  }
  el.settingsSonosAlarmFields.hidden = !el.settingsSonosAlarmVisible.checked;

  const items = sonosAlarmDiscovery.items.filter(item => typeof item?.id === "string" && item.device_id);
  const alarms = items.filter(item => item.id.startsWith("switch."));
  const selectedAlarm = alarms.find(item => item.id === entity);
  const players = items.filter(item => item.id.startsWith("media_player.") && item.device_id === selectedAlarm?.device_id);
  if (selectedAlarm && !players.some(item => item.id === player)) {
    player = players.length === 1 ? players[0].id : "";
  }
  for (const [select, entries, value] of [
    [el.settingsSonosAlarmEntity, alarms, entity],
    [el.settingsSonosAlarmPlayer, players, player],
  ]) {
    const choices = entries.map(item => [item.id, item.name || item.id]);
    if (value && !choices.some(([id]) => id === value)) choices.push([value, value]);
    choices.sort((a, b) => a[1].localeCompare(b[1]));
    select.replaceChildren(...[["", t("settings.sonos_alarm.select")], ...choices].map(([id, name]) => {
      const option = document.createElement("option");
      option.value = id;
      option.textContent = name;
      return option;
    }));
    select.value = value || "";
  }

  const playerInfo = el.settingsSonosAlarmPlayerInfo;
  const needsPlayerChoice = players.length > 1;
  if (el.settingsSonosAlarmPlayerChoice) el.settingsSonosAlarmPlayerChoice.hidden = !needsPlayerChoice;
  if (playerInfo) {
    playerInfo.hidden = !entity || !player || needsPlayerChoice;
    playerInfo.textContent = playerInfo.hidden ? "" :
      t("settings.sonos_alarm.player_info", { name: players[0]?.name || player });
  }

  const discovery = sonosAlarmDiscovery.status;
  if (el.settingsSonosAlarmSearch) el.settingsSonosAlarmSearch.disabled = discovery === "searching";
  const status = el.settingsSonosAlarmStatus;
  status.textContent = "";
  if (!el.settingsSonosAlarmVisible.checked) return;
  if (discovery === "searching" || discovery === "failed") {
    status.textContent = t(`settings.sonos_alarm.${discovery}`);
  } else if (discovery === "ready" && !alarms.length) {
    status.textContent = t("settings.sonos_alarm.empty");
  } else if (!entity) {
    status.textContent = t("settings.sonos_alarm.choose_alarm");
  } else if (!player) {
    status.textContent = t(needsPlayerChoice ? "settings.sonos_alarm.required" : "settings.sonos_alarm.no_player");
  } else {
    const alarm = editor.stateMeta.get(entity);
    const state = editor.states.get(entity);
    if (alarm?.sonos_alarm && (state === "on" || state === "off")) {
      status.textContent = alarm.sonos_alarm_grouped ? t("settings.sonos_alarm.grouped") :
        [t(state === "on" ? "settings.sonos_alarm.on" : "settings.sonos_alarm.off"),
          alarm.sonos_alarm_time].filter(Boolean).join(" · ");
    } else if (!selectedAlarm) {
      status.textContent = t("settings.sonos_alarm.unavailable");
    }
  }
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

// The saved panel text size into the layout actions (the legacy control ID remains for binding compatibility).
function applyTextStepToForm(ui) {
  if (!el.settingsUiTextStep) return;
  el.settingsUiTextStep.value = String(normalizeTextStep(ui ? ui.text_step : 0));
  updateTextStepInfo();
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
  if (el.settingsWifiCsiNightRow) el.settingsWifiCsiNightRow.hidden = !night;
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
function pushUiLive(extraTopbar = {}) {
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
      topbar: { left_slots: leftSlots, weather_entity_id: weatherEntity || null, stock_entity_id: stockEntity || null, ...extraTopbar },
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
  el.settingsSonosAlarmVisible?.addEventListener("change", () => {
    refreshSonosAlarmOptions();
    if (el.settingsSonosAlarmVisible.checked && sonosAlarmDiscovery.status === "idle") {
      void discoverSonosAlarmOptions();
    }
  });
  el.settingsSonosAlarmEntity?.addEventListener("change", () => {
    refreshSonosAlarmOptions(el.settingsSonosAlarmEntity.value, "");
  });
  el.settingsSonosAlarmPlayer?.addEventListener("change", () => refreshSonosAlarmOptions());
  el.settingsSonosAlarmSearch?.addEventListener("click", () => void discoverSonosAlarmOptions());
  for (const input of [el.settingsUiStyle, el.settingsPageAnimations, el.settingsUiTextStep, el.settingsLanguage, el.settingsTopbarSlot1,
    el.settingsTopbarSlot2, el.settingsTopbarSlot3, el.settingsTopbarWeatherEntity, el.settingsTopbarStockEntity]) {
    if (input) input.addEventListener("change", () => pushUiLive());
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
  if (el.settingsSonosAlarmVisible) {
    el.settingsSonosAlarmVisible.checked = false;
    el.settingsSonosAlarmWake.checked = true;
    refreshSonosAlarmOptions("", "");
  }
  pushUiLive(readSonosAlarmSettings());
  setStatus(t("settings.reset.done"));
}
