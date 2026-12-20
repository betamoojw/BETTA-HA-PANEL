<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->
# AI Assistant resources

## HTTP connections

COM24 logged `httpd_accept_conn: error in accept (23)` with 12 HTTP sessions
allowed against 16 global lwIP sockets. HTTPD needs three more descriptors.
HA, voice, MQTT and health probes could exhaust the pool before HTTPD's LRU threshold.

Default profiles allow 32 sockets. `http_socket_budget.h` caps HTTP clients at 12
and reserves at least 12 descriptors (three for HTTPD, nine for outbound services).
A 16-socket sdkconfig allows four clients until reconfigured. Startup logs both limits.
Assistant status polling allows one request at a time, aborts after eight seconds
and discards replies predating an edit. Command order is unchanged.

## Local transcript font

Panel10, panel86-v1 and panel86-v3 share a dialogue font chain across UI languages.
The embedded CJK subset covers 989 characters. Optional Noto Sans SC 2.004 covers
29,417 code points including 20,976 unified ideographs through U+9FEF, 6,582
Extension A characters through U+4DB5, punctuation and other source glyphs.
Coverage excludes some Unicode characters and regional Traditional Chinese shaping.

The manifest records source, weight, size and SHA256 for `main/ui/fonts/noto_cjk_reply.ttf.gz`
(OFL-1.1, `NOTO_CJK-OFL.txt`). Regeneration uses the compact font's pinned source.

```bash
python tools/prepare_reply_font.py --source NotoSansSC-VF.ttf --check
```

The 10,178,080-byte font exceeds the 6,815,744-byte application slot. Install it separately
on each panel. A private read-only LVGL drive streams LittleFS outlines with a 4 KiB file
cache and 64 cached glyphs per size, avoiding a full PSRAM copy. Only the two transcript
labels use the extended fallback. New instances share the 96-font budget. Widget font chains
stay intact. Font lookup works offline and sends no transcript off the device.

### Installation and storage

[Release packaging](release.md#publish-a-release) puts the unchanged gzip and license in
one optional `chinese-font.zip` for all three boards. Unzip it from the matching release.
As administrator, expand the Chinese font section under **Settings → AI Assistant**.

- Select `noto_cjk_reply.ttf.gz` or, if the browser cannot open gzip, the extracted
  `noto_cjk_reply.ttf`. Click **Install on this panel**. Web Crypto may be unavailable
  over plain HTTP. The panel always checks the pinned hash. Pairing and switches stay intact.
- Expand status or select **Refresh** for font and temporary file sizes and remaining
  LittleFS capacity. The verified font uses 9.71 MiB of 18.625 MiB, excluding filesystem overhead.
- Confirm **Remove font files** to reclaim space, including interrupted or invalid uploads.
  OTA slots stay intact. The embedded fallback may lack some Chinese glyphs until
  reinstallation. Cancelling, disabling voice or resetting the assistant keeps the font.

Older firmware with the font API supports this checkout's CLI.

```bash
python tools/install_reply_font.py --url http://PANEL_IP --install
```

Omit `--install` for status only. For Basic auth pass `--username` and set
`BETTA_EDITOR_PASSWORD` in the environment. The tool verifies the repository resource
before upload. It never prints credentials, changes settings, deletes reports or restarts the panel.

### Font API

GET `/api/xiaozhi/font` reports readiness, expected identity and upload progress.
Guarded writes target only the versioned resource and its private `.part` file.

- **PUT** accepts up to 32 KiB at the exact `X-Font-Offset` under the flash gate,
  reserving at least 1 MiB. Rerunning the installer restarts the partial file.
  An atomic rename requires the compiled hash and never overwrites a final file.
  Inspect an invalid final file before explicitly removing it for reinstallation.
- **DELETE** checks `X-Font-SHA256` and `X-Font-State`. Stale state returns 409,
  a busy flash or display lock 503. Under the display lock, stable wrappers revert to
  compact fallback and release file-backed faces. Deletion runs outside that lock.
  Failure restores the previous verified state. Reinstallation reuses the wrappers.

Boot verifies the saved file before UI/HTTP startup. Missing or invalid files leave the
compact fallback active. A verified upload takes effect on the next dialogue refresh
without reboot. Flashing the application alone does not install the font.

## Panel86 transcript verification, 2026-12-04

The [COM27 voice check](panel86-voice-validation.md) and pre-flash LittleFS inventory
lacked COM24's separately installed font. Boxes cannot reveal the original characters.
A synthetic time question and answer reproduced gaps on both display profiles using
the production LVGL popup and embedded subset. Mounting the file fixed them even in English.

WebSocket fragments join before JSON parsing (8,192 bytes per complete message).
STT and TTS replace their respective snapshots, each limited to 511 bytes with
valid UTF-8 truncated at code point boundaries. Both label styles refresh even
when text is unchanged. Standard profiles use 24 px questions and 28 px answers.
Poppins falls back to the verified font, compact CJK and emoji in that order.

The editor reads `reply_font_ready` from the existing status poll to check file verification.
Allocation or budget limits when opening a size can still force embedded fallback.
Font data, decoder, partitions and text processing stayed unchanged.

### Offline results

- Both roles at 720×720 and 1280×800 had 21 missing character occurrences before
  installation and none after. LVGL verified 27,558 ideographs per role and profile.
  Seven UI languages covered Dark and Light with Glow, Dark with Flat and Pure Black with Glow.
- Host tests exercised 284 STT/TTS fragment combinations, disconnect, incomplete JSON, long UTF-8,
  mid-dialogue font changes, repeat opens and multiline scrolling over 600 virtual seconds.
- All 720 web tests passed. The ZIP's gzip and extracted TTF each passed a 311-chunk mock upload.
  Cancellation sent no DELETE. Chrome checked controls in seven languages at five widths.
- Host checks covered admin access, CSRF, stale state, busy locks, interrupted uploads,
  failed verification, deletion errors and partial-file cleanup.
- Each of three SDL sizes passed 486 font checks. Four detach/reload cycles reused the
  same file, including at the instance limit. Windows regained exclusive access on detach.
  A separate popup test showed equal heap use after cycles 2 and 32.

On Windows a monotonic SDL timer covered production popup creation, layout and an
RGB888 snapshot with mocked status. Draw times compare compact → verified for the
same time dialogue. Warm values are medians over 100 reopens.

| Profile | Cold draw (ms) | Warm draw (ms) | Verify file (ms) | Open both sizes (ms) |
| --- | ---: | ---: | ---: | ---: |
| 720×720 | 1.346 → 2.114 | 1.124 → 1.053 | 45.427 | 0.196 |
| 1280×800 | 1.565 → 2.892 | 1.497 → 1.994 | 49.520 | 0.199 |

Opening both sizes added 10,000 host heap bytes before drawing and raised font instances
from 7 to 11. Timers and counts stayed stable. Heap use matched after closes 21 and 101
in each run. Device heap, PSRAM and LCD refresh latency still need physical measurements.

### Firmware size

Windows ESP-IDF 6.1.1 builds on `e620ef1` kept each board's configuration, lock
and partition table across the editor change. Concurrent test edits left a dirty
Panel10 baseline stamp. Sizes in bytes predate the release ZIP instructions.

| Build | Baseline BIN | Install only | Install and remove | Free per slot |
| --- | ---: | ---: | ---: | ---: |
| panel10 | 6,742,208 | 6,745,168 | 6,749,328 | 66,416 |
| panel86-v1 | 6,577,216 | 6,580,048 | 6,584,336 | 231,408 |
| panel86-v3 | — | 6,556,848 | 6,561,136 | 254,608 |

Changing font labels and the ZIP name reduced Panel10 BIN size from 6,749,728 to
6,749,648 bytes, leaving 66,096 per slot. Four local assets passed SHA-256 checks.
The renamed 6,136,067-byte ZIP and its gzip retained their hashes. The separate
[COM27 font check](panel86-chinese-font-validation.md) covers Panel86 v1.3 installation,
removal, storage accounting, physical speech bubbles and retained settings.

## Local checks

On 2026-10-25, 326 browser tests and web-source checks passed, including single-flight
polling, timeout recovery and stale replies after edits. Host checks covered legacy
and current socket budgets, resource bounds, interrupted uploads, invalid hashes,
immutable files and restart verification. Real LVGL checked 20,976 unified ideographs,
Latin/emoji fallback, cache reuse and a rendered simplified/traditional transcript.
Native settings and Xiaozhi overlay lifecycle regressions passed.

## Waveshare P4 validation

On 2026-10-25 the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 on COM24 ran
`0d61e0d6-dirty` (ELF SHA256 prefix `314c4245`). The supported 32 MiB stub verified
the application and unchanged metadata, coredump and LittleFS checksums before first
boot. OTA passed. Startup reported 12 HTTP client sessions and 32 global sockets.
Separate font installation then added a LittleFS file with the expected SHA256.

Both bounded HTTP trials held eight connections and sent 120 requests each from four
concurrent workers. All 240 succeeded, including the second trial with real voice.
Over 713 seconds, 318 status samples showed no polling failures or new crash archives.
Restoring English via the settings API triggered one documented settings restart.
The font verified again. Settings, layout and themes matched pre-flash, including
Classic Emoji, English and 180-degree rotation. The owner confirmed clear simplified
and traditional Chinese replies, normal voice responses and automatic dismissal.

## Unresolved white flashes

**Screen stability remains unverified.** The owner saw full-screen white flashes even
while idle with Live Display closed. None were seen during a 100-second passive COM24
UART capture or 90 successful read-only HTTP requests (settings, version, Xiaozhi and layout).
UART showed no display underrun, watchdog or crash errors.

Investigation stopped at the owner's request before the voice-specific UART comparison finished.
No driver, firmware or settings changed. On 2026-10-26 the owner again reported flashes during
the MCP device-tool trial. Controls worked. The cause remains unknown. Passing HTTP, font and
later bounded dialogue and header-icon checks cannot establish a display fix or all-day stability.

## Custom wake recognition

The worker owns WakeNet presets and the optional ESP-SR 2.4.7 `mn7_cn` engine.
`POST /api/xiaozhi` accepts `{"action":"wake_config","value":{"word":3,
"phrase":"ni hao guan jia"}}`. IDs 0–2 select presets. ID 3 selects custom Chinese pinyin.
HTTP checks syntax and bounds and returns 202 once queued. Confirm application
by reading `wake_word`, `wake_phrase` and `wake_model_ready` via `GET`. The worker
validates with MultiNet before committing one `wake_config` NVS blob. Invalid blobs
fall back to defaults. Invalid engine input reports `wake_config_error`.

Editor saves await the worker result revision even for unchanged values. Commands
expire after 10 seconds and model requests including response bodies after 20 seconds,
releasing controls for retry. Switching presets keeps an invalid custom draft editable.
Saving a preset still works and retains the last valid saved phrase.

### Model and installation

The packed model includes `mn7_cn` and `fst/commands_cn.txt` seeded with the pinned
component's comma format (`1,ni hao xiao zhi`). The worker immediately replaces these
commands, but ESP-SR 2.4.7 requires the FST at initialization. The loader checks for
it first to prevent the vendor initializer from dereferencing a failed model creation.

`xiaozhi_custom_wake.c` loads the verified model into PSRAM with one catalog at a time.
The worker destroys the engine before releasing the catalog and buffer. Detection requires command
ID 1 and the upstream 0.20 threshold. Detection and timeout clear MultiNet state
without the unsafe WakeNet clean hook. The mono 16 kHz microphone path sends no idle
audio upstream and adds no echo cancellation or noise suppression.

`prepare_custom_wake_model.py` verifies the pinned identity and builds
`build/<variant>/xiaozhi-custom-wake.bin` for `panel10`, `panel86-v1` and `panel86-v3`.
Packaging copies it unchanged to `betta86-ha-panel-<version>-<variant>.wake-model.bin`.
Authenticated `GET /api/xiaozhi/wake-model` reports status. Authenticated PUT accepts up to 32 KiB
per chunk with `X-Model-Offset`. It uses a temporary file, final SHA256 verification, immutable rename and a 1 MiB reserve.
Boot rechecks the model before inference. Partitions stay unchanged.

Install local builds with the editor file picker or the CLI.

```sh
python tools/install_custom_wake_model.py --url http://<panel-ip> --install
```

The installer leaves the microphone and preferences unchanged. Custom words still
require physical speech trials even after host checks and engine readiness.

### COM24 wake trials, 2026-10-31

The first trial exposed the missing seed FST. Crash report `679ce109` (ELF `997410f33`)
was archived and retained on the panel. The corrected resource initialized and passed
subsequent checks without a new report. The editor banner can still refer to that crash.

The Waveshare 10.1-inch panel ran ELF `db2854d06` with resource SHA256 prefix
`2edad3a5633b`. Serial readback matched the application. OTA was valid and
`ni hao xiao bei` survived restart. Browser save/reload, wake disable/re-enable,
all three presets, invalid syntax and MultiNet rejection preserved expected settings,
layout and unrelated preferences. The device logged a custom wake hit, recognized a
time query, received the answer and resumed local detection after inactivity.
Xiaozhi stack low-water was 6,912 bytes, minimum internal heap 138,948 bytes and free
PSRAM 3,731,896 bytes. These measurements cover only this Panel10 dialogue.

Despite recorded hits the owner reported several seconds of latency at threshold
0.90. The follow-up used 0.20 and logged detection, UI and listening milestones.
`loud_age_ms` tracks time since a microphone peak of at least 256. This energy
marker identifies neither a speech endpoint nor end-to-end acoustic latency.

Follow-up ELF `2b71290cc` (stamp `2026-10-31 12:29:30`) reached valid OTA on the same
panel. Four trials measured 81–205 ms from local detection to the UI show call and
815–916 ms to listening. A host regression accepts the first score of 0.319 and
rejects low scores, wrong IDs and missing results. The UI lifecycle regression passed.
Software timing excludes physical display onset. The owner separately confirmed
noticeably faster dialogue display within about one second of finishing "ni hao xiao bei".
