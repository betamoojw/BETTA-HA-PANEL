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

Both profiles use the [LCD-4B](panel4.md) ST7703 display, GT911 touch, 720 × 720 layout,
ES8311 chime path and ESP32-C6 Wi-Fi. Each has its own project name for OTA.
The separate LCD-4B assembly uses the existing `panel4` image.

## Wired network

Connect RJ45 to a network with DHCP. The panel prefers Ethernet after link and IPv4 acquisition.
A configured Wi-Fi station supplies the fallback route. Settings → Network reports the active
interface. Without an upstream connection the setup AP and editor remain available.
Connecting the cable after startup can bring up the dashboard without cycling relay outputs.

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

Both images have local build and software test coverage. Physical checks are pending for each chip
revision: cold boot and PSRAM stability, display/touch and orientation, DHCP and cable reconnection,
Wi-Fi fallback, two independent contacts at startup and reset, RS485 transmit/receive with a peer,
and OTA acceptance with the matching image. Start contact checks with loads disconnected.

[Waveshare hardware and connector diagrams](https://docs.waveshare.com/ESP32-P4-WIFI6-Touch-LCD-4B)
· [Waveshare reference driver](https://github.com/waveshareteam/ESP32-P4-WIFI6-Touch-LCD-4B/blob/642bb78010b6a5782d3ee88fefcb08206391db9e/examples/factory/components/bsp_extra/src/bsp_board_peripherals.c)
· [Build and flash](../development/build.md#waveshare-eth-2ro)
