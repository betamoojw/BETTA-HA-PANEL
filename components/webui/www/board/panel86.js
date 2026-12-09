/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw */
// Only embedded on the ETH-2RO. Opening this section reads status; consuming
// UART bytes or changing a physical output always requires a separate click.
const labels = {
  en: ["Relay", "On", "Off", "Refresh", "Apply", "Send", "Read", "No bytes received", "Enter 1–64 hex bytes"],
  de: ["Relais", "Ein", "Aus", "Aktualisieren", "Übernehmen", "Senden", "Lesen", "Keine Bytes empfangen", "1–64 Hex-Bytes eingeben"],
  es: ["Relé", "Activado", "Desactivado", "Actualizar", "Aplicar", "Enviar", "Leer", "Sin bytes recibidos", "Introduzca de 1 a 64 bytes hexadecimales"],
  fr: ["Relais", "Marche", "Arrêt", "Actualiser", "Appliquer", "Envoyer", "Lire", "Aucun octet reçu", "Saisissez 1 à 64 octets hexadécimaux"],
  pl: ["Przekaźnik", "Wł.", "Wył.", "Odśwież", "Zastosuj", "Wyślij", "Odczytaj", "Nie odebrano bajtów", "Wpisz 1–64 bajty szesnastkowe"],
  "zh-cn": ["继电器", "开", "关", "刷新", "应用", "发送", "读取", "未收到字节", "请输入 1 至 64 个十六进制字节"],
  "zh-tw": ["繼電器", "開", "關", "重新整理", "套用", "傳送", "讀取", "尚未收到位元組", "請輸入 1 至 64 個十六進位位元組"],
};

export function hexBytes(input) {
  const digits = input.trim().replace(/\s+/g, "");
  if (!/^(?:[0-9a-f]{2}){1,64}$/i.test(digits)) return null;
  return digits.match(/../g).map(pair => parseInt(pair, 16));
}

async function request(signal, path, method = "GET", body) {
  const response = await fetch("/api/board/" + path, {
    method, signal, cache: "no-store",
    headers: body && { "Content-Type": "application/json", "X-Betta-Request": "1" },
    body: body && JSON.stringify(body),
  });
  const result = await response.json();
  if (!response.ok) {
    const accepted = result.accepted === undefined ? "" : ` (TX FIFO: ${result.accepted} B)`;
    throw new Error((result.error || response.statusText) + accepted);
  }
  return result;
}

export async function openBoardIo(form, language, relayCount, rs485, signal) {
  const [relay, on, off, refresh, apply, send, read, empty, invalid] = labels[String(language).toLowerCase()] || labels.en;
  const panel = document.createElement("fieldset");
  const row = channel => `<div>${relay} ${channel} <output id="relay${channel}">—</output>
    <button type="button" data-channel="${channel}" data-level="1" disabled>${on}</button>
    <button type="button" data-channel="${channel}" data-level="0" disabled>${off}</button></div>`;
  const channels = Array.from({length:Math.min(relayCount, 2)}, (_, i) => i + 1);
  const serial = rs485 ? `<label>RS485 · 8N1 <input type="number" min="1200" max="115200" step="1" value="115200" aria-label="Baud"></label>
    <button type="button" data-action="baud" disabled>${apply}</button>
    <label>TX (hex)<input type="text" maxlength="191" placeholder="01 03 00 00" spellcheck="false"></label>
    <button type="button" data-action="tx" disabled>${send}</button>
    <button type="button" data-action="rx" disabled>RX · ${read}</button>` : "";
  panel.innerHTML = `<legend>ETH-2RO</legend>${channels.map(row).join("")}
    <button type="button" data-action="refresh">${refresh}</button>${serial}
    <output role="status"></output>`;
  form.replaceChildren(panel);
  const status = panel.querySelector('[role="status"]');
  const rate = panel.querySelector('input[type="number"]');
  function showState(state) {
    for (const channel of channels) {
      const value = state.relays?.[channel - 1];
      panel.querySelector("#relay" + channel).textContent = typeof value === "boolean" ? (value ? on : off) : "—";
      for (const button of panel.querySelectorAll(`[data-channel="${channel}"]`)) button.disabled = typeof value !== "boolean";
    }
    if (rs485) {
      for (const action of ["baud", "rx", "tx"]) panel.querySelector(`[data-action="${action}"]`).disabled = !state.baud;
      rate.value = state.baud || "";
    }
  }
  async function run(button) {
    if (signal.aborted) return;
    panel.disabled = true;
    status.textContent = "";
    try {
      if (!button || button.dataset.action === "refresh") showState(await request(signal, "io"));
      else if (button.dataset.channel) {
        showState(await request(signal, "relay", "PUT", { channel: Number(button.dataset.channel), on: button.dataset.level === "1" }));
      } else if (button.dataset.action === "baud") {
        if (!rate.value || !rate.reportValidity()) return;
        showState(await request(signal, "rs485", "POST", { baud: Number(rate.value) }));
      } else if (button.dataset.action === "rx") {
        const { rx } = await request(signal, "rs485", "POST", { read: true });
        status.textContent = rx ? "RX: " + rx.match(/../g).join(" ") : empty;
      } else if (button.dataset.action === "tx") {
        const bytes = hexBytes(panel.querySelector('input[type="text"]').value);
        if (!bytes) throw new Error(invalid);
        const { sent } = await request(signal, "rs485", "POST", { tx: bytes });
        status.textContent = `TX: ${sent} B`;
      }
    } catch (error) { status.textContent = error.message; }
    finally { panel.disabled = false; }
  }
  panel.onclick = event => {
    const button = event.target.closest("button");
    if (button && !button.disabled && !panel.disabled) void run(button);
  };
  await run(null);
}
