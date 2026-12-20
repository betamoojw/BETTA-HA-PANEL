<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# KNX

KNXnet/IP is off by default. The panel uses its active Wi-Fi or Ethernet interface to
exchange telegrams without a Home Assistant relay. Use a KNX/IP router with Routing on
the same multicast-capable LAN. Tunneling, discovery and KNX Secure are unsupported.

## Configuration

1. In the web editor, open **Settings → KNXnet/IP**. Import **knxConfig.json** or edit the JSON.
2. Choose an unused KNX individual address (`physical_address`), match the router's
   multicast address and UDP port, and check the communication objects.
3. Select **Save configuration**, then enable KNXnet/IP.
4. Choose a readable object and select **Request read**.
5. After bus feedback, select **Refresh cached values**.

Only writable objects show a value field and **Send value**. Changing objects clears
the input and result. Select **Refresh cached values** again for the new object.

Tap **K** in the [top bar](top-bar.md#status-chips) for a read-only view of Routing state,
multicast endpoint, interface label and panel's KNX address. **K** lights up when Routing runs
and stays muted while waiting for the network or on failure. **Routing active** only means
the multicast socket is open. Check feedback from a known object to confirm device communication.

The switch works without rebooting. Once loaded, it remains usable during refreshes and saves.
The editor saves your latest choice or shows the error and restores the last confirmed state.
Turning KNX off stops Routing and clears live values but keeps bindings, local graph history
and the saved registry. You can still edit or export it. Re-enable KNX as a widget source
to add KNX widgets or change bindings.

Imports remain drafts until saved. **Export draft** includes unsaved edits. **Reload saved**
asks before discarding edits. Saving atomically replaces the registry and restarts active Routing
without rebooting. Invalid input leaves the file and objects intact. You can edit or export
the text of a damaged file for recovery.

Panel backups include the registry and switch state. Above 512 objects, the editor displays
the limit in your language before writing anything. Other registry errors also stop restoration
before other settings change. Older backups without KNX leave the registry intact.

Replace the synthetic addresses and datapoints below with your installation's values.

~~~json
{
  "media_type": "knx_ip",
  "media_parameters": {
    "multicast_address": "224.0.23.12",
    "udp_port": 3671,
    "transport_mode": "routing",
    "interface_identifier": "KNX-IP-Interface",
    "nat": false
  },
  "physical_address": "15.15.199",
  "comObjects": [
    {
      "id": "living_light",
      "name": "Living room light",
      "description": "Switch command for the ceiling light",
      "group_address": "1/0/1",
      "datapoint_type": "DPT-1.001",
      "readable": false,
      "writable": true,
      "unit": null
    },
    {
      "id": "living_temperature",
      "name": "Living room temperature",
      "group_address": "1/0/2",
      "datapoint_type": "DPT-9.001",
      "readable": true,
      "writable": false,
      "unit": "°C"
    }
  ]
}
~~~

Routing requires `nat` set to `false`. The `interface_identifier` is only a descriptive label.
Each object needs a unique ID and at least one permission. Objects sharing a group address
must share a DPT. For separate command and status addresses, use separate objects.
Feedback must be readable and can also be writable.

- Each registry allows up to **512 communication objects** and 512 distinct group addresses.
- The JSON limit is **256 KiB (262,144 UTF-8 bytes)** including whitespace. Byte limits are
  48 for IDs, 80 for names, 192 for descriptions and 32 for units.
- Group addresses use main/middle/sub (0–31, 0–7, 0–255). Individual addresses
  use area.line.member (0–15, 0–15, 0–255).
- Unknown or duplicate fields and unsupported DPTs invalidate the entire import.

If saving reports an unknown DPT, check **Build** in the editor sidebar.
`tests/knx/knxConfig.json` requires initial synchronization and the subtypes `DPT-7.010`
and `DPT-20.1000`, first accepted in `b09ddf0`. The editor rejects `DPT-7.10` and suggests
`DPT-7.010`. **Use this file only on an isolated test network.** Saving it while KNX runs
starts a pass of 61 group reads with no retries.

## Initial state synchronization

By default, the panel waits for external feedback. To request states when Routing starts or
reconnects, make both changes as an administrator in **Settings → KNXnet/IP**.

1. Add `"initial_sync": {"enabled": true, "interval_ms": 500, "timeout_ms": 3000, "retries": 1}`
   beside `media_type` at the root.
2. Add `"initial_read": true` to selected **readable feedback objects** whose devices
   answer group reads. Start with a few important states.
3. Save the configuration. Replacing the registry while KNX runs starts a new pass.

Set `initial_sync.enabled` to `false` to pause automatic reads without losing selections.
The example shows the defaults for the three optional integer fields.

| Field | Range | Meaning |
| --- | --- | --- |
| `interval_ms` | 200–10,000 | Minimum spacing between automatic requests |
| `timeout_ms` | 200–60,000 | Minimum response window after the last attempt in a pass before retrying |
| `retries` | 0–2 | Extra passes over addresses still missing valid feedback |

Each pass reads a group address at most once and never writes. Replies update all readable
aliases. Feedback stays unknown until a valid bus update. Command display rules stay separate.
Remove `initial_sync` and `initial_read` before downgrading to older firmware.
See [timing and isolated tests](development/knx-initial-sync.md).

## Dashboard widgets

In **Layout → + Widget**, choose **KNX**, then the widget type. Assign objects by role,
select **Use bindings** and **Save** the layout. Selectors list names, IDs, group addresses,
DPTs and access (R, W or R/W). Empty selectors show the required access and DPT.

In layout JSON, set `binding.source` to `"knx"` and use `binding.roles` or a supported legacy
`binding.object_id`. KNX widgets cannot bind HA entities. Omit `entity_id` or set it to `""`.

| Widget | Command (writable) | Feedback (readable) |
| --- | --- | --- |
| Button in switch mode | Switch, DPT 1 (e.g. 1.001) | Switch, DPT 1 |
| Slider | Absolute percentage, DPT 5.001 (0–100%), or angle, DPT 5.003 (0–360°) | Optional matching subtype |
| Select | HVAC operating preset, DPT 20.102 | Optional operating preset, DPT 20.102 |
| Light | Switch (DPT 1) and brightness (DPT 5.001) | Independent switch (DPT 1) and brightness (DPT 5.001) |
| Sensor | — | Any supported DPT, including an R/W object |
| Gauge, Graph | — | Numeric DPT 5–9 (except 6.020), 12–14 or 29. Graph keeps local samples. |
| Binary, Contact | — | DPT 1 |
| Scene / fixed-value action | Any supported DPT with a fixed value in the indicated format | — |
| Cover | Move (DPT 1.008 or 1.009), optional stop (1.010 or 3.008) and optional absolute position (5.001) | Actual position, DPT 5.001 |
| Climate | Absolute target temperature (DPT 9.001) and optional HVAC mode (20.105) | Separate target and current temperatures (DPT 9.001) and optional mode (20.105) |
| Fan | Switch (DPT 1) and speed percentage (5.001) | Switch (DPT 1) and actual speed percentage (5.001) |

For a dimmer **Slider**, bind **Brightness command** to the input (e.g. `2/0/2`) and
**Brightness feedback** to status (e.g. `2/1/2`). An R/W object can fill either or both roles.
If you request 80% and the actuator reports 62%, the LCD and editor show 62%.

- **With a feedback binding**, only valid bus feedback counts, even if the status object is missing.
  Failed sends and local echoes never supply feedback. Clear that selector to display commands.
  Sensors and graphs always use readings.
- **Without a feedback binding**, widgets sharing a command address show the last successful
  command (including Off and 0%) or external write to that address. Until then the value is unknown.
  You can send explicit values immediately. The first command-only power toggle sends On.

While **Layout** is visible, previews automatically check the panel cache for the selected page
without bus reads or writes. First load and registry replacement can take longer.
Reconnecting or replacing the registry invalidates live widget values. Each role needs
a new command or its bound external feedback. Existing HA bindings keep their behavior.

- **Slider** keeps angle and percentage roles separate. Choose angle roles for both directions.
  One byte spans 0–360°, so feedback may differ by one rounding step.
- **Light** supports four objects. Assign only the switch pair for on/off lights to hide
  brightness. For an existing single-object RGB Light, choose another R/W DPT 232 object
  in the RGB selector to keep colour control or **Unassigned** for separate switch and brightness.
- **Select** (DPT 20.102) offers Auto (0), Comfort (1), Standby (2), Economy (3) and Building Protection (4).
  DPT 20.105 HVAC modes and DPT 22.101 compound status use different encodings.
  The panel and editor show **Unavailable** while Routing is offline, then `--` until a new
  command or, if bound, feedback arrives. A reserved preset clears the reading to `--`.
  The next valid report restores it, including Auto (0).
- **Sensor** shows DPT 5.001 as whole percentages (e.g. `62%`). Set the object's
  `display_precision` to 0–6 decimal places. Other sensors and decoded API values stay unchanged.
- **Scene** clears its fixed value when you change targets. Enter a new value or leave it
  blank for a text DPT that accepts empty strings.

In the Inspector, use **Edit KNX bindings** to change or clear a role independently or
**Home Assistant** to select an HA entity. Restoring a missing object's saved ID reconnects
the binding even at a different group address.

Cover, Climate and Fan use existing panel styles and allow feedback-only bindings. Missing commands
disable their controls. Routing disconnects disable all commands.

### Cover

Check the actuator's ETS application. In **Cover**, bind **Up/down command** and **Position feedback**.
Up/open sends 0 and down/close sends 1 (DPT 1.008/1.009). With only **Position command**, arrows
send endpoint percentages. The bar displays position only. The tile never infers travel time or motion.

By default KNX reports 0% fully open and 100% fully closed, so 70% displays as 30% open.
Enable **KNX 100% means fully open** only if the actuator reverses this scale. The setting persists
across reloads and reverses position commands and feedback while keeping move polarity.

Bind a stop object to enable Stop. DPT 1.010 sends zero and DPT 3.008 sends the break code.
DPT 1.007 is a step command and cannot be selected as a universal stop.

### Climate

Bind **Target temperature command**, **Target temperature feedback** and **Measured temperature
feedback** separately. Use absolute Celsius (DPT 9.001). DPT 9.002 represents a difference.
Measured temperature needs its own readable object. Plus/minus requires a writable target and
a known value from feedback or, if unassigned, the last command. Adjust in 0.5°C steps
within 7–35°C. The panel sends the draft after an 800 ms input delay.

Optional HVAC control (DPT 20.105) offers Auto (0), Heat (1), Cool (3), Off (6), Fan only (9)
and Dry (14). Check controller support because the DPT cannot identify installed capabilities.
Unmapped reports show no mode. KNX Climate excludes DPT 20.102 presets such as Comfort and
Economy, temperature offsets, fan modes and swing modes.

Missing feedback or the DPT 9 invalid-data marker clears only the affected reading. Other malformed
telegrams preserve valid cached values. Valid feedback restores the reading and eligible controls.

### Fan

Bind power and speed separately. Power waits for bound switch feedback. Speed alone cannot confirm
power. Slower/faster needs a known speed. With writable speed the large tile can send 25%, 50%,
75% or 100% before feedback. The actuator may have a different number of hardware speeds.

Use DPT 5.001 percentages. DPT 5.010 step counts require a mapping this tile lacks.
DPT 20.111 describes fan behavior and cannot specify low, medium or high speeds.
Oscillation and device-specific presets remain HA-only.

## Values and voice control

The reference adapter's subtype checks limit support to selected DPTs in families 1–31,
232, 234 and 251. Follow the configured DPT and the object's `value_format` hint. Enter
on/off for DPT-1.001, percentages for DPT-5.001, decimals for DPT-9.001 and comma-separated
fields for compound values.

Reads and writes are asynchronous. Only writes or responses from another individual address
validate cached feedback. Local sends and multicast loopback never count. After a reconnect,
older readings and their timestamps remain available for diagnostics only.

On supported panels, enable and pair [AI Assistant](xiaozhi-ai.md) as usual. Ask it to turn on
the configured living room light or read the room temperature. MCP supplies IDs, names and
permissions. AI cannot override a DPT, choose arbitrary destinations, configure or enable KNX.
Use the editor for setup. Wake-up, dialogue, emoji and timeout behavior stay unchanged.
Profiles without assistant audio retain editor/API access. KNX adds no audio drivers.

## Validation

Local protocol, codec, configuration and MCP tests use synthetic objects. Firmware builds
cannot verify a real bus connection. On 2026-10-25, the Waveshare 10.1-inch P4 trial verified
editor import/export, persistence, enable/disable and WLED power control with real feedback
and state restoration. The owner confirmed Xiaozhi voice on/off, replies and idle auto-close.
Other datapoints and boards need separate validation. The trial established no display fix
for the unresolved [intermittent white flashes](development/knx.md#unresolved-white-flashes).
See [KNX development](development/knx.md) for API, tests and provenance.
