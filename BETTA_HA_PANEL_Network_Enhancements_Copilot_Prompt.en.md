# GitHub Copilot Agent Prompt: Network Enhancements Across All Hardware Variants

## Task metadata

- Repository: https://github.com/betamoojw/BETTA-HA-PANEL
- Target development branch: `dev`
- Reviewed baseline: `8e3a621494d480c6524c11bd54792fbd0337643a`
- Review date: 2026-12-11, Asia/Shanghai
- Intended use: GitHub Copilot Agent mode with this repository open.
- Task type: review, design, implement, and verify complete firmware/backend/web enhancements.

The baseline observations below come from source inspection, not from running firmware or testing hardware. Recheck the current checkout before implementation: `dev` may have advanced. Use the current branch and repository instructions as authoritative; do not reset the checkout to the reviewed commit.

---

## 1. Your role and objective

Act as a senior ESP-IDF embedded networking engineer and web application engineer. Review and understand the existing implementation, then deliver production-quality networking enhancements across every maintained hardware variant.

Implement these capabilities wherever the actual board, compiled firmware, and Wi-Fi transport support them:

1. Wi-Fi access point operation for local setup, recovery, and management.
2. Wi-Fi station operation for connecting the panel to an existing network.
3. Ethernet operation for supported boards and supported Ethernet hardware configurations.
4. Independent DHCP and static IPv4 configuration for Wi-Fi STA and Ethernet.
5. Complete support through persistent configuration, backend services, authenticated HTTP APIs, the frontend Network settings interface, provisioning, status, backup/restore, and documentation.

Complete the implementation and meaningful verification. A design document, UI mockup, disconnected configuration fields, or a plan without working implementation does not complete this task.

Treat Wi-Fi STA and Ethernet as upstream interfaces. Treat the AP as a local management network with its own address and DHCP server. The requested DHCP/static selection applies to the STA and Ethernet DHCP clients; do not expose an upstream DHCP-client mode on the AP.

## 2. Repository workflow and boundaries

Read `AGENTS.md` and applicable directory instructions first. Check Git status and preserve unrelated work. Work in an appropriate local feature branch based on current `dev`, following the repository's workflow. Record the actual starting commit.

Create a concise implementation plan in the location required by the current repository instructions. At the reviewed baseline this is `.local/plans/plan-network-enhancements-MM-DD.md`. Record findings, the capability matrix, settings/API design, migration, apply/recovery behavior, files to change, and verification. Continue directly into implementation after documenting reasonable design decisions; the plan is not an approval checkpoint.

Use the repository's existing C/C++ conventions, ESP-IDF managers, classic JavaScript frontend, and maintained dependency versions. Keep modules focused, preserve attribution, apply formatting to changed code, and follow source-size and documentation limits. Extract cohesive network configuration or lifecycle helpers when needed instead of enlarging existing large files indiscriminately.

Use project build wrappers and build variants serially because generated manifests and managed dependencies share locations. The reviewed branch specifies ESP-IDF 6.1.1; verify the current requirement before building. Maintained variant manifests and lockfiles are authoritative, not generated `main/idf_component.yml` or downloaded `managed_components`.

Local implementation, checks, and builds are in scope. Follow existing authorization requirements for commits, pushing, flashing, device resets, and external system changes. Do not use live household devices or real Home Assistant configuration as test fixtures without explicit authorization. If hardware or tools are unavailable, complete the source work and available checks, then report the exact remaining verification; never claim unexecuted checks passed.

Keep this enhancement focused on IPv4 network configuration and lifecycle. New PHY families, USB Ethernet, arbitrary board ports, NAT/routing/bridging, VPN, enterprise Wi-Fi, an IPv6 settings UI, and a new mDNS service are outside this task unless current repository requirements make a specific item necessary. Preserve existing IPv6 behavior where enabled.

## 3. Verified starting point: extend what already exists

Revalidate these observations against the current checkout:

| Area | Reviewed implementation | Required direction |
| --- | --- | --- |
| Wi-Fi | `main/net/wifi_mgr.c/.h` supports native Wi-Fi and ESP-Hosted, scanning, station recovery, and setup AP+STA | Add shared addressing/configuration support while preserving radio serialization, transport recovery, and board initialization |
| Ethernet | `main/net/eth_mgr.c/.h` implements optional IP101 Ethernet with separate link/address readiness | Add persistent runtime configuration and DHCP/static handling through this manager |
| Interface selection | `main/net/net_mgr.c/.h` prefers usable Ethernet, falls back to usable STA, and excludes the AP from upstream status | Preserve and extend this shared authority for routing and effective state |
| Settings | `main/settings/runtime_settings.h` currently stores Wi-Fi SSID/password/country/BSSID, with no STA/Ethernet IP profiles or AP settings | Add independent profiles, defaults, validation, migration, and round-trip persistence |
| HTTP | `GET/PUT /api/settings`, `GET /api/wifi/scan`, and `/api/version` already exist | Extend compatible contracts and authorization; keep configuration distinct from live status |
| Web | Existing Network navigation still leads to a Wi-Fi credential/scan form | Expand the existing destination with capability-driven STA, Ethernet, AP, and address settings |
| Capabilities | `main/device_capabilities.c` and `components/webui/www/js/capabilities.js` expose/use `wifi`, `ethernet`, and `hosted_c6` | Extend the established manifest and backend checks for relevant network operations |
| Lifecycle | ETH-2RO has special handling for setup AP, late upstream availability, and handoff without reboot | Generalize behavior by capability while preserving ETH-2RO relay continuity |

Specific integration traps to resolve:

- `provisioningStageForSettings()` currently forces Wi-Fi provisioning whenever `wifi.setup_ap_active` is true. An intentionally active management AP must not hide the editor or force provisioning when a usable upstream exists.
- Several setup-AP event/recovery branches in `wifi_mgr.c` and `app_finish_panel86_provisioning()` in `app_main.c` are specific to `CONFIG_APP_PANEL_86_ETH_2RO`. Other variants have a reboot-based recovery path. Review the complete lifecycle before generalizing it.
- `net_watchdog_esp.c` suppresses upstream expectations while the setup AP is active. Distinguish temporary provisioning from deliberate AP+STA management so supervision remains correct.
- `api_settings.c` currently reports `scan_supported=true` unconditionally. Report actual support separately from temporary scan availability.
- `network.ethernet.enabled` currently reflects the compiled Ethernet option. Do not silently change its meaning to the user's runtime preference without compatibility handling.
- `settings_need_restart()` currently compares only the existing Wi-Fi strings for network changes. Cover every new setting or deliberately apply it through the network service.
- `settingsForBackup()` is an explicit allowlist. Extend it and restore handling so new configuration survives backups.
- At the baseline, `APP_SETTINGS_MAX_JSON_LEN` is 4096 bytes and the capability manifest uses a 576-byte formatting buffer. Measure complete serialized/request sizes and memory use; adding fields without capacity handling is incomplete.

Useful source areas include `main/app_main.c`, `main/net/`, `main/settings/runtime_settings.*`, `runtime_secrets.*`, `settings_restart.*`, `main/device_capabilities.*`, `main/api/api_settings.c`, `api_wifi.c`, `api_routes.c`, `http_user_auth.c`, `main/settings/user_auth_policy.c`, `main/util/net_watchdog_esp.c`, and `components/webui/`.

## 4. Hardware capability matrix

Cover every maintained preset, not just the board available on the developer's desk. Reconcile the current presets, manifests, Kconfig, BSPs, effective sdkconfig, and hardware guides before changing code.

| Maintained variant at the baseline | Wi-Fi implementation | Current Ethernet eligibility |
| --- | --- | --- |
| `panels3` | Native ESP32-S3 Wi-Fi | No supported Ethernet profile |
| `panel4` | ESP32-P4 with ESP32-C6 through ESP-Hosted/SDIO | No Ethernet in the ordinary profile |
| `panel86-v1` | P4/C6 ESP-Hosted | Onboard IP101, compiled on |
| `panel86-v3` | P4/C6 ESP-Hosted | Onboard IP101, compiled on |
| `panel10` | P4/C6 ESP-Hosted | Optional external IP101 module; default build has Ethernet off |
| `paneljc` | P4/C6 ESP-Hosted | No supported Ethernet profile |
| `paneljc-v2` | P4/C6 ESP-Hosted | No supported Ethernet profile |
| `tab5` | P4/C6 ESP-Hosted with board-specific power/wiring | No supported Ethernet profile |

Derive Wi-Fi support from both native radio capability and the configured remote Wi-Fi transport. ESP32-P4's lack of native Wi-Fi must not hide the C6-backed interface.

Derive Ethernet support from the board profile, supported PHY/driver, and build configuration. Preserve PHY pin, clock, power, reset, silicon revision, flash, and board identity constraints. ETH-2RO's build guard requires Ethernet support to be compiled in; runtime disablement is a separate concept.

Verify AP and AP+STA support through the effective host configuration, ESP-Wi-Fi-Remote implementation, and supported coprocessor firmware. The shared P4 defaults contain `CONFIG_ESP_WIFI_SOFTAP_SUPPORT=n`, while S3 enables it. This alone does not prove hosted AP support is absent; inspect the actual remote path before changing flags. Preserve Tab5's C6 power/initialization ordering.

Use the backend capability manifest for frontend visibility and backend write validation. Keep these concepts distinct: supported/compiled, user-enabled, initialized, failed, linked/associated, address-ready, and selected upstream. A missing PHY or failed coprocessor must produce a useful runtime error, not masquerade as successful connectivity.

Unsupported interfaces must build cleanly, stay inactive, and expose no actionable settings that the firmware cannot honor. Test unsupported/disabled combinations with existing test mechanisms; do not claim new hardware support merely because a stub compiles.

## 5. Persistent network model and validation

Define one coherent typed model for IPv4 client configuration, reused independently by Wi-Fi STA and Ethernet. Each profile must support:

- A configured enable preference where applicable.
- Address mode: `dhcp` or `static`, defaulting to DHCP for existing installations.
- Static IPv4 address, subnet mask, optional gateway, primary DNS, and secondary DNS.
- Retention of static values while DHCP is selected or the interface is disabled, so switching modes does not destroy the user's configuration.

STA also retains SSID, credential semantics, country, optional BSSID lock, scanning, and reconnect behavior. AP configuration must remain separate from station configuration.

Keep configured values separate from effective addresses, lease-derived DNS, connection state, errors, and route selection. Do not persist runtime status as configuration. Prefer existing field names and request structure where compatible; document any new nested fields and schema/migration strategy before implementing them. Avoid two competing sources of truth for the same setting.

Support migration from existing settings files and backups. Missing new fields must reproduce existing behavior: DHCP on supported upstream interfaces, Ethernet preference when usable, and existing automatic provisioning/recovery defaults. Preserve unrelated settings and secrets on partial updates. Unknown future versions, invalid types, storage corruption, and unsupported target fields need explicit handling.

Perform authoritative backend validation before side effects, with matching frontend guidance:

- Strict IPv4 parsing; valid contiguous subnet masks; usable host addresses for the supported LAN subnet model.
- Reject malformed, unspecified, multicast, loopback, network, or broadcast host assignments where inappropriate.
- Validate a supplied gateway against the interface subnet and reject a gateway equal to the panel's address. Allow an intentionally gateway-free local network.
- Validate DNS addresses independently; DNS servers do not have to be in the local subnet. Allow local-only operation without external DNS, with clear hostname-resolution guidance.
- Detect duplicate static host addresses across enabled interfaces and AP/uplink subnet conflicts. Do not reject all Wi-Fi/Ethernet subnet overlap blindly; both may legitimately connect to one LAN.
- Validate SSID/password lengths, country/channel constraints, AP client limits, and any exposed AP address/DHCP-pool settings.
- Reject invalid changes atomically with stable field-level errors. Validation of unchanged or inactive fields must not unexpectedly block unrelated settings edits or erase retained values.

Extend the existing public-settings/secret-storage transaction. AP passwords must use the existing secret mechanism, not public settings JSON, logs, API status, or public backups. Preserve omitted-secret semantics and require an explicit operation for clearing credentials.

Measure worst-case settings size, request size, capability serialization, heap/internal RAM, and stack impact, especially on S3. Adjust limits deliberately or use a focused storage/module design consistent with the repository. Add boundary and fault-injection coverage; do not solve the problem through unchecked buffer growth.

## 6. DHCP, static addressing, routing, and interface lifecycle

Apply the selected profile during initial startup and every relevant restart, reconnect, recovery, and mode change. Native S3 and C6-hosted Wi-Fi must have equivalent user-visible addressing behavior.

For static configuration, use the project's ESP-NETIF APIs to stop the correct DHCP client, apply the address/mask/gateway, and configure DNS in the correct order. For DHCP, remove stale static effective state and restart the correct client. Handle already-started/already-stopped states appropriately; propagate real errors rather than treating all failures as success.

A static address stored in an interface object is not proof of connectivity. Readiness must require the applicable physical Ethernet link or Wi-Fi association, an operational netif, and a usable effective address. Both static and DHCP paths must drive coherent readiness events, status, route updates, and dependent services. Do not wait indefinitely for a DHCP-only event in static mode.

Preserve Ethernet-first selection when Ethernet is usable, with Wi-Fi fallback when it is not. Ethernet initialization, cable presence, or a retained old lease must not displace a working station. Reconcile the default route on link loss, IP loss, new addressing, deliberate disablement, and successful failback—not only on one GOT_IP event.

Handle DNS ownership explicitly. Verify the pinned ESP-IDF/lwIP configuration, including whether DNS is global or tracked per default netif. Prevent a background DHCP update on a nonselected interface from leaving the resolver inconsistent with the selected route. Switching back to DHCP must not retain stale static DNS. Use the framework's supported mechanism, with behavioral tests, instead of assuming a DNS API's netif argument guarantees isolation.

Support Ethernet-only operation without requiring saved Wi-Fi credentials. Wi-Fi transport failure must not prevent an otherwise healthy Ethernet path from starting. When neither upstream is ready, use the board's supported recovery path and accurate guidance.

Keep event callbacks short and bound waits/retries. Preserve Wi-Fi RPC serialization, scan coordination, recovery cooldowns, event-handler ownership, and cleanup. Handle repeated enable/disable, partial initialization, and recovery without duplicate handlers, leaked tasks/timers, deadlocks, or stale callbacks. Network changes must not block LVGL or perform slow transport work under the display lock.

## 7. Access point and provisioning behavior

Provide a coherent AP lifecycle on every Wi-Fi-capable variant:

- Automatic secure setup/recovery AP when provisioning or recovery requires it, preserving existing defaults.
- Explicit management AP controls through the backend and web UI, with a clearly defined policy for automatic versus intentionally enabled operation.
- AP+STA coexistence where the driver/transport supports it, and coexistence with Ethernet on applicable boards. Report limitations accurately.
- AP status including enabled policy, active state, SSID, actual address, channel, and client count where supported; keep credentials protected.

Reuse secure generated passphrases by default. If user-selected AP credentials are exposed, validate them and store them through the secret layer. Keep necessary setup credential presentation on the existing authorized/local provisioning surface. Do not add plaintext credential exposure to general status responses.

Use a local AP address and DHCP server for connecting clients. Preserve the existing default subnet unless conflict handling requires a different documented choice. Ensure actual AP address information reaches both the web UI and local setup display. If AP subnet/pool editing is offered, validate and apply it fully, including DHCP-server stop/reconfigure/start sequencing.

Define AP+STA channel behavior according to the real driver. The UI must show the actual channel and explain when the upstream station controls it. Preserve scan/probe behavior that protects active provisioning clients.

Separate AP active state from `provisioning_required`, upstream readiness, and deliberately AP-only operation. An active management AP must not force the editor back into Wi-Fi setup or cause the watchdog to suppress valid station supervision.

Generalize late-network handoff across supported variants: a lease or static connection appearing after boot must start the required services and update the UI. Preserve ETH-2RO's handoff without reboot or relay interruption. AP retirement must respect the selected policy and ongoing management access.

Show Ethernet-specific recovery instructions on configurations without usable Wi-Fi. Never display a fictitious setup SSID or AP address when AP startup failed or is unsupported.

## 8. Safe save, apply, reconnect, and recovery

A network edit can invalidate the address serving the browser. Implement a bounded, device-owned apply/recovery flow appropriate to the existing architecture:

1. Validate the complete candidate and capability constraints before modifying active state.
2. Preserve a recoverable last-known-good configuration, including its matching secret generation.
3. Return an accurate API response before disrupting the HTTP connection. Indicate whether changes are pending, applying, require a reboot, or are confirmed, and provide reconnect information when known.
4. Apply through serialized network service operations. Prefer targeted reconfiguration; justify any required reboot and preserve ETH-2RO relay behavior.
5. For changes that can remove management access, use a bounded confirmation/rollback mechanism or an equally effective device-side recovery design. Document the success criteria and timeout. A browser timer alone is insufficient.
6. Recover if the browser closes, confirmation never arrives, the driver fails, storage fails, or power is lost while a candidate is pending. Avoid endless reboot/retry loops and unbounded retries of an unusable static profile.

Do not automatically confirm a static configuration merely because an address was written, or require Internet/HA reachability to accept a valid local-only network. Define confirmation in terms of successful management access and the intended interface state. Preserve first-setup authorization behavior when no administrator exists.

Disabling STA must not implicitly disable the entire radio if the AP should remain active. Disabling Ethernet must retain its profile. Deliberate AP-only operation must not be treated as a failed Internet connection. Prevent a remote edit from disabling every management/recovery path without an effective recovery method.

Keep the existing `reboot` request behavior compatible. New fields must not be silently saved but left unapplied when `reboot:false` is used; return an explicit pending/restart result or perform the supported live apply.

## 9. Backend API and frontend implementation

Extend the established API rather than creating a parallel network stack. Prefer compatible additions to `/api/settings` and the existing capability/status mechanisms. Add focused status/apply/confirm endpoints only if the chosen lifecycle requires them, documenting authorization and payloads.

Return sufficient information to distinguish:

- Saved configuration from live interface state.
- Unsupported, disabled, initializing, disconnected, awaiting address, static-ready/DHCP-ready, and failed states.
- Physical/link or association readiness from upstream selection and Internet availability.
- Effective IP/mask/gateway/DNS, interface MAC, Wi-Fi SSID/RSSI/channel, Ethernet link information, and AP state as applicable.
- Pending apply/rollback state and a useful error reason.

Update role-based filtering for every new object. Configuration changes require the repository's existing administrator policy; retain its intentional first-setup mode and installer scan policy. Preserve same-origin protections, session handling, request guards, and the central browser fetch mechanism. Hidden controls are not authorization.

Build the web interface in the current classic JavaScript/CSS/HTML stack. Keep ordered source files, CMake bundles, `index.html`, state/bindings, and test loaders consistent. Use the existing capability generation/invalidation behavior.

Enhance the existing Network settings destination with clear sections for:

1. Overview: active upstream and useful per-interface state.
2. Wi-Fi station: enable preference, scan/credentials/BSSID/country, DHCP/static selection, conditional static fields.
3. Ethernet: supported runtime enable preference, link/status, independent DHCP/static selection and static fields.
4. Access point: policy/management controls and actual operational state, with supported configuration options.

Show only supported actionable controls. Explain initialization failures and temporary unavailability separately from unsupported hardware. Missing/unknown capabilities must follow the project's established compatibility policy, not silently enable new unsupported writes.

Retain typed static values while toggling DHCP or interface enablement. Distinguish unsaved, saved/pending, applying, connected, and rollback outcomes. Provide field-level errors, reconnect guidance, and confirmation countdown where used. Status refresh must not overwrite in-progress edits. Show disconnected state without displaying a stale address as current.

Keep the UI responsive, keyboard accessible, consistent with existing themes, and usable on narrow screens. Use native project translations for English, German, Spanish, French, Polish, Simplified Chinese, and Traditional Chinese. Follow `components/webui/i18n/README.md` and generation tools; update validation, status, AP, and reconnect text as well as labels.

Extend backup/export and restore explicitly. Include public network profiles and AP policy; exclude secrets, runtime status, and transient apply records. Preserve credentials when omitted. On cross-board restore, identify and report unsupported network fields without making unusable configuration active. Make reset/default behavior consistent with firmware defaults and the established UI model.

## 10. Dependent services and regression protection

Audit actual consumers of `wifi_mgr_*`, `eth_mgr_*`, `net_mgr_*`, IP events, interface keys, and default routes. Preserve existing service behavior and adapt only where the new lifecycle changes its assumptions.

Verify:

- Home Assistant WebSocket/REST reconnects after interface/address changes and does not trigger unnecessary Wi-Fi recovery while using Ethernet.
- KNXnet/IP binds the selected interface, leaves/rejoins multicast correctly, and renews transport state on address/interface changes without replaying stale commands across generations.
- MQTT reconnects and refreshes discovery/configuration URLs when effective addressing changes.
- SNTP works when networking becomes ready late and after DNS/route changes.
- HTTP/editor access, camera streams, remote display, and Xiaozhi operations recover appropriately when their sockets or routes change.
- OTA eligibility works over Ethernet without a Wi-Fi RSSI requirement, while validation and deferred coprocessor update safeguards remain intact.
- Network watchdog behavior distinguishes expected upstream operation, deliberate disablement, AP-only management, provisioning, and transient reconfiguration.
- Boot/setup/status displays use actual interface capabilities and state, with no regressions in display/touch, local relay outputs, or unrelated board initialization.

The project already contains HA and KNX route-change handling. Preserve it and extend its tests rather than claiming it is absent or replacing it unnecessarily. No mDNS subsystem was found in the reviewed startup/server paths; do not rely on an unimplemented hostname for reconnect instructions.

## 11. Verification and acceptance matrix

Add focused behavioral tests for real failure risks, using existing test infrastructure. Cover event → model → request → validation → persistence → apply → status → reload, not just the existence of a field or event handler.

### Configuration, API, and web tests

- Legacy settings migration; default DHCP behavior; independent STA/Ethernet profiles.
- Partial updates, retained static values, disable/re-enable, reset, backup/restore, and cross-board filtering.
- Valid and invalid IP/mask/gateway/DNS combinations, incorrect types, length/size boundaries, and AP subnet conflicts.
- Unsupported/unknown capabilities; role enforcement; first setup; same-origin guards; no secret disclosure.
- Atomic storage, generation consistency, interrupted writes, pending apply, rollback, and restart classification.
- AP active versus provisioning-required behavior, including Ethernet connected with AP active.
- Field-level errors, reconnect/confirmation behavior, translations, narrow layout, and preservation of unsaved edits.

### Runtime/network tests

| Scenario | Required outcome |
| --- | --- |
| Wi-Fi STA DHCP and static | Correct addressing, DNS, readiness, service startup, and persistence |
| Ethernet DHCP and static | Same guarantees on supported PHY configurations |
| DHCP → static → DHCP | No stale address, resolver, lease, or readiness state |
| Cable down/up or STA disconnect/reconnect | Correct loss/recovery, fallback/failback, and service rebinding |
| Ethernet link up without address | Working Wi-Fi remains selected |
| Static address with no link/association | Interface remains unavailable |
| Ethernet-only with no Wi-Fi credentials or failed C6 | Ethernet still operates; guidance remains accurate |
| AP-only / AP+STA / AP+Ethernet | Correct management access, DHCP-server behavior, channel/status, and upstream distinction |
| No DHCP server, bad credentials, unusable static candidate | Bounded recovery and retained management access |
| Late readiness after startup | Required services/UI start without a stale setup state |
| Both upstreams active | Deterministic route and resolver policy; no accidental AP upstream selection |
| Browser loss or power interruption during apply | Defined recovery/rollback; no permanent lockout |
| Repeated lifecycle transitions | No duplicate handlers, resource growth, deadlock, or restart loop |

Extend relevant existing tests, including `tests/knx/test_net_mgr.c`, `tests/knx/test_mcp_network.c`, `tests/host/test_boot_network_status.c`, `test_runtime_storage.c`, `test_device_capabilities.c`, user/auth tests, `tests/tools/test_panel86.py`, and the web capability/settings/backup/localization suites. Add new focused tests where these do not cover the production behavior.

Use current repository commands. Baseline entry points include:

```bash
uv run --locked --only-group checks scripts/check.sh --changed
node --test tests/webui/*.test.mjs
python3 tools/check_web.py
```

Build every maintained variant serially through the wrapper. On Windows use the native wrapper where appropriate:

```powershell
idf.py --version
./scripts/build.ps1 <variant> reconfigure build
```

On a supported Bash environment:

```bash
scripts/build.sh <variant> reconfigure build
```

The build matrix must include all eight variants and both Panel10 Ethernet configurations. At the reviewed baseline, `scripts/check.sh --build` covers seven P4 variants, so it is not a substitute for explicitly building `panels3`.

For the extra Panel10 Ethernet build, the existing overlay is `config/sdkconfig.defaults.panel10.ethernet`, accepted through `EXTRA_DEFAULTS`. Use an isolated configuration or the documented wrapper workflow and inspect the effective generated sdkconfig: existing sdkconfig values can override defaults. Restore the temporary override before unrelated builds. Preserve clean separation of build outputs and configuration identity.

Record firmware/image size and relevant resource changes against the same configuration baseline. Run formatting/source-size, API documentation, web-bundle, and documentation checks required by the modified areas and current `AGENTS.md`. Avoid broad unrelated refactoring to satisfy a gate.

For physical acceptance, provide a concise matrix for native S3, hosted P4, ETH-2RO, and Panel10 with the external PHY where available. Exercise DHCP/static, AP client assignment, cable/Wi-Fi recovery, DNS/route handoff, and management recovery. Distinguish automated host tests, firmware compilation, simulation, and actual device evidence. Do not extrapolate one board's physical result to every variant.

## 12. Deliverables and definition of done

Deliver the implemented changes, focused tests, and updated user/developer documentation. Include a completion report with:

- Starting and final source identifiers when available, plus the actual variant/capability matrix.
- Current-design findings and the decisions made for settings, API compatibility, AP policy, DNS, and safe apply/recovery.
- Files changed and the resulting backend/frontend behavior.
- Migration/default behavior and documented JSON request/response examples without secrets.
- Exact checks/builds performed, outcomes, meaningful failures, and measured size/resource impact.
- Hardware evidence separated from unexecuted physical checks, with reproducible instructions for the latter.
- Any remaining blockers or deliberately deferred requirements, with their user-visible effect.

The task is complete when supported variants provide AP and STA functionality according to their real capabilities; supported Ethernet configurations work; both upstream interfaces offer working independent DHCP/static configuration; frontend actions reach validated, persisted, applied backend behavior; network recovery protects management access; existing integrations remain functional; and evidence covers the implemented behavior. Unsupported hardware must remain correctly unavailable rather than being advertised as working.

## 13. Review references

These links document the reviewed starting point. Reopen the corresponding current files during implementation.

- [Reviewed commit](https://github.com/betamoojw/BETTA-HA-PANEL/commit/8e3a621494d480c6524c11bd54792fbd0337643a)
- [Repository agent guide](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/AGENTS.md)
- [Build presets](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/CMakePresets.json)
- [Hardware capability contract and board table](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/docs/development/hardware-capabilities.md)
- [Ethernet build eligibility](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/Kconfig.projbuild)
- [Wi-Fi lifecycle](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/net/wifi_mgr.c)
- [Ethernet lifecycle](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/net/eth_mgr.c)
- [Shared network manager](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/net/net_mgr.c)
- [Startup and provisioning handoff](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/app_main.c)
- [Runtime settings model](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/settings/runtime_settings.h)
- [Settings persistence](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/settings/runtime_settings.c)
- [Settings API](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/api/api_settings.c)
- [Capability implementation](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/main/device_capabilities.c)
- [Web settings and provisioning](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/components/webui/www/js/settings.js)
- [Existing network tests](https://github.com/betamoojw/BETTA-HA-PANEL/blob/8e3a621494d480c6524c11bd54792fbd0337643a/tests/knx/test_net_mgr.c)
- [Espressif ESP-NETIF IPv4/DHCP/DNS API reference](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32p4/api-reference/network/esp_netif_programming.html)
