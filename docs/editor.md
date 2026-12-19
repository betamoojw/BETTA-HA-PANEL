<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Web editor

Open `http://<panel-ip>` in a browser once the panel has joined your network. The editor runs on the panel and
edits its saved layout and settings. Network setup and the optional Home Assistant connection are in
[Install and set up](getting-started.md).

**Settings** shows the options supported by the connected firmware and your account. A supported feature keeps its setup entry while switched off or offline. A panel without a built-in camera can still save external camera sources and add them to its layout. Manual brightness and night mode remain available on every display.

## Live Display

Select **Live Display** as soon as its tab appears to view the panel's screen,
including popups and notifications. It connects while the dashboard loads.
**Disconnect** stops the mirror, including a pending connection request. Select
**Connect** to start a fresh session.
**Actual size** shows one screen pixel per browser pixel, and **Download PNG**
saves the last complete frame. Only one browser viewer can connect at a time.
If the pane reports that a viewer is already connected, disconnect that viewer.
If the panel reports low memory, finish any active capture and select **Connect**
to try again. A temporary startup or firmware-update delay retries automatically.
The editor retries if a connection request takes five seconds or a frame stops
advancing for five seconds. A complete picture enables remote control and PNG download.

Viewing is read-only and does not wake the backlight. Select **Enable control**
to tap, drag or hold controls just as on the panel; these actions can also
operate the configured Home Assistant entities. Physical touch takes priority.
Leaving the pane, hiding the browser tab, losing focus or losing the connection
cancels remote input. Reconnecting always starts with control disabled.

The feature is shared by all board profiles and follows the logical display
orientation. Rotation reconnects with the new dimensions. Firmware updates pause
the mirror. Slow links reduce the update rate; this is a live view, not video.
It shows LVGL's rendered pixels and cannot diagnose electrical display flicker.
The panel's configured administrator login also protects mirror session creation.

## Layout: pages and widgets { #layout-workspace }

![Current editor showing a living-room page and its light inspector](img/examples/editor-layout.png)

The **page list** and **widget list** are on the left, the dashboard **preview** in the centre and the
**inspector** of the selected widget on the right.
On desktop, the two lists scroll independently so the preview and actions stay in view.

1. Under **Pages**, choose **+ Page → Blank page**. Use the pencil beside its name to rename it; choose a navigation icon in the page inspector
   ([Pages and layouts](pages.md)). For a complete first exercise, follow [your first light](getting-started.md#5-control-your-first-light).
2. Open **+ Widget**. Choose **Home Assistant** to search entities, or **KNX** to select a
   [configured communication object](knx.md#dashboard-widgets). Choose a compatible widget.
3. Drag it into place and resize it. Select it to edit its entity, title and options.
4. **Save** to apply the layout to the panel.

Dragging and resizing snap to 2 logical pixels; preview grid lines are 10 logical pixels apart.
Arrow keys move a selected widget by 2 logical pixels, or 1 with Shift held.
Widget size limits and canvas edges take priority over snapping.

**+ Widget** checks the panel's Home Assistant connection before looking up entities
or adding a widget that uses Home Assistant. It reports missing settings,
rejected credentials or an unavailable connection. Panel administrators can open
**Home Assistant & MQTT** from the message. Select **Retry** after checking the
address, token or connection. **Empty Tile** is available without Home Assistant.

Entity searches explain when the panel is busy, short of memory or waiting for
Home Assistant. A stalled search stops with a reason and a **Retry** button.
Retry keeps the search text and existing widgets; closing the picker cancels the search.
Opening another entity picker stops the previous search. If another editor window
replaces a query, the older window stops and offers Retry instead of polling forever.

The preview follows the display's dashboard area and the active theme and style. It is a browser
representation: check the panel itself for exact fonts, clipping and touch. The
[page examples](pages.md) use the firmware's LVGL simulator.
Click an empty spot (or press Esc) to leave a widget and edit the page itself.
Use **Navigation → Visible on panel** to hide or restore the selected page, then
**Save**. Hidden pages remain editable and keep their content; see [page visibility](pages.md#navigation-and-limits).
You can also delete the last page and save an empty layout. The panel then shows
its default flip clock. Use hiding when you want to retain page content and graph history.

The capacity strip above the header shows remaining pages, widgets that can be added to the selected page,
and widgets remaining across the whole layout, each with used/maximum counts. It includes unsaved edits
and hidden pages, and updates after add, delete, copy, move, import, Undo and Redo. Fixed Energy and Room
overview pages have no editable widgets; their generated nodes/cards are separate. The current-page
allowance also respects the total widget budget. JSON size and available canvas space remain separate limits.

The page budget follows the panel’s current logical width, including rotation; the editor checks it every
10 seconds while visible and before loading or saving. A changed orientation requires Reload. If an existing
layout exceeds the narrower page budget, all pages stay visible in the editor with zero remaining and an
excess warning; reduce the page count or rotate back before saving. Nothing is deleted automatically.

The header groups the page title, status and **Text size** on the left. Undo, Redo, Reload and Save are icon buttons on the
right, beside the JSON menu and the dark/light toggle. Hover an icon to read its action; JSON offers Export and
Import JSON, from a file or pasted text. The info button beside Text size shows the panel's current font sizes. With **Panel follows** (off by default, remembered by
the browser) the panel shows the page you choose in the editor, as far as it is saved.
Standard, Larger and Largest apply immediately to the whole
panel and are saved on their own, independent of the layout's Save button.

The **Live view** button after **Panel follows** shows one screenshot of what the panel displays, popups included, taken when the dialog opens.
**Refresh** takes a new one, **Download** saves the shown image. Supported P4 panels use JPEG, which can soften fine text;
S3 uses lossless PNG. This snapshot updates when opened or refreshed; it
does not save the layout, apply unsaved editor changes or change the panel's page (use **Panel follows** or the panel
itself), and it is no proof of backlight or touch behavior. If a request fails or takes longer than 30 s, the previous image stays, marked as such.
Closing or timing out releases the pending browser image. A screenshot already started on the panel may still finish.

??? info "Tab5: portrait and landscape"

    The editor loads the orientation currently shown on the device. Both layouts are stored separately, and
    rotating the panel does not change an already open layout: reload it to edit the other orientation.
    Saving from a stale orientation is refused with a reload message. See
    [automatic rotation](display.md#tab5-automatic-rotation).

An Energy page has its own options in the page inspector: the data source and **Seven-day view**
(popup or right-hand panel, see [Energy dashboard](pages.md#seven-day-details)). Both are saved with the layout.

![Energy page options in the inspector: data source and Seven-day details](img/examples/editor-energy.png){ width="314" }

The Inspector column stays reserved when changing selection in **Layout**. Its title has an info icon for each widget and
page, with the summary of its guide and a documentation link.

The widget inspector has the same order for every widget. Its header shows the widget type, the name (edit it
in place) and the main entity's device class and unit. Below follow **Entities** (what the
tile reads or controls, including its data source), **Display** (what it shows) and **Controls** (what tap and
long press do); a section without options is left out. **Placement** comes last and shows position and size in
its heading; it starts folded, since the canvas moves and sizes a widget by mouse. A click on a section heading folds it. Optional groups such as the Energy timeline's battery and forecast sensors fold and
start open when something is set in them. A section with explanations has an info icon behind its heading;
click it to read them in a popup. Close it with Escape, the Close button or a click outside.
The device class comes from Home Assistant, for example **Temperature**, **Shutter**, **Speaker** or **Outlet**.
It describes the selected entity, while **Room**, **Sensor** or **Cover** identifies the widget type.
**No device class** means HA listed a class-capable entity without a class; domains such as locks and scenes
do not receive that badge. Classes are informational here; the Sensor widget offers additional number,
unit and time formats where applicable. Control actions follow the entity's supported features.
The page inspector has the same form: the kind of page and its title (edit it in place), then **Navigation**
for the bar icon, **Rooms** on a Room overview, and **Entities** and **Display** on an Energy dashboard, where battery
and gas/water sensors fold.

Entities are rows: the role and the entity's Home Assistant name, for a widget shortened by the words all of
its entities share; the entity ID is in the tooltip. The Energy page's sensors and the weather and stock entities
in the settings use the same rows. A click opens the entity search, whose results match the field's allowed entity
types. The entity that is set stays on top with **Keep**, and the search starts with its ID without the last word,
which lists the other entities of the same device; typing replaces it. **Remove** clears an optional entity, and a
typed ID can be used only when it meets the field’s domain and metadata filters; it is marked as not found once a completed search
does not list it. Room entities use **Add entity**, with up to seven additional rows. Click a row to change it, **↑** to reorder it or **×** to remove it; the extra field uses an entity already assigned to the card.

Car, Parqet, Energy timeline, Gauge and Solar forecast show only configured optional bindings. Select a free function
next to **Add assignment**, then choose its entity. **×** removes that assignment and makes the role available again.
Solar forecast days are offered in order and each entity only once; **×** removes the last day. Sensor lists and Stocks & ETFs rows have **↑** and **×** like room entities.
The primary entity stays visible; changing widgets preserves their saved bindings.

Every search popup shows its active domains and field-specific filters, including when no entity matches.
Fields that accept every entity of their domains say that no additional device-class filter applies.
Temperature, power, range, battery, monetary and percentage fields use their corresponding measurements;
Stocks & ETFs and Sonos targets also check their integration. The printer's field searches use its detected
role assignments. Energy counters require suitable state classes, and electricity prices require a price series.
Some meanings need your choice: **Monetary** does not distinguish portfolio value from fees, and an energy
reading alone does not identify a forecast. Those limits are stated in the popup. Existing bindings are preserved.
The **Entities** info icon explains source requirements, optional bindings and what to check when a chart stays empty.
A confirmed mismatch shows only a short status; its field details are in that help popup. Missing cached metadata
alone is not an incompatibility warning: open the entity search to load the source information.

The Wallbox detects its bindings from the selected evcc loadpoint and instance. Its entity rows are read-only;
with one loadpoint, a new blank widget selects it automatically. Enable missing entities in Home Assistant and
press **Find loadpoints** again. Both optional headers need extra tile height; the inspector names the minimum
when the selected header does not fit in the preview or on the panel.

The widget list names each widget by its title (its kind and entity are in the tooltip); the search also finds
the widget type and entity ID, such as `media_player`. Use the widget row's **⧉** button to duplicate it, or its **⋯** menu for **Copy to page** / **Move to page**.
Choose another normal page; all entity bindings and options are retained. The destination is selected
and the widget is placed in free space when available. Energy and Room overview pages have no editable widgets.

**Undo** and **Redo** cover widget, page and Inspector edits, including imports. One drag or continuous text edit
is one step. Use Ctrl/Cmd+Z and Ctrl/Cmd+Shift+Z (also Ctrl+Y); shortcuts inside fields keep their normal text behavior.
Save keeps the history; undoing a saved change requires saving again. A successful Reload or browser refresh
starts a new history. Failed loads and saves preserve current edits. History is limited to 50 steps and a memory budget.

Widget options change the editor model as you edit; **Save** writes it to the panel. Sensor history has two
separate switches: the Graph's [History from Home Assistant](widgets/graph.md#history-source) selects its data
source, [History on tap](history.md#enable-and-open-history) adds a detail popup to other widgets.

## Settings

Everything outside the dashboard is under **Settings**, in three groups:

| Group | Page | What you set |
| --- | --- | --- |
| Device and connections | **Device** | Room name (the device ID), status, restart, log |
| | **Network** | Wi-Fi station, wired Ethernet when supported, and local access point |
| | **Home Assistant & MQTT** | Address and token, optional MQTT broker for notifications |
| Display and messages | **Display** | Night mode, brightness, display protection, built-in camera ([guide](display.md)) |
| | **Design** | Appearance style and colour theme ([guide](appearance.md)) |
| | **Top bar** | Items beside the clock ([guide](top-bar.md)) |
| | **Sound** | Volume and night mute, on displays with audio ([guide](notifications.md#sound)) |
| | **Alerts** | Doorbell and event cards ([guide](notifications.md#doorbell-and-event-alerts)) |
| System | **Language & time** | Language, searchable city time zone, device local time, time server |
| | **Users** | Accounts, roles and enabled state; see [Users](users.md) |
| | **License** | Device activation status, signed key import and Agreement reading record; see [License management](license-management.md) |
| | **Backup & security** | Backup and restore, factory reset |
| | **Firmware** | Update check, manual install, versions and memory |

Closing connection details, switching tabs or changing language keeps your edits. **Reload Settings** asks before discarding them.
Many settings apply live. Changes to Home Assistant, MQTT, the time server or room settings may need a restart.
Network changes that affect access are tried before they are saved permanently. Custom themes and translations are JSON files.

### Network settings

**Settings → Network** shows the active connection. Ethernet takes priority once it has a usable address.
**Connection details** shows link, MAC and IP settings. Wi-Fi also shows the channel, BSSID and saved password status.

- **mDNS address** defaults to `betta-` plus the last six hex digits of the panel's factory MAC. For example,
  `…:55:A9:A8` gives `http://betta-55a9a8.local/`. Save a different name to rename it or clear it to turn mDNS off.
  A name conflict may add `-2`. Open the panel by IP to rename it or if `.local` names do not resolve.
- **Wi-Fi station** and **Ethernet** have separate enable switches and IPv4 profiles. Use DHCP unless you know an unused address
  and the subnet mask. A gateway is optional; without one, access is limited to the local subnet. Use an IP address instead of a
  hostname if no DNS server can resolve it. Switching to DHCP or disabling an interface keeps valid static entries
  and restores the saved value of a malformed address. Disabling Wi-Fi leaves the saved station credentials untouched.
- **Keep one connection enabled.** Wi-Fi stays enabled on Wi-Fi-only panels. You can still change its network and IPv4 settings.
  On a dual-interface panel, enable Ethernet before turning off Wi-Fi. To turn off Ethernet, first enable Wi-Fi and enter its
  network name (SSID). The editor locks the last switch. Confirm the change from the remaining connection.
- **Access point** defaults to automatic setup and recovery. **Always on** adds a local management connection.
  Neither option replaces Wi-Fi or Ethernet. The panel manages the access point address and DHCP range without forwarding traffic.
  When connected to Wi-Fi, the access point shares its channel.
  Use the administrator's password or read the generated one in the panel's network popup.
  If an older configuration left both connections off, join the access point and enable one connection before saving network changes.
- **Reset IPv4 and access point options** edits the form only. It enables supported uplinks, selects DHCP, clears static entries,
  and selects automatic access point mode with a generated passphrase. Wi-Fi credentials and the mDNS name stay unchanged.
  You can reset or edit the form as soon as you reopen Settings. A pending read keeps your changes.
  Select **Save** to apply. If a trial rolls back, the same open form keeps the reset choices for another attempt.
- For changes that start a network trial, reconnect if needed and select **Confirm network settings**. A changed, enabled uplink must be
  ready; for example, a working cable alone does not confirm new Wi-Fi credentials. If a DHCP address is not known in advance,
  find it on the panel or router. Unconfirmed changes roll back after three minutes, including if the browser closes. Power loss
  before confirmation resumes the last saved configuration.
- To restore the saved profiles sooner, select **Roll back** once. The connection may drop briefly.
  The editor checks the result without sending another cancellation. If the address changes, reopen the editor at the
  address shown on the panel. The original three-minute deadline still applies.

## Backups and restore

Open **Settings → Backup & security** to export or restore the dashboard configuration.

| Export | Includes |
| --- | --- |
| Full backup | Layout, non-secret settings, custom themes and translations |
| Layout JSON (Layout tab) | Pages, widgets and configured alerts |

Wi-Fi station, access point and MQTT passwords, the Home Assistant token and all panel accounts/password hashes are **excluded**: enter them again
after a factory flash or a move to another device. Local graph samples are not part of the exports. Backups
still contain entity IDs, network names and static addresses, so review them before sharing. Restore keeps an omitted password
and reports network settings the target firmware cannot use. A restored network change still needs confirmation.

Saved layouts, language, appearance, text size and colours apply live. If the panel is busy, it retries automatically.

## Firmware updates

**Settings → Firmware** checks for new firmware daily and can install it at night. Use **Install manually** to
upload an image or enter an OTA URL, always for the exact variant of your display. Read the
[upgrade notes](release-notes.md#upgrading-from-upstream-v082) first: bootloader and partition-table changes
need USB, see [Install and set up](getting-started.md#update-later).

If an image removes a built-in feature or its capabilities cannot be verified,
automatic installation stops. To switch profiles deliberately, select **Allow a different or unknown firmware
profile for the next manual install** before uploading the file or starting its URL. This confirmation applies
only to that attempt. It does not permit an image for a different board or chip.
## Restart and crash reports

**Settings → Device → Restart panel** restarts the device without clearing layout or settings; the page also
shows the recent restart history, device information, memory and the log. On a slow connection,
Device and Display wait for the current status read to finish before polling again.

**Device status → C6 Wi-Fi memory** shows the Wi-Fi coprocessor's free heap, its lowest free heap since
the C6 started and its largest internal allocation block. A report arrives about once a minute; the minimum
appears after the first periodic report. Samples older than three minutes or from a lost transport are marked stale.
Expand **Memory details** for DMA memory, the last diagnostic error and the sample retained at the last
connection incident. That incident is separate from the live reading and can belong to an earlier panel boot.
Unavailable diagnostics do not prevent Wi-Fi from working. When the co-processor firmware has no memory monitor (the prebuilt
ESP-Hosted 3.1.0 image), the whole **C6 Wi-Fi memory** row is hidden. C6 memory is separate from the
panel's RAM and PSRAM; internal and DMA memory overlap and cannot be added together.

If a crash report is stored, the editor shows a banner. Download the report under **Settings → Device** before
removing it; it may belong to an earlier run, so check its time, and it can contain private memory contents,
so share it only with someone you trust.

For access protection see the [Security](SECURITY.md). Developers: [Web editor source](editor-source.md) and
[crash-dump details](coredump.md).

### Time zones

In **Language & time**, search for a city or region, then choose a location such
as `Asia/Shanghai` or `Europe/Berlin`. Selection is saved and applies immediately,
without restarting the panel. While **Language & time** is open, changes from
the panel's **System settings** update the selected location and clock preview
on the next device check. An open search keeps its text and shows the new
location when dismissed. The preview uses the panel's local time and shows an
unavailable message when the clock is unsynchronized or its status becomes stale.

The selected location also determines the numeric date on the dashboard and in
the editor. For November 19, 2026, New York shows **11/19/2026**, London
**19/11/2026**, Berlin **19.11.2026**, and Tokyo and Shanghai **2026/11/19**.
Weekday names use the interface language. UTC, fixed offsets and legacy POSIX
rules without a location use **2026-11-19**. A Home Assistant date without a
time keeps its calendar day. A timestamp with an offset shows the day it falls
on at the panel.

Existing POSIX rules stay unchanged until another location is selected. They
remain usable through settings backups and the API. Location rules use a bundled
snapshot of recurring daylight-saving rules, not full historical IANA data.
