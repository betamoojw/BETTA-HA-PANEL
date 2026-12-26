<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Web editor

Once the panel joins your network, open `http://<panel-ip>` to edit its layout and settings.
See [Install and set up](getting-started.md) for networking and optional Home Assistant (HA) setup.

## Live Display

**Live Display** works across board profiles as soon as the tab appears, even while the dashboard loads.
It mirrors orientation, popups and notifications without waking the backlight. With accounts enabled,
installers and administrators can open this tab. Slow links reduce refresh rates. The LVGL mirror cannot
diagnose electrical flicker or stream video.

- **Actual size** maps each screen pixel to one browser pixel. **Download PNG** saves the last complete frame.
- **Enable control** lets administrators tap, drag or hold controls, including HA controls, after the first
  complete frame on panels with remote touch. Each session starts read-only. Physical touch takes priority.
  Leaving the pane, hiding the tab or losing focus or connection cancels input.
- **Disconnect** stops even a pending request. **Connect** starts a new session. Disconnect any existing viewer
  first (one at a time). For low memory, finish active captures and select **Connect**.
- Rotation reconnects at the new size. Firmware updates pause mirroring. The editor retries automatically
  after startup or update delays or five seconds without a connection or frame progress.

## Layout: pages and widgets { #layout-workspace }

![Current editor showing a living-room page and its light inspector](img/examples/editor-layout.png)

The page and widget lists on the left scroll independently on desktop. The centre preview follows the
panel's dashboard area, theme and style. Check exact fonts, clipping and touch on the panel.
[Page examples](pages.md) use the firmware's LVGL simulator. The right column stays reserved for the inspector.

1. Choose **Pages → + Page → Blank page**. Rename it with the pencil and choose a navigation icon in the
   [page inspector](pages.md). For a walkthrough, follow [your first light](getting-started.md#5-control-your-first-light).
2. Open **+ Widget**. Choose **Home Assistant** to search entities or **KNX** to select a
   [configured communication object](knx.md#dashboard-widgets). Pick a compatible widget.
3. Drag and resize it, then select it to edit its entity, title and options.
4. **Save** writes your layout changes to the panel.

Drag and resize snap every 2 logical pixels. Grid lines are 10 apart. Arrow keys move 2 pixels, or 1 with
Shift. Use Alt with the arrow keys to resize. Widget size limits and canvas edges take priority.

### Pages and capacity

Click an empty spot or press Esc to edit the page. Change **Navigation → Visible on panel** and **Save**.
[Hidden pages](pages.md#navigation-and-limits) stay editable and retain content and graph history.
Deleting the last page and saving an empty layout shows the default flip clock.

The capacity strip above the header shows used, maximum and remaining pages, widgets on this page and widgets
across the layout. It counts unsaved edits and hidden pages and updates on add, delete, copy, move, import,
Undo and Redo. The total widget budget also limits this page. Fixed Energy and Room overview pages have
generated nodes or cards and no editable widgets. JSON size and canvas space impose separate limits.

The editor checks the page budget against current logical width every 10 seconds while visible and before
loading or saving. **Reload** after rotation. If the narrower budget is exceeded, the editor keeps all pages,
shows a warning and zero remaining. Reduce the page count or rotate back before saving.

### Copy a page

Select **Configuration** above the canvas to copy or download the current page as JSON, including unsaved edits.
On the receiving panel select a blank page and open **Configuration**. Paste the JSON and click **Import page**
or choose a file. Confirm before replacing an existing page. Conflicting widget IDs and page titles change
automatically. Check placement, orientation and the receiving panel's limits before saving.

### Share an image

Use the **Copy screenshot image** icon next to **Download** or **Copy preview image** above the layout canvas to
share an image. The layout image includes unsaved edits and the optional panel bars. When the browser allows direct
clipboard access, the editor confirms that the image was copied. On the panel’s HTTP connection, right-click or
touch and hold the live screenshot or the generated preview image, then choose **Copy Image** from the browser menu.

In **Live view**, **←** and **→** (arrow keys or buttons) go to the previous or next saved page, from the last page on to the
first. The panel switches to that page and stays there; then a new picture is taken. The panel does not report which page
it shows, so the first step counts from the page selected in the editor.

??? info "Tab5: portrait and landscape"

    Portrait and landscape share pages, widgets and settings but keep separate positions and sizes.
    After [rotation](display.md#tab5-automatic-rotation), reload to switch views and enable saving.

### Layout toolbar

Title, status and **Text size** sit on the left. Hover over right-hand icons for Undo, Redo, Reload and Save.
Beside the dark/light toggle, the JSON menu exports layouts or imports files or pasted text.

- **Text size** offers Standard, Larger and Largest. It applies immediately across the panel and saves
  independently of layout changes. The info button shows current font sizes.
- **Panel follows** opens the selected page on the panel if saved. The browser remembers this choice, initially off.
- **Live view** beside it takes a snapshot including popups. **Refresh** retakes it. **Download** saves
  the displayed image. Supported P4 panels use JPEG, which can soften fine text. S3 uses lossless PNG.
  Opening or refreshing never saves, applies unsaved edits or switches pages. Use the arrow buttons to switch pages. Snapshots cannot verify backlight or touch. Failure or a 30-second timeout marks the
  previous image as stale. Closing or timeout releases the pending browser image. Panel capture may still finish.

**Undo** and **Redo** cover widgets, pages, inspector edits and imports. Each drag or continuous text edit
counts once. Use Ctrl/Cmd+Z and Ctrl/Cmd+Shift+Z or Ctrl+Y. Fields keep normal text shortcuts. Save keeps
history, so save again after undoing a saved edit. Successful Reload or browser refresh clears history.
Failed loads and saves preserve edits. History has a 50-step limit and a memory budget.

### Inspector

The title info icon opens the widget or page guide summary and link. Edit the name in place. Click headings
to fold sections and their info icons to open explanations. Dismiss help with Escape, Close or a click outside.

- **Pages** show kind, title and **Navigation** for the bar icon. Room overviews add **Rooms**.
  Energy dashboards add **Entities** and **Display**, with folding battery and gas/water sensors.
  The data source and [Seven-day view](pages.md#seven-day-details) (popup or right-hand panel) save with the layout.
- **Widgets** show type, name, main entity class and unit. **Entities** lists sources and bindings,
  **Display** sets visible content and **Controls** defines tap and long press. Empty sections disappear.
  **Placement** starts folded with position and size in the heading. Optional groups such as Energy timeline
  battery and forecast sensors start open when configured.

![Energy page options in the inspector: data source and Seven-day details](img/examples/editor-energy.png){ width="314" }

HA classes (Temperature, Shutter, Speaker, Outlet) describe entities and guide Sensor number, unit and time
formats. Room, Sensor and Cover are widget types. **No device class** marks class-capable entities listed
without one, excluding locks and scenes. Actions depend on supported features.

### Entity search

The picker adds device and room names for same-name entities. Search by either detail or by ID.
Removing an optional binding leaves the picker open for a replacement.

**+ Widget** checks HA before searches or HA additions. **Empty Tile** works without HA. For missing settings,
rejected credentials or connection failures, administrators can open **Home Assistant & MQTT** from the message.
Check the address, token or connection and select **Retry**. Search reports busy panels, low memory or HA waits.
If search stalls or another window replaces it, the editor explains why and offers **Retry**, keeping
your text and widgets. Closing the picker or opening another cancels the search.

1. Click a row to search. Each shows the role and HA name, with the ID in a tooltip. Widget rows shorten
   names by removing shared words. Energy sensors and weather and stock settings use the same rows.
2. The current entity appears first with **Keep**. Search starts with its ID minus the last word to find related
   device entities. Type to replace it. A typed ID must meet domain and metadata rules. A completed search
   marks an unlisted ID as not found. **Remove** clears an optional binding.
3. Review domains and filters even for empty results. The popup says when no extra class filter applies.
   Temperature, power, range, battery, monetary and percentage fields use matching measurements.
   Stocks & ETFs and Sonos also check integration. Printer fields use detected roles. Energy counters
   require suitable state classes and electricity prices need a price series.

The popup explains ambiguous matches. **Monetary** includes portfolio values and fees. An energy reading
alone cannot identify a forecast. Existing bindings stay saved. The **Entities** info icon explains sources,
optional assignments, empty charts and confirmed mismatches, which show a short status inline.
Missing cached metadata alone raises no warning. Open search to load it.

The missing-entity warning identifies the page and widget or room with a missing binding.
Select the affected item and replace its entity ID.

### Widget options

- **Vacuum** fills empty map, mode and battery fields when each has a single match. Choose among
  multiple matches in the picker or set a source manually.

- **Room** supports up to seven additional rows via **Add entity**. Click to edit, **↑** to reorder or
  **×** to remove. The extra field uses a card entity. Sensor lists and Stocks & ETFs share these row controls.
- **Car, Parqet, Energy timeline, Gauge and Solar forecast** show the primary entity and configured options.
  Pick a free role beside **Add assignment**, then its entity. **×** frees that role. Solar forecast days
  appear in order, with each entity used once and only the last day removable. Switching widgets keeps bindings.
- **Wallbox** detects read-only bindings from the selected evcc instance and loadpoint. A blank widget
  auto-selects a lone loadpoint. Enable missing HA entities and press **Find loadpoints** again.
  Both optional headers need extra height. The inspector gives the minimum if the preview or panel cannot fit one.
- The Graph's [History from Home Assistant](widgets/graph.md#history-source) chooses a data source.
  [History on tap](history.md#enable-and-open-history) adds a detail popup to other widgets.

The widget list shows titles. Hover for type and entity or search by type or ID such as `media_player`.
Use **⧉** to duplicate or **⋯ → Copy to page** / **Move to page** to transfer to another normal page.
The editor selects the destination and uses free space if available, keeping all bindings and options.

## Settings

**Settings** reflects firmware and permissions. Supported features stay listed while off or offline. All displays
offer manual brightness and night mode. Even without a built-in camera, you can save external sources for layouts.

| Group | Page | What you set |
| --- | --- | --- |
| Device and connections | **Device** | Room name (the device ID), status, restart, log |
| | **Network** | Wi-Fi station, wired Ethernet when supported, and local access point |
| | **Home Assistant & MQTT** | Address and token, optional MQTT broker for notifications |
| | **AI Assistant** | Pairing and voice controls on supported panels |
| | **KNXnet/IP** | Routing and communication objects |
| Display and messages | **Display** | Night mode, brightness, display protection, built-in camera ([guide](display.md)) |
| | **Cameras** | External sources and built-in camera options where supported |
| | **Wi-Fi CSI** | [Motion wake](display.md#wi-fi-csi) on camera-free panels with CSI support and the Wi-Fi station enabled |
| | **Design** | Appearance style and colour theme ([guide](appearance.md)) |
| | **Top bar** | Items beside the clock ([guide](top-bar.md)) |
| | **Sound** | Volume and night mute, on displays with audio ([guide](notifications.md#sound)) |
| | **Alerts** | Doorbell and event cards ([guide](notifications.md#doorbell-and-event-alerts)) |
| System | **Language & time** | Language, searchable city time zone, device local time, time server |
| | [**Users**](users.md) | Accounts, roles and enabled state |
| | [**License**](license-management.md) | Device activation status, signed key import and Agreement reading record |
| | **Backup & security** | Backup and restore, factory reset |
| | **Firmware** | Update check, manual install, versions and memory |

Closing connection details, switching tabs or changing language keeps your edits. **Reload Settings** asks before discarding them.
Most changes apply live. HA connection, MQTT, time server or room changes may require a restart.
The panel tests network changes before saving them. Custom themes and translations use JSON.

### Network settings

**Settings → Network** shows the active connection. Ethernet takes priority with a usable address.
**Connection details** shows link, MAC and IP settings, plus Wi-Fi channel, BSSID and saved password status.

- **Scan** lists the strongest signal for each network name. Select a name to allow roaming.
  To lock the connection to one access point, select its BSSID separately or enter it manually.
- **mDNS address** defaults to `betta-` plus the factory MAC's last six hex digits. For example,
  `…:55:A9:A8` gives `http://betta-55a9a8.local/`. Save a new name or clear it to disable mDNS.
  Conflicts may add `-2`. Use the IP to rename the panel or if `.local` fails.
- **Wi-Fi station** and **Ethernet** have separate switches and IPv4 profiles. Use DHCP unless you know a
  free address and subnet mask. Without a gateway only the local subnet is reachable. Use IPs if DNS fails.
  Switching to DHCP or disabling an interface retains valid static entries and restores malformed ones
  from saved values. Disabling Wi-Fi preserves station credentials.
- **Keep one connection enabled.** The editor locks the last switch. Wi-Fi-only panels still allow network
  and IPv4 edits. On dual-interface panels, enable Ethernet before disabling Wi-Fi, or enable Wi-Fi
  and enter its SSID before disabling Ethernet. Confirm through the remaining connection.
- **Access point** defaults to automatic setup and recovery. **Always on** adds local management.
  Neither replaces Wi-Fi or Ethernet. The panel manages address and DHCP range without forwarding traffic
  and shares the connected Wi-Fi channel. Use the access point passphrase you set or read the generated one
  in the panel's network popup. If both uplinks were off, join this network and enable one before saving.
- **Reset IPv4 and access point options** only edits the form. It enables supported uplinks, selects DHCP,
  clears static entries and restores automatic access point mode with a generated passphrase.
  Wi-Fi credentials and mDNS stay unchanged. You can reset or edit immediately on reopening Settings,
  even during a pending read. **Save** applies changes. The open form keeps reset choices after rollback.

For a trial, reconnect if needed and select **Confirm network settings**. Changed, enabled uplinks must be ready.
A cable alone cannot confirm Wi-Fi credentials. Find new DHCP addresses on the panel or router.
After three minutes unconfirmed changes roll back even if the browser closes. Power loss before confirmation
restores the last saved configuration. For earlier recovery select **Roll back** once. The editor checks
without repeating cancellation. Reopen at the address on the panel if it changes after a brief disconnect.

### Time zones

In **Language & time**, search by city or region and select a location such as `Asia/Shanghai` or `Europe/Berlin`.
It saves and applies immediately without restart. While open, this page picks up panel **System settings**
changes on the next device check. Search text stays intact until dismissal reveals the new location.
The clock preview shows panel local time or an unavailable message if unsynchronized or stale.

Location sets numeric dates on the dashboard and in the editor. November 19, 2026 appears as **11/19/2026**
in New York, **19/11/2026** in London, **19.11.2026** in Berlin and **2026/11/19** in Tokyo and Shanghai.
UTC, fixed offsets and legacy POSIX rules without a location show **2026-11-19**. Weekdays use the interface
language. HA dates without times keep their day. Offset timestamps use the panel's local day.

Selecting a location replaces any existing POSIX rule. Until then it remains available via backups and API.
Locations use bundled recurring daylight-saving rules with no full IANA history.

## Backups and restore

**Settings → Backup & security** includes the layout, non-secret settings, KNX configuration, camera sources,
custom themes and translations. **Layout → JSON** exports pages, widgets and configured alerts.

After a factory flash or device move, re-enter Wi-Fi, access point, MQTT and camera passwords, the HA token
and panel accounts. Exports exclude these, password hashes and local graph samples. Review entity IDs,
network names and static addresses before sharing. Restore keeps omitted passwords, reports unsupported
network settings and requires confirmation for network changes. Network rollback leaves earlier restore steps in place.

Saved layouts, language, appearance, text size and colours apply live. Busy panels retry automatically.

## Firmware updates

**Settings → Firmware** checks daily and can install at night. Read the
[upgrade notes](release-notes.md#upgrading-from-upstream-v082) first. Bootloader and partition-table changes
[require USB](getting-started.md#update-later). **Install manually** accepts an image or OTA URL for your exact variant.

Automatic installation stops for removed built-in features or unverifiable capabilities.
To switch profiles, select **Allow a different or unknown firmware profile for the next manual install**
before uploading or starting the URL. Approval covers one attempt on the same board and chip only.

## Restart and crash reports

**Settings → Device → Restart panel** preserves layout and settings. Device also shows restart history,
device information, memory and logs. Device and Display wait for each status read before polling again.

**Device status → C6 Wi-Fi memory** shows coprocessor free heap, minimum since C6 startup (after the first
periodic report) and largest internal allocation block. Reports arrive about once a minute. Samples older
than three minutes or from a lost connection appear stale. **Memory details** adds DMA memory, the last
diagnostic error and the last connection incident sample, which can predate the current panel boot.

Wi-Fi works without diagnostics. Firmware lacking a monitor (prebuilt ESP-Hosted 3.1.0) hides the C6 row.
C6 memory is separate from panel RAM and PSRAM. Internal and DMA memory overlap and cannot be added.

A banner signals a stored crash report. Download it under **Settings → Device** before removal.
Check its time for earlier runs and share only with someone you trust. It can contain private memory.

[Security](SECURITY.md) · [Web editor source](editor-source.md) · [Crash-dump details](coredump.md)
