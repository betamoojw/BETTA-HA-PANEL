<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 Cpt_Kirk | Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md -->

# Display and brightness

**Settings → Display** in the [web editor](editor.md) holds everything about the backlight: night mode, brightness,
display protection and the camera options. All of it applies live, without a restart.

[![Settings → Display in the web editor: night mode, brightness levels, display protection and the built-in camera](img/examples/editor-display.png){ .float-shot }](img/examples/editor-display.png)

## Brightness

Three levels apply, always in the order **night ≤ dimmed ≤ active**; the editor keeps them in order.

- **Active:** while you use the panel, and for a moment after a touch. 1–100 %.
- **Dimmed:** after the dim delay, outside the night window. 1–100 %.
- **Night:** inside the night window. 0–100 %; **0 % turns the backlight off**.

The three situations have their own groups: **While in use**, **When idle** and **Night mode**. Idle brightness,
the dim delay and the behavior afterwards belong together under **When idle**.

**Test** beside each slider shows that percentage on the panel for 30 seconds, regardless of the clock, idle timer
or automatic room-light adjustment. The dashboard stays visible. Adjusting the slider updates the running test and
saves the chosen setting normally; it does not extend the test. **Stop test**, a touch on the panel, or the timeout
returns to brightness for use. The first touch only ends the test, including at 0 %, and operates no widget.
After reopening Settings, you can adjust the slider immediately. A quick drag saves the last percentage you chose.
The night schedule is unchanged. The panel ends the test even if the browser disconnects.


## Night mode

Enable it, pick start and end (for example **22:00–06:00**, across midnight is fine) and a night brightness: **0 %**
for darkness, a low value for a dim display. The schedule uses local time, so check the time zone under
**Settings → Language & time**. A touch brings back active brightness until the dim delay ends. The panel keeps
running with the backlight off.

New installations start with night mode on from 22:00 to 06:00 at 1 %; saved settings keep their values.
The Display page uses headings for use, inactivity, night mode and camera settings, with two columns when
space allows. Disabled features hide their dependent controls without clearing saved values. Camera sensitivity and
testing, and LCD pixel movement, are under expandable options. Changes apply immediately; this page shows Reload instead of a Save action.
Camera-based brightness and presence controls appear on builds with ambient sensing. Manual brightness remains available when sensing is absent. Automatic rotation appears on firmware with an orientation sensor.
One **Reset display settings** button at the bottom restores every group: brightness (100/50 %, 300 s),
night mode (on, 22:00–06:00, 1 %), protection (brightness only, default timings), camera sensitivity (5), and the
board's camera/rotation defaults. Sounds and settings on other pages keep their values.

Notification sounds are muted by the same schedule, see [Panel sound](notifications.md#sound).

## Clock screensaver

Choose **Clock** under **Settings → Display → When idle**, then choose
**Digital clock**, **Analog clock** or **Flip clock** from **Clock style**.
The same choice is available on the panel under **System settings**.
Existing installations keep their saved digital or analog style until changed.
Digital time uses large digits sized to the screen and selected format. It fits
landscape, portrait and square displays, including seconds and AM/PM; the date
stays smaller below the time. Turning seconds off gives the digits more room.

The flip clock stays centred, follows the system colour theme and appearance,
and always shows hours, minutes, seconds, weekday and date. Its seconds/date
switches are hidden; their saved values return when choosing digital or analog.

All three styles use the local time and [date format of the selected location](editor.md#time-zones). They share the idle delay,
brightness, automatic screen-off and wake gesture. Digital and analog clocks
move periodically to reduce static pixels and offer optional seconds and date.
For the analog dial, **Show seconds** controls the coral second hand. The
12/24-hour preference controls the digital and flip clocks, header and the default
[flip clock shown when no pages are visible](pages.md#navigation-and-limits);
analog hands always use a 12-hour dial. Before time is synchronised the dial
has no hands.
Night mode retains priority. Turning the clock off preserves its saved options.

## Display protection

Choose what happens after the idle time:

=== "Brightness only"

    The normal dim delay and night schedule, nothing more. This is the default.

=== "Turn off"

    A black overlay and 0 % backlight.

=== "Weather, then off"

    Live weather from a `weather.*` entity at its own 1–30 % brightness, moved every minute, then off. Without
    usable data the display goes straight to off. The saver reads current states only.

=== "Cycle pages, then off"

    Steps through the pages at dimmed brightness (interval 1–30 minutes, duration 1–120 minutes), then turns off.
    Its widgets stay loaded, so use it when you want those pages shown while idle.

The first touch on the protection screen only wakes the panel and does not operate anything underneath. The wake
option returns to the first page or keeps the last one. A night level of 0 % always uses the off presentation.

??? info "Move LCD pixels while the display is off"

    Redraws small colour patches every five seconds with the backlight at 0 %. It is an optional measure against
    image persistence, adds display traffic and does not guarantee protection from afterimages.

## Room light and presence

The cameras of the Guition JC8012P4A1, M5Stack Tab5 and Waveshare LCD-X 10.1-inch
sense light and movement without recording or streaming in automation mode. LCD-X
also has separate, default-off [image output controls](cameras.md). A bounded Waveshare
trial passed light response and approach/night wake; wider calibration is pending.

- **Adapt to room light** scales active and dimmed brightness; night brightness stays as chosen.
- **Wake on approach** wakes a dimmed or protected display on movement. Set the sensitivity; **Wake at night** is a
  separate switch.

Sensitivity runs from 1 (low) to 10 (high), with 5 as the default. **Test now (30s)**
samples movement while the display is awake and expires on the panel even if the
browser closes. Sensitivity edits do not extend the test. A failed camera reports
a test failure instead of claiming that no movement was detected. Movement sensing
needs visible light; enabling night wake does not add infrared or dark-room vision.

Both options default off on Tab5 and LCD-X, and on for JC. On one Tab5 (2026-10-05) covering the camera dropped the measured light factor from
89 % to 27–28 %. More in [Cameras and chimes](hardware/peripherals.md#ambient-camera).

## Wi-Fi CSI

On camera-free panels, **Settings → Wi-Fi CSI** appears when the firmware supports channel measurements
and the Wi-Fi station is enabled. The Guition and Waveshare S3 presets include this feature.
The LCD-4B and both ETH-2RO presets require the [optional C6 firmware and host build](development/wifi-csi-c6.md).
The stock C6 adapter cannot supply CSI. Camera-equipped panels use the camera controls above.

1. Connect the panel to Wi-Fi. A setup access point or Ethernet alone cannot supply measurements.
2. Enable motion wake and save. Stay still while the panel learns the baseline from 24 usable frames.
3. Let the display dim, then walk across the path between the panel and the access point.
   If you miss an approach, increase sensitivity from **5** towards **10**. Reduce it towards **1** for false wakes.
4. Choose how long to keep the display active after movement, **5–300 seconds** (default **30**).
   The normal dim delay follows that interval. Enable night wake separately to allow it during the Display night schedule.
   Both switches start off. Brightness tests have priority.

Refresh the status to compare the motion score with the threshold. Normally three changes in five
samples confirm motion. Two changes in four slower readings can also confirm motion when the
changes are at least half a second apart. Repeated frames can age a vote without shortening the
measured interval between changes. While a single slow vote remains, the detector holds the
reference steady so copies of a spike and the return to normal cannot confirm motion together.
**Present** means recent movement, so a stationary person may stop registering.
Fans, moving doors and activity in adjoining rooms may also trigger it. CSI cannot identify a person,
measure distance or tell whether someone is approaching or leaving.

On S3, saving starts detection immediately. If the display only wakes while the editor is open,
restart the panel once with motion wake enabled. At startup it can prefer Wi-Fi rates that carry
channel measurements. If it cannot connect, it retries with the default rates. Saving settings
does not disconnect an active Wi-Fi session to change rates. Rolling back a network trial restores
the station's previous rate preference, including a fallback to default rates.

If the S3 receives regular Wi-Fi acknowledgements addressed to the panel, it can use their
channel measurements. An acknowledgement identifies the receiver only. The panel checks its
own station address, keeps ordinary data samples restricted to the connected access point and
learns the two baselines separately. A faster, calibrated source can take over even when the first
source still delivers occasional frames. When both sources deliver a sample in the same millisecond,
the panel counts the current source first. During a pause, a calibrated second source can confirm a
crossing before it takes over. That confirmation keeps its original time and cannot restart the
hold on takeover. Short bursts do not erase an existing baseline. Each baseline
expires after two seconds without samples from that source. A two-second gap across both sources
also clears the presence hold. The panel never reads packet content for motion sensing.

Open **Signal diagnostics** under **Last reading** to inspect the sample rate and counters. Take a reading,
leave the editor closed for a minute, then reopen it and refresh. Valid frames should increase and resets
should stay unchanged. During calibration the reading shows progress out of 24 usable frames.
Valid frames and the rate refer to the selected source. The settings API counts samples from the other
source separately in `standby_frames`. Switching sources can reuse a warm baseline. Calibration resets
count lost active baselines. Frequent refreshes can supply extra Wi-Fi traffic and hide gaps. Probe replies
count distinct, checksum-valid responses within two seconds, which may not contain usable measurements. Rejected samples are invalid,
weak or from a different access point. Dropped samples indicate a full queue. Counters restart after
reconnection, a CSI setting change or a reboot.

A wake request can arrive while the screen is already bright. The settings API counts a screen wake
only when the UI raises the backlight for motion. `wake_source` distinguishes saver dismissal from
a direct backlight change. `wake_latency_ms` measures the time from that request to the software
brightness change. Neither value measures light output. The API's `motion_events` counts confirmations
spaced at least one second apart. A single walk can produce several confirmations.

While enabled, the panel sends ICMP echo requests to its Wi-Fi gateway about eight times per second
to obtain regular replies. Processing stays on the panel and its radio. If the router filters ICMP, other
traffic from the connected access point may still provide samples.
Reconnecting or changing access points restarts calibration. Turning off Wi-Fi hides this page and stops
detection while preserving the saved options. Re-enable the station to finish any pending CSI edits.
The editor keeps the draft during a failed device check. If Save skips motion settings, the editor
warns you and keeps Save highlighted. Retry hardware detection and save again. Only changed motion
settings are sent.
If a backup omits the station state, the editor uses the last confirmed network settings for restore.

If a paired C6 disconnects, the editor hides the CSI page until the radio responds again.
Saved tuning stays in backups during the interruption. Pending edits remain in the editor.

## Display rotation

Choose **Settings → Display → Orientation → Display rotation** in the editor,
or **Display rotation** on the panel's **System settings** screen. All panel
profiles offer **0°, 90°, 180° and 270°**. **0°** retains the board's normal
orientation; existing settings keep that default. The panel's Save button
stores the choice; the editor saves automatically. No reboot is required.

Close open controls or wake the screensaver to apply a pending rotation.
The current page stays selected. On rectangular screens, portrait keeps
independent widget positions and scrolls long pages vertically. Landscape
positions are preserved. After rotating, use **Reload** in the editor's Layout
view to load the new canvas; save or export any unsaved work first. A save from
the wrong orientation is refused. Square screens keep the same canvas size.

Live Display ends its old session when orientation changes; reconnect it to
use the new dimensions and touch coordinates. Physical rotation and touch
still need validation on each board; see [Display rotation validation](development/display-rotation.md).

## Tab5: automatic rotation

On the M5Stack Tab5 **Automatic rotation** is on by default: hold it upright in a new orientation for about a second
to switch between portrait and landscape, upside down included. Lying flat or shaking keeps the current orientation;
turn the option off to use the saved manual angle (0° gives normal landscape).
Other panels do not show the automatic option. Re-enabling it retains the manual choice.

The startup screen uses the mounting orientation too. If the panel is lying flat or the sensor is unavailable,
it starts in the last stable orientation; without a saved orientation it uses normal landscape.

- The current page stays selected. Portrait shows the same widgets in reading order, swipe vertically for long pages;
  with more than eight pages swipe the bottom navigation sideways.
- Rotation waits until an open popup or the protection screen is dismissed.
- The editor loads the orientation the panel shows; reload the layout after turning the panel. Saving an older
  orientation is refused. Portrait and landscape keep separate widget positions and share everything else; backups
  hold both.

[Top bar](top-bar.md) · [Notifications](notifications.md) · [Display devices](choose-display.md) ·
[Brightness implementation](hardware/resources.md#brightness-and-display-policy) (for developers)
