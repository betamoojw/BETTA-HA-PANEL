<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# BETTA HA Panel production readiness assessment and top five roadmap

**Decision date** — 2026-12-21 · **Baseline** — `dev` at `4248cd738a65256f66a746bbb578cb0289596634` · **Firmware** — `v0.9.2` in [CMakeLists.txt](CMakeLists.txt#L7)

## 1. Executive Summary

**Suitable for a supervised pilot on selected hardware in a trusted home network. Hold general commercial release.** An experienced owner can already build a useful local dashboard, change it from a browser, and diagnose failures. A customer buying an installed panel needs to know who can control it, which updates to trust, and whether their configuration will survive a failed change.

The strongest assets are the embedded web editor and native renderer, independent HA and KNX data sources, device-aware settings, and unusually specific board trial records. The most consequential gaps occur at transitions between working subsystems. The install guide and updater disagree on the release source. A new panel can be administered without an account. An automatic update can be credited to the wrong build. A second editor can silently undo the first editor's work.

**First decision** — identify the authorized distributor, initial supported hardware revisions and one update channel. Keep development builds available under applicable terms. Require explicit release evidence for every supported combination. In parallel, preserve the reproducible failure cases in recommendations 3–5 as regression tests before changing code.

### Evidence and limits

- **Scope** — inventoried all 2,303 tracked paths, including 797 under `main/`, 511 under `tests/` including fixtures, and 171 Markdown files under `docs/`. Traced boot, runtime, control, persistence, update and recovery paths through code, tests, documentation and release automation. The review followed high-risk paths across subsystems. Coverage varied by file.
- **Fresh checks** — Node 24.15.0, `node --test --test-reporter=tap 'tests/webui/*.test.mjs'` across 60 files, 827 tests, 825 passed, zero failed. Two cases require the native KNX service and skipped locally (registry import and command-only/feedback slider). The [native runner](tools/test_knx_host.py) is a separate check. No native pass is inferred.
- **Fresh probes** — temporary host programs exercised the real OTA result function and an isolated subset of HA functions. Two editor experiments used the existing Node harness with simulated HTTP. Inputs, controls and limits are given under recommendations 3–5. No production code, device or service was changed.
- **Historical observations** — device records below refer to their own image hashes. The two local S3 records were also checked against archived image metadata. No new firmware build, full CI, device, radio, fault-injection on hardware or external service test was run for this assessment.
- **Unknowns** — commercial agreements outside the tree, hosted branch protections, current live release contents, fleet reliability, compliance, product costs and customer demand were not independently established. Scores are engineering judgments. Proposed thresholds below are future acceptance targets.

## 2. Production Readiness Assessment

### Product and system boundaries

The primary user configures a household touch panel without recompiling firmware. The editor runs in the browser and is served by the panel. An installer maintaining several panels or handing one to another owner is the intended commercial scenario for this assessment. The unit of deployment is a single panel. Requiring a fleet service would add a dependency to an already functional local product.

| Path | Existing behavior and limits |
|---|---|
| Boot and recovery | [app_main](main/app_main.c#L351) initializes storage, display and networking, starts time sync with an 8 s wait when online, starts HTTP and selects setup or dashboard. KNX, voice, OTA validation and watchdogs follow. A responsive editor and a synchronized clock are distinct readiness signals. |
| Editor → device | [Ordered fragments and scripts](docs/editor-source.md) become embedded assets. [Capabilities](main/device_capabilities.c#L133) and runtime limits guide the editor. [Layout API](main/api/api_layout.c#L132) validates input, persists it and notifies consumers. [Layout store](main/layout/layout_store.c#L29) uses atomic file replacement. |
| Settings and state | [Runtime settings](main/settings/runtime_settings.c#L919) coordinate a LittleFS document with generation-matched [NVS secrets](main/settings/runtime_secrets.c#L92). [Limits](main/app_config.h#L127) include 32,768 layout bytes, 32 widgets/page, 5/8/12 pages by width and at most 160/224/224 widgets respectively. Byte limits can bind first. [Rotation](docs/pages.md#navigation-and-limits) needs separate compatibility tests. |
| Live display | [Application events](main/app_events.c) use 96 preallocated slots. [UI runtime](main/ui/ui_runtime.c#L1135) reconciles model changes and drives LVGL under UI ownership. Rendering, camera buffers and HTTP share finite internal RAM and PSRAM. Preserve the display lock rules, DMA constraints and 14 KiB HTTP stack. |
| Integrations | [HA](main/ha/ha_client.c) combines WebSocket state and service calls with supporting HTTP fetchers. [KNX Routing](main/knx/knx_service.cc#L285) separates live feedback from commands, tracks connection epochs and offers opt-in initial reads. [KNX scope](docs/knx.md) excludes tunnelling and KNX Secure. [HTTP/MQTT notifications](docs/notifications.md) are transient. [Voice](docs/xiaozhi-ai.md) is optional, cloud-paired and limited to Panel10 and the two Panel86 targets. |
| Build → support | [Build wrappers](docs/development/build.md) use ESP-IDF 6.1.1, variant manifests and locks. Generated component inputs are shared, so local builds must be serialized. [Checks](.github/workflows/check.yml) separate Web, Host and four SDL configurations. [Release builds](.github/workflows/build.yml#L37) enumerate nine targets. A normal dev push does not exercise all firmware builds. |

### Evidence by hardware and workload

The [board matrix](docs/choose-display.md#hardware-validation) distinguishes device checks from software checks. Use silicon revision, driver variant, enabled options and image digest as the evidence key. A successful build for a sibling board does not extend the claim.

| Profile | Strongest relevant evidence | Remaining boundary |
|---|---|---|
| `panels3` and `panels3-ws4` | Different 480 × 480 S3 targets. [Guition](docs/hardware/panels3.md) has a matching OTA upload trial. [Waveshare](docs/development/panels3-ws4-com29-validation.md) has V2/V3 detection and RGB startup trials. | Separate USB, driver and memory profiles. Neither recent USB write proves rollback. |
| `panel86-v1` and `panel86-v3` | [v1.3 network and I/O](docs/development/panel86-io-network-acceptance.md) and [voice](docs/development/panel86-voice-validation.md) have device evidence. | Relay commands and local RS485 submission do not verify contact continuity or a remote peer. v3.x remains software-only in the matrix. |
| `panel10` | [LCD-X trials](docs/hardware/panel10.md) cover display, touch, HA, camera and audio in bounded scenarios. | Optional Ethernet and simultaneous peak workloads require their own evidence. |
| `panel4` and `tab5` | [LCD-4B](docs/hardware/panel4.md) dashboard and touch, [Tab5](docs/hardware/tab5.md) ST7121 display, light sensing and chime. | LCD-4B audible chime and broader Tab5 presence calibration remain open. |
| `paneljc` and `paneljc-v2` | [Original JC](docs/hardware/paneljc.md) has dashboard and touch evidence. | V2 has software checks only and separate driver provenance. |

- **Same-source S3 evidence** — local COM28 and COM29 records dated 2026-12-20, `4248cd73`. Guition `7249ce98` was 4,656,864 B with 2,158,880 B slot headroom. WS4 `a73786d2` was 4,648,560 B with 2,167,184 B headroom. Both recorded matching reads outside the slot and `valid` at runtime. The 110 s and 121 s observations used serial and web access. No fresh optical or touch confirmation. COM28 included a 7,771 B free-internal sample and two HA energy preference failures. COM29 had no equivalent active HA workload.
- **Performance and recovery** — [COM24 two-window KNX trial](docs/development/panel10-knx-preview-validation.md#results) measured paired P95 455.18 ms and maximum 2,929.71 ms. Both windows were under 500 ms for 96/100 simulated responses, with none missed. This measures browser delivery. [Panel10 voice](docs/development/panel10-size-com24-validation.md#physical-and-software-observations) on `b00867fb` had 11 successful codec opens and no previous I²S close errors over 885.333 s. Largest internal blocks at +180 s were 45,056 / 52,224 / 52,224 B versus 96,256 B cold. Three calls cannot establish a leak.
- **Network timing** — [COM27 `69deb6e0`](docs/development/panel86-io-network-acceptance.md#com27-repeated-starts-on-69deb6e0) met the 8 s clock budget on first start and one of three subsequent resets. Two alternate-address attempts timed out, then recovered about 28–43 s from the wait marker. All four first settings reads returned 200. No packet evidence establishes a DNS race.

### Scorecard

1–3 means a material gap for unattended deployment, 4–6 means usable with supervision, 7–8 means strong evidence within a defined scope, 9–10 requires repeatable field qualification. P0 blocks the proposed commercial release, P1 affects reliable scale or a supported workload, P2 is incremental. A high score elsewhere cannot offset a blocker.

| Assessment Area | Score (1–10) | Current Maturity | Key Gaps | Priority |
|---|---:|---|---|---|
| Architecture and scalability | 7 | Bounded event, model and UI paths with per-device capabilities. | HA admission and expiry span multiple owners. Fixed layout and queue limits constrain growth. | P1 |
| Code quality and maintainability | 6 | [Size checks](tools/check_source_sizes.py) and [conventions](AGENTS.md) give useful guardrails. | 7,435-line HA client and incomplete C++ size coverage complicate lifecycle changes. | P1 |
| Feature completeness and product functionality | 8 | Local editing, HA, MQTT, KNX and optional voice already interoperate. | Protocol and board-specific limits constrain what an installer can promise. | P2 |
| Reliability, stability, and fault recovery | 5 | Network rollback, watchdogs and observed time recovery. | A missed HA result can block later reads. OTA validation has unchecked failures. | P0 |
| Performance and resource efficiency | 6 | Fast typical KNX preview and measured S3 flash margin. | Long tail and low internal RAM remain workload-dependent. No defined operating envelope. | P1 |
| Security, privacy, and access control | 3 | Roles, protected routes and session checks exist. | [Open initial access, HTTP and unencrypted secrets](docs/SECURITY.md) restrict safe deployments. | P0 |
| UI/UX consistency and end-user friendliness | 7 | [Seven languages and themes](docs/appearance.md#language), adaptive controls, live preview. | A failed initial load can look like a legitimately empty editor. No conflict resolution. | P1 |
| Hardware compatibility and platform portability | 7 | Nine distinct build profiles and board-specific drivers. | Two profiles have software evidence only. Optional peripherals need separate sign-off. | P1 |
| Configuration, persistence, and data integrity | 4 | Atomic layout writes, generation-aware secrets, backup filtering. | Stale writes, partial restores and automatic storage reinitialization can defeat recovery. | P0 |
| Testing, validation, and regression prevention | 8 | [Explicit result checks](tools/ci_regressions.py#L104), host, editor and SDL suites. | The probes below expose missing assertions across components. Four SDL groups cannot qualify peripherals. | P1 |
| Build, deployment, firmware updates, and rollback | 5 | Pinned builds, image-pair checks, rollback support and health checks. | Mismatched feeds, unsigned delivery and ambiguous same-version outcomes. | P0 |
| Logging, diagnostics, and observability | 6 | [Crash archives](docs/coredump.md), task metrics and dated trials. | Some failures lack cause codes. Raw dumps may contain secrets. | P1 |
| Documentation and developer experience | 7 | Detailed hardware evidence, [testing guide](docs/development/testing.md) and reproducible wrappers. | Install, persistence and release instructions diverge from implementation. | P1 |
| Commercial competitiveness and product differentiation | 4 | Local control, visual configuration and optional voice are credible differentiators. | Distribution clearance and predictable owner handover remain open. Market position and willingness to pay are unassessed. | P0 |

### Drift and maintenance findings

- [Development overview](docs/development.md#architecture) describes a P4 project with settings in NVS and limited Panel10 coverage. The build matrix, settings path and newer device records above supersede those descriptions. [Components](docs/development/components.md#module-ownership) and the [editor source inventory](docs/editor-source.md) also disagree about embedded assets. The three-file description omits the Alerts image and optional Panel86 script. Derive current claims from the build and capability matrix while preserving dated records.
- [Release guidance](docs/development/release.md#automatic-install) describes a Wi-Fi requirement. [Eligibility](main/util/auto_update.c#L64) accepts Ethernet. The documented requirement for a valid image is stronger than the outcome logic tested below.
- Both `python tools/check_source_sizes.py` and its `--docs` run exited 0. The former counted 54 files over 800 lines in scope. The latter checked 129 pages and reported 15 warnings. These are size checks only. The suffix filter misses C++ files including the 901-line KNX service. Extend coverage when touching that boundary. Treat the [GSL3680 TODO](main/drivers/gsl3680/esp_lcd_gsl3680.c#L481) as a vendor verification question, with no demonstrated driver defect.

## 3. Top 5 Recommendations

Rank weighs harm, recoverability, reach across boards, dependencies and return on effort. Risk describes the change itself. Effort is relative engineering scope, excluding license negotiations, procurement and elapsed field trials.

| Rank | Recommendation | Priority | User Value | Production Impact | Effort | Risk |
|---|---|---|---|---|---|---|
| 1 | Establish one authorized release channel and supported board list | P0 | Choose the right image and get support | Resolves distribution and release identity across nine profiles | Medium | Medium |
| 2 | Require owner-controlled setup and protected administration | P0 | Keep household access and credentials private | Sets the trust boundary for installation and service | Extra Large | High |
| 3 | Verify the installed image and prove recovery | P0 | Know whether an update really succeeded | Prevents misleading success and limits failed rollout exposure | Large | High |
| 4 | Prevent stale saves and recover interrupted restores | P0 | Keep dashboards, bindings and history intact | Removes repeatable loss paths during routine use and migration | Large | Medium |
| 5 | Recover stalled HA reads and expose actionable health | P1 | Restore live readings without a reboot | Bounds degraded operation and reduces diagnosis time | Medium | Medium |

### 3.1 Establish one authorized release channel and supported board list

**Priority** — P0 · **Category** — Other (release engineering and distribution)

- **Current State** — [Build automation](.github/workflows/build.yml#L123) creates releases in the executing repository. [Asset checks](tools/check_release_assets.py) verify nine factory/OTA pairs, three wake models, a licensed font ZIP and checksums. The [device license](docs/license-management.md) is informational, with a 60-minute trial and an LCD warning after 30 minutes.
- **Identified Gap** — the repository license alone does not authorize commercial distribution. Installation and automatic discovery also point to different publishers. The release job directly depends on checksums without a visible same-commit dependency on all functional checks and strict docs.
- **Supporting Evidence** — [LICENSE](LICENSE) Sections 1–5 and 11–12 specify non-commercial use, separate written permission, change notices and third-party terms. [JC driver provenance](main/drivers/display_init_paneljc.c#L6) identifies a V1 reference with no declared license and V2 material under [PolyForm Noncommercial](https://polyformproject.org/licenses/noncommercial/1.0.0). Review the actual inputs to each package. Device activation is independent of distribution rights.
- [Getting started](docs/getting-started.md#download-the-files) links both `andre68723` and `betamoojw`. [Release notes generator](scripts/release_body.sh#L18) uses the current repository with a `betamoojw` fallback. [APP_OTA_RELEASE_REPO](main/app_config.h#L354) selects `andre68723/BETTA-HA-PANEL` for [discovery](main/net/update_check.c#L204). No misdelivered binary was observed.
- **Why It Matters** — customers following the manual and those using automatic updates can follow different support histories even if every file passes its checksum.
- **Proposed Solution** — choose a distributor-approved publisher per channel. Generate the release inventory from the existing checker and build matrix. Attach the source SHA, board and chip range, capabilities, required auxiliary assets, hashes, migration notes, support window, rights clearance and dated hardware evidence. Keep private agreements outside the repository.
- **Implementation Plan** — (1) Inventory shipped drivers, dependencies, fonts, voice assets and branding. Obtain written clearance or exclude the affected deliverable. (2) Align install links, release notes, hosted documentation and discovery with the selected channel. Preserve historical attribution. (3) Require same-SHA regression, strict docs, build and qualification results before promotion. Keep experimental builds distinct from supported downloads.
- **Affected Components** — [release workflow](.github/workflows/build.yml), [checks](.github/workflows/check.yml), [docs deployment](.github/workflows/docs.yml), release scripts, update checker, build metadata and installation guides.
- **Dependencies** — product owner and rights-holder decisions precede commercial shipment. The inventory defines the identity used by #3. No device migration should occur merely because a fork changes its repository name.
- **Expected Benefits** — one answer to “which file and who supports it?” for every offered revision, with fewer manual checks and no extra always-on panel service.
- **Risks and Trade-offs** — a feed switch can strand old clients. Publish a tested transition path. [Discovery](main/net/update_check.c#L46) caps responses at 128 KiB and requests five releases for previews. Its four-asset estimate predates the current 23-file bundle. Actual overflow is unverified.
- **Estimated Effort** — Medium. Existing packaging and verification cover most file checks. Cross-workflow evidence and old-client behavior need new tests.
- **Acceptance Criteria** — each supported profile resolves exactly one matching OTA asset for each eligible version. All nine build IDs have explicit support status. Zero ambiguous links, unapproved packages or missing same-SHA results can pass promotion. Record recovery and support ownership.
- **Validation Strategy** — run read-only `dry_run` against stable and RC fixtures from two publishers. Test mixed S3 and P4 profiles, duplicate or missing assets, different source SHAs, unsupported silicon and a full five-release response below and above the byte cap. Fail visibly on excessive size. Test the old updater against the migration instructions.

### 3.2 Require owner-controlled setup and protected administration

**Priority** — P0 · **Category** — Enhancement

- **Current State** — the [HTTP guard](main/api/http_user_auth.c#L250) enforces role, session and origin checks. Unreadable account storage closes protected routes with HTTP 503. [Role policy](main/settings/user_auth_policy.c) controls authenticated access. The current trusted-LAN mode explicitly grants admin privileges when accounts are unset.
- **Identified Gap** — a fresh installation exposes configuration and firmware management before ownership is established. Editor traffic is plain HTTP. Stored HA, Wi-Fi and MQTT credentials and raw crash contents require protection. A configured web account does not independently approve privileged cloud tools.
- **Supporting Evidence** — [Security](docs/SECURITY.md#running-a-panel-safely), [implementation](docs/security-implementation.md#exposure), [voice tool scope](docs/xiaozhi-ai.md#device-tools) and [restart/update dispatch](main/xiaozhi/xiaozhi_mcp_tools.c#L222). User-only MCP discovery can enable restart and HTTPS update in the paired session. Existing HA layout scope and KNX object permissions should remain.
- **Why It Matters** — the panel is both a controller and a store of household access. Moving it to a shared LAN, changing installers or enabling cloud features changes who can affect that household.
- **Proposed Solution** — add a production setup state that allows only bounded provisioning until a local owner claims the panel. Use a short-lived proof displayed on the device and a protected enrollment channel. Require an owner policy or local confirmation for privileged remote actions. Keep normal dashboard use local.
- **Implementation Plan** — (1) Specify fresh, claimed, legacy, account-store-error and transfer states. Reuse sessions and roles. (2) Test device TLS and certificate provisioning on the lowest-memory board. If a managed gateway is needed, restrict its backend network and remove any direct unprotected admin route. (3) Protect secrets and sensitive storage, redact support exports and give owners a verified transfer/recovery path.
- **Affected Components** — setup AP, HTTP server and role policy, account and secret storage, editor setup, LCD enrollment, Live Display, logs and crash export, MCP, OTA entry points and manufacturing instructions.
- **Dependencies** — #1 defines target profiles and credential provisioning responsibility. Share release identity checks with #3. Keep an explicit migration path for owner-operated legacy installations before enforcing a new default.
- **Expected Benefits** — every production panel has a named administrator before normal control, and service personnel can collect diagnostics without receiving household credentials.
- **Risks and Trade-offs** — certificate setup, clock availability, offline recovery and S3 contiguous RAM are real constraints. Test reset and key replacement on dedicated units before any irreversible provisioning. A headless upgrade must not silently lock out an existing owner.
- **Estimated Effort** — Extra Large. Enrollment, transport, storage and owner transfer span firmware, UI and factory operations.
- **Acceptance Criteria** — before claim, zero privileged writes, streams, dumps or updates. Exactly one winner for simultaneous claims. Expired proof is rejected. Protected operations follow the role matrix across reboots. No seeded secrets appear in ordinary backups or support bundles. Recovery works with the WAN down.
- **Validation Strategy** — exercise [account and route behavior](docs/users.md) for fresh and upgraded devices, unavailable storage, revoked sessions, claimed and unclaimed states, and voice permission changes. Check encrypted admin traffic, seven languages and the smallest screen. Measure handshakes, HTTP task stack and free/largest internal blocks under normal dual-window use on S3 and P4.

### 3.3 Verify the installed image and prove recovery

**Priority** — P0 · **Category** — Enhancement

- **Current State** — automatic OTA is opt-in. [Eligibility](main/util/auto_update.c#L14) checks digest availability, rollback support, network, time, activity and RAM. [OTA streaming](main/api/api_ota.c#L439) checks known digests and image capabilities. [Boot health](main/util/ota_health.h#L13) uses 60 s uptime, HTTP and connectivity. Preserve these checks.
- **Identified Gap** — an attempt records a version tag but cannot distinguish two builds carrying that tag. A metadata read error is folded into `undefined`. Validation task creation and the result of marking the image valid are not reliably carried into the final outcome. The [security guide](docs/SECURITY.md#what-to-know) explicitly describes unsigned firmware.
- **Supporting Evidence** — [release comparison](main/net/update_check_parse.c#L308) can use upload time to break a tie. [resolve_attempt](main/net/auto_update_task.c#L211) defers a matching version on `pending_verify`. [The resolver](main/util/auto_update_state.c#L39) tests version equality before the previous-run failure flag. The normal publication workflow skips an existing release, so the tie case is conditional.
- **Host reproduction** — compile `auto_update_state.c` with a fresh state per case. Begin `v0.9.2` at epoch 1000, day 1, resolve at 1030. Running `v0.9.1` gave `failed` or `rolled_back` as the previous-failure flag changed from false to true. Running `v0.9.2` gave `installed` for both flags, cleared the attempt and raised no notice. This proves ambiguity in the function. No physical rollback was induced.
- [Validator](main/util/ota_validate.c#L87) does not check `xTaskCreate`, attempts the mark once and invokes deferred C6 handling even after a mark error. [Wi-Fi manager](main/net/wifi_mgr.c#L1083) separately checks for a pending image. No unsafe C6 flash was observed. [Older WS4 trials](docs/development/panels3-ws4-com29-validation.md#setup-and-memory) logged 15 OTA metadata mapping failures, illustrating why read errors matter.
- **Why It Matters** — a household may be told a fix is running while the previous binary is still active. Automatic retry suppression and service diagnosis need trustworthy outcomes.
- **Proposed Solution** — persist a versioned attempt with target digest, expected slot, profile and previous identity. Resolve success only with a matching running image and confirmed valid state. Distinguish proven rollback, failed transfer and unknown evidence. Require independent publisher authentication on all production update paths.
- **Implementation Plan** — (1) Add state migration and explicit metadata-error handling. Preserve pending evidence on bounded retries. (2) Check worker creation, mark result and read-back before recording success or releasing dependent C6 work. Keep bootloader recovery viable. (3) Verify signed release identity for upload, URL, auto and voice paths. Rehearse key rotation, recovery and staged promotion.
- **Affected Components** — release assets, NVS attempt state, UI and status API, boot health task, streaming OTA, C6 sequencing and service tooling.
- **Dependencies** — #1 supplies publisher and image identity. #2 supplies authorization. Check [ESP-IDF OTA semantics](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/api-reference/system/ota.html), [S3 signing options](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32s3/security/secure-boot-v2.html) and [P4 security support](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32p4/security/security.html) separately before selecting a provisioning model.
- **Expected Benefits** — support can identify the exact running build, stop a bad rollout and distinguish recoverable read failures from rollback.
- **Risks and Trade-offs** — budget signature bytes and validation RAM per profile. Avoid treating an older tag-only record or a factory image with undefined state as a verified automatic install. Preserve compatibility with existing bootloaders.
- **Estimated Effort** — Large. The resolver change is localized. All ingress paths, key custody and physical recovery drills account for most work.
- **Acceptance Criteria** — zero false successes in the version × digest × slot × state matrix. Wrong-board, unauthorized and damaged images never activate. A valid update is confirmed once. Failed validation leaves a recoverable previous image and no premature C6 operation.
- **Validation Strategy** — repeat the host matrix with injected task, storage, metadata and mark failures. On dedicated S3 and P4 units exercise real inactive-slot OTA, reset before validation, roll back to the previous digest, then perform a successful upgrade. Record data preservation, slot status and user notice for every promoted revision.

### 3.4 Prevent stale saves and recover interrupted restores

**Priority** — P0 · **Category** — Enhancement

- **Current State** — server validation and atomic file replacement protect a single layout write. The browser handles stale loads, undo and capability changes. [Backup rules](docs/editor.md#backups-and-restore) exclude passwords, HA tokens, accounts and local graph samples. [COM24](docs/development/panel10-knx-backup-restore-validation.md#restore-attempts-and-object-512) already rejected 513 KNX objects before any write.
- **Identified Gap** — a complete, valid layout can still overwrite newer data. The restore path lacks a shared preflight and commit boundary. A failed mount also has consequences beyond a single file.
- **Supporting Evidence** — [first-load fallback](components/webui/www/js/layout-model.js#L1137), [saveLayout](components/webui/www/js/layout-io.js#L7), [alert save](components/webui/www/js/settings-alerts.js#L139) and [layout handler](main/api/api_layout.c#L132) lack a common write precondition. [Backup restore](components/webui/www/js/settings-backup.js#L164) issues sequential PUTs. [History pruning](main/ui/graph_history_store.c#L105) makes removed bindings consequential.
- **Editor reproduction** — two instances of the [layout harness](tests/webui/layout_editing.test.mjs) read three pages. A renamed page 1 to A. B renamed page 2 to B and saved its older snapshot. The stored page 1 reverted to `First`. After a failed initial GET, an explicit Save once connectivity returned sent zero pages to the same mock. [Layout validation](main/layout/layout_validate.c#L1624) allows intentionally empty layouts. No automatic write or actual panel loss was observed.
- **Restore reproduction** — used [KNX backup fixtures](tests/webui/knx_backup.test.mjs) with simulated successful writes until HTTP 400. Rejecting layout left three accepted writes (registry, KNX switch, cameras). Rejecting settings left four including layout. Changing only the export version from 1 to 999 still allowed all five requests and a success message against the permissive mock. The number varies with optional assets.
- **Storage boundary** — [init_nvs and init_littlefs](main/app_main.c#L161) erase NVS on two initialization errors and allow format on mount failure. These paths warrant populated-device tests. No actual flash loss was established.
- **Why It Matters** — an owner correcting one page can undo an installer's work on another. A failed restore can leave a changed network service or remove graph bindings that an exported backup cannot reconstruct.
- **Proposed Solution** — use optimistic concurrency on canonical persisted layouts. Treat unknown content differently from confirmed empty content. Preflight the whole restore on the device, stage bounded changes and persist a small recovery record before publishing them.
- **Implementation Plan** — (1) Return an ETag on GET. Compare If-Match under the write lock on Save, alerts and import. Retain a conflicted draft with reload and export options. (2) Validate schema versions, capabilities, dependencies, free space and all resources before writes. Stage files incrementally. (3) Reuse settings generations and the 180 s network trial. Defer KNX effects and history pruning until commit. Resume or reverse interrupted operations after boot. Distinguish blank provisioning from unreadable populated storage.
- **Affected Components** — editor model, backup and alerts, layout API/store, themes, translations, camera and KNX configuration, NVS/LittleFS startup, network confirmation and graph retention.
- **Dependencies** — #2 supplies owner approval for destructive replacement. Coordinate the stored schema with #3 for software rollback. Version the API so old clients receive a clear upgrade path and cannot silently bypass protection.
- **Expected Benefits** — zero undetected stale saves, zero changes on invalid imports and a known recovery outcome after interruption.
- **Risks and Trade-offs** — extra writes, flash wear and temporary space. Reject insufficient staging space before mutation. Use device-side references for existing secrets. Keep Tab5 projection aliases out of stored revisions. Preserve supported legacy backups that omit KNX.
- **Estimated Effort** — Large. The save precondition is small and can ship first. Multi-resource recovery needs coordination with live services.
- **Acceptance Criteria** — a stale writer gets HTTP 412 and keeps its draft. A failed initial load cannot replace an existing layout. Unknown formats and invalid late sections cause zero writes. Every interruption recovers the complete old or new state, with no unintended KNX traffic or lost unrelated history.
- **Validation Strategy** — rerun both editor probes including reversed response order, rotation and a true empty layout. Inject failures at each write and restart boundary with synthetic graph samples. Verify hashes, credentials, registry generation, history, network cancellation and timeout. Use disposable fixtures for mount failure tests.

### 3.5 Recover stalled HA reads and expose actionable health

**Priority** — P1 · **Category** — Refinement

- **Current State** — [HA send policy](main/ha/ha_client.c#L394) spaces large WebSocket operations by 400 ms and allows light traffic. [Four callback slots](main/ha/ha_client.c#L3059) carry 15 s expiry times. Reply, send failure, explicit cancellation and disconnect have cleanup paths.
- **Identified Gap** — [command submission](main/ha/ha_client.c#L7315) checks the busy flag before registration can evict an expired slot. A missing result with the connection still up can keep later heavy work waiting. Admission and reservation also use separate critical sections. A real concurrent double admission remains unverified.
- **Supporting Evidence** — the registry comment names only to-do. [Energy timeline](main/ha/ha_energy_timeline.c#L102) also uses it. After a 20 s wait that consumer advances its generation to ignore late replies. [Weekly history](main/ha/ha_history_week.c#L314) explicitly cancels. [Cancellation](main/ha/ha_client.c#L7416) matches the user pointer, so independently generated numeric IDs deserve collision tests.
- **Isolated reproduction** — compiled the production gate, slot, epoch-send and cancel functions with stubbed locking, JSON and successful transport. Fixed one connected epoch, no other pressure, start at simulated 1,000 ms and withhold the first reply. At +15,001, +20,000, +45,000 and +60,000 ms, heavy requests returned `ESP_ERR_INVALID_STATE`. Light traffic was eligible and total sends stayed at one. Cancelling the original owner allowed a second send 500 ms later. This isolates ordering, without the rest of the worker or a real server.
- **Separate observation** — COM28 recorded two HA energy preference failures and the earlier COM24 voice trial recorded 15. The [negative-result handler](main/ha/ha_client.c#L4611) schedules a 60 s retry without recording the specific HA reason. These are replies. The missing-reply probe does not establish their cause or implicate RAM.
- **Why It Matters** — the panel can appear connected while history, weather or energy work stops progressing. A generic reconnect instruction gives little help when HA actually rejected the request.
- **Proposed Solution** — let one bounded request owner manage expiry, completion and cancellation in the existing HA worker. Expose the age of the last successful result and a sanitized failure class through [HA diagnostics](main/api/api_ha_diagnostics.c). Keep normal dashboards quiet.
- **Implementation Plan** — (1) Write failing host tests for lost replies and colliding ownership. (2) Reserve under a single lock, key by epoch, message and owner, and expire independently of new requests. Reconcile the 15 s registry and 20 s caller budgets. Detach under lock, notify once outside it. (3) Track timeouts, negative results, busy age, queue drops and recovery with fixed-size counters. Never replay controls. Surface stale readings explicitly.
- **Affected Components** — HA client, timeline/history, to-do and other pending consumers, diagnostics API, editor status and affected widget states. Isolate only this lifecycle from the large client.
- **Dependencies** — can start immediately. Use #2's redaction rules and #1's board qualification matrix. Retain existing connection epochs, pressure limits, priority and reconnect behavior.
- **Expected Benefits** — bounded recovery from a lost result and a way to distinguish resource pressure, an HA refusal and a transport interruption during support.
- **Risks and Trade-offs** — early expiry could discard legitimate slow responses. Late callbacks could touch released state. Use a monotonic deadline, an explicit owner lifecycle and no unbounded event history or new polling task.
- **Estimated Effort** — Medium. Existing hooks cover normal cleanup. Integrating consumer-specific timeout behavior and full-worker tests is the main cost.
- **Acceptance Criteria** — with no other pressure, a waiting heavy read becomes eligible within one worker tick plus the existing cooldown after its deadline. Exactly one terminal outcome per request. Zero stale callbacks, duplicated controls or growing slot counts after 100 simulated failure/recovery cycles. Light traffic continues.
- **Validation Strategy** — use the real worker with a fake clock and transport for dropped, late, duplicate and rejected replies, reconnect, HA disable/re-enable and concurrent callers. Compare queue depth, stale age, stack margins and free/largest internal blocks on a low-memory S3 and a camera/voice P4 under matched workloads. Record measured budgets before widening support.

## 4. Recommended Implementation Roadmap

### Phase 1 — Production Fundamentals

Release engineering and the product owner settle #1 first. Select one S3 revision and one P4 revision with available test units as pilot candidates. Verify permission, publishable inputs, support responsibility and recovery access before promising either model. Keep any otherwise useful but unqualified board in the development matrix.

In parallel, firmware and editor maintainers turn the #3–#5 reproductions into required failing-then-passing tests. Start #2 with owner enrollment and the RAM feasibility check. Deliver #3's truthful status and #4's conditional Save early. **Exit** — a same-SHA dry run, a documented pilot scope and green regression cases for these first slices. No public promotion yet.

### Phase 2 — Product Maturity and Refinement

Finish #2 and #3 together so every administrative path uses the same owner policy and trusted image verification. Complete #4's staged restore and #5's worker recovery. Verify upgrade from the supported legacy version, owner handover, offline access, failed update and interrupted restore on dedicated units. Exercise the smallest screen, both language-length extremes and active warnings in all seven catalogs.

**Exit** — the owner can recover without an engineer, firmware and data identities match the expected state after failure, and HA data returns within the agreed budget. A profile that fails stays out of the supported set. Proceed only with a limited release of cleared profiles.

### Phase 3 — Competitive Differentiation and Scalability

Extend #1's evidence record per revision using #3's exact build identity, #4's verified migration and #5's diagnostics. Use the existing capability model to show installers which functions will transfer before replacing a panel. Rehearse a room migration between different board families without disclosing credentials or promising unsupported peripherals.

**Exit** — every promoted combination has reproducible setup, rollback, support and data-retention evidence. Track first-attempt setup completion, recovery without USB, update outcomes, stale duration and support contacts per installation. Establish baselines in the pilot before setting business targets.

## 5. Final Recommendation

1. **Ready for production?** Only for bounded, supervised deployments in the documented trust model. Open first use, unresolved distribution scope, uncertain update outcomes and non-transactional recovery preclude a general commercial recommendation.
2. **Most important next step?** #1. Confirm authority to distribute and define the exact channel, artifacts and supported hardware. That decision constrains every later release investment.
3. **Best return per engineering effort?** #5 as a complete initiative. One ownership fix benefits several HA consumers without adding a service. For the smallest immediate data-protection change, implement #4's failed-load guard and revision check first.
4. **What must be resolved before release?** All four P0 gates for each shipped profile. Where HA is offered, also pass #5's missing-reply recovery test. Keep broader telemetry and additional hardware qualification incremental.
5. **What would make it more competitive?** A household can set up a local panel, see trustworthy readings and replace hardware without rebuilding rooms or losing work. Demonstrating that journey on both an affordable S3 and a multimedia P4 is more persuasive than adding another widget before reliability is proven.
