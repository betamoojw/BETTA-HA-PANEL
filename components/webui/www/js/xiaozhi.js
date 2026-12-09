/* SPDX-License-Identifier: LicenseRef-FNCL-1.1
 * Copyright (c) 2026 andre68723
 */
function createXiaozhiView() {
  const lifetime = new AbortController();
  const requests = new Set();
  const listen = (target, event, handler) => target.addEventListener(event, handler, {signal:lifetime.signal});
  const allowed = () => !lifetime.signal.aborted && deviceCapability("voice_assistant") === true &&
    userAccess.authenticated && userIsAdmin();
  const node = (id) => document.getElementById(id);
  const setText = (id, value) => {
    const element = node(id), text = String(value ?? "");
    if (element.textContent !== text) element.textContent = text;
  };
  let busy = 0, talking = false, pending = Promise.resolve(), refreshing = false, revision = 0;
  let wakeDirty = false, wakePending = null, wakeRevision = 0, pendingRevision = 0, wakePendingAt = 0;
  let savedWakePhrase = "ni hao xiao zhi";
  let voiceActive = false, spectrumAt = 0, spectrumVisible = false;
  let statusReady = false;
  let statusController = null;
  let fontBusy = false, fontReady, fontMeta = null;
  let dialogSeq = null, dialogEpoch = null, endedSeq = null, dialogActive = false, voiceOpened = false, capture = null;
  const spectrumNow = () => typeof performance !== "undefined" ? performance.now() : Date.now();
  const spectrumBars = [];
  const spectrum = node("xiaozhiSpectrum");
  if (spectrum && document.createElement) for (let i = 0; i < 24; i++) {
    const bar = document.createElement("span");
    spectrum.appendChild(bar); spectrumBars.push(bar);
  }
  function pageVisible() {
    const section = node("settingsXiaozhiSection");
    return allowed() && !document.hidden && section && !section.classList.contains("hidden") &&
      !node("settingsPane")?.classList.contains("hidden") &&
      (!section.checkVisibility || section.checkVisibility());
  }
  function clearSpectrum() {
    spectrumAt = 0;
    if (!spectrumVisible) return;
    for (const bar of spectrumBars) { bar.style.height = "4px"; bar.style.opacity = "0.3"; }
    spectrumVisible = false;
  }
  function updateSpectrum(s, requestedAt) {
    if (!voiceActive || !pageVisible() || spectrumNow() - requestedAt >= 350) { clearSpectrum(); return; }
    const data = s.spectrum;
    const bands = data?.speaker_active ? data.speaker : data?.mic_active ? data.microphone : null;
    if (!Array.isArray(bands) || bands.length !== 24 || bands.some(n => !Number.isFinite(n) || n < 0 || n > 255)) {
      clearSpectrum(); return;
    }
    spectrumAt = requestedAt; spectrumVisible = true;
    spectrumBars.forEach((bar, i) => {
      // Keep the central segment and grow equally upward/downward in whole cells.
      const rows = Math.round(bands[i] / 255 * 5);
      const height = `${4 + rows * 12}px`, opacity = rows ? "0.9" : "0.3";
      if (bar.style.height !== height) bar.style.height = height;
      if (bar.style.opacity !== opacity) bar.style.opacity = opacity;
    });
  }
  const manualMode = (s) => !s.wake_enabled || !s.wake_ready ||
    (s.dialog_active && s.dialog_voice_opened === false);
  function conversationHint(s) {
    if (!s.enabled) return "";
    if (s.state === "connection_error" || s.state === "audio_or_connection_error")
      return t(s.wake_enabled && s.wake_ready ? "xiaozhi.hint_error" : "xiaozhi.hint_manual_error");
    if (s.dialog_active && Number.isInteger(s.silence_remaining_ms) &&
        s.silence_remaining_ms > 0 && s.silence_remaining_ms <= 5000)
      return t(manualMode(s) ? "xiaozhi.hint_timeout_manual" : "xiaozhi.hint_timeout")
        .replace("%u", String(Math.ceil(s.silence_remaining_ms / 1000)));
    if (s.duplex_active && s.speaking && s.listening) return t("xiaozhi.hint_duplex");
    if (s.listening) return t("xiaozhi.hint_listening");
    if (s.state === "waiting" || s.state === "connecting") return t("xiaozhi.hint_thinking");
    if (s.speaking) return "";
    return t(s.wake_enabled && s.wake_ready ? "xiaozhi.hint_ready" : "xiaozhi.talk");
  }
  const normalizePhrase = (value) => value.trim().toLowerCase().replace(/\s+/g, " ");
  const validPhrase = (phrase) => phrase.length <= 95 && /^[a-z]{1,6}( [a-z]{1,6}){2,11}$/.test(phrase);
  function wakeFields() {
    node("xiaozhiCustomFields").hidden = Number(node("xiaozhiWakeWord").value) !== 3;
  }
  function acceptDialog(s) {
    // Older application images retain their existing controls after rollback.
    if (s.dialog_seq === undefined || s.dialog_epoch === undefined) {
      dialogSeq = dialogEpoch = endedSeq = null; return true;
    }
    if (!Number.isInteger(s.dialog_seq) || s.dialog_seq < 0 || s.dialog_seq > 0xffffffff) return false;
    if (!Number.isInteger(s.dialog_epoch) || s.dialog_epoch <= 0 || s.dialog_epoch > 0xffffffff) return false;
    if (s.dialog_epoch !== dialogEpoch) {
      // A restarted device owns a fresh generation space. Polls are single-flight
      // and revision-guarded, so an earlier boot cannot arrive after this one.
      dialogEpoch = s.dialog_epoch; dialogSeq = endedSeq = null;
      talking = false; capture = null;
    }
    const seq = s.dialog_seq;
    if (dialogSeq !== null && seq !== dialogSeq) {
      // Unsigned generations remain ordered across rollover. A completed old
      // request must never revive a closed or subsequently reopened dialogue.
      const distance = (seq - dialogSeq) >>> 0;
      if (distance >= 0x80000000) return false;
    }
    if (seq !== dialogSeq) { dialogSeq = seq; endedSeq = null; }
    if (!s.dialog_active && s.dialog_end_seq === seq) endedSeq = seq;
    return !(s.dialog_active && endedSeq === seq);
  }
  function reconcileCapture(s) {
    if (!talking || !capture || capture.legacy) return;
    if (s.dialog_epoch !== capture.epoch || (s.dialog_active && s.dialog_voice_opened) ||
        (!capture.pending && (s.dialog_seq !== capture.seq || !s.dialog_active))) {
      talking = false; capture = null; return;
    }
    if (!capture.pending) return;
    if (s.dialog_seq === capture.seq) {
      if (!s.dialog_active) { talking = false; capture = null; return; }
      capture.pending = false;
      command("start_turn", capture.seq, capture.epoch);
    } else if (s.dialog_seq !== capture.before) { talking = false; capture = null; }
  }
  function hideConversation() {
    voiceActive = false; clearSpectrum();
    node("xiaozhiConversation").hidden = true;
    node("xiaozhiStatus").hidden = false;
    node("xiaozhiOtto").removeAttribute("src");
    setText("xiaozhiRecognized", ""); setText("xiaozhiText", "");
    setText("xiaozhiConversationHint", "");
  }
  async function refresh() {
    const section = node("settingsXiaozhiSection");
    if (!section || !pageVisible()) {
      leaveView(); return;
    }
    if (busy || refreshing) return;
    refreshing = true;
    const started = revision;
    const requestedAt = spectrumNow();
    const controller = new AbortController();
    statusController = controller;
    const deadline = setTimeout(() => controller.abort(), 8000);
    try {
      const s = await apiGet("/api/xiaozhi", controller.signal);
      // A delayed poll must not undo a user's newer edit or re-open hidden UI.
      if (started !== revision || busy || !pageVisible()) return;
      if (!acceptDialog(s)) return;
      statusReady = true;
      if (typeof s.dialog_active !== "boolean") s.dialog_active = !!(s.conversation || s.listening || s.speaking);
      dialogActive = s.dialog_active; voiceOpened = !!s.dialog_voice_opened;
      node("xiaozhiEnabled").checked = s.enabled;
      node("xiaozhiEnabled").disabled = !s.supported;
      node("xiaozhiReset").disabled = !s.supported;
      node("xiaozhiFields").hidden = !s.enabled || !s.supported;
      if (!fontBusy) showFontState(s.supported ? s.reply_font_ready : undefined);
      node("xiaozhiTalk").disabled = !s.paired;
      if (document.activeElement !== node("xiaozhiVolume")) node("xiaozhiVolume").value = s.volume;
      node("xiaozhiCode").textContent = s.code;
      node("xiaozhiWake").checked = !!s.wake_enabled;
      node("xiaozhiDuplex").checked = !!s.duplex_enabled;
      node("xiaozhiWakeSettings").hidden = !s.wake_enabled;
      node("xiaozhiModelInstall").hidden = !!s.wake_model_ready;
      if (validPhrase(s.wake_phrase || "")) savedWakePhrase = s.wake_phrase;
      if (wakePending && s.wake_config_revision !== pendingRevision && !s.wake_config_failed &&
          s.wake_word === wakePending.word && s.wake_phrase === wakePending.phrase) {
        // A hidden, invalid custom draft must not block saving a preset or be lost.
        wakeDirty = wakePending.word !== 3 && normalizePhrase(node("xiaozhiWakePhrase").value) !== wakePending.phrase;
        wakePending = null;
        node("xiaozhiWakeResult").textContent = t("xiaozhi.wake_saved");
      } else if (wakePending && ((s.wake_config_revision !== pendingRevision && s.wake_config_failed) || Date.now() - wakePendingAt > 30000)) {
        wakePending = null;
        node("xiaozhiWakeResult").textContent = t("xiaozhi.state.wake_config_error");
      }
      if (!wakeDirty && !wakePending) {
        node("xiaozhiWakeWord").value = s.wake_word || 0;
        node("xiaozhiWakePhrase").value = s.wake_phrase || "ni hao xiao zhi";
      }
      wakeRevision = s.wake_config_revision || 0;
      node("xiaozhiWakeWord").disabled = node("xiaozhiWakePhrase").disabled = !!wakePending;
      node("xiaozhiWakeSave").disabled = !!wakePending;
      wakeFields();
      node("xiaozhiWakeHint").hidden = !s.wake_enabled;
      node("xiaozhiTalk").hidden = !manualMode(s);
      if (document.activeElement !== node("xiaozhiEmoji")) node("xiaozhiEmoji").value = s.emoji_style === 1 ? 1 : 0;
      const failed = s.state === "connection_error" || s.state === "audio_or_connection_error";
      const visible = !!(s.enabled && s.supported && (s.dialog_active || failed));
      if (!visible) hideConversation();
      node("xiaozhiConversation").hidden = !visible;
      node("xiaozhiStatus").hidden = visible;
      setText("xiaozhiRecognized", s.dialog_active ? s.recognized : "");
      setText("xiaozhiText", s.dialog_active ? (s.reply ?? s.text) : "");
      node("xiaozhiUserBubble").hidden = !visible || !s.dialog_active || !s.recognized;
      node("xiaozhiReplyBubble").hidden = !visible || !s.dialog_active || !(s.reply ?? s.text);
      node("xiaozhiSpectrum").hidden = !visible || !s.dialog_active;
      setText("xiaozhiConversationHint", visible ? conversationHint(s) : "");
      voiceActive = !!(visible && s.dialog_active &&
        ["listening", "speaking", "speaking_listening", "waiting"].includes(s.state));
      updateSpectrum(s, requestedAt);
      const emotions = {neutral:"😐",happy:"🙂",laughing:"😆",funny:"😂",sad:"😔",angry:"😠",crying:"😭",loving:"😍",embarrassed:"😳",surprised:"😮",shocked:"😱",thinking:"🤔",winking:"😉",cool:"😎",relaxed:"😌",delicious:"😋",kissy:"😘",confident:"😏",sleepy:"😴",silly:"😜",confused:"😕"};
      setText("xiaozhiEmotion", emotions[s.emotion] || emotions.neutral);
      const otto = visible && s.emoji_style !== 1;
      node("xiaozhiEmotion").hidden = otto;
      node("xiaozhiOtto").hidden = !otto;
      const emotion = Object.hasOwn(emotions, s.emotion) ? s.emotion : "neutral";
      const src = `/api/xiaozhi/emoji?emotion=${emotion}`;
      if (otto && node("xiaozhiOtto").getAttribute("src") !== src) node("xiaozhiOtto").setAttribute("src", src);
      if (!otto) node("xiaozhiOtto").removeAttribute("src");
      const key = `xiaozhi.state.${s.state}`;
      const stateText = t(key) === key ? s.state : t(key);
      setText("xiaozhiStatus", stateText); setText("xiaozhiConversationState", stateText);
      reconcileCapture(s);
    } catch (_) {
      voiceActive = false; clearSpectrum();
      if (started === revision && !busy && pageVisible()) {
        hideConversation();
        node("xiaozhiStatus").textContent = t("xiaozhi.state.connection_error");
      }
    } finally { clearTimeout(deadline); statusController = null; refreshing = false; }
  }
  function leaveView() {
    // Cancellation alone cannot prevent an already parsed reply from applying
    // after a quick return. Invalidate its revision as well as aborting the GET.
    if (statusController) { revision++; statusController.abort(); }
    voiceActive = false; clearSpectrum(); stop(); node("xiaozhiOtto").removeAttribute("src");
  }
  function command(action, value = 0, epoch = null) {
    if (!allowed()) return Promise.resolve(false);
    revision++;
    busy++;
    clearSpectrum();
    const closing = ["disable", "disconnect", "dismiss", "reset"].includes(action);
    const closingSeq = dialogSeq, closingEpoch = dialogEpoch;
    if (closing) {
      talking = false; capture = null;
      dialogActive = false;
      hideConversation();
    }
    // Keep rapid edits and start/release in order; never silently discard an edit.
    pending = pending.then(async () => {
      const controller = new AbortController();
      requests.add(controller);
      const deadline = setTimeout(() => controller.abort(), 10000);
      try {
        if (!allowed()) return false;
        const body = epoch === null ? {action, value} : {action, value, epoch};
        const response = await fetch("/api/xiaozhi", {method: "POST", headers: {"Content-Type": "application/json"}, body: JSON.stringify(body), signal: controller.signal});
        if (!allowed()) return false;
        if (!response.ok) throw new Error(t("xiaozhi.failed"));
        if (closing && dialogSeq === closingSeq && dialogEpoch === closingEpoch) endedSeq = closingSeq;
        return true;
      } catch (_) { if (allowed()) node("xiaozhiStatus").textContent = t("xiaozhi.failed"); return false; }
      finally { clearTimeout(deadline); requests.delete(controller); busy--; }
    });
    return pending;
  }
  function stop() {
    if (!talking) return;
    talking = false;
    const held = capture; capture = null;
    if (held?.legacy) return command("stop");
    if (held && !held.pending) return command("stop_turn", held.seq, held.epoch);
  }
  async function start(event) {
    if (event.type === "keydown" && ![" ", "Enter"].includes(event.key)) return;
    if (!statusReady || talking || node("xiaozhiTalk").disabled || node("xiaozhiTalk").hidden) return;
    event.preventDefault();
    if (dialogSeq !== null && dialogActive && voiceOpened) return;
    talking = true;
    if (dialogSeq === null) { capture = {legacy:true}; return command("start"); }
    if (dialogActive) {
      capture = {seq:dialogSeq, epoch:dialogEpoch};
      return command("start_turn", dialogSeq, dialogEpoch);
    }
    // Opening a manual dialogue is asynchronous. Do not start recording until
    // its own generation is confirmed, and do nothing if released while waiting.
    const held = {seq:(dialogSeq + 1) >>> 0, before:dialogSeq, epoch:dialogEpoch, pending:true};
    capture = held;
    if (!await command("dialog_turn", dialogSeq, dialogEpoch)) {
      if (capture === held) { talking = false; capture = null; }
      return;
    }
    if (capture === held && talking) await refresh();
  }
  listen(node("xiaozhiWakeWord"), "change", () => { wakeDirty = true; revision++; wakeFields(); });
  listen(node("xiaozhiWakePhrase"), "input", () => { wakeDirty = true; revision++; });
  listen(node("xiaozhiWakeSave"), "click", async () => {
    let phrase = normalizePhrase(node("xiaozhiWakePhrase").value);
    const word = Number(node("xiaozhiWakeWord").value);
    if (!Number.isInteger(word) || word < 0 || word > 3 || (word === 3 && !validPhrase(phrase))) {
      node("xiaozhiWakeResult").textContent = t("xiaozhi.phrase_help"); return;
    }
    if (word !== 3 && !validPhrase(phrase)) phrase = savedWakePhrase;
    wakePendingAt = Date.now();
    pendingRevision = wakeRevision;
    wakePending = {word, phrase}; wakeDirty = true;
    node("xiaozhiWakeWord").disabled = node("xiaozhiWakePhrase").disabled = true;
    node("xiaozhiWakeSave").disabled = true;
    node("xiaozhiWakeResult").textContent = t("xiaozhi.wake_saving");
    if (!await command("wake_config", wakePending) && allowed()) {
      wakePending = null; node("xiaozhiWakeSave").disabled = false;
      node("xiaozhiWakeWord").disabled = node("xiaozhiWakePhrase").disabled = false;
      node("xiaozhiWakeResult").textContent = t("xiaozhi.state.wake_config_error");
    }
  });
  async function resourceRequest(path, options = {}, timeout = 20000) {
    if (!allowed()) throw new Error("permission");
    const controller = new AbortController();
    requests.add(controller);
    const deadline = setTimeout(() => controller.abort(), timeout);
    try {
      const response = await fetch(path, {...options, signal: controller.signal, cache: "no-store"});
      if (!response.ok) throw new Error(response.status === 507 ? "storage" : "upload");
      const data=await response.json();
      if(!allowed())throw new Error("permission");
      return data;
    } finally { clearTimeout(deadline); requests.delete(controller); }
  }
  const modelRequest = (options) => resourceRequest("/api/xiaozhi/wake-model", options);
  const fontPath = "/api/xiaozhi/font";
  const fontAdmin = () => allowed();
  const fontState = m => m.ready ? "installed" : m.present ? "invalid" : m.partial ? "partial" : "absent";
  const removable = m => m?.can_remove === true && fontState(m) !== "absent";
  const byteCount = n => Number.isSafeInteger(n) && n >= 0;
  function checkFontMeta(m) {
    if (typeof m.ready !== "boolean" || !byteCount(m.bytes) || !m.bytes ||
        !/^[a-f0-9]{64}$/.test(m.sha256)) throw new Error("status");
    if (m.can_remove === true && (typeof m.present !== "boolean" || typeof m.partial !== "boolean" ||
        !byteCount(m.stored_bytes) || !byteCount(m.pending_bytes) || (!m.partial && m.pending_bytes) ||
        (!m.present && m.stored_bytes) || (m.ready && m.stored_bytes !== m.bytes))) throw new Error("status");
    return m;
  }
  function renderFont() {
    const m = fontMeta, lock = fontBusy || !fontAdmin(), invalid = m?.present && !m.ready;
    node("xiaozhiFont").hidden = typeof fontReady !== "boolean" || !fontAdmin();
    node("xiaozhiFontLimited").hidden = fontReady !== false;
    node("xiaozhiFontReady").hidden = fontReady !== true;
    node("xiaozhiFontInstall").hidden = fontReady !== false || !!invalid;
    node("xiaozhiFontRefresh").disabled = lock;
    node("xiaozhiFontFile").disabled = lock;
    node("xiaozhiFontUpload").disabled = lock || !node("xiaozhiFontFile").files?.length;
    node("xiaozhiFontRemove").hidden = !removable(m);
    node("xiaozhiFontRemove").disabled = lock || !removable(m);
    node("xiaozhiFontNote").hidden = fontReady || (!invalid && !m?.partial);
    setText("xiaozhiFontNote", invalid ? t("xiaozhi.font_invalid") : m?.partial ? t("xiaozhi.font_partial") : "");
    const mib = n => byteCount(n) ? (n / 1048576).toFixed(2) : "—";
    const used = m?.stored_bytes + m?.pending_bytes;
    setText("xiaozhiFontSpace", m ? t("xiaozhi.font_storage", {
      size: mib(m.bytes), bytes: byteCount(used) ? used : "—", used: mib(used), free: mib(m.free_bytes)
    }) : "");
  }
  function showFontState(ready) {
    // Older firmware may omit this field. Never treat that as a missing file.
    if (ready !== fontReady) {
      fontMeta = null;
      setText("xiaozhiFontProgress", "");
    }
    fontReady = ready;
    renderFont();
  }
  async function readFont(file, meta) {
    const size = meta.bytes;
    if (size > 16 * 1024 * 1024 || !file.size || file.size > size) throw new Error("size");
    let data;
    if (/\.gz$/i.test(file.name)) {
      if (typeof DecompressionStream !== "function" || !file.stream) throw new Error("unpack");
      // Stop inflation at the pinned size. The panel only accepts raw TTF.
      const stream = file.stream().pipeThrough(new DecompressionStream("gzip"));
      const reader = stream.getReader();
      data = new Uint8Array(size);
      let count = 0;
      try {
        for (;;) {
          const {value, done} = await reader.read();
          if (done) break;
          if (count + value.length > size) { await reader.cancel(); throw new Error("size"); }
          data.set(value, count);
          count += value.length;
        }
      } finally { reader.releaseLock(); }
      if (count !== size) throw new Error("size");
    } else {
      if (file.size !== size) throw new Error("size");
      data = new Uint8Array(await file.arrayBuffer());
    }
    if (data[0] !== 0 || data[1] !== 1 || data[2] !== 0 || data[3] !== 0) throw new Error("ttf");
    // Plain HTTP may lack Web Crypto. The panel always verifies SHA-256
    // before making the file available to LVGL.
    if (globalThis.crypto?.subtle) {
      const digest = new Uint8Array(await crypto.subtle.digest("SHA-256", data));
      if (Array.from(digest, b => b.toString(16).padStart(2, "0")).join("") !== meta.sha256) throw new Error("checksum");
    }
    return data;
  }
  listen(node("xiaozhiFontFile"), "change", () => {
    renderFont();
    setText("xiaozhiFontProgress", "");
  });
  async function fontAction(action) {
    if (fontBusy || !fontAdmin() || !statusReady || node("xiaozhiFont").hidden) return;
    const input = node("xiaozhiFontFile"), file = input.files?.[0];
    if (action === "install" && (!file || node("xiaozhiFontInstall").hidden)) return;
    const previous = fontMeta;
    if (action === "remove" && (!removable(previous) || !window.confirm(t("xiaozhi.font_confirm")))) return;
    fontBusy = true;
    renderFont();
    setText("xiaozhiFontProgress", action === "install" ? "0%" : "");
    try {
      const meta = checkFontMeta(await resourceRequest(fontPath));
      fontMeta = meta;
      if (action === "remove") {
        // Do not let a stale partial-file cleanup remove a completed install.
        const keys = ["sha256", "bytes", "ready", "present", "partial", "stored_bytes", "pending_bytes"];
        if (!fontAdmin() || !removable(meta) || keys.some(k => meta[k] !== previous[k])) throw new Error("changed");
        const state = checkFontMeta(await resourceRequest(fontPath, {
          method:"DELETE", headers:{"X-Font-SHA256": meta.sha256, "X-Font-State": fontState(meta)}
        }));
        if (state.sha256 !== meta.sha256 || state.bytes !== meta.bytes || state.ready ||
            state.present !== false || state.partial !== false ||
            state.stored_bytes !== 0 || state.pending_bytes !== 0) throw new Error("removal");
        fontMeta = state;
      } else if (action === "install" && !meta.ready) {
        if (meta.present) throw new Error("invalid");
        const data = await readFont(file, meta);
        for (let offset = 0; offset < data.length;) {
          if (!fontAdmin()) throw new Error("permission");
          const end = Math.min(offset + 32768, data.length);
          const state = await resourceRequest(fontPath, {
            method: "PUT", headers: {"Content-Type": "application/octet-stream", "X-Font-Offset": String(offset)},
            body: data.subarray(offset, end)
          }, 60000);
          if (state.received !== end || state.sha256 !== meta.sha256 || state.bytes !== data.length ||
              state.ready !== (end === data.length)) throw new Error("verification");
          offset = end;
          setText("xiaozhiFontProgress", `${Math.floor(100 * end / data.length)}%`);
          if (end < data.length) await new Promise(resolve => setTimeout(resolve, 150));
          else fontMeta = checkFontMeta(state);
        }
      }
      if (action !== "refresh") input.value = "";
      setText("xiaozhiFontProgress", action === "remove" ? t("xiaozhi.font_removed") : "");
    } catch (err) {
      if (!allowed()) return;
      fontMeta = null;
      // A lost response may follow a successful write. Recheck once without
      // repeating a mutation or silently discarding a partial file.
      if (action !== "refresh" && fontAdmin()) {
        try { fontMeta = checkFontMeta(await resourceRequest(fontPath)); } catch (_) {}
      }
      setText("xiaozhiFontProgress", t(err.message === "storage" ? "xiaozhi.font_space" :
        err.message === "unpack" ? "xiaozhi.font_unpack" :
        action === "install" ? "xiaozhi.font_failed" : "xiaozhi.font_recheck"));
    } finally {
      revision++; // A late voice poll cannot undo a newer font status.
      if (fontMeta) fontReady = fontMeta.ready;
      fontBusy = false;
      if (allowed()) renderFont();
    }
  }
  listen(node("xiaozhiFont"), "toggle", () => {
    if (node("xiaozhiFont").open) return fontAction("refresh");
  });
  listen(node("xiaozhiFontUpload"), "click", () => fontAction("install"));
  listen(node("xiaozhiFontRemove"), "click", () => fontAction("remove"));
  listen(node("xiaozhiFontRefresh"), "click", () => fontAction("refresh"));
  listen(node("xiaozhiModelFile"), "change", async (event) => {
    const file = event.target.files?.[0]; if (!file) return;
    busy++; revision++; event.target.disabled = true;
    try {
      const meta = await modelRequest();
      if (file.size !== meta.bytes) throw new Error("size");
      if (!meta.ready) for (let offset = 0; offset < file.size; offset += 32768) {
        const state = await modelRequest({method:"PUT", headers:{"Content-Type":"application/octet-stream", "X-Model-Offset":String(offset)}, body:file.slice(offset, offset + 32768)});
        if (offset + 32768 >= file.size && !state.ready) throw new Error("checksum");
        node("xiaozhiWakeResult").textContent = `${Math.min(100, Math.round((offset + 32768) * 100 / file.size))}%`;
        await new Promise(resolve => setTimeout(resolve, 150));
      }
      if (allowed()) node("xiaozhiWakeResult").textContent = t("xiaozhi.model_ready");
    } catch (_) { if (allowed()) node("xiaozhiWakeResult").textContent = t("xiaozhi.model_failed"); }
    finally { busy--; if (allowed()) { event.target.disabled = false; event.target.value = ""; } }
  });
  listen(node("xiaozhiEnabled"), "change", (e) => command(e.target.checked ? "enable" : "disable"));
  listen(node("xiaozhiWake"), "change", (e) => command("wake", e.target.checked ? 1 : 0));
  listen(node("xiaozhiDuplex"), "change", (e) => command("duplex", e.target.checked ? 1 : 0));
  listen(node("xiaozhiEmoji"), "change", (e) => {
    const value = Number(e.target.value);
    if (value === 0 || value === 1) return command("emoji", value);
  });
  listen(node("xiaozhiPair"), "click", () => command("pair"));
  listen(node("xiaozhiReset"), "click", async () => { if (await command("reset")) { wakeDirty = false; wakePending = null; node("xiaozhiWakeResult").textContent = ""; } });
  listen(node("xiaozhiStop"), "click", () => {
    if (!statusReady) return;
    talking = false;
    return command(dialogSeq === null ? "disconnect" : "dismiss", dialogSeq ?? 0, dialogEpoch);
  });
  listen(node("xiaozhiVolume"), "change", (e) => command("volume", Number(e.target.value)));
  listen(node("xiaozhiTalk"), "pointerdown", start);
  listen(node("xiaozhiTalk"), "keydown", start);
  listen(node("xiaozhiTalk"), "keyup", stop);
  listen(window, "pointerup", stop);
  listen(window, "pointercancel", stop);
  listen(window, "blur", stop);
  listen(window, "pagehide", leaveView);
  listen(document, "visibilitychange", viewChanged);
  // Idle settings poll slowly. Active conversations share the same bounded,
  // single-flight status request; no additional audio or WebSocket connection.
  let timers = [];
  function viewChanged() {
    if (!pageVisible()) {
      for (const id of timers) clearInterval(id);
      timers = [];
      leaveView(); return;
    }
    if (timers.length) return;
    timers.push(setInterval(() => { if (!voiceActive) return refresh(); }, 1000));
    timers.push(setInterval(() => { if (voiceActive) return refresh(); }, 200));
    timers.push(setInterval(() => {
      if (!pageVisible()) { leaveView(); return; }
      if (spectrumVisible && spectrumNow() - spectrumAt >= 350) clearSpectrum();
    }, 100));
  }
  return {viewChanged, dispose() {
    lifetime.abort(); revision++;
    for (const controller of requests) controller.abort();
    viewChanged(); hideConversation(); showFontState(undefined);
    node("xiaozhiFields").hidden = true;
    node("xiaozhiWakeResult").textContent = node("xiaozhiCode").textContent = "";
    node("xiaozhiFontFile").value = node("xiaozhiModelFile").value = "";
    node("xiaozhiModelFile").disabled = false;
    spectrum?.replaceChildren();
  }};
}

// Old images report voice support only through the assistant status endpoint.
// Discover it once per device, without polling an unknown or unsupported build.
(() => {
  let view, generation, probe;
  window.xiaozhiCapabilitiesChanged = () => {
    const current = deviceCapabilityGeneration();
    const admin = userAccess.authenticated && userIsAdmin();
    const support = deviceCapability("voice_assistant");
    if (current !== generation || !admin || support !== true) {
      view?.dispose(); view = null;
    }
    if (current !== generation || !admin || !deviceCapabilitiesLegacy()) {
      probe?.abort(); probe = null;
    }
    generation = current;
    if (!admin) return;
    if (support === true) {
      const section = document.getElementById("settingsXiaozhiSection");
      if (!view && section && !section.classList.contains("hidden") &&
          !document.getElementById("settingsPane")?.classList.contains("hidden")) view = createXiaozhiView();
      view?.viewChanged();
    } else if (support === null && deviceCapabilitiesLegacy() && !probe) {
      const controller = new AbortController();
      probe = controller;
      const timeout = setTimeout(() => controller.abort(), 8000);
      apiGet("/api/xiaozhi", controller.signal).then(data => {
        if (!controller.signal.aborted && current === deviceCapabilityGeneration() && userAccess.authenticated && userIsAdmin())
          setLegacyDeviceCapabilities({voice_assistant:data.supported});
      }).catch(() => {}).finally(() => {
        clearTimeout(timeout); if (probe === controller) probe = null;
      });
    }
  };
})();
