/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 */
// The panel's epoch catches off/on in another window between polls. The local
// revision rejects replies from searches started before that transition.
const haAccess = { request: 0, applied: 0, revision: 0, saving: false, polling: false };

function haEnabled() { return editor.settings?.ha?.enabled !== false; }

function haWidgetDisabled(widget) {
  if (haEnabled() || !widget || widget.binding?.source === "knx" || widget.type === "empty_tile") return false;
  if (widget.type === "camera_tile" && widget.camera_source) return cameraEditor.usesHa(widget.camera_source);
  return !!widget.entity_id;
}

function haPreviewUnavailable(widget) {
  // Some schematic tiles have sample values. After a lifecycle change, wait
  // for the actual reading before showing them again.
  return haWidgetDisabled(widget) || (haAccess.revision > 0 && !!widget.entity_id &&
    widget.binding?.source !== "knx" && !widget.camera_source && !editor.states.has(widget.entity_id));
}

function renderHaSwitch() {
  const ha = editor.settings?.ha || {};
  if (el.settingsHaEnabled) {
    if (!haAccess.saving) el.settingsHaEnabled.checked = haEnabled();
    el.settingsHaEnabled.disabled = !userIsAdmin() || typeof ha.enabled !== "boolean";
  }
  if (el.settingsHaInfo) el.settingsHaInfo.textContent = [
    ...(!haEnabled() ? [t("settings.ha.disabled")] : []),
    ...(haEnabled() && ha.configured === false ? [t("add_tile.ha_not_configured")] : []),
    `${t("settings.info.configured")}: ${ha.configured ? t("common.yes") : t("common.no")}`,
    `${t("settings.info.connected")}: ${haEnabled() && ha.connected ? t("common.yes") : t("common.no")}`,
    ...(haEnabled() && HA_AUTH_REASONS.includes(ha.auth) ? [t(`ha_auth.${ha.auth}.title`)] : []),
    `${t("settings.info.token_stored")}: ${ha.access_token_set ? t("common.yes") : t("common.no")}`,
    `${t("settings.info.rest_fallback")}: ${ha.rest_enabled ? t("common.yes") : t("common.no")}`,
  ].join(" | ");
}

function haStateChanged(previous) {
  const ha = editor.settings?.ha;
  const changed = haEnabled() !== (previous?.enabled !== false) ||
    (previous?.epoch != null && ha?.epoch != null && previous.epoch !== ha.epoch);
  if (changed) {
    ++haAccess.revision;
    editor.entities = [];
    editor.states.clear();
    editor.stateMeta.clear();
    editor.energySnapshot = null;
    editor.haDiagnostics.total = 0;
    renderHaDiagnosticsBanner();
    renderHaAuthBanner(ha?.auth);
    if (editor.editorStarted) {
      cameraEditor.stopHaPreview();
      resetHaPickers();
      renderEntityOptions();
      renderKnxInspector(selectedWidget());
      refreshEntitySourceWarning();
      renderCanvas();
    }
  }
  if (editor.editorStarted && haEnabled() && (changed || (!previous?.connected && ha?.connected))) {
    void loadEntities();
    void loadEnergyPreview();
  }
}

function receiveHaStatus(data, request) {
  if (!editor.settings || typeof data.ha_enabled !== "boolean" || request < haAccess.applied) return;
  haAccess.applied = request;
  const previous = editor.settings.ha;
  const ha = { ...previous, enabled: data.ha_enabled, epoch: data.ha_epoch ?? previous?.epoch,
    connected: data.ha_enabled && data.ha_connected === true };
  if (ha.enabled === previous?.enabled && ha.epoch === previous.epoch && ha.connected === previous.connected) return;
  if (ha.connected) ha.auth = "";
  editor.settings.ha = ha;
  haStateChanged(previous);
  if (ha.connected) renderHaAuthBanner("");
  renderHaSwitch();
}

function bindHaSwitch() {
  const checkbox = el.settingsHaEnabled;
  if (!checkbox) return;
  checkbox.onchange = async () => {
    if (!userIsAdmin() || checkbox.disabled || haAccess.saving) return;
    haAccess.saving = true;
    haAccess.applied = ++haAccess.request;
    try {
      // Keep the checkbox interactive, serialize writes and coalesce to the last choice.
      while (checkbox.checked !== haEnabled()) {
        const enabled = checkbox.checked;
        setStatus(t("status.saving_settings"));
        const controller = new AbortController();
        const timer = setTimeout(() => controller.abort(), 10000);
        const data = await putSettings({ ha: { enabled }, reboot: "auto" }, controller.signal)
          .finally(() => clearTimeout(timer));
        if (data?.ok !== true || ("ha_enabled" in data && data.ha_enabled !== enabled)) throw new Error(t("common.request_failed"));
        receiveHaStatus({ ha_enabled: enabled, ...data }, ++haAccess.request);
        setStatus(t("status.settings_saved"));
      }
    } catch (err) {
      setStatus(t("status.settings_save_failed", { error: localizedRequestError(err) }), true);
    } finally {
      haAccess.saving = false;
      haAccess.applied = ++haAccess.request;
      renderHaSwitch();
      if (haEnabled() && editor.editorStarted) void refreshStates();
    }
  };
}

async function refreshEditorStates() {
  if (haAccess.saving || haAccess.polling || document.hidden || !userAccess.authenticated) return;
  haAccess.polling = true;
  const controller = new AbortController();
  const timer = setTimeout(() => controller.abort(), 10000);
  try {
    if (!haEnabled()) {
      const request = ++haAccess.request;
      // Local read-only panel status. No HA discovery, state or credential request.
      const data = await apiGet("/api/settings?time_only=1", controller.signal);
      receiveHaStatus(data, request);
    }
    if (haEnabled()) await refreshStates(controller.signal);
  } catch (_) { /* Leave the last confirmed switch state intact. */ }
  finally { clearTimeout(timer); haAccess.polling = false; }
}
