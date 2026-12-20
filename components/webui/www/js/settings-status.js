/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 Cpt_Kirk
 * Modified 2026 by andre68723 in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
 * Modified 2026 by BetaMoojw
 *
 * Device identity, shared version polling, runtime status, logs and restart.
 */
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

function renderBuildTime() {
  if (!el.buildTimeLabel) return;
  const built = [panelBuildDate(editor.appBuildDate), editor.appBuildTime].filter(Boolean).join(" ");
  const commit = editor.appGitCommit || "";
  const text = commit ? `${built} (${commit})` : built;
  if (el.buildTimeValue) el.buildTimeValue.textContent = text;
  el.buildTimeLabel.hidden = built.length === 0;
}

// Use the project ID because paneljc and panel10 both report 1280x800. The tooltip retains the revision.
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

// Preview the ID for the edited room, falling back to the ID reported by the panel.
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

const STATUS_POLL_MS = 3000;
let statusTimer = null;

function formatKb(bytes) {
  if (!Number.isFinite(bytes) || bytes < 0) return "-";
  return `${Math.round(Number(bytes) / 1024)} KB`;
}

// SDIO and Room Import previously stalled with int_largest near 31 KB.
// See "Memory and heap" in docs/development/learnings.md.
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
