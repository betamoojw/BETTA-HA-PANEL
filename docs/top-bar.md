<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->
# Top bar

The strip across the top of every page: your chosen **items** on the left (date, weather, a stock quote), the
**clock** in the middle and **status chips** for the connections on the right. It stays in place while the pages
change, separate from the [widgets](widgets/README.md).

![Top bar of a 10-inch panel: date, weather, stock quote, clock and the HA and Wi-Fi chips](img/examples/topbar-10-inch-weather.png)

## Choose the items

Without a valid device license, the LCD shows a translucent black/yellow
[license warning](license-management.md#lcd-warning-after-30-minutes) after
30 minutes of uptime. It partly covers left-side items while keeping the clock
and right-hand controls usable. Dashboard positions and all functions remain
unchanged; a valid activation removes the overlay.

Open **Settings → Top bar**, pick what goes into each left-hand slot, and choose the entities that need one.
Changes apply immediately.

| Choice | Shows | You need |
| --- | --- | --- |
| Date | The local date | nothing |
| Weather | A condition icon and the temperature | a `weather.*` entity in **Weather entity** |
| Stock | A symbol and value | a numeric sensor in **Stock sensor** |
| None | an empty slot | nothing |

How many slots there are depends on the display: **two** on the 4-inch panel and **three** on the 5-inch Tab5 and
the 10-inch panels (the third is **Left item 3**). A choice that is used twice appears once, and weather or stock
disappear while their entity has no usable value. New panels show only the date.

**Quote history:** a tap on the stock item opens its history: the daily means of the last 30 days, and with the second
button the weekly means of the last 12 months, with the change over the range. The data comes from the Home Assistant
statistics of the sensor, so it needs a numeric sensor with a `state_class` (Easy Stock sensors have `measurement`);
a sensor that Home Assistant has recorded for a short time shows less.
Missing days or weeks leave gaps in the line. Dates keep their elapsed-time positions, including across clock changes.

!!! tip "Example: an ETF quote"

    An **Easy Stock** sensor such as `sensor.vwce_de` works: the bar takes the value and currency
    from the sensor and the symbol from its attributes (or from the entity ID, here `VWCE.DE`). The price in the
    pictures is a demo value.

## Clock and time

The clock shows hours and minutes, with a 12/24-hour choice in the panel's screen settings. Set the **time zone** and the **time server** under
**Settings → Language & time → Time**. The time zone applies at once; save a changed time server.
The top bar, clocks and dated widgets use the selected location's numeric date order
and separator. See [Time zones](editor.md#time-zones) for examples.

## Status chips

Tap the Home Assistant, MQTT or network icon for connection details. On the Tab5
each touch area is as tall as the bar. Blue indicates a connection and grey
indicates a disconnection. MQTT appears only while its client runs.

The dotted **K** appears when you enable [KNXnet/IP](knx.md#configuration).
It uses the same highlight as a connected Home Assistant icon while KNX Routing
is running. In every other Routing state, the K is muted and you can still tap
it. Disabling KNX removes the icon and frees its space.

Tap the K for Routing status and the panel's KNX individual address.
**UDP multicast** shows the group address and port together. The card also lists the media type,
transport mode, configured interface label and NAT setting.
Use the network icon to see which Ethernet or Wi-Fi interface is carrying traffic.
The card updates when the connection changes and closes if you turn KNX off.

![720-pixel simulator with the active KNX Routing icon between Home Assistant and Wi-Fi](img/examples/topbar-knx-720.png)

The network icon beside the settings gear shows Ethernet or Wi-Fi. Both use the same frame size as Home Assistant. The frame widens for **AP** during Wi-Fi setup. The rightmost gear opens **System settings**. On compact panels optional left items disappear when space runs out.

The AI Assistant robot icon highlights in the selected theme while its dialogue
is open. Closing it, saying goodbye or reaching 30 seconds of audio silence
returns to the dashboard and restores the normal icon. The saved wake phrase
can start another conversation; see [AI Assistant](xiaozhi-ai.md#conversation).

## System settings

The rightmost gear opens language, time zone, appearance, colour theme and display controls.
Choose a language by its native name, a Region/City time zone, one of the four appearances,
or a built-in or imported colour theme. The saved custom language and legacy POSIX zone
remain available as the first option. Only changed fields are saved; Cancel keeps existing settings.
Language, appearance and colour changes rebuild the dashboard after saving.

The dialog uses the dashboard's current appearance and colour theme, including imported palettes.
Open a list to see the selected option highlighted. Brightness sliders and switches in the on
position use the theme accent. **Cancel** and **Save** stay in place as you scroll, even on
480 × 480 panels. The [license warning](license-management.md#lcd-warning-after-30-minutes)
can cover part of the title.

- Set active and dimmed brightness and the delay before dimming. **Preview** temporarily shows a brightness level for 30 seconds; touch the screen to end it early.
- Choose disabled, clock, screen off, weather or cycling pages after inactivity. Existing weather and page options remain configurable in the editor.
- For the clock, set its start delay, brightness, optional duration before turning off, seconds and date. The 12/24-hour choice also controls the top bar. The clock moves periodically; night mode retains priority. A wake touch dismisses the saver without activating the dashboard below it.
- **Save** applies the changes and stores only the fields edited on this page. **Cancel** discards unsaved changes. A failed save keeps the form open for retry; reopen the page to check values if storage failed partway through saving. Credentials, layouts and unrelated settings are preserved.

The editor's **Settings → Display** has the same clock options. Disabling the clock or its automatic screen-off retains its configured values. All labels are included in the seven offline language catalogs. Existing installations retain their current display-protection mode; the new clock is opt-in.

## Connection details

[![Top bar with the MQTT, Home Assistant and Wi-Fi chips on the right](img/examples/topbar-10-inch-mqtt.png)](img/examples/topbar-10-inch-mqtt.png)

Tap the network icon to check the active connection. The card updates while open.
The IPv4 address, netmask and gateway appear once the interface has an address.

=== "Ethernet"

    ![Simulated Ethernet card with IP101 link and IPv4 details](img/examples/popup-ethernet.png)

    **Link** shows the negotiated speed and duplex. **PHY** identifies the Ethernet controller.
    A cable can have a link before the panel receives an IPv4 address. If another connection
    supplies the route during that interval, its icon and details appear instead.

=== "Wi-Fi"

    ![Wi-Fi card with network name, IP address and signal strength](img/examples/popup-wifi.png)

    A connected station shows its network name, access point BSSID, channel, negotiated Wi-Fi PHY
    and signal strength. **MAC** belongs to the panel; **BSSID** belongs to the access point.
    In setup mode the card shows the local AP's address, password, channel and enabled radio protocols.

=== "Home Assistant"

    ![Simulated Home Assistant card showing connection status, host, firmware and Reconnect](img/examples/popup-ha.png)

    The card shows connection and sync status, host, firmware version, build and any available update.
    **Host** includes the port if specified and omits sign-in details, the path and the query.
    If Home Assistant rejects access, **Access** tells you whether to check the token or an IP ban.

    When disconnected, use **Reconnect** to retry without restarting the panel. Wait at least 15 seconds between attempts.

=== "MQTT"

    ![MQTT card with status, broker and device ID](img/examples/popup-mqtt.png)

    Status, broker with port and the device ID that Home Assistant discovery uses.

An open Home Assistant or MQTT card keeps its last known host or broker while settings are busy.
Connection status continues to update.

Tap outside a card or use its close button. Configure connections in the [web editor](editor.md#settings).
For MQTT, see [Notifications](notifications.md).
The cards grow with the text size. Long values wrap, and details can scroll when they exceed the screen height.

## Sonos alarm

In the Sonos app, open **Settings** (gear icon) → **Alarms** → **Add alarm**. Choose the room and
set the time, playback source, duration and repeat pattern. Tap **Save**.
For a single room, turn off **Include grouped rooms**. In the BETTA editor, open
**Settings → Top bar → Sonos alarm**, enable the control and select the alarm found in Home Assistant.
The editor shows the matching player and asks you to choose only if Home Assistant returns several
for the same Sonos device. If you have just created the alarm, use
**Find Sonos alarms** to refresh the list. Save the settings on each panel where you want the control.

The chip shows the time when the alarm is scheduled for tomorrow. The question mark shows that
the panel cannot verify the alarm. Tap to see the next calculated occurrence, change the time and
volume, or turn the Sonos alarm on or off. The popup shows **Repeat** and the configured days.
Changing the alarm time applies to all those days. Change the repeat days in the Sonos app.
Wait for **Saved in Sonos** after changing the alarm. Hiding the chip leaves the alarm active in Sonos.

The **Show alarm controls at the scheduled time** option is on by default. It opens a short-lived alarm
view when it observes the scheduled time pass. The view uses night brightness during night mode.
**Stop Sonos playback** is offered when the selected, ungrouped player reports playing and supports
Stop. It stops that playback. **Close** only closes the view. Sonos starts the alarm itself.

## Alerts { #crash-warning }

The yellow triangle sits to the left of the AI agent icon, or to the left of the
connection icons when the assistant is hidden. Tap it to open **Alerts** with
scrollable details. It is hidden when there are no alerts. Closing the screen
does not delete reports or send Home Assistant commands.

- **Crash reports:** the two newest retained reports, with time, task, cause,
  build and report identifiers. These are historical records, not necessarily
  current faults. Download or erase them in **Web Settings → Device**.
- **Connections:** Wi-Fi, Home Assistant and MQTT failures after a 30-second boot
  grace period. Unconfigured integrations stay silent. A Wi-Fi outage shows one
  network alert instead of duplicate HA/MQTT failures. Entries clear on recovery.
- **Configured sensors:** an editor alert whose entity is `on` stays listed until
  a usable state turns off. Unknown/unavailable samples do not erase a known
  active alert. An already-active sensor appears after boot without ringing.
- **Doorbell events:** a new `event.*` timestamp adds a temporary entry for the
  configured timeout (30 seconds by default, at most one hour). Boot/reload does
  not replay earlier events. These entries are not a persistent event history.

The list updates while open, and an empty list shows **No alerts**. All display
variants, rotations, text sizes and seven built-in languages share the screen.

## What fits on each display

How much room the left side has depends on the width. Pictures from the simulator at one pixel scale with
**Date + Stock**, and **Date + Weather + Stock** where three slots exist; click to enlarge.

=== "4-inch (720 px)"

    <div class="topbar-examples">
      <figure>
        <a href="img/examples/topbar-4-inch.png"><img class="topbar-compact" src="img/examples/topbar-4-inch.png" alt="4-inch top bar: date, compact stock quote, clock and HA/Wi-Fi chips" width="720" height="60"></a>
        <figcaption>Two items fit. A stock quote may shorten its symbol, drop the currency or show only the value.</figcaption>
      </figure>
    </div>

=== "5-inch Tab5 (1280 px)"

    <div class="topbar-examples">
      <figure>
        <a href="img/examples/topbar-5-inch.png"><img src="img/examples/topbar-5-inch.png" alt="5-inch Tab5 top bar: date, full stock quote, clock and HA/Wi-Fi chips" width="1280" height="60"></a>
        <figcaption>Date + Stock: room for the full identifier, value and currency.</figcaption>
      </figure>
      <figure>
        <a href="img/examples/topbar-5-inch-weather.png"><img src="img/examples/topbar-5-inch-weather.png" alt="5-inch Tab5 top bar: date, weather and ETF quote, clock and HA/Wi-Fi chips" width="1280" height="60"></a>
        <figcaption>Date + Weather + Stock: all three fit left of the clock.</figcaption>
      </figure>
    </div>

=== "10-inch (1280 px)"

    <div class="topbar-examples">
      <figure>
        <a href="img/examples/topbar-10-inch.png"><img src="img/examples/topbar-10-inch.png" alt="10-inch top bar: date, full stock quote, clock and HA/Wi-Fi chips" width="1280" height="60"></a>
        <figcaption>Date + Stock, the same 1280 × 60 pixels as the Tab5.</figcaption>
      </figure>
      <figure>
        <a href="img/examples/topbar-10-inch-weather.png"><img src="img/examples/topbar-10-inch-weather.png" alt="10-inch top bar: date, weather and ETF quote, clock and HA/Wi-Fi chips" width="1280" height="60"></a>
        <figcaption>Date + Weather + Stock.</figcaption>
      </figure>
    </div>

These are simulator renderings of the firmware layout; [device validation](choose-display.md) is recorded separately.
