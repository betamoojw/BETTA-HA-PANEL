// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
import test from "node:test";
import assert from "node:assert/strict";
import { loadEditor } from "./load_editor.mjs";

const config = { address: "192.168.10.32", netmask: "255.255.255.0", gateway: "192.168.10.1", dns1: "1.1.1.1" };

test("static IPv4 requires canonical IPv4 addresses and valid hosts on a contiguous subnet", () => {
  const validate = loadEditor().fn("validateNetworkProfile");
  const profile = config => ({ enabled: true, mode: "static", dns2: "", ...config });
  const check = config => validate("wifi", profile(config), {});
  assert.doesNotThrow(() => check(config));
  assert.doesNotThrow(() => check({ address: "10.0.0.2", netmask: "255.255.255.252", gateway: "10.0.0.1", dns1: "10.0.0.1" }));
  // Both DNS entries and the gateway are optional for local networks.
  assert.doesNotThrow(() => check({ ...config, gateway: "", dns1: "" }));
  for (const change of [
    { address: "192.168.10.032" }, { address: "192.168.10.256" }, { address: "192.168.10.0" },
    { address: "127.0.0.2", gateway: "127.0.0.1" }, { address: "192.168.10.32\n" }, { address: "" },
    { gateway: config.address }, { gateway: "192.168.11.1" }, { gateway: "192.168.10.255" },
    { netmask: "255.255.250.0" }, { netmask: "255.255.255.254" }, { netmask: "0.0.0.0" },
    { dns1: "239.1.2.3" }, { dns2: "127.0.0.1" },
    { dns1: "192.168.10.255" }, { dns2: "192.168.10.0" },
  ]) assert.throws(() => check({ ...config, ...change }), JSON.stringify(change));
});
