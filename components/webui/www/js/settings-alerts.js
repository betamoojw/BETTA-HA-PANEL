/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * Doorbell alerts stored with the layout.
 */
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
