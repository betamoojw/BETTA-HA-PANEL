<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 BetaMoojw -->
# Waveshare ETH-2RO

The ESP32-P4-86-Panel-ETH-2RO (Waveshare SKU 31570) combines a 4-inch touch display with a bottom board carrying an RJ45 socket, an RS485 port and two relay outputs.

## Firmware selection

Identify the P4 **chip revision** before selecting an image. With the board connected to the
**USB TO UART** port, `esptool --chip esp32p4 -p <port> chip-id` reports it. This command can reset the panel.

| Chip revision | Firmware | Memory |
| --- | --- | --- |
| v1.00–v1.99 | `panel86-v1` | 32 MiB flash, 32 MiB Hex PSRAM at 200 MHz |
| v3.00–v3.99 | `panel86-v3` | 32 MiB flash, 32 MiB Hex PSRAM at 250 MHz |

Both profiles use the [LCD-4B](panel4.md) 720 × 720 layout, GT911 touch,
ES8311 speaker output and ESP32-C6 Wi-Fi. The factory assembly can have an ST7703 or a
JD9365DA LCD controller. The v1.x image identifies the controller at boot.
If three reads do not agree on a valid ID, it logs the identification as
unconfirmed and tries the existing ST7703 profile. The v3.x image uses the ST7703 path.
Each profile has its own project name for OTA.
The separate LCD-4B assembly uses the existing `panel4` image.

## Wired network

Connect RJ45 to a network with DHCP. The boot screen shows **Initializing Ethernet**
while the panel starts its wired interface and waits for an IPv4 address. Once the
wired connection is usable, it shows **Ethernet connected**. If the panel tries a
saved Wi-Fi network before Ethernet has an address, it also shows **Initializing Wi-Fi**.
A configured Wi-Fi station supplies the fallback route. Settings → Network reports the active
interface. Without an upstream connection the setup AP and editor remain available.
Connecting the cable after startup can bring up the dashboard without cycling relay outputs.
The [top-bar network icon](../top-bar.md#connection-details) follows the usable route.
Ethernet takes priority once it has an IPv4 address. Until then, a connected Wi-Fi station
keeps its icon and address. With neither route, the card shows the setup AP when active
or the IP101 cable and lease status. Link loss clears the old route's address from the card.

The [COM27 flip clock and Ethernet popup check](../development/panel86-ethernet-boot-validation.md#com27-flip-clock-and-ethernet-popup-on-68644c0f)
records the address shown on the v1.3 panel and the touch interaction that returns to the clock.

## AI Assistant and chimes

Both ETH-2RO images include the optional [AI Assistant](../xiaozhi-ai.md).
It starts disabled. The panel has two microphones. For spoken replies and
chimes, check that a speaker is fitted to the **AUDIO** connector.
[Waveshare specifies](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-4B#onboard-resources)
an 8 Ω, 2 W speaker with a two-pin MX1.25 connector.

In the editor, enable **Settings → AI Assistant** and select **Pair / check pairing**.
Pairing and conversations need internet access over Ethernet or Wi-Fi. Switching
interfaces preserves pairing but may end a conversation. Start another once connected.
The three built-in wake phrases need no upload. For a [custom Chinese phrase](../xiaozhi-ai.md#custom-wake-phrase),
use the matching `panel86-v1` or `panel86-v3` wake model from the firmware release.

If either conversation bubble shows boxes for Chinese characters, check the
[optional transcript font](../development/xiaozhi-resources.md#local-transcript-font).
Both bubbles can use it in any interface language. The application includes
only a compact subset. Installing a wake model does not add display glyphs.

[Notification chimes](../notifications.md#sound) can play while the assistant
waits for a wake phrase. An active conversation takes priority over chimes.

### Audio checks

The [COM27 voice and chime trial](../development/panel86-voice-validation.md)
covers v1.3 over Ethernet. Repeat these checks on v3.x and when changing interfaces.

1. Pair over Ethernet. Tap the top-bar robot, press **Hold to talk**, ask for the
   panel's IP address and release. Check the transcript, audible reply and touch response.
2. Enable **Voice wake-up** and **Allow voice interruptions**. Say the selected phrase, ask a question and speak
   during the reply. Check that your speech interrupts it and that the panel
   does not transcribe its own voice.
3. Close the dialogue. Use **Settings → Sound → Test chime**, then wake the
   assistant again. Check that a chime request during speech leaves the reply intact.
4. With Wi-Fi configured, repeat the IP query after switching to Wi-Fi and back.
   Compare each answer with the network card and check that pairing persists.
5. Disable the assistant and check that the phrase no longer opens the dialogue.
   Restore the settings you want to use.

## Relays and RS485

In the web editor, open **Settings → Device → ETH-2RO · I/O**. The section reads current output
commands and the baud rate when opened. Use **On** or **Off** for the selected physical channel.
At startup the firmware sets both output latches low before enabling either GPIO driver.
The editor reports the commanded levels. The board provides no contact-position feedback.

The RS485 port starts at **115200 baud, 8N1**. Apply a baud rate from 1200 to 115200 for the
current boot. Enter 1–64 bytes in hexadecimal and choose **Send**. Choose **RX · Read** to
consume up to 64 buffered bytes. Reading an empty buffer returns immediately. A transmission
count describes the local UART; confirmation from a peripheral requires its response.
The port carries raw bytes. Protocol framing and checksums belong to the connected application.

### Local HTTP API

These routes use the editor's administrator policy, including its normal open-access mode
until accounts are configured. Send JSON with the same mutation headers as other editor APIs.

| Request | Body | Result |
| --- | --- | --- |
| `GET /api/board/io` | — | `{"relays":[false,false],"baud":115200}`; null relays or zero baud indicates an unavailable peripheral |
| `PUT /api/board/relay` | `{"channel":2,"on":true}` | Updated output levels; channel is 1 or 2 |
| `POST /api/board/rs485` | `{"baud":9600}` | Updated baud rate |
| `POST /api/board/rs485` | `{"tx":[0,255]}` | `{"sent":2}` after local TX completion |
| `POST /api/board/rs485` | `{"read":true}` | For example `{"rx":"00FF"}` or `{"rx":""}` |

Each RS485 request performs one operation. A failed send reports how many bytes entered the FIFO.
Check the peer before repeating a partial or timed-out send. Reads consume bytes from the shared
port, including bytes buffered before a baud-rate change.

## Wiring and verification

The IP101 uses RMII with PHY address 1, reset GPIO51 and an external 50 MHz clock on GPIO50.
Relay 1 is GPIO32 and relay 2 is GPIO46, both active-high. UART1 uses TX GPIO47 and RX GPIO48;
the transceiver switches direction automatically. Display initialization supplies their 3.3 V VO4 rail.

Both images have local build and software test coverage. Check each chip revision separately:
cold boot and PSRAM stability, display/touch and orientation, DHCP and cable reconnection,
Wi-Fi fallback, both independent contacts at startup and reset, RS485 transmit/receive with a peer,
and OTA acceptance with the matching image. Start contact checks with loads disconnected.

On one v1.3 ETH-2RO the factory firmware displayed normally. BETTA at
`44a8a116` initialized the ST7703 and lit the backlight. The editor returned
a clock screenshot and a touch opened Settings, while the physical LCD stayed blank.
On 2026-12-02 a RAM-only probe on that unit read `93 65 04` from DCS 04 and
`93` / `65` from page-one registers 8D / 8E after each of three independent resets.
The corrected `panel86-v1` firmware repeated those reads at boot, selected
JD9365DA and completed display initialization. On the physical screen the owner
saw the BETTA OS boot logo followed by the default flip clock, then opened and
closed Settings by touch. The 110-second boot capture contained no GPIO27
conflict warnings. This display check covers the v1.3 unit with that controller.
See the [COM27 display validation](../development/panel86-jd9365da-validation.md) for the tested image and readback.
The [matching factory LCD probe](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/blob/6453df39ae1235e994f3fd5aeedb0fc4dd9fa6db/examples/factory/components/esp32_p4_wifi6_touch_lcd_4b/bsp_panel_probe.c)
uses DCS 04 for ST7703 and page-one registers 8D/8E for JD9365DA.

[Waveshare hardware and connector diagrams](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-4B)
· [Main board schematic](https://files.waveshare.com/wiki/ESP32-P4-WIFI6-Touch-LCD-4B/ESP32-P4-WIFI6-Touch-LCD-4B.pdf#page=1)
· [Waveshare reference driver](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/blob/642bb78010b6a5782d3ee88fefcb08206391db9e/examples/factory/components/bsp_extra/src/bsp_board_peripherals.c)
· [Build and flash](../development/build.md#waveshare-eth-2ro)
