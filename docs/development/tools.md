<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Scripts and tools

[scripts/README.md](https://github.com/andre68723/BETTA-HA-PANEL/blob/main/scripts/README.md) lists the manually invoked shell entry points.
[tools/README.md](https://github.com/andre68723/BETTA-HA-PANEL/blob/main/tools/README.md) lists internal checks, generators and shared modules.
The [simulator](../simulator.md#test-pages), [test layouts](testing.md#test-layouts) and [build guide](build.md) cover
their task-specific commands. There is no additional dispatcher.

## Checks

The daily command is:

```bash
uv run --locked --only-group checks scripts/check.sh --changed
```

Add `--list` to explain the selection or `--quick` for the fast stage. For all local regression groups,
replace `--changed` with `--full --force`. Run the strict documentation build separately with `--group docs`.

| Level | Coverage |
| --- | --- |
| `--quick` | Syntax, Node, Python tooling, translations, sizes and catalogs. Some Python tests compile host C fixtures. The full host suites and SDL are excluded. |
| Standard | Quick checks, panel4/paneljc host tests, the [KNX host suite](knx-initial-sync.md#host-ci), Guition 480×480 cases and simulator layouts at text step 0 on panel4, paneljc and tab5 |
| `--full` | Standard plus Larger/Largest layout checks; CI always forces the full coverage of its selected group |
| Explicit `--build` | All seven ESP32-P4 presets, including both ETH-2RO revisions. For a single P4 or S3, use the [platform wrapper](build.md#build-and-flash-a-variant). |

`--changed` selects from each step's stamp inputs, including common runner/lock/tool metadata. There is no second
path-to-check table. It includes staged, unstaged, deleted, moved and non-ignored untracked paths relative to HEAD.
An unmapped path forces the selected level without cached passes. `--list` prints the actual selected steps and
inputs without running checks or probing tool versions. An empty diff selects none. Existing uncommitted work still counts.
Standard `--changed` runs the strict docs build when its inputs match. `--group docs` checks that responsibility
explicitly. `--quick` deliberately omits that build. Local quick/changed modes are rejected under CI.

Successful checks print one summary with exit code, duration, passed/cached/unavailable/warning counts and log path.
Unavailable prerequisites are distinct from cached passes and fail under CI. The first failure stops by default,
prints its log path and rerun command; `--keep-going` collects later results. `--verbose` prints full per-step output.
`--help` exits successfully; invalid combinations exit 2. There is no `--json` interface without an actual consumer.

Each run gets a log directory under `${TMPDIR:-/tmp}/betta-check.*`; `BETTA_CHECK_LOG_DIR` overrides it. Passing steps
retain stamps in `build/check-stamps/`. Commands, input contents, locked metadata and tool versions decide reuse;
`tool-versions.log` records tool versions, the compiler selection and the effective shared simulator clock.
`--force` reruns selected steps only. CI never reuses local stamps.

## Offline network demo

From the repository root on Windows, run one command in PowerShell with Python 3.11 or newer.
Open the printed loopback URL. Stop the server with Ctrl+C before reusing its port.

```powershell
python -X utf8 tools/editor_local.py --variant panels3 --network-scenario setup --language zh-cn
python -X utf8 tools/editor_local.py --variant panel86-v1 --network-scenario dhcp --language en
python -X utf8 tools/editor_local.py --variant panel10 --network-scenario dhcp
python -X utf8 tools/editor_local.py --variant panel10 --panel10-ethernet --network-scenario static
```

- **First setup** — Scan, choose BETTA Studio, use a sample password such as `DemoOnly123`, then apply and confirm.
  Skip Home Assistant. The editor opens **Settings → Network**. Use sample data only. Passwords become presence flags.
- **Network profiles** — `dhcp` and `static` configure each supported uplink. ETH-2RO v1 and v3 have Ethernet.
  Panel10 needs `--panel10-ethernet`. `fallback` starts with a disconnected cable and `no-lease` with no wired DHCP lease.
  The toolbar changes link availability. Ethernet takes priority once it has an address.
- **Access point** — `ap-only` loads a legacy profile for testing recovery. Re-enable an uplink before saving network changes.
  Use `ap-sta` to test an always-on management AP alongside Wi-Fi. Drop the simulated link to test an outage.
  The simulator switches recovery AP availability immediately. It never changes host adapters or routes.
- **Trials** — Save a change, then keep it or roll back. Select **Interrupt browser** to simulate a lost status poll.
  Reconnect links select a simulated destination on loopback. Each changed, enabled path must be ready.
  Unconfirmed changes expire after 180 seconds even with the browser closed. Use **+180 s** to jump to expiry.
  With `--manual-clock`, time advances only by button or API. Press **+1 s** after Save to reach confirmation.
- **Replay** — The scenario JSON is in `tools/editor_local/network-scenarios.json`. Each board, Ethernet option,
  scenario and layout demo has a separate save. `--reset` replaces the selected save. Use `--state-file` to isolate it.
  A restart drops an unconfirmed trial. After rollback the browser retains the draft. Reload settings to discard it.

The [local editor](../editor-source.md#local-test-server) serves the real WebUI. Only its adapter supplies simulation controls.
`POST /api/local/network` accepts one control per call, for example `{"advance":180}`, `{"ethernet":"down"}`,
`{"wifi":"no_lease"}`, `{"offline":true}` or `{"destination":"198.51.100.18"}`. Use `"up"` to restore a link.

Run the HTTP tests with Python alone. The optional browser check needs Node.js 22+ and Playwright.
Install them before working offline. Use `--browser` with an installed Chromium executable or install Playwright Chromium.
Add `--video` to record desktop WebM walkthroughs with Playwright's FFmpeg. Output defaults to `.local/network-demo/`.

```powershell
python -X utf8 -m unittest discover -s tests/tools -p "test_editor_local*.py"
npm install --prefix .local/network-tools --no-save playwright
$env:NODE_PATH = (Resolve-Path .local/network-tools/node_modules).Path
& .local/network-tools/node_modules/.bin/playwright.cmd install chromium
node tools/check_network_editor.cjs --video
```

## Home Assistant Template export

If HA works in the browser but an API client or connector cannot reach it, the owner
can export a diagnostic snapshot through **Developer tools → Template**
(`/developer-tools/template`; some versions label the tools menu differently).
This needs no token or helper. Paste the template below and copy the rendered JSON
result, not the template subscription list. Rendering only reads data; it does not
save configuration or call services. See HA's [templating guide](https://www.home-assistant.io/docs/templating/).

Replace `entity_ids` with exact IDs from the entity settings or States tool.
Set `include_device_sensors` to `false` to export only those entities; `true` also
includes sensor siblings from their devices. Use one known entity per device to
inspect several devices. The example IDs are public synthetic placeholders.

```jinja
{% set entity_ids = ['sensor.demo_room_humidity', 'sensor.demo_air_co2'] %}
{% set include_device_sensors = true %}
{% set ns = namespace(ids=entity_ids, rows=[]) %}

{% if include_device_sensors %}
  {% for eid in entity_ids %}
    {% set did = device_id(eid) %}
    {% if did %}
      {% for sibling in device_entities(did) %}
        {% if sibling.startswith('sensor.') and sibling not in ns.ids %}
          {% set ns.ids = ns.ids + [sibling] %}
        {% endif %}
      {% endfor %}
    {% endif %}
  {% endfor %}
{% endif %}

{% for eid in ns.ids | unique | sort %}
  {% set did = device_id(eid) %}
  {% set ns.rows = ns.rows + [{
    'entity_id': eid,
    'friendly_name': state_attr(eid, 'friendly_name'),
    'device_id': did,
    'device_name': device_attr(did, 'name') if did else none,
    'device_name_by_user': device_attr(did, 'name_by_user') if did else none,
    'manufacturer': device_attr(did, 'manufacturer') if did else none,
    'model': device_attr(did, 'model') if did else none,
    'state': states(eid),
    'has_value': has_value(eid),
    'unit': state_attr(eid, 'unit_of_measurement'),
    'device_class': state_attr(eid, 'device_class'),
    'state_class': state_attr(eid, 'state_class'),
    'options': state_attr(eid, 'options')
  }] %}
{% endfor %}

{{ {'captured_at': now().isoformat(), 'entities': ns.rows}
   | to_json(pretty_print=True) }}
```

Always guard `device_attr()` and `device_entities()` with a valid device ID.
Standalone sensors have none; an unguarded call raises
`TemplateError: Must provide a device or entity ID`.
Exact IDs avoid ambiguous room/device names; device membership establishes siblings,
whereas a shared area or similar names do not. Additional attributes can be exported
explicitly with `state_attr(eid, 'attribute_name')` when needed.

`has_value` distinguishes a usable state from `unknown`/`unavailable`; it does not
validate numeric format, units or device freshness. `unknown` can also mean no state
exists for the ID. `captured_at` is export time, not measurement time. This export
does not establish registry disabled/hidden flags, integration identity or every device
capability; inspect those on the device/entity settings pages when relevant. Preserve
reported units and enum options literally; option order is not a severity scale.
Review household names and values before sharing. Record the output as an
owner-supplied HA UI snapshot, not a successful connector read or panel hardware test.

## Impeccable

[Impeccable](https://impeccable.style/docs/) is the design review aid for both user interfaces. Product facts are in
`PRODUCT.md`, the design system in `DESIGN.md`; both are repository sources.

- **Web editor and documentation styles (automatic):** the design hook scans edited `components/webui/www/` and
  `docs/stylesheets/` files and reports contrast, text size and layout findings. `.impeccable/config.json` is shared and
  excludes generated and local trees (`site/`, `build/`, `.local/`, `managed_components/`, `release/`);
  `.impeccable/config.local.json` and `hook.cache.json` stay local. `impeccable hooks status` shows the wiring.
- **On-device UI (manual):** the hook cannot read LVGL. Use `critique`, `audit` and `polish` as criteria on SDL renders
  from `scripts/simulator.sh` and `scripts/layout_report.sh`, in all four styles and the built-in themes, together with the
  `widget-visual-review` skill. Renders show layout fit, not hardware behavior.
- **Parity:** after a widget change compare the editor preview with the SDL render (`tools/compare_editor_previews.py`).

Triage every finding: fix real problems, persist the narrowest ignore (`impeccable hooks ignore-value`) for confirmed
false positives with the reason, and leave unclear ones standing. Findings are not a release gate; `check.sh` stays the gate.

## Tool versions

[pyproject.toml](https://github.com/andre68723/BETTA-HA-PANEL/blob/main/pyproject.toml) pins Python packages and declares
CI targets under `tool.betta.ci`. `check_web.py` checks workflow bootstrap values against them. Node is a separate
executable; newer local Node versions can run the same tests. ESP-IDF owns its own Python environment, separate
from the uv tooling environment. Do not install another SDK environment just to run these checks.

CI removes the Azure entry from the runner's APT mirror list, preferring Ubuntu's archive with the remaining
fallbacks. Package installs have bounded retries and a six-minute step limit. Host and Web install cJSON,
zlib and pkg-config. Web also installs CJK fonts and runs Chromium with the locked Playwright package.
Simulator groups use SDL2 and pinned CMake. The documentation workflow installs pngquant through APT.
