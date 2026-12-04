<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# Panel86 Chinese font validation

This check on 2026-12-04 used a Waveshare ESP32-P4-86-Panel-ETH-2RO,
P4 v1.3, on COM27 with Ethernet and no Wi-Fi configuration.
See [font installation](../xiaozhi-ai.md#chinese-interface) and
[offline font checks](xiaozhi-resources.md#offline-results).

## Image and backup

| Item | Value |
| --- | --- |
| Windows build | ESP-IDF 6.1.1, `panel86-v1`, v0.9.2, `e620ef10-dirty`, P4 revisions 100–199 |
| App bytes / free bytes per OTA slot | 6,584,656 / 231,088 |
| BIN SHA-256 | `6ce5d87c2ef4beab29a701d596501d8df6c43d8706860f3f281aba5c577cba47` |
| ELF SHA-256 | `a1688e23befe53f766c8f1d478a06f84dd434c510df36951558553a57598c2ab` |

The HTTP device identity, Ethernet MAC, serial chip identity, partition table
and OTA selection matched the expected board and `ota_0`. The previous app
matched `9401d893`. Each block of the 32 MiB backup was checked against
device MD5 before reuse or serial read. Whole-chip MD5 and SHA-256 of the
backup read from disk were checked before writing. A separate copy of the
old slot and the HTTP diagnostics are retained locally.

The pre-flash LittleFS inventory contained the layout, registry, settings and
active theme ID. It contained no font, partial upload or local chart history
samples. The layout and registry were empty. No retained crash was reported.

## Flash and boot

Serial write covered the application starting at `0x20000` and its final
erase sector, ending just before `0x668000`. All 6,815,744 bytes read back
from `ota_0` matched the app, 1,712 bytes of erased padding and 229,376
unchanged bytes at the end of the slot. Slot SHA-256 was
`cf7b7029a21b1cfa4a3ee8c2e8bc212efb154490614a7b5eaa295bc2f30a820e`.
The full-chip MD5 matched the expected image including the untouched regions
before the device restarted.

During 130.008 seconds of serial capture the bootloader loaded `0x20000`,
the ELF prefix was `a1688e23b`, and the LCD driver selected JD9365DA.
There were eight MAC type query errors. Ethernet, the editor and voice
remained available. HTTP reported build time 10:34:44, the expected source
stamp and `ota_0` valid. The app header retained the earlier 07:10:21
timestamp. The matched BIN, ELF and running stamp identify the build.

## Web editor

Chrome used the HTML and scripts served by the panel. A browser-only language
change showed **Chinese font** and **中文字库** at 390 and 1,440 px.
Both sets of instructions named `chinese-font.zip` and `noto_cjk_reply.ttf.gz`.
Neither title used the service brand. The panel language stayed English.
The local ZIP contained the pinned gzip and its license. No public release
was downloaded or published.

| Step | Language of action | PUT | DELETE | Verified | LittleFS free bytes |
| --- | --- | ---: | ---: | --- | ---: |
| Initial | English and Simplified Chinese | 0 | 0 | No | 19,484,672 |
| Install | English | 311 | 0 | Yes | 9,285,632 |
| Cancel removal | English | 0 | 0 | Yes | 9,285,632 |
| Confirm removal | Simplified Chinese | 0 | 1 | No | 19,484,672 |
| Reinstall | Simplified Chinese | 311 | 0 | Yes | 9,285,632 |

The 10,178,080-byte font consumed 10,199,040 bytes of data space, including
20,960 bytes of additional allocation. Removal restored the full initial
free count. The app slots did not change size. Each action was followed by
a separate request for the device's font status. Both uploads had contiguous
offsets and successful HTTP responses. Only the final chunk reported ready.
The pinned TTF SHA-256 was
`262d7226685dbe47fa5fceb3ffa3902baecacec92b6f6d86582765d52f3c90a2`.

## Physical display and software evidence

The operator used **Hold to talk** with voice wake off. The two prompts
were “现在几点了？” and “请从一慢慢数到五十”. The assistant was already
enabled and paired before the test. On boot, the first status preceded
voice initialization. After the stored settings loaded, wake was switched
off and checked before the first question.

- **Before installation** the operator saw boxes in both bubbles. The HTTP
  status contained the complete time question and “现在是10点48分啦。”.
  The corresponding LVGL image showed boxes for 几, 了 and 啦. All three
  are absent from the embedded CJK subset.
- **After installation** the operator saw complete text in both bubbles.
  The screenshot showed the same question and “现在是10点55分喔。” with
  the glyphs intact. The counting request was transcribed differently in
  each run. Both replies reached 50. Speech recognition and reply wording
  can vary independently of font coverage.
- **After reinstallation** the operator confirmed both time and counting
  dialogues were free of boxes. LVGL images showed “现在几点了？”,
  “现在是上午11点06分喔。”, “请从一慢慢数到50。” and the assistant’s
  opening sentence. The final counting samples stopped at 30. They do not
  establish whether the last reply reached 50.

## Final state and scope

At the operator's request the verified font stayed installed. The assistant
and voice wake were both switched off. Pairing remained active. Language
was English and the time zone was Asia/Taipei. Before and final settings
matched after excluding the advancing local clock. The layout, registry,
theme catalog, active theme, login status and board I/O responses matched
byte for byte. Login protection was off throughout. KNX remained enabled
with no objects. Both relays remained off and RS485 was 115200 baud.

The post-flash and final boot logs matched, uptime increased, and `ota_0`
remained valid without rollback or a retained crash. No restart was needed
for font management. Reboot persistence after reinstallation, character
coverage beyond the sample and other panel hardware were outside this
check. Physical appearance was confirmed by the operator. Screenshots,
network traces, backing files and serial logs remain local.
