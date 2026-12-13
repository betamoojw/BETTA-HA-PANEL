/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723 */
const KNX_MAX_OBJECTS = 512;
const KNX_MAX_CONFIG_BYTES = 262144;
const knxSettings = (() => {
  const node = id => document.getElementById(id);
  let loaded = false, dirty = false, busy = false, polling = false;
  let savingSwitch = false, switchRevision = 0, statusRequest;
  let currentStatus = null, selectedObjects = [];
  const message = text => { node("knxMessage").textContent = text; };
  function showError(e) {
    const title = t("knx.failed");
    message(e.message && e.message !== title ? title + ": " + e.message : title);
  }
  const controls = ["knxImport", "knxExport", "knxFormat", "knxReload", "knxSave", "knxRefresh"];
  function buttons() {
    const blocked = busy || savingSwitch || polling || !loaded;
    for (const id of controls) node(id).disabled = blocked;
    node("knxEnabled").disabled = busy || !currentStatus;
    node("knxConfig").disabled = busy || savingSwitch || !loaded;
    const o = selectedObjects[Number(node("knxObject").value)];
    node("knxOperations").hidden = !currentStatus?.enabled || !selectedObjects.length;
    node("knxObject").disabled = busy;
    node("knxWriteField").hidden = node("knxWrite").hidden = !o?.writable;
    node("knxRead").disabled = blocked || currentStatus?.state !== "running" || !o?.readable;
    node("knxWrite").disabled = blocked || currentStatus?.state !== "running" || !o?.writable;
  }
  async function request(url, method = "GET", body, raw = false) {
    const controller = new AbortController();
    const deadline = setTimeout(() => controller.abort(), url === "/api/knx/config" ? 60000 : 10000);
    try {
      const options = {method, signal: controller.signal, cache: "no-store"};
      if (body !== undefined) { options.headers = {"Content-Type":"application/json"}; options.body = body; }
      const r = await fetch(url, options);
      if (!r.ok) throw new Error((await r.text()).slice(0, 300));
      return raw ? await r.text() : await r.json();
    } finally { clearTimeout(deadline); }
  }
  function acceptStatus(s) {
    if (typeof s?.enabled !== "boolean") throw new Error(t("knx.failed"));
    const previous = currentStatus;
    currentStatus = s;
    if (!s.enabled || previous?.routing_epoch !== s.routing_epoch || previous?.generation !== s.generation) {
      node("knxCache").textContent = "";
    }
    if (previous?.enabled !== s.enabled || previous?.enable_session !== s.enable_session ||
        previous?.instance !== s.instance || previous?.generation !== s.generation) {
      knxAccessChanged(previous);
    }
  }
  function showStatus(s) {
    if (!currentStatus) message(dirty ? t("knx.unsaved") : "");
    acceptStatus(s);
    node("knxEnabled").checked = !!s.enabled;
    const key = "knx.state." + s.state;
    node("knxStatus").textContent = t(key) + " · " + s.object_count + " " + t("knx.objects") +
      (s.last_error ? " · " + s.last_error : "");
    buttons();
  }
  function objectInfo() {
    const o = selectedObjects[Number(node("knxObject").value)];
    node("knxCache").textContent = "";
    node("knxValue").value = "";
    node("knxObjectInfo").textContent = o ?
      [o.description, o.datapoint_type, o.unit].filter(Boolean).join(" · ") : "";
    buttons();
  }
  function setSaved(text) {
    // Keep malformed stored content editable/exportable so it can be repaired.
    // The device remains authoritative for validation and never starts it.
    let config;
    try { config = validate(text); } catch (_) { config = null; }
    selectedObjects = config ? config.comObjects.filter(o => o && typeof o === "object") : [];
    node("knxConfig").value = config ? formattedConfig(config, text) : text; dirty = false;
    node("knxObject").replaceChildren();
    selectedObjects.forEach((o, i) => {
      const option = document.createElement("option");
      option.value = String(i); option.textContent = o.name + " (" + o.group_address + ")";
      node("knxObject").appendChild(option);
    });
    node("knxObject").value = selectedObjects.length ? "0" : "";
    objectInfo();
  }
  function validate(text) {
    if (new TextEncoder().encode(text).length > KNX_MAX_CONFIG_BYTES) throw new Error(t("knx.invalid"));
    const c = JSON.parse(text);
    if (!c || Array.isArray(c) || c.media_type !== "knx_ip" || !c.media_parameters ||
        !Array.isArray(c.comObjects) || c.comObjects.length > KNX_MAX_OBJECTS) throw new Error(t("knx.invalid"));
    return c;
  }
  function formattedConfig(config, original) {
    const pretty = JSON.stringify(config, null, 2);
    return new TextEncoder().encode(pretty).length <= KNX_MAX_CONFIG_BYTES ? pretty : original;
  }
  async function action(fn) {
    if (busy || savingSwitch || polling) return;
    busy = true; buttons();
    try { await fn(); }
    catch (e) { showError(e); }
    finally { busy = false; buttons(); }
  }
  async function poll() {
    const section = node("settingsKnxSection");
    const settingsOpen = editor.activePane === "settings" && section && !section.classList.contains("hidden") && userIsAdmin();
    if (!userAccess.authenticated || !userCanEdit() || document.hidden || busy || savingSwitch ||
        (!settingsOpen && (!editor.editorStarted || editor.activePane !== "layout"))) return;
    polling = true;
    // An administrator can enter Settings and click before the next poll or registry load.
    const updateControls = section && userIsAdmin();
    const revision = switchRevision;
    if (updateControls) buttons();
    try {
      if (settingsOpen && !loaded) {
        const config = await request("/api/knx/config", "GET", undefined, true);
        setSaved(config); loaded = true;
      }
      const status = await request("/api/knx");
      if (revision === switchRevision) {
        if (updateControls) showStatus(status);
        else acceptStatus(status);
      }
    } catch (e) {
      if (settingsOpen && revision === switchRevision) showError(e);
    }
    finally { polling = false; if (updateControls) buttons(); }
  }
  function refresh() {
    return statusRequest ??= poll().finally(() => { statusRequest = null; });
  }
  node("knxConfig").addEventListener("input", () => { dirty = true; message(t("knx.unsaved")); });
  node("knxEnabled").addEventListener("change", async () => {
    const toggle = node("knxEnabled");
    if (toggle.disabled) return;
    ++switchRevision; // Discard any status read started before this click.
    if (savingSwitch) return;
    savingSwitch = true;
    buttons();
    message(t("settings.screen.saving"));
    try {
      // Keep the latest choice in the checkbox and send one update at a time.
      for (;;) {
        const enabled = toggle.checked, revision = switchRevision;
        try {
          acceptStatus(await request("/api/knx", "PUT", JSON.stringify({enabled})));
          if (toggle.checked === enabled) break;
        } catch (e) {
          if (revision === switchRevision) throw e;
        }
      }
      message(dirty ? t("knx.unsaved") : "");
    } catch (e) { showError(e); }
    finally {
      savingSwitch = false;
      showStatus(currentStatus);
    }
  });
  node("knxSave").addEventListener("click", () => action(async () => {
    validate(node("knxConfig").value);
    showStatus(await request("/api/knx/config", "PUT", node("knxConfig").value));
    setSaved(await request("/api/knx/config", "GET", undefined, true));
    message(t("knx.saved"));
  }));
  node("knxReload").addEventListener("click", () => action(async () => {
    if (dirty && !window.confirm(t("knx.discard"))) return;
    setSaved(await request("/api/knx/config", "GET", undefined, true)); message("");
  }));
  node("knxFormat").addEventListener("click", () => action(async () => {
    const text = node("knxConfig").value;
    node("knxConfig").value = formattedConfig(validate(text), text);
    dirty = true; message(t("knx.unsaved"));
  }));
  node("knxImport").addEventListener("click", () => node("knxFile").click());
  node("knxFile").addEventListener("change", () => action(async () => {
    const file = node("knxFile").files?.[0]; if (!file) return;
    try {
      if (file.size > KNX_MAX_CONFIG_BYTES) throw new Error(t("knx.invalid"));
      const text = await file.text(); validate(text);
      if (dirty && !window.confirm(t("knx.discard"))) return;
      node("knxConfig").value = text; dirty = true; message(t("knx.unsaved"));
    } finally { node("knxFile").value = ""; }
  }));
  node("knxExport").addEventListener("click", () => action(async () => {
    const url = URL.createObjectURL(new Blob([node("knxConfig").value], {type:"application/json"}));
    const a = document.createElement("a"); a.href = url; a.download = "knxConfig.json"; a.click();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  }));
  node("knxObject").addEventListener("change", objectInfo);
  async function command(write) {
    const o = selectedObjects[Number(node("knxObject").value)];
    if (!currentStatus?.enabled || currentStatus.state !== "running" || !o || !(write ? o.writable : o.readable)) throw new Error(t("knx.invalid"));
    const body = {object_id:o.id, action:write ? "write":"read"};
    if (write) body.value = node("knxValue").value;
    const result = await request("/api/knx/command", "POST", JSON.stringify(body));
    message(result.local_only ? result.message : t("knx.queued"));
  }
  node("knxRead").addEventListener("click", () => action(() => command(false)));
  node("knxWrite").addEventListener("click", () => action(() => command(true)));
  node("knxRefresh").addEventListener("click", () => action(async () => {
    const o = selectedObjects[Number(node("knxObject").value)];
    if (!o) return;
    const offset = Math.floor(Number(node("knxObject").value)/20)*20;
    const r = await request("/api/knx/objects?offset=" + offset);
    const value = r.objects.find(item => item.id === o.id);
    node("knxCache").textContent = value ? JSON.stringify(value,null,2) : t("knx.unknown");
  }));
  setInterval(refresh, 3000);
  buttons();
  return {refresh, get status() { return currentStatus; }};
})();
