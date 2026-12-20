<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# AI Assistant

Xiaozhi voice is available on Waveshare [LCD-X](hardware/panel10.md) (`panel10`)
and [ETH-2RO](hardware/panel86.md) (`panel86-v1`, `panel86-v3`).
The assistant and voice wake-up are off by default. Other images, including the standalone
LCD-4B `panel4`, do not support voice audio.

## Device tools

- **Common Tools** report device, network and display status, adjust assistant volume and active
  display brightness, select themes and query or control Home Assistant (HA) entities in the saved layout.
- **KNX tools** can query configured [KNX communication objects](knx.md) and cached values through
  MCP even when KNXnet/IP is off. Bus reads and writes require active Routing and object permissions.
  Voice commands cannot change KNX settings or enable the interface.
- **User Only Tools** report firmware, system information and display geometry. They can also
  restart the panel or start an HTTPS firmware update.

Normal discovery lists Common and KNX tools. MCP marks User Only Tools with `audience: user`.
Only requests with `withUserTools: true` list these tools. Once requested, they remain callable until
MCP reinitializes or disconnects. This cloud convention requires no second local login. Use only a trusted Xiaozhi
client for restarts and updates. The panel checks HTTPS, image identity and OTA compatibility.
Brightness, theme and volume share the panel and editor's saved settings. No tools capture
camera images, upload screenshots, preview images or download assets.

**Network.** Ask “What is this panel's IP address?” or “Which Wi-Fi network are you connected
to, and how strong is the signal?” The tool reports the active interface, IPv4 address, gateway,
netmask, DNS servers, hostname and MAC address. Active Wi-Fi adds its name, signal strength and
channel. Missing fields show as unknown. The tool cannot read passwords or change network settings.

**HA readings.** Ask “Which Home Assistant entities are on this panel?” or “What is the living
room temperature shown on this panel?” Each query reads the latest cached states, units and
selected attributes, identifying offline, unsynchronized and unavailable states. HA updates
the cache automatically. The paired Xiaozhi service gets HA readings only on request and only for
entities in the saved layout. Adding or removing a binding changes access to readings and controls.

**HA controls.** Ask “Through this panel's Home Assistant, turn on WLED-MTech”, then
“Set WLED-MTech brightness to 50 percent” or “Turn WLED-MTech off”. The assistant checks supported
actions first. Lights, switches, fans, covers, climate controls, numbers, selects, buttons, scenes
and scripts offer bounded actions. Sensors and unsupported actions remain read-only. The tools
reject offline or unavailable entities and invalid values. They cannot change HA settings or credentials.
Sending a command alone cannot confirm a change. The assistant must check HA feedback before
reporting success. The COM24 trial verified WLED power and feedback. Other actions have local
tests only.

## Pairing

1. In the web editor, open **Settings → AI Assistant**.
2. Enable the assistant and select **Pair / check pairing**.
3. Sign in to [xiaozhi.me](https://xiaozhi.me) yourself and enter the code shown on the panel.
4. Wait for **Ready**. Pairing retries expire after three minutes. Start again if needed.

Pairing requires internet access and a Xiaozhi account. It sends the device identifier and
firmware information to the service. ETH-2RO uses one pairing across Ethernet and Wi-Fi.
Changing networks may end a conversation. Pairing credentials stay on this device. The editor
API never returns them and ordinary layout/settings exports exclude them.

Wake detection runs locally. The panel uploads no idle microphone samples. Only Talk or
a detected wake phrase starts a conversation and sends audio.

## Conversation

- **Manual.** Tap the **AI agent (robot) icon** in the top bar, even with **Voice wake-up** on.
  Opening the window alone starts no cloud conversation. Press **Hold to talk**, speak toward the
  microphone and release for a reply. Hold again for a follow-up. The browser offers Talk when
  wake detection is off or unavailable. It uses the **panel microphone**. Manual capture stops
  after at most 60 seconds even if the browser disappears.
- **Hands-free.** Enable **Voice wake-up** and say the saved phrase (default **Ni hao Xiao Zhi**,
  你好小智). The popup opens automatically. Wait for **Listening** and speak. The panel detects
  when you stop. Talk stays hidden unless wake detection becomes unavailable. Close the popup
  and reopen it from the icon for manual use.

The robot icon matches the settings icon's frame, size and theme colours. It highlights while
either dialogue is visible and returns to normal on close, timeout or disable. The popup follows
system colours, appearance and text size. The header shows listening, waiting or speaking.
The footer suggests the next action or counts down to exit. Your question appears on the right,
the answer on the left. The panel plays replies through its speaker. Scroll to read longer
answers. Sound bars and manual controls stay visible.

Segmented bars on the panel and in the editor show live speaker frequencies during replies and
microphone frequencies otherwise. Silence, stale data and ended conversations stop the bars.
They indicate neither connection quality nor speech recognition. The display records no audio
and leaves echo cancellation and interruption unchanged. See the
[conversation display reference](development/xiaozhi-spectrum.md) for implementation and test limits.

**Allow voice interruptions** defaults to on for hands-free use. You can speak during a reply.
Local echo cancellation uses the speaker signal to reduce self-recognition. Microphone audio
continues to the cloud during playback until you close or disconnect, or the idle timeout expires.
The setting alone never starts capture. Turn it off to alternate turns and resume listening after
playback. Changing it ends the current conversation. Start a new one to use the new mode.
Hold to talk stays manual. Wake detection pauses during all cloud conversations.

**Automatic exit** ends the conversation and closes the popup after
**30 seconds without effective user speech or actual speaker audio**, even if you only opened
manual controls. New speech or audible playback resets this fixed interval so long replies can finish.
Speaking during the last five seconds cancels the return-to-home hint. In manual mode, hold Talk
and speak. Noise, silent frames, queued replies, text, network messages and scrolling do not
extend the interval.

**Finish.** Say “bye bye”, “see you”, “再见” or “拜拜” to close without another answer and resume
the saved local wake mode. Only a user farewell recognized by the cloud service counts. Asking
what “bye bye” means, quoting it, saying not to say goodbye or hearing it in a reply keeps the
popup open. The web conversation closes but settings stay available. To cancel, tap the top-bar
icon again, close the popup or use **Disconnect** in the editor. Disabling the assistant stops
pairing, capture and the cloud connection.

**Emotion style.** The default **Otto Robot** has 21 animated expressions on a black background
inside the themed popup. **Classic Emoji** is also available. Both controls share one preference.
Choose **Emotion style** under **Settings → AI Assistant** in the editor or **AI emotion style**
under **System settings** on the panel. On the panel choose **Save** to apply or **Cancel** to
keep the previous style. Changing the style cannot enable the assistant or microphone.

**Preferences.** Editor controls save immediately except the wake phrase, which has its own Save
button. Volume is limited to 80%. Start low when testing a speaker. Turning the assistant off and
back on preserves pairing, volume, duplex preference and style. **Reset to defaults** keeps
pairing, disables the assistant and voice wake-up, and restores 50% volume, a 30-second idle
timeout, full duplex and Otto Robot.

### Check full-duplex conversation

1. Use the panel's microphone and speaker. Enable **Allow voice interruptions** and **Voice wake-up**.
   Say the saved phrase, ask the assistant to count from one to twenty and let it finish.
2. Ask it to count again. During playback say “Stop, what is two plus two?” Check that it answers
   the new question without treating its own reply as speech from you.
3. Ask what “bye bye” means. The popup should stay open. Say goodbye and check that it closes
   without an error. Wake it again and ask another question. Verify that frequency bars and speech resume.
4. Stay quiet for 30 seconds after an answer. Check the last-five-second hint and automatic close.
   Repeat, speaking during the hint to check that the conversation continues.

If speaker feedback recurs, lower the volume or temporarily turn off full duplex and start a new
conversation. Keep the existing pairing.

## Connection recovery

A farewell, silence timeout or normal service close returns the panel to standby without an error.
The assistant buffers brief send contention and bursts of received speech within fixed limits.
A persistent stall, failed transmission, network fault or connection timeout ends the conversation.
Abnormal disconnects and connection timeouts show an error. Pairing and duplex preference survive.
Wait for **Ready**, then use the wake phrase or open the robot icon and use **Hold to talk**.
Each conversation opens a new cloud connection.

If failures repeat, check network and service availability. Save **Device status**, the panel log
and any [crash reports](coredump.md) before restarting. Closing the error popup acknowledges the
guidance. Diagnostics survive that dismissal, the next wake and normal closes. Collect them promptly
as a later fault can replace them. Routine recovery needs no preference reset or repeat pairing.

The [COM24 recovery guide](development/assistant-spectrum-baseline.md#restore-or-roll-back)
applies only to LCD-X.
On ETH-2RO, use the [image for your chip revision](hardware/panel86.md#firmware-selection).

## Custom wake phrase

In **Settings → AI Assistant**, enable **Voice wake-up** and choose **Custom Chinese phrase**.

**Install the model once.** Use the file picker to install the `.wake-model.bin` matching your
board profile and firmware version. The panel checks size and SHA256. Restart interrupted uploads
with the same file. The model survives firmware updates and assistant resets. Without it you can
use manual Talk and presets (Ni hao Xiao Zhi, Hi ESP and Jarvis) but cannot save custom phrases.

**Choose a phrase.** Enter 3–12 lowercase pinyin syllables separated by spaces, without tones
(for example `ni hao guan jia` for 你好管家). Only Chinese phrases are supported. Select
**Save wake phrase** and wait for **Wake phrase saved**. Recognition changes locally without
training or rebuilding firmware. Test a distinctive phrase in your room. Speech and noise affect
sensitivity and false wakes.

Saving ends the conversation and validates the phrase locally. Rejection or storage failure keeps
the previous choice. Disabling wake-up or the assistant preserves it. **Reset to defaults** restores
Ni hao Xiao Zhi and the custom draft `ni hao xiao zhi` along with the other defaults. Layout and
settings exports exclude these device-local preferences.

## Chinese interface

The editor and LVGL panel each include independent Simplified Chinese (`zh-cn`) and Traditional
Chinese (`zh-tw`) catalogs. Labels and status messages use local translations with optional
custom overrides. Speech recognition and answers still require the cloud. Replies appear as
received, without automatic conversion between simplified and traditional Chinese.

The panel's embedded CJK font covers built-in labels. Other characters may appear as boxes
in either speech bubble. Panel10 and both Panel86 revisions share a 29,417-character Noto Sans SC
font. The browser uses its own installed fonts.

1. As an administrator, open **Settings → AI Assistant** in the web editor.
   Expand the Chinese font section.
2. Follow the firmware releases link, find your panel’s version, download `chinese-font.zip` and unzip it.
3. Select `noto_cjk_reply.ttf.gz` and click **Install on this panel**. Keep the page open until
   verification finishes. If your browser can’t open the font, unpack the `.gz` file and select
   `noto_cjk_reply.ttf`.

The font stays installed across app updates and while the assistant is off. To reclaim about
9.71 MiB, click **Remove font files** and confirm. Boxes may return in either bubble.
Removal and reinstallation require neither enabling the assistant nor restarting the panel.
See [coverage and installation on older firmware](development/xiaozhi-resources.md#local-transcript-font).

## Validation limits

COM24 results apply only to LCD-X. A build alone cannot establish voice support on other boards.
Both ETH-2RO revisions still need [physical audio checks](hardware/panel86.md#audio-checks).

The current local [dc55fb12 baseline](development/assistant-spectrum-baseline.md) covers speech,
interruption/AEC, goodbye/rewake, real spectrum, quiet line and physical display/touch on COM24.
It records exact images, CPU, memory and stack measurements and open lock-wait/HTTP-latency
observations. The earlier [f30122b8 record](development/assistant-acceptance.md) retains farewell
intent, 30-second silence and countdown renewal. The later trial did not repeat all cases.

COM24 exercised saved pairing, manual speech, hands-free wake/reply, both emotion choices and idle
auto-close. The owner confirmed Otto animation and stable physical output during speech.
Far-field sensitivity and false-activation rates remain unmeasured.

On 2026-11-06, COM24 `panel10` running `7ec2109d` passed a 239.6-second full-duplex observation
at the saved 80% volume. The owner confirmed complete answers, active interruption, no self-recognition
or false interruption, normal goodbye, reawakening, sound, physical display and touch. Diagnostics
recorded two normal service closes, zero connection errors and no new crash. The trial did not
cover other rooms, volume levels, boards or all-day operation. Speaker feedback in other rooms
remains unmeasured. These tests did not resolve previously reported intermittent white flashes.

See the [acceptance baseline](development/xiaozhi-acceptance.md) for exact images, evidence limits
and recovery. Earlier acoustic success on `de6dc171` preceded a TLS crash. That image is excluded
from the accepted recovery baseline.

COM24 voice trials passed status, volume, brightness, theme and network queries (IP, Wi-Fi name
and signal strength). A read-only HA voice trial on COM24 covered layout discovery, live on/off
updates and available brightness values. The owner confirmed replies, auto-close, touch and normal output.

On 2026-10-24, the AI agent header icon build (`a4eeaa88-dirty`, app SHA256
`514afdf107d81d5b5e8b6ce5c701f6e413329e83e9e186277ccb0b1b0dbcba79`)
passed an app-only COM24 update with the supported P4 stub. Application readback matched.
Metadata/NVS, crash storage and complete LittleFS checksums were unchanged before boot.
The running ELF matched and OTA was valid. This test covered header UI only, excluding speech and audio.

- Remote clicks opened and closed the assistant. Screenshots showed matching icon frames without
  overlap at 1280 x 800 and 800 x 1280. The test restored and compared the original 90-degree
  portrait setting, English, latest settings, layout and themes.
- The owner confirmed the icon, click behaviour, portrait layout, stable physical output and aligned
  touch. Monitoring covered 31 samples over 454 seconds with no unexpected restart or new crash.
- After restoration the owner selected 180 degrees and asked to retain it. Final comparison confirmed
  that choice and English. Layout differences were limited to orientation projection.

[Implementation](development/xiaozhi-ai.md) · [LCD-X](hardware/panel10.md) · [ETH-2RO](hardware/panel86.md)
