/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * Settings and layout backup, restore and factory reset.
 */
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

// The backup combines layout, settings without secrets, themes and translations.
async function backupGet(path) {
  const response = await fetch(path, { cache: "no-store" });
  if (!response.ok) throw new Error(`${path}: ${response.status}`);
  return response.json();
}

function settingsForBackup(s) {
  const network = networkConfigForBackup(s);
  // Archive the allowlisted settings even if version discovery failed. Restore checks the target.
  const csi = networkFields(s.wifi_csi, wifiCsiKeys);
  const wifi = {
    ...(networkLegacyWifiAvailable() ? { ssid: s.wifi?.ssid || "", country_code: s.wifi?.country_code || "DE", bssid: s.wifi?.bssid || null } : {}),
    ...network.wifi,
  };
  return {
    ...(Object.keys(wifi).length ? { wifi } : {}),
    ...(Object.keys(csi).length ? { wifi_csi: csi } : {}),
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
      sonos_alarm_visible: s.topbar?.sonos_alarm_visible === true,
      sonos_alarm_wake: s.topbar?.sonos_alarm_wake !== false,
      sonos_alarm_entity: s.topbar?.sonos_alarm_entity || null,
      sonos_alarm_player: s.topbar?.sonos_alarm_player || null,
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
  if (!userAccess.authenticated || !userIsAdmin() || networkApplyActive() || settingsSaving) return;
  const msg = document.getElementById("settingsBackupMsg");
  const input = document.getElementById("settingsBackupFile");
  const generation = deviceCapabilityGeneration();
  const checkDestination = () => {
    if (generation !== deviceCapabilityGeneration() || !userAccess.authenticated || !userIsAdmin())
      throw new Error(t("settings.capabilities.retry"));
  };
  const restorePart = (path, body) => {
    checkDestination();
    return backupSend(path, "PUT", body);
  };
  // A restore can start the same network trial as Save. Protect its writes from
  // an older discovery failure until the trial takes over or the restore exits.
  settingsSaving = true;
  try {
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
    const skipped = [];
    await filterRestoreCameraTiles(backup.layout, skipped);
    const settings = {...backup.settings, reboot:true};
    if (settings.hardware) settings.hardware = hardwareForDevice(settings.hardware, skipped);
    sanitizeNetworkRestore(settings, skipped);
    sanitizeWifiCsiRestore(settings, skipped);
    const cameras = backup.cameras && cameraEditor.forWrite(backup.cameras);
    for (const field of Object.keys(backup.cameras?.local || {}))
      if (!Object.hasOwn(cameras.local || {}, field)) skipped.push("cameras.local." + field);
    const report = skipped.length ? "\n" + t("settings.backup.skipped", {fields:skipped.join(", ")}) : "";
    checkDestination();
    if (networkApplyActive() || !window.confirm(t("settings.backup.confirm") + report)) return;
    networkDraftRevision++;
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
      await restorePart("/api/knx/config", backup.knx.configuration);
      await restorePart("/api/knx", {enabled: backup.knx.enabled});
    }
    for (const [code, texts] of Object.entries(backup.languages?.custom || {})) {
      await restorePart(`/api/i18n/custom?lang=${encodeURIComponent(code)}`, texts);
    }
    for (const theme of backup.themes?.custom || []) {
      await restorePart("/api/themes/custom", theme);
    }
    if (backup.themes?.active_id) {
      await restorePart("/api/themes/active", { id: backup.themes.active_id });
    }
    if (cameras) await restorePart("/api/camera/config", cameras);
    await restorePart("/api/layout", backup.layout);
    checkDestination();
    const result = await putSettings(settings);
    checkDestination();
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
  } finally {
    settingsSaving = false;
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
