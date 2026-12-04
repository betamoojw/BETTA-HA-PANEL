<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# AI Assistant

AI Assistant uses the Xiaozhi voice service on the Waveshare [LCD-X](hardware/panel10.md)
(`panel10`) and [ETH-2RO](hardware/panel86.md) (`panel86-v1`, `panel86-v3`).
It is off by default. Other images, including the standalone LCD-4B `panel4`, do not support voice audio.

Configured [KNX communication objects](knx.md) are available to the assistant
through MCP when KNXnet/IP is enabled. Object permissions apply to voice commands;
the assistant cannot change KNX configuration or enable the interface.

## Device tools

- **Common Tools:** read device/network/display status, set assistant volume,
  set active display brightness, select a theme and query/control layout-bound HA entities.
- **KNX tools:** inspect configured objects and use their read/write permissions.
- **User Only Tools:** read firmware/system information, restart the panel,
  start an HTTPS firmware update and read display geometry.

Common and KNX tools are visible during normal tool discovery. User Only Tools
carry the MCP `audience: user` annotation and remain hidden until a
`withUserTools` discovery request opts into them for the current connection.
They are then callable until the MCP session is initialized again or
disconnected. This audience signal is a cloud protocol convention, not a second
local login prompt; use restart and firmware-update tools only from a Xiaozhi
client you trust.

Brightness, theme and volume changes use the same saved settings as the panel
and editor. Firmware URLs must pass the panel's existing HTTPS, image identity
and OTA compatibility checks. Camera capture, screenshot upload, image preview
and asset-download tools are unavailable.

Ask **"What is this panel's IP address?"** or **"Which Wi-Fi network are you
connected to, and how strong is the signal?"** The network tool reports the active
interface, IPv4 address, gateway, netmask, DNS servers, hostname and MAC address.
Wi-Fi name, signal strength and channel are available when Wi-Fi is active.
Unavailable fields are unknown. The tool cannot read passwords or change network settings.

Ask **"Which Home Assistant entities are on this panel?"** or
**"What is the living room temperature shown on this panel?"** The assistant can
discover entities used by the saved layout and read their latest cached states,
units and selected attributes. HA state changes update this cache automatically;
adding or removing a layout binding changes what the assistant can query.
Only layout entities are shared with the paired Xiaozhi service when queried.
Offline, unsynchronized and unavailable states are identified explicitly.
Each new query reads the cache again; changes are not continuously pushed to the cloud.

Ask **"Through this panel's Home Assistant, turn on WLED-MTech"**, then
**"Set WLED-MTech brightness to 50 percent"** or **"Turn WLED-MTech off"**.
The assistant discovers the entity's supported actions before controlling it.
Lights, switches, fans, covers, climate controls, numbers, selects, buttons,
scenes and scripts have bounded actions; sensors and unsupported actions remain
read-only. Only entities in the current saved layout can be controlled.
Removing a binding removes access. Offline/unavailable entities and invalid
values are rejected. A sent command is not proof that a device changed: the
assistant must query HA feedback before claiming completion. HA configuration
and credentials cannot be changed through these tools. The COM24 trial verified
WLED power control and state feedback; other actions currently have local tests.

## Pairing

1. Open **Settings → AI Assistant** in the web editor.
2. Enable the assistant, then select **Pair / check pairing**.
3. Sign in to [xiaozhi.me](https://xiaozhi.me) yourself and enter the code shown
   by the panel. Pairing retries expire after three minutes.
4. Wait for **Ready**. If pairing expired, start it again.

Pairing requires internet access and a Xiaozhi account. It sends the device
identifier and firmware information to the service. On ETH-2RO, Ethernet
and Wi-Fi use the same pairing. A network change may end the current conversation.
Only Talk or a detected wake phrase starts a conversation and sends audio.
Wake detection runs locally. Idle microphone samples are not uploaded.

## Conversation

Tap the **AI agent (robot) icon** on the panel's top bar. Its frame, size and
colour follow the settings icon and the selected theme. The icon opens manual
controls, including **Hold to talk**, even when **Voice wake-up** is enabled.
It highlights while the dialogue is visible and returns to its normal colours
when closed, timed out or disabled, including dialogues opened by a wake word.
Hold the button, speak toward the microphone, then release to request a reply.
Opening the window alone does not start a cloud conversation.

With **Voice wake-up** enabled, say the saved wake phrase (default **Ni hao Xiao Zhi**, 你好小智), wait for
**Listening**, then speak. A voice wake opens the dialogue automatically with
the Talk button hidden. If the wake engine becomes unavailable, manual Talk
returns. Closing a voice dialogue and reopening it with the header icon returns
to manual controls. The browser offers Talk when wake detection is off or
unavailable; it uses the **panel microphone**. Manual capture ends after
at most 60 seconds even if the browser disappears.

The reply plays through the panel speaker. The face and connection status stay
in the header. Your recognized words appear in a right-aligned bubble and the
assistant's answer in a left-aligned bubble. Long text scrolls within the
conversation; the sound display and manual Talk control remain below it.
The popup follows the system palette, appearance and text-size setting.
The bubbles show the current recognized phrase and reply, not a full history.
Very long text is shortened at a complete character; unchanged replies keep
your scroll position while the sound bars update.

Segmented sound bars show live frequency bands from the panel audio, including
in the web editor. They follow speaker output during a reply and the microphone
otherwise. Full-duplex microphone capture continues during replies even though
the bars show the speaker. Silence, stale data and ended conversations stop the
bars; they are not a connection-quality or speech-recognition indicator.
The display does not record audio or change echo cancellation or interruption.
Implementation and validation limits are in the
[conversation display reference](development/xiaozhi-spectrum.md).

**Otto Robot** is the default emotion style, with 21 animated expressions.
The original **Classic Emoji** remains available. Select **Emotion style** in
the editor's **Settings → AI Assistant** page, or **AI emotion style** in the
panel's **System settings**. Web changes save immediately; panel changes apply
when you select **Save**, and **Cancel** keeps the previous choice. Both controls
use the same saved preference. Changing the style does not enable the assistant
or microphone. The Otto face keeps its black background inside the themed popup.

**Automatic exit** ends the conversation and closes the popup after **30 seconds
without effective user speech or actual speaker audio**. New speech or audible
playback starts that interval again, so a long spoken answer can finish. The last
five seconds show a gentle return-to-home hint; speaking cancels that hint.
In manual mode, use **Hold to talk** and speak to continue.
Background noise, silent audio frames, queued replies, text, network messages
and scrolling do not extend the interval. Opening manual controls starts the
same interval even before you speak. This is a fixed timeout, not a setting.

Say **"bye bye"**, **"see you"**, **"再见"** or **"拜拜"** to end a conversation
without waiting for another answer. The panel closes the popup and resumes the
saved local wake mode. Only a recognized user farewell triggers this: asking
what "bye bye" means, quoting it, saying not to say goodbye, or an assistant reply
containing those words does not close the popup. Recognition still depends on
the cloud speech service. The web conversation view closes while its settings
page remains available.

After a wake word, automatic end-of-speech detection is used. **Full-duplex conversation**
is on by default: the panel keeps listening while the reply plays, so you can
speak to interrupt and continue the conversation. Local echo cancellation uses
the speaker reference to reduce the panel hearing its own reply. Conversation
audio continues to the cloud during playback, until you close or disconnect the
dialogue or its idle timeout expires. This preference alone does not start capture.
Turn it off for alternating speech and replies; listening then resumes after
playback. Changing the setting ends the current conversation; start another to
use the new mode. **Hold to talk** always remains manual: release to request a
reply and hold again for a follow-up. Wake-word detection pauses during either
kind of cloud conversation. Use the icon/close button or Disconnect to cancel.
Voice wake-up is independently off by default.
Press the top-bar button again or use **Disconnect** in the editor to end the
session. Disable the assistant to stop pairing, capture and the cloud connection.
When the service normally ends a conversation, the popup closes and the panel
returns to standby without a connection error. Use the wake phrase
again to start another conversation. An abnormal disconnect or connection timeout still
reports a connection error and retains diagnostic details for troubleshooting.
Volume is limited to 80%; start low when first testing a connected speaker.

Controls save immediately except the wake phrase, which has its own Save button.
**Reset to defaults** disables
the assistant and voice wake-up, and restores 50% volume, a 30-second idle
timeout, full-duplex conversation and Otto Robot style while retaining cloud pairing. Disabling
and re-enabling also preserves pairing, volume, duplex preference and emotion style. Pairing credentials remain
on this physical device; they are not included in ordinary layout/settings
exports and are never returned by the editor API.

### Check full-duplex conversation

1. Enable **Full-duplex conversation** and **Voice wake-up**, then use the saved
   wake phrase. Ask the assistant to count from one to twenty and let it finish.
2. Ask it to count again. While it is speaking, say "Stop, what is two plus two?"
   Check that it changes to your question without treating its own reply as new speech.
3. Ask what "bye bye" means and check that the reply does not close the popup.
   Say goodbye. Check that the popup closes without a connection error, then wake
   it again and ask another question. Check that both frequency bars and speech resume.
4. After an answer finishes, stay quiet for 30 seconds. Check the last-five-second
   hint and automatic close. In a second trial, speak during that hint and check
   that the conversation continues.

Use the panel's microphone and speaker. **Hold to talk** remains manual, even
when full-duplex is enabled. If speaker feedback recurs, lower the volume or
temporarily turn full-duplex off and start a new conversation; keep the existing pairing.

## Connection recovery

A farewell, silence timeout or normal service close returns to standby. A network fault or connection timeout ends the
current conversation; it does not erase pairing or the saved full-duplex setting.
Brief internal send contention and bursts of received speech are buffered within
fixed limits. A persistent stall or failed transmission still ends the conversation.
Wait for **Ready**, then use the wake phrase again, or open the robot icon and
use **Hold to talk**. Each new conversation establishes a new cloud connection.

If failures repeat, check the panel's network connection and service availability.
Save **Device status**, the panel log and any [crash reports](coredump.md) before
restarting. A real connection-fault diagnosis remains available after the next
wake and normal closes; a later fault can replace it, so collect it promptly. Resetting
assistant preferences or pairing again is not a routine connection-recovery step.
Closing an error popup acknowledges the guidance without deleting that diagnosis.

The [COM24 recovery guide](development/assistant-spectrum-baseline.md#restore-or-roll-back)
applies only to LCD-X. On ETH-2RO, use the [image for your chip revision](hardware/panel86.md#firmware-selection).

## Custom wake phrase

Under **Settings → AI Assistant**, enable **Voice wake-up**, choose **Custom Chinese
phrase**, and enter 3–12 lowercase pinyin syllables separated by spaces, without
tones (for example `ni hao guan jia` for 你好管家). Select **Save wake phrase** and
wait for **Wake phrase saved**. This changes actual local recognition; no model
training or firmware rebuild is needed when changing the phrase. Only Chinese
phrases are supported by the custom model. Choose a distinctive phrase and test
it in your room; sensitivity and false activations depend on speech and noise.
The bundled presets remain available: Ni hao Xiao Zhi, Hi ESP and Jarvis.

Install the `.wake-model.bin` for your firmware version and board profile once using the file
picker shown for custom phrases. The panel checks its size and SHA256 before
using it. An interrupted upload can be restarted with the same file. The model
survives firmware updates and reset of assistant preferences. Without it, custom
phrases cannot be saved; presets and manual Talk remain available.

Saving ends the current conversation and validates the phrase locally. A rejected
phrase or storage failure keeps the previous saved choice. Disabling voice wake-up
or the assistant preserves the phrase. **Reset to defaults** restores Ni hao Xiao
Zhi and the custom draft `ni hao xiao zhi`, along with the other assistant defaults.
These device-local preferences are not included in layout/settings exports.

## Chinese interface

Simplified Chinese (`zh-cn`) and Traditional Chinese (`zh-tw`) have independent
built-in catalogs for the editor and native LVGL panel. Interface labels and
status messages are selected locally, without an online translation service.
The editor bundles its catalogs; the panel embeds its catalogs and CJK font.
Local custom translations may override the built-in wording.

This does not make speech recognition or answers offline. Those remain cloud
services; reply text is displayed as received, without automatic conversion
between simplified and traditional Chinese. The embedded font covers built-in
interface text. Other Chinese characters can appear as boxes in either speech bubble.
Panel10 and both Panel86 revisions share a 29,417-character Noto Sans SC font.

1. As an administrator, open **Settings → AI Assistant** in the web editor and expand the Chinese font section.
2. Follow the firmware releases link. Find your panel’s version, download `chinese-font.zip` and unzip it.
3. Select `noto_cjk_reply.ttf.gz` and click **Install on this panel**. Keep the page open until verification finishes.

If your browser can’t open the font, unpack the `.gz` file and select `noto_cjk_reply.ttf`.
The font remains installed across app updates and while the assistant is off.
To reclaim about 9.71 MiB, click **Remove font files** and confirm. Some characters in either bubble may appear as boxes again.
You can remove or reinstall the font without enabling the assistant or restarting the panel.
See [coverage and installation on older firmware](development/xiaozhi-resources.md#local-transcript-font).
The browser uses its installed fonts.

## Validation limits

The COM24 results below apply to LCD-X only. Both ETH-2RO revisions still need
[physical audio checks](hardware/panel86.md#audio-checks).

The current local [dc55fb12 baseline](development/assistant-spectrum-baseline.md)
records COM24 acceptance of speech, interruption/AEC, goodbye/rewake, real spectrum,
quiet line and physical display/touch. It preserves exact images, measured CPU,
memory/stacks and open lock-wait/HTTP-latency observations. The earlier
[f30122b8 record](development/assistant-acceptance.md) retains its farewell-intent,
30-second silence and countdown-renewal trial; those cases were not all repeated.

The Waveshare COM24 trial exercised saved cloud pairing, manual speech,
hands-free wake/reply, both emotion choices and idle auto-close. The owner
confirmed Otto animation and stable physical output during speech. These are
bounded device checks: far-field sensitivity, false-activation rates, speaker
feedback in other rooms and all-day operation have not been measured.

On 2026-11-06, COM24 `panel10` running `7ec2109d` passed a 239.6-second
full-duplex observation at the saved 80% speaker volume. The owner accepted
complete answers, active interruption, no self-recognition or false interruption,
normal goodbye, reawakening, sound, physical display and touch. Diagnostics
recorded two normal service closes, zero connection errors and no new crash.
Other rooms, volume levels, boards and all-day operation remain unverified;
intermittent display flashes reported in earlier work are not resolved by this change.
See the [acceptance baseline](development/xiaozhi-acceptance.md) for exact images,
evidence limits and recovery steps. Earlier acoustic success on `de6dc171` did
not prevent a later TLS crash; that image is not the accepted recovery baseline.

COM24 voice trials accepted status, volume, brightness, theme and network
queries (IP, Wi-Fi name and signal strength). These bounded checks do not
resolve the previously reported intermittent white flashes. Read-only Home Assistant
queries passed a COM24 voice trial: layout discovery, live on/off updates and
available brightness values. The owner confirmed replies, auto-close, touch and
normal output. This remains a bounded trial. A successful build alone does not establish
voice hardware support on another board.

[Implementation](development/xiaozhi-ai.md) · [LCD-X](hardware/panel10.md) · [ETH-2RO](hardware/panel86.md)

On 2026-10-24, the AI agent header icon build (`a4eeaa88-dirty`, app SHA256
`514afdf107d81d5b5e8b6ce5c701f6e413329e83e9e186277ccb0b1b0dbcba79`)
passed an app-only COM24 update with the supported P4 stub. Application readback
matched; metadata/NVS, crash storage and complete LittleFS checksums were unchanged
before boot. The running ELF matched and OTA was valid. Remote clicks opened and
closed the assistant, and screenshots showed matching icon frames without overlap
at 1280 x 800 and 800 x 1280. The original 90-degree portrait setting, English,
latest settings, layout and themes were restored and compared. This was a header
UI test, not a cloud speech or audio acceptance test.

The owner confirmed the icon and click behavior, portrait layout, stable physical
output and aligned touch. Monitoring covered 31 samples over 454 seconds without
an unexpected restart or new crash. After restoration, the owner intentionally
selected 180 degrees and asked to retain it. Final comparison preserved that
choice and English; layout differences were only orientation projection.
