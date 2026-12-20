/* SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
 * Run with Node and Playwright from the repository root. The server itself only needs Python.
 */
const assert = require("node:assert/strict");
const { spawn } = require("node:child_process");
const { once } = require("node:events");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { createInterface } = require("node:readline");
const { parseArgs } = require("node:util");
const playwright = process.env.BETTA_PLAYWRIGHT || "playwright";
const { chromium } = require(playwright);
const { values } = parseArgs({options: {
  out: {type: "string", default: ".local/network-demo"},
  video: {type: "boolean"}, browser: {type: "string", default: process.env.BETTA_BROWSER},
  python: {type: "string", default: process.env.PYTHON || (process.platform === "win32" ? "python" : "python3")},
}});
const root = path.resolve(__dirname, "..");
const output = path.resolve(values.out);
const boards = [
  ["panels3", "setup", "s3"], ["panel86-v1", "dhcp", "eth-2ro"],
  ["panel10", "dhcp", "panel10"], ["panel10", "static", "panel10-eth"]
];
const checks = [];

async function withServer([variant, scene, name], lang, action) {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), "betta-network-"));
  const server = spawn(values.python, ["-X", "utf8", "-u", "tools/editor_local.py", "--port", "0",
    "--variant", variant, "--language", lang, "--network-scenario", scene, "--manual-clock",
    "--state-file", path.join(temp, "state.json"), ...(name === "panel10-eth" ? ["--panel10-ethernet"] : [])],
    {cwd: root, stdio: ["ignore", "pipe", "inherit"], windowsHide: true});
  const closed = once(server, "close");
  try {
    const lines = createInterface({input: server.stdout});
    const url = await new Promise((resolve, reject) => {
      server.once("error", reject);
      server.once("exit", code => reject(new Error("Local server stopped: " + code)));
      lines.on("line", line => {
        const match = /^Local editor: (http:\/\/127\.0\.0\.1:\d+\/)$/.exec(line);
        if (match) resolve(match[1]);
      });
    });
    await action(url);
  } finally {
    server.kill();
    await closed;
    fs.rmSync(temp, {recursive: true, force: true});
  }
}

// Check visible fields against their own group, including forms taller than the viewport.
async function checkBounds(page) {
  const problems = await page.evaluate(() => {
    const issues = [];
    if (document.documentElement.scrollWidth > innerWidth + 1) issues.push("horizontal document overflow");
    for (const group of document.querySelectorAll("#localNetworkBar,.network-apply,.provisioning-card," +
        "#settingsNetworkWifiGroup,#settingsNetworkEthernetGroup,#settingsNetworkApGroup,.network-ip-fields")) {
      if (!group.checkVisibility()) continue;
      const box = group.getBoundingClientRect();
      if (box.left < -1 || box.right > innerWidth + 1) issues.push(group.id || group.className);
      for (const field of group.querySelectorAll("input,select,button,a,summary,dt,dd")) {
        // Chromium can retain layout rectangles for controls inside a collapsed <details>.
        if (!field.checkVisibility()) continue;
        const b = field.getBoundingClientRect();
        if (b.width && (b.left < box.left - 1 || b.right > box.right + 1 ||
            b.top < box.top - 1 || b.bottom > box.bottom + 1)) {
          issues.push([group.id || group.className, field.id || field.outerHTML.slice(0, 80)]);
        }
      }
    }
    return issues;
  });
  assert.deepEqual(problems, []);
}

async function run(browser, url, name, lang, mobile) {
  const viewport = mobile ? {width: 390, height: 844} : {width: 1440, height: 1000};
  const prefix = lang + "/" + (mobile ? "mobile-" : "desktop-") + name;
  const dest = path.join(output, prefix);
  const video = values.video && !mobile && ["s3", "eth-2ro"].includes(name);
  const context = await browser.newContext({viewport, locale: lang === "zh-cn" ? "zh-CN" : "en-US",
    isMobile: mobile, hasTouch: mobile, deviceScaleFactor: 1, serviceWorkers: "block",
    ...(video ? {recordVideo: {dir: output, size: viewport}} : {})});
  const errors = [];
  const shots = [];
  await context.route("**/*", route => {
    if (route.request().url().startsWith(url)) return route.continue();
    errors.push("External request: " + route.request().url());
    return route.abort();
  });
  const page = await context.newPage();
  page.setDefaultTimeout(8000);
  page.on("pageerror", error => errors.push(error.message));
  page.on("response", r => {
    if (r.status() >= 400 && !(r.status() === 503 && r.url() === url + "api/settings?network_only=1"))
      errors.push(r.status() + " " + r.url());
  });
  if (video) {
    // Show the pointer only in the recording. Screenshots retain the original page.
    await page.addInitScript(() => {
      const cursor = document.createElement("span");
      cursor.id = "demo-pointer";
      cursor.style.cssText = "position:fixed;z-index:99999;width:22px;height:22px;pointer-events:none;" +
        "border:2px solid #ffda77;border-radius:50%;background:#ffbd4355;box-shadow:0 1px 4px #0008;transform:translate(-50%,-50%)";
      addEventListener("mousemove", e => {
        if (!cursor.isConnected) document.body.append(cursor);
        cursor.style.left = e.clientX + "px";
        cursor.style.top = e.clientY + "px";
      }, true);
      addEventListener("mousedown", () => cursor.animate([{scale: "1.8"}, {scale: "1"}], 350), true);
    });
  }
  const pace = ms => video ? page.waitForTimeout(ms) : Promise.resolve();
  const $ = selector => page.locator(selector);
  async function point(selector) {
    if (!video) return;
    const target = $(selector);
    await target.scrollIntoViewIfNeeded();
    const b = await target.boundingBox();
    await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2, {steps: 16});
    await pace(240);
  }
  async function click(selector) {
    await point(selector);
    await $(selector).click();
  }
  async function select(selector, value) {
    await point(selector);
    await $(selector).selectOption(value);
    await pace(450);
  }
  async function shot(id, focus = null) {
    await checkBounds(page);
    if (focus) {
      await $(focus).evaluate(node => {
        if (node.id === "settingsNetworkApply" || node.id === "settingsNetworkOverview") {
          const top = node.closest(".workspace").getBoundingClientRect().top + scrollY;
          window.scrollTo({top: innerWidth < 1100 ? top : 0, behavior: "instant"});
        } else node.scrollIntoView({block: "center", behavior: "instant"});
      });
    } else {
      await page.evaluate(() => window.scrollTo({top: 0, behavior: "instant"}));
    }
    const file = dest + "-" + id + ".png";
    await page.screenshot({path: file, fullPage: !focus, animations: "disabled", style: "#demo-pointer{display:none}"});
    shots.push(path.basename(file));
    if (video && /static|ap-sta|wifi-required/.test(id)) {
      const group = id.includes("static") ? "#settingsNetworkEthernetGroup" : "#settingsNetworkApGroup";
      await $(group).evaluate(node => node.scrollIntoView({block: "center", behavior: "instant"}));
    }
    await pace(1500);
  }
  const state = expected => page.waitForFunction(value => networkStatus.apply?.state === value && !networkStatus.busy, expected);
  const upstream = expected => page.waitForFunction(value => networkStatus.network?.interface === value, expected);
  const advance = seconds => click('[data-advance="' + seconds + '"]');
  const save = mobile ? "#stackedSaveBtn" : "#saveSettingsBtn";
  const apply = "#settingsNetworkApply";
  const prov = "#provisioningNetworkApply";
  const eth = "#settingsNetworkEthernet";
  const field = key => eth + ' [data-network-field="' + key + '"]';
  const trialStart = async selector => {
    await click(selector);
    await state("pending");
    await advance(1);
    await state("awaiting_confirmation");
    await page.waitForFunction(() => networkStatus.apply.confirmable);
    assert.equal(await page.evaluate(() => networkRemainingSeconds()), 179);
    const links = await page.locator(".network-apply:visible a").evaluateAll(nodes => nodes.map(a => a.href));
    assert.ok(links.length && links.every(href => href.startsWith(url + "#")), "Reconnect escaped loopback");
  };
  const stored = () => page.evaluate(async () => (await (await fetch("/api/settings")).json()).ethernet.ipv4);
  try {
    await page.goto(url);
    await $("#localNetworkBar").waitFor();
    await page.waitForFunction(code => networkStatus.loaded && editor.i18nLanguage === code, lang);
    const wired = name === "eth-2ro" || name === "panel10-eth";
    assert.equal(await $("#local-ethernet").count(), Number(wired));
    if (name === "s3") {
      await $("#provWifiSaveBtn").waitFor();
      assert.equal(await $("#provisioningNetworkEthernet").isVisible(), false);
      await shot("01-first-setup");
      const wifiOptions = "#provWifiCredentials details > summary";
      await click(wifiOptions);
      const wifiSwitch = $('#provisioningNetworkWifi [data-network-field="enabled"]');
      assert.ok(await wifiSwitch.isVisible() && await wifiSwitch.isChecked() && await wifiSwitch.isDisabled());
      await checkBounds(page);
      await click(wifiOptions);
      assert.equal(await $("#provWifiScanInfo").isVisible(), false);
      assert.equal(await $("#provWifiScanResults").isVisible(), false);
      await click("#provScanWifiBtn");
      await $("#provWifiScanResults option:nth-child(3)").waitFor({state: "attached"});
      assert.equal(await $("#provWifiScanInfo").isVisible(), false);
      await select("#provWifiScanResults", {index: 1});
      assert.equal(await $("#provWifiSsid").inputValue(), "BETTA Studio");
      await $("#provWifiPassword").fill("DemoOnly123");
      await shot("02-scan");
      await trialStart("#provWifiSaveBtn");
      await shot("03-confirm");
      await click(wifiOptions);
      await checkBounds(page);
      await click(wifiOptions);
      await click(prov + " [data-network-confirm]");
      await $("#provHaSkipBtn").waitFor();
      await shot("04-skip-ha");
      await click("#provHaSkipBtn");
    }
    await $("#settingsNetworkOverview").waitFor();
    await page.waitForFunction(() => window.localEditorReady);
    assert.equal(await $("#settingsNetworkEthernetGroup").isVisible(), wired);
    assert.equal(await $("#settingsNetworkWifi").isVisible(), true);
    assert.equal(await $("#settingsNetworkApGroup").isVisible(), true);
    assert.equal(await $("#settingsNetworkApClearRow").isVisible(), false);
    await upstream(wired ? "ethernet" : "wifi");
    const sta = '#settingsNetworkWifi [data-network-field="enabled"]';
    const cable = field("enabled");
    assert.ok(await $(sta).isChecked());
    assert.equal(await $(sta).isDisabled(), !wired);
    if (name !== "s3") assert.equal(await $("#settingsWifiScanResults").isVisible(), false);
    if (wired) {
      for (const policy of ["auto", "always"]) {
        await select("#settingsNetworkApPolicy", policy);
        for (const [first, last] of [[sta, cable], [cable, sta]]) {
          await click(first);
          assert.ok(await $(last).isDisabled() && await $(last).isChecked());
          await click(first);
          assert.ok(await $(last).isEnabled());
        }
      }
      await select("#settingsNetworkApPolicy", "auto");
      const ssid = $("#settingsWifiSsid");
      const previous = await ssid.inputValue();
      await ssid.fill("");
      assert.ok(await $(cable).isDisabled());
      await ssid.fill(previous);
      assert.ok(await $(cable).isEnabled());
      assert.equal(await page.evaluate(() => editor.settingsDirty), false);
    }
    if (name === "s3") {
      await state("confirmed");
      await shot("05-wifi", mobile ? "#settingsNetworkOverview" : null);
      await click(apply + " [data-network-dismiss]");
      await select("#settingsNetworkApPolicy", "always");
      await trialStart(save);
      await click(apply + " [data-network-confirm]");
      await state("confirmed");
      await page.waitForFunction(() => networkStatus.network.ap.active && !networkStatus.refreshing);
      await shot("06-ap-sta", mobile ? "#settingsNetworkApGroup" : null);
      assert.ok(await $(sta).isChecked() && await $(sta).isDisabled());
      await page.reload();
      await $("#settingsNetworkApInfo").waitFor();
      await page.waitForFunction(() => window.localEditorReady);
      await upstream("wifi");
      assert.ok(await $(sta).isChecked() && await $(sta).isDisabled());
      assert.equal(await $("#settingsNetworkApPolicy").inputValue(), "always");
      assert.ok(await $("#settingsWifiCredentials").isVisible());
      assert.ok(await $("#settingsNetworkWifi [data-network-uplink-hint]").isVisible());
      await shot("07-wifi-required", mobile ? "#settingsNetworkWifiGroup" : null);
    } else if (name === "eth-2ro") {
      await shot("01-priority", mobile ? "#settingsNetworkOverview" : null);
      assert.equal(await $("#settingsNetworkDraftInfo").isVisible(), false);
      assert.equal(await $("#settingsActionsHint").isVisible(), false);
      const wifiSummary = "#settingsNetworkWifiGroup summary";
      await click(wifiSummary);
      assert.match(await $("#settingsWifiDetails").innerText(), /BSSID/);
      await checkBounds(page);
      await click(wifiSummary);
      const summary = "#settingsNetworkEthernetGroup summary";
      const details = $("#settingsEthernetDetails");
      assert.equal(await details.isVisible(), false);
      await click(summary);
      assert.match(await details.innerText(), /255\.255\.255\.0/);
      await checkBounds(page);
      await select("#local-ethernet", "no_lease");
      await upstream("wifi");
      await page.waitForFunction(() => networkStatus.network.ethernet.state === "awaiting_address");
      assert.ok(await details.isVisible());
      assert.doesNotMatch(await details.innerText(), /255\.255\.255\.0/);
      await click(summary);
      await shot("02-fallback", mobile ? "#settingsNetworkEthernetGroup" : null);
      await select("#local-ethernet", "down");
      await page.waitForFunction(() => !networkStatus.network.ethernet.link_up);
      await select("#local-ethernet", "up");
      await upstream("ethernet");
      await select(field("mode"), "static");
      for (const [key, text] of Object.entries({address:"198.51.100.77", netmask:"255.255.255.0", gateway:"198.51.100.1"})) {
        await point(field(key));
        await $(field(key)).fill(text);
        await pace(350);
      }
      assert.ok(await $("#settingsNetworkDraftInfo").isVisible());
      await shot("03-static", mobile ? "#settingsNetworkEthernetGroup" : null);
      await trialStart(save);
      assert.equal((await stored()).mode, "dhcp");
      await advance(30);
      await page.waitForFunction(() => networkRemainingSeconds() === 149);
      await shot("04-trial", apply);
      await click("#local-offline");
      await page.waitForFunction(() => networkStatus.unreachable);
      assert.ok(await $(apply + " [data-network-confirm]").isDisabled());
      await shot("05-interrupted", apply);
      await click(apply + ' a:text-is("198.51.100.77")');
      await page.waitForFunction(() => networkCanConfirm());
      await click(apply + " [data-network-confirm]");
      await state("confirmed");
      await page.waitForFunction(() => !networkStatus.refreshing);
      assert.equal((await stored()).address, "198.51.100.77");
      await shot("06-confirmed", apply);
      await select(field("mode"), "dhcp");
      await trialStart(save);
      await click(apply + " [data-network-cancel]");
      await state("rolled_back");
      assert.equal((await stored()).mode, "static");
      await shot("07-cancel", apply);
      await trialStart(save);
      await advance(180);
      await state("rolled_back");
      assert.equal(await page.evaluate(() => networkStatus.apply.error), "ESP_ERR_TIMEOUT");
      await shot("08-timeout", apply);
      await page.reload();
      await fieldReady();
      assert.equal(await $(field("mode")).inputValue(), "static");
      assert.equal(await $(field("address")).inputValue(), "198.51.100.77");
    } else {
      if (wired) await fieldReady();
      await shot(wired ? "optional-ethernet" : "wifi-only",
                 mobile ? (wired ? "#settingsNetworkEthernetGroup" : "#settingsNetworkWifiGroup") : null);
    }
    await checkBounds(page);
    if (wired && !video) {
      // Exercise the real form, trial and reload together, including an always-on management AP.
      for (const [wifiOn, ethOn] of [[false, true], [true, false], [true, true]]) {
        // Enable the replacement before unchecking the previous uplink.
        if (wifiOn) await $(sta).check();
        if (ethOn) await $(cable).check();
        if (!wifiOn) await $(sta).uncheck();
        if (!ethOn) await $(cable).uncheck();
        const policy = wifiOn && ethOn ? "auto" : "always";
        await select("#settingsNetworkApPolicy", policy);
        await trialStart(save);
        await click(apply + " [data-network-confirm]");
        await state("confirmed");
        await page.reload();
        await page.waitForFunction(() => window.localEditorReady && networkStatus.loaded);
        await upstream(ethOn ? "ethernet" : "wifi");
        assert.equal(await $(sta).isChecked(), wifiOn);
        assert.equal(await $(cable).isChecked(), ethOn);
        assert.equal(await $(sta).isDisabled(), !ethOn);
        assert.equal(await $(cable).isDisabled(), !wifiOn);
        assert.equal(await $("#settingsNetworkApPolicy").inputValue(), policy);
        await checkBounds(page);
      }
    }
    assert.deepEqual(errors, []);
    checks.push({name, lang, viewport, screenshots: shots});
    console.log("PASS", prefix, shots.length, "screenshots");
  } catch (error) {
    console.error(prefix, errors, await page.evaluate(() => ({state: networkStatus.apply, info: el.provWifiInfo?.textContent,
      pane: editor.activePane, status: document.querySelector("#status")?.innerText})).catch(() => null));
    await page.screenshot({path: dest + "-failure.png", fullPage: true}).catch(() => {});
    throw error;
  } finally {
    await context.close();
    if (video) {
      await page.video().saveAs(dest + ".webm");
      await page.video().delete();
    }
  }
  async function fieldReady() {
    await $(field("address")).waitFor();
    await page.waitForFunction(() => window.localEditorReady);
  }
}

(async () => {
  fs.mkdirSync(output, {recursive: true});
  const browser = await chromium.launch({executablePath: values.browser});
  try {
    for (const lang of ["zh-cn", "en"]) {
      for (const board of boards) {
        for (const mobile of [false, true]) {
          await withServer(board, lang, url => run(browser, url, board[2], lang, mobile));
        }
      }
    }
    fs.writeFileSync(path.join(output, "checks.json"), JSON.stringify({
      chromium: browser.version(), playwright: require(playwright + "/package.json").version, checks
    }, null, 2) + "\n");
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });
