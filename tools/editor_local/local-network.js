/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
 * Loaded by the loopback editor before main.js. Keep the local session for Users, License and Live Display.
 */
const localNetworkRoot = document.body.dataset;
const localNetworkManual = localNetworkRoot.localClock === "manual";
if (localNetworkRoot.localLanguage) browserSetupLanguage = () => localNetworkRoot.localLanguage;
networkAdmin = () => Boolean(localNetworkRoot.localUi && userAccess.local && userAccess.authenticated && userIsAdmin());
if (localNetworkManual) networkRemainingSeconds = () => networkStatus.apply?.seconds_remaining ?? null;

// The old provisioning hint promises a reboot. Explain the local trial beside the real Save button.
const localProvisionInfo = setProvisioningInfo;
setProvisioningInfo = function (stage, text, isError) {
  if (stage === "wifi" && !isError && text === t("provision.wifi.hint")) {
    text = ({
      "zh-cn": "仅使用示例密码。请在 180 秒内确认，本地模拟不会重启设备。",
      de: "Nur Testpasswörter verwenden. Innerhalb von 180 Sekunden bestätigen. Kein Neustart in der Simulation."
    })[editor.i18nLanguage] || "Use sample passwords only. Confirm within 180 seconds. The simulator will not reboot.";
  }
  localProvisionInfo(stage, text, isError);
};

const localRenderApply = renderNetworkApply;
renderNetworkApply = function () {
  localRenderApply();
  // A real reconnect anchor must never leave loopback, even on middle-click or "open in new tab".
  for (const {links} of networkStatus.panels) {
    for (const link of links.querySelectorAll("a[target]")) {
      link.removeAttribute("target");
      link.href = "#local-network";
      link.onclick = event => {
        event.preventDefault();
        void localNetworkControl({destination: link.textContent});
      };
    }
  }
};

function localNetworkUpdate(controls) {
  for (const name of ["wifi", "ethernet"]) {
    const input = document.getElementById("local-" + name);
    if (input) input.value = controls[name];
  }
  document.getElementById("local-offline").checked = controls.offline;
}

async function localNetworkControl(body) {
  const result = await fetch("/api/local/network", {
    method: "POST", headers: {"Content-Type": "application/json"}, body: JSON.stringify(body)
  });
  if (!result.ok) throw new Error((await result.json()).error);
  localNetworkUpdate(await result.json());
  stopNetworkStatusPoll();
  await refreshNetworkStatus();
}

async function localNetworkToolbar(config, toolbar) {
  const controls = await (await fetch("/api/local/network")).json();
  const bar = document.createElement("div");
  bar.id = "localNetworkBar";
  bar.className = "local-network-bar";
  const language = localNetworkRoot.localLanguage || (config.network_scenario ? "en" : "de");
  const word = (en, zh, de) => ({en, "zh-cn": zh, de})[language];
  const title = document.createElement("strong");
  const model = ({"panels3": "ESP32-S3", "panels3-ws4": "ESP32-S3", "panel86-v1": "ETH-2RO v1", "panel86-v3": "ETH-2RO v3",
                  panel10: controls.ethernet ? "Panel10 + ETH" : "Panel10"})[config.variant] || config.variant;
  title.textContent = word("Offline demo", "离线模拟", "Lokale Demo") + "  ·  " + model;
  bar.append(title);
  const modes = {up: word("Available", "可用", "Verfügbar"), down: word("Disconnected", "已断开", "Getrennt"),
    no_lease: word("No DHCP lease", "无 DHCP 租约", "Keine DHCP-Lease")};
  for (const name of ["wifi", "ethernet"]) {
    if (!controls[name]) continue;
    const label = document.createElement("label");
    label.textContent = name === "wifi" ? "Wi-Fi" : word("Ethernet", "以太网", "Ethernet");
    const select = document.createElement("select");
    select.id = "local-" + name;
    for (const [value, text] of Object.entries(modes)) select.add(new Option(text, value));
    select.onchange = () => localNetworkControl({[name]: select.value});
    label.append(select);
    bar.append(label);
  }
  const label = document.createElement("label");
  const offline = document.createElement("input");
  offline.type = "checkbox";
  offline.id = "local-offline";
  offline.onchange = () => localNetworkControl({offline: offline.checked});
  label.append(offline, word("Interrupt browser", "模拟浏览器断线", "Browser trennen"));
  bar.append(label);
  const clock = document.createElement("div");
  clock.textContent = controls.manual ? word("Manual clock", "手动计时", "Manuelle Uhr") : word("Fast-forward", "快进", "Vorspulen");
  for (const seconds of [1, 30, 180]) {
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = "+" + seconds + " s";
    button.dataset.advance = seconds;
    button.onclick = () => localNetworkControl({advance: seconds});
    clock.append(button);
  }
  bar.append(clock);
  if (config.network_scenario) {
    toolbar.classList.add("network-demo");
    window.localNetworkStart = () => {
      setActivePane("settings");
      setActiveSettingsSection("settingsWifiSection");
    };
    if (window.localEditorStartupComplete) window.localNetworkStart();
  }
  toolbar.after(bar);
  localNetworkUpdate(controls);
  if (!localNetworkManual) setInterval(() => {
    if (networkApplyActive() && !document.hidden) renderNetworkApply();
  }, 1000);
}
