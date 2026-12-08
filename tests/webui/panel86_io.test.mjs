// SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw
import test from "node:test";
import assert from "node:assert/strict";
import { loadEditor } from "./load_editor.mjs";
import { hexBytes } from "../../components/webui/www/board/panel86.js";

test("only ETH-2RO administrators see bottom-board controls", () => {
  const { run } = loadEditor();
  run('var io = {}; document.getElementById = id => id === "panel86Io" ? io : null;');
  for (const [name, role, visible] of [
    ["86-v1", "administrator", true], ["86-v3", "administrator", true],
    ["86-v1", "installer", false], ["86-v3", "viewer", false],
    ["", "administrator", false], ["10.1", "administrator", false], ["s3", "administrator", false],
  ]) {
    const project = name ? "betta-ha-panel-" + name : "betta-ha-panel";
    run(`editor.appProject = ${JSON.stringify(project)}; userAccess.role = ${JSON.stringify(role)}; acceptDeviceVersion({project:editor.appProject});`);
    assert.equal(run("!io.hidden"), visible);
  }
});

test("RS485 hex field preserves zeroes and rejects malformed or oversized writes", () => {
  assert.deepEqual(hexBytes("00 0a FF"), [0, 10, 255]);
  assert.deepEqual(hexBytes("ff".repeat(64)), Array(64).fill(255));
  for (const input of ["", "0", "abc", "xx", "0x12", "ff".repeat(65)]) assert.equal(hexBytes(input), null);
});
