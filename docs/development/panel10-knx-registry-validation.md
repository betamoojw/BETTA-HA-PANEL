<!-- SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723 -->

# Panel10 KNX registry capacity validation

On November 27, 2026 the Waveshare ESP32-P4-WIFI6-Touch-LCD-10.1 LCD-X on COM24
retained 512 KNX objects across a power cycle. A 513th object was rejected without
changing the registry. The trials used an isolated, host-simulated KNXnet/IP Routing peer.

## Backup and application

The original `c9d61c30` firmware had 76 objects and 10 pages with 61 widgets,
including **Light Angle** and **Power history** graphs. The administrator exported
the layout, KNX registry and state, settings, accounts, themes, camera configuration
and diagnostics. The crash inventory was empty. The first pre-write check opened an
older reference image and stopped. After restart the application and ELF hashes matched
the archived `c9d61c30` build. A repeat backup rechecked the data and running application.

The first two trials each mounted a 19,529,728-byte LittleFS backup with eight files.
Each registry matched the web export byte for byte. Layouts agreed after excluding
three API-added geometry fields. None of the three pre-flash backups contained
`.grph` or `.grph.tmp` files, so individual graph history samples could not be compared.

All three COM24 writes targeted only `ota_0` at `0x20000`. Before each reset,
independent readback of all 6,815,744 bytes matched the pinned application plus
the original tail. The inactive `ota_1`, metadata (including NVS and OTA selection),
crash partition and LittleFS retained their pre-write digests.

| ESP-IDF 6.1.1 build | Application bytes | Original tail bytes |
| --- | ---: | ---: |
| Nov 26 2026 23:52:05, `bdc15576-dirty` | 6,813,520 | 2,224 |
| Nov 27 2026 20:33:45, clean `8b423afc` | 6,814,640 | 1,104 |
| Nov 27 2026 21:25:04, `53f5d07e-dirty` | 6,814,400 | 1,344 |

The first serial write covered `0x020000–0x69ffff`. The workspace image has panel stamp
**23:52:05** and ESP-IDF application descriptor time **23:31:47**.

| Artifact | SHA-256 |
| --- | --- |
| Application | `5c96f28580bf4bc9451532e2bac89de9a1a3a34457586a7b8430433f964c9e25` |
| Matching ELF | `194c7df6852f2543bf599fbe8a43c0b44479656427dd8e3b71e84c183477ee84` |
| Entire `ota_0` read back on COM24 | `74556f7bf207270a27f08b045e9254f73d0c5538a18c8649ab486e0d87c3eee4` |

In the 100.018-second recording from final reset, the bootloader selected `0x20000`
at 1.317 s. COM24 logged ELF prefix `194c7df68` at 2.791 s, HTTP startup at 22.856 s,
the original 76 objects at 24.903 s and splash closure at 25.536 s. The authenticated
API reported v0.9.2, `bdc15576-dirty`, **23:52:05**, valid `ota_0`, next `ota_1`
and idle OTA. The served editor JavaScript matched the embedded copy.

## Isolated registry

The panel and peer used `239.255.71.179:43674`. The fixture paired 512 unique IDs
with 512 unique group addresses. Only the last object, `qa_cap_511` on `30/7/255`,
allowed both reads and writes (DPT 5.001 percentage). The other 511 were read-only.

Chrome imported a 144,435-byte JSON file through the panel editor, saved it and
listed all 512 objects after reload. COM24 logged a 106,494-byte LittleFS registry
write in 1,276 ms. A routing restart preserved ID and address order. The authenticated
objects API returned 26 pages ending with 12 objects at offset 500.

- **Editor import of 513 objects.** The editor kept all 512 and displayed
  “KNX request failed: Invalid or oversized KNX configuration/value”.
- **Direct authenticated submission.** The same input returned HTTP 400 with
  `Too many KNX communication objects`. Generation 8 and routing epoch 9 held.
  The saved 106,494 bytes were identical before and after, with SHA-256
  `816d6b717d4e3166438c9fd3d0e5bb16eca92185618098d5a76e7dc44e0f6267`.
- **Binding after rejection.** The editor fetched offset 500 and saved a temporary
  slider using `qa_cap_511` for brightness command and feedback, preserving all ten pages.
- **Read and write.** The peer captured a GroupValueRead on `30/7/255`. Its
  GroupValueResponse with raw 64 appeared as 25.10% in the cache. An editor 80%
  command returned HTTP 202, then the peer captured a GroupValueWrite with raw 204.
- **Fresh feedback.** A GroupValueResponse with raw 158 yielded 61.96% in the cache
  and **62%** on the native slider and reopened editor preview.

![Panel screenshot of the bound Registry point 512 slider showing 62 percent](../img/development/panel10-knx-registry-512.png)

![Reopened editor preview of Registry point 512 showing 62 percent](../img/development/panel10-knx-registry-512-editor.png){ width="302" }

Both captures, the read and the 80% write came from the **23:52:05** session after
rejection and before restoration. A single native tap through Live Display produced
no captured write. After restoring the original registry and reinstalling the fixture,
a recorded drag and release issued 61%. The sent count rose from 2 to 3 and the peer
captured raw 156 on `30/7/255`.

With 512 objects, active routing, dashboard and web services, internal heap had
138,155 bytes free and an 83,968-byte largest block. This run covered browser reload
and routing restart. The [later power cycle](#power-cycle-with-512-stored-objects)
tested startup with 512 objects already stored.

## Restoration

Every trial restored routing with 76 objects and the original layout. In the first two
trials both exports matched their pre-flash copies byte for byte.

| Export | SHA-256 |
| --- | --- |
| Layout | `b14c3c3dc9adb56498241a024326ff785485a2196237b0f7d967de137043f196` |
| Registry | `07ed6611a32e06e4f52dd65c094b4b1192e9dece712d63a578d8981b86bc1b4b` |

Both graphs kept their bindings. Accounts, themes, cameras, languages and saved settings
matched. Anonymous layout access returned HTTP 401 after sign-out. The first two trials
also confirmed both graph IDs, English, Glow, Asia/Shanghai, 12-hour time, flip clock
and 23:00 night start. Only live time and Wi-Fi signal differed in those settings exports.
The first trial ended at uptime 381 s on boot 266 (264 before testing, 265 after the stop).

## Local pre-commit checks

- The production parser accepted the archived 76 objects, 128 in the old format and fixtures of
  352 and 512. In a 352-object replacement, feedback reached two aliases at opposite ends of
  the file and the objects API preserved order.
- The native service loaded 512 objects from simulated storage. Allocation failure
  at each step of the final two-object page, including a composite value and widget
  roles, returned an error and freed all page allocations. A subsequent read succeeded.
  The browser rejected a short final page and accepted a complete retry.
- Isolated Chromium downloaded a 512-object backup from a synthetic dashboard
  without an active custom theme. Restoring 513 over 128 failed on the first write
  and preserved the registry. Restoring 512 and reloading reproduced every object in
  order. A legacy backup without KNX kept all 512.

All 13 CTest cases, 696 editor tests and 19 local-server tests passed. Panel10 SDL
passed 273 KNX and 388 general control checks. Allocation failure and full-backup
restore ran on the host. Only the **23:52:05** image had run on COM24 at this review.

Both local builds used ESP-IDF 6.1.1 and reviewed changes on `a76324f`. In an isolated
`panels3` checkout the component manager reproduced the pending lock from the tracked
lock, updating the IDF entry and four graphics or compression libraries. KNX transport
kept its component hash and pinned revision `19059496`.

| Image | Application bytes | Smallest application partition | Free bytes |
| --- | ---: | ---: | ---: |
| Panel10, COM24 at 23:52:05 | 6,813,520 | 6,815,744 | 2,224 |
| Panel10, local Nov 27 at 19:52:10 | 6,814,032 | 6,815,744 | 1,712 |
| PanelS3, local Nov 27 at 19:46:33 | 4,645,888 | 6,815,744 | 2,169,856 |

## Cold-start and backup-restore follow-up for `8b423af`

The November 27 follow-up began on boot 266 with **23:52:05** in `ota_0`.
Chrome's 62,731-byte panel backup matched individual exports of the layout (10 pages,
61 widgets), 76-object registry, settings and cameras. The crash inventory was empty.
Event times use the recording host's clock (UTC+8).

### Application readback

The clean **20:33:45** image's embedded C6 3.1.0 adapter decompressed to the reference
SHA-256. Old application, metadata, crash partition and LittleFS backups matched device
digests. Readback included the original 1,104 tail bytes.

| Artifact | SHA-256 |
| --- | --- |
| Application | `99bb6e6eb9a8bbc39d8fd67a6cbe1d3e5cc44b9fca9808461a84712856fc75cc` |
| ELF matched by the application descriptor | `eb4f7133ca8322cf86d81252d085708446f8a0105d534af68fabd7c356a635d3` |
| Entire `ota_0` read back on COM24 | `cf7aecde70254a1f43943cc87c27e0cbdc007f6547bac9ea75cffd4e0e09f5d3` |

COM24 logged bootloader selection of `0x20000` at 1.318 s from reset, the matching
ELF prefix at 2.791 s, 76 objects at 20.376 s and splash closure at 21.018 s.
The authenticated API identified boot 267, v0.9.2, `8b423afc`, **20:33:45**,
valid `ota_0`, next `ota_1` and idle OTA.

### Power cycle with 512 stored objects

The panel editor saved the isolated fixture and listed all 512 objects after reload.
COM24 logged 106,494 bytes written in 1,178 ms. Before power removal the objects API
returned 26 ordered pages ending with `qa_cap_511` at `30/7/255`.

Power was disconnected for at least ten seconds. Sampled outages including startup
lasted 16.501 s for COM24 and 32.783 s for HTTP. Boot 267 advanced to **268** with
reason `power-on`. COM24 logged `Configuration: valid, objects=512, enabled=1`.
Bootloader, running version and OTA state confirmed the verified `ota_0` image.

Before any post-boot registry write, the authenticated registry API returned the same 106,494 bytes
(SHA-256 `816d6b717d4e3166438c9fd3d0e5bb16eca92185618098d5a76e7dc44e0f6267`).
All 512 IDs and addresses remained ordered across 26 pages at generation 1, routing
epoch 1. Offset 500 returned 12 objects. Point 512 was readable and writable without
cached feedback.

The editor appended a temporary page to the ten originals and bound both slider roles
to `qa_cap_511` (DPT 5.001). The peer captured a GroupValueRead on `30/7/255` and
replied with raw 64 (25.10%). KNX settings queued 80% (HTTP 202), then the peer
captured a GroupValueWrite with raw 204. A native Live Display drag produced raw 156
(61%) and raised the panel's sent count from 2 to 3.

### Oversized backup and restoration

A host logging error after the drag triggered restoration of the 76 objects and original
layout. Both later attempts on boot **268** reloaded the same 512 objects and rebound
the slider. The first returned HTTP 400 at 20:52:12. The browser timed out waiting for
the specific reason in the visible message. Cleanup restored the original registry and layout.

Before the final attempt, simulated feedback of raw 158 yielded 61.96% on the panel
and **62%** in both the LVGL screenshot and web preview. Chrome downloaded a full
backup. Only object 513 was added to a copy. Confirming **Restore** sent one write,
`PUT /api/knx/config`. At 20:55:15 COM24 recorded HTTP 400 with
`Too many KNX communication objects`. The editor showed only
“Backup failed: Request failed. Check the connection and try again.”

The registry and slider layout immediately matched their pre-restore exports byte for
byte at generation 5, routing epoch 9. In the same session the peer captured raw 0
and the panel accepted 0% feedback. The next GroupValueRead received raw 158,
again 61.96% in the object API.

After [restoration](#restoration), boot 268 reported valid `ota_0`, idle OTA and no retained crashes at 417 s uptime.

## Local verification of the backup limit message, November 27, 2026

On `8b423afc` the editor prefixed the HTTP 400 reason with the request path.
Its translation filter then substituted the generic connection error. The revision
checks backups before confirmation and recognizes the KNX endpoint's capacity error.

Chrome 158 on Windows loaded the revised image's embedded HTML, CSS and JavaScript
with a local API, 512 synthetic objects and a slider bound to the last one.

- A 513-object backup with KNX disabled and an empty layout showed the 512-object
  limit in all seven built-in languages with zero confirmations or writes. Registry,
  enable setting and layout exports stayed identical, even after a direct oversized PUT (HTTP 400).
- After rejection the web test sent 80% and a read to object 512. The KNX settings cache
  showed independent feedback of 62 (DPT 5.001). Separately, the native production
  worker rejected 513, sent off to `1/1/255` and accepted a fresh false response
  from a simulated peer. Both transports were local.

Build-time checks passed 698 web tests, 13 native CTest cases and 19 local API tests.
Pre-commit passed 699 web tests including pending language autosave, plus the same
13 native and 19 API tests. The **21:25:04** `panel10` image left 1,344 bytes per
slot (previous local 1,712, clean COM24 1,104). Checks verified the application,
matching ELF digest and embedded C6 3.1.0 adapter. Application SHA-256 was
`6c31bd63843ebc43a258f220197f6cf25f13c6dac9d4556e2e89cc4ba886f1f0`.

## COM24 restore limit in English and Simplified Chinese, November 27, 2026

The 62,731-byte editor backup matched independent exports. COM24 verified the old
application, metadata, crash partition and 19,529,728-byte LittleFS. Full-slot
readback of **21:25:04** plus the original 1,344 tail bytes had SHA-256
`21e6e56d5b6e27d479d9392c9f04253003c8ee1f9fc66e05f240764780175852`.
The 367.1-second capture showed one boot at the expected address with ELF prefix
`b0f5d0657`. Boot 269 reported `53f5d07e-dirty`, valid `ota_0` and idle OTA.

Chrome loaded the panel editor. Both **Restore backup** clicks used the same download
with only object 513 appended. Neither produced a confirmation or write through readback.
An earlier trace included a language autosave. In the completed run (UTC+8) the
Chinese `PUT /api/settings` finished at 21:48:58.547, restore ran from 21:49:00.931
to 21:49:02.988 and the return to English finished at 21:49:03.606. Both saves returned HTTP 200.

| Editor language | Visible restore message | Next write on object 512 | Next read reply |
| --- | --- | --- | --- |
| English | A KNX registry supports at most 512 communication objects. | 80% (raw 204) | Raw 158 (61.96%) |
| Simplified Chinese | KNX 注册表最多支持 512 个通信对象。 | 0% (raw 0) | Raw 64 (25.10%) |

Both refusals left the layout and 512-object registry byte-identical at generation 6,
routing epoch 11. The peer captured each write and read on `30/7/255`. The API showed
both independent replies as live feedback. After restoration all 10 pages and 61 widgets
matched the pre-flash layout. Only the live clock advanced in settings.
The [clean 5ca8249 build](panel10-knx-backup-restore-validation.md) has a separate COM24 record.
