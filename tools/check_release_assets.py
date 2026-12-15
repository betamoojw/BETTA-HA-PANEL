# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Check the exact release asset set and the identities of the shipped ESP images."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
from zipfile import BadZipFile, ZipFile

VARIANTS = {
    'panel4': ('betta-ha-panel', 32),
    'panel86-v1': ('betta-ha-panel-86-v1', 32),
    'panel86-v3': ('betta-ha-panel-86-v3', 32),
    'panel10': ('betta-ha-panel-10.1', 32),
    'paneljc': ('betta-ha-panel-jc', 16),
    'paneljc-v2': ('betta-ha-panel-jc-v2', 16),
    'tab5': ('betta-ha-panel-tab5', 16),
    'panels3': ('betta-ha-panel-s3', 16),
    'panels3-ws4': ('betta-ha-panel-s3-ws4', 16),
}
VOICE_VARIANTS = {'panel10', 'panel86-v1', 'panel86-v3'}
PARTITION_ENTRY = struct.Struct('<HBBII16sI')


def check_partitions(factory, flash_mb, asset, *, s3):
    partitions = {}
    table = factory[0x8000:0x8C00]
    for offset in range(0, len(table) - 31, PARTITION_ENTRY.size):
        entry = table[offset:offset + PARTITION_ENTRY.size]
        if entry[:16] == b'\xeb\xeb' + b'\xff' * 14:
            if hashlib.md5(table[:offset], usedforsecurity=False).digest() == entry[16:]:
                break
        magic, kind, subtype, address, size, name, flags = PARTITION_ENTRY.unpack(entry)
        name = name.rstrip(b'\0')
        if magic != 0x50AA or name in partitions:
            raise ValueError(f'{asset}: invalid partition table at 0x8000')
        partitions[name] = (kind, subtype, address, size, flags)
    else:
        raise ValueError(f'{asset}: missing partition table checksum')

    expected = {
        b'ota_0': (0, 0x10, 0x20000, 0x680000, 0),
        b'ota_1': (0, 0x11, 0x6A0000, 0x680000, 0),
        b'storage': (1, 0x83, 0xD60000, (flash_mb << 20) - 0xD60000, 0),
    }
    if s3:
        expected.update({
            b'nvs': (1, 2, 0x9000, 0x6000, 0),
            b'otadata': (1, 0, 0xF000, 0x2000, 0),
            b'phy_init': (1, 1, 0x11000, 0x1000, 0),
            b'coredump': (1, 3, 0xD20000, 0x40000, 0),
        })
    matches = partitions == expected if s3 else expected.items() <= partitions.items()
    if not matches:
        raise ValueError(f'{asset}: partition layout does not match {flash_mb} MB release defaults')
    return expected[b'ota_0'][2:4]


def check_image_pair(directory, base, variant, version):
    project, flash_mb = VARIANTS[variant]
    s3 = variant in ('panels3', 'panels3-ws4')
    chip_id, boot_offset = (9, 0) if s3 else (18, 0x2000)
    app_name, factory_name = f'{base}.ota.bin', f'{base}.factory.bin'
    app = (directory / app_name).read_bytes()
    factory = (directory / factory_name).read_bytes()
    if len(factory) > (flash_mb << 20):
        raise ValueError(f'{factory_name}: image exceeds {flash_mb} MB flash')

    # ESP-IDF places esp_app_desc_t at the start of the first segment (24 + 8).
    if len(app) < 32 + 256 + 32 or app[0] != 0xE9 or app[32:36] != b'\x32\x54\xcd\xab':
        raise ValueError(f'{app_name}: expected a standalone ESP application image')
    if int.from_bytes(app[12:14], 'little') != chip_id:
        raise ValueError(f'{app_name}: wrong application chip ID (expected {chip_id})')
    if app[48:80].split(b'\0', 1)[0] != version.encode() or app[80:112].split(b'\0', 1)[0] != project.encode():
        raise ValueError(f'{app_name}: application must report {project} {version}')
    if app[23] != 1 or hashlib.sha256(app[:-32]).digest() != app[-32:]:
        raise ValueError(f'{app_name}: invalid application image digest')

    boot = factory[boot_offset:boot_offset + 24]
    if len(boot) != 24 or boot[0] != 0xE9 or int.from_bytes(boot[12:14], 'little') != chip_id:
        raise ValueError(f'{factory_name}: expected chip ID {chip_id} bootloader at {boot_offset:#x}')
    if boot[3] >> 4 != {16: 4, 32: 5}[flash_mb]:
        raise ValueError(f'{factory_name}: bootloader does not declare {flash_mb} MB flash')
    app_offset, slot_size = check_partitions(factory, flash_mb, factory_name, s3=s3)
    if len(app) > slot_size or factory[app_offset:app_offset + len(app)] != app:
        raise ValueError(f'{factory_name}: ota_0 does not contain the matching OTA image')
    if s3 and len(factory) != app_offset + len(app):
        raise ValueError(f'{factory_name}: unexpected data after the ota_0 application')


def check_s3_config(build, variant):
    """Check IDF's effective configuration after the last reconfigure."""
    config = json.loads((build / 'config/sdkconfig.json').read_text(encoding='utf-8'))
    ws4 = variant == 'panels3-ws4'
    expected = {
        'IDF_TARGET': 'esp32s3',
        'APP_PANEL_VARIANT_S3_480': True,
        'APP_PANEL_S3_WS4': ws4,
        'ESPTOOLPY_FLASHSIZE_16MB': True,
        'PARTITION_TABLE_CUSTOM_FILENAME': 'config/partitions.panels3.csv',
        'BOOTLOADER_APP_ROLLBACK_ENABLE': True,
        'SPIRAM_BOOT_INIT': True,
        'SPIRAM_MODE_OCT': True,
        'SPIRAM_SPEED_80M': True,
        'SPIRAM_XIP_FROM_PSRAM': True,
        'SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY': ws4,
        'ESP_CONSOLE_USB_SERIAL_JTAG': ws4,
        'ESP_CONSOLE_UART_DEFAULT': not ws4,
        'LCD_RGB_ISR_IRAM_SAFE': True,
        'LCD_RGB_RESTART_IN_VSYNC': False,
    }
    for key, value in expected.items():
        if config.get(key) != value:
            raise ValueError(f'{variant}: expected CONFIG_{key}={value}, got {config.get(key)}')
    for key in ('APP_WS4_RGB_DIAGNOSTICS', 'ESP_HOSTED', 'APP_FEATURE_VOICE_ASSISTANT'):
        if config.get(key):
            raise ValueError(f'{variant}: disable CONFIG_{key} for release')
    console = 'USB Serial/JTAG' if ws4 else 'UART'
    print(f'Verified {variant} sdkconfig: {console}, octal PSRAM 80 MHz, RGB restart at every VSYNC disabled')


def check_assets(directory, version, variants, build_root=None):
    if not version or len(variants) != len(set(variants)) or set(variants) - VARIANTS.keys():
        raise ValueError('expected a release version and unique, supported variants')
    bases = {v: f'betta86-ha-panel-{version}-{v}' for v in variants}
    assets = {f'{base}.{kind}.bin' for base in bases.values() for kind in ('factory', 'ota')}
    voice = bases.keys() & VOICE_VARIANTS
    assets.update(f'{bases[v]}.wake-model.bin' for v in voice)
    if voice:
        assets.add('chinese-font.zip')
    expected = assets | {'SHA256SUMS'}
    actual = {p.name for p in directory.iterdir()}
    if expected != actual:
        raise ValueError(f'asset set mismatch: missing {sorted(expected - actual)}, unexpected {sorted(actual - expected)}')

    sums = []
    for name in sorted(assets):
        path = directory / name
        if not path.is_file() or path.stat().st_size == 0:
            raise ValueError(f'{name}: expected a nonempty file')
        with path.open('rb') as f:
            sums.append(f'{hashlib.file_digest(f, "sha256").hexdigest()}  {name}')
    reported = (directory / 'SHA256SUMS').read_text(encoding='ascii').splitlines()
    # Git Bash checksum tools use the binary-mode '*' marker.
    if sorted(line.replace(' *', '  ', 1) for line in reported) != sorted(sums):
        raise ValueError('SHA256SUMS does not match the release assets')
    for variant, base in bases.items():
        if build_root is not None and variant in ('panels3', 'panels3-ws4'):
            check_s3_config(build_root / variant, variant)
        check_image_pair(directory, base, variant, version)
    if voice:
        with ZipFile(directory / 'chinese-font.zip') as font:
            if sorted(font.namelist()) != ['NOTO_CJK-OFL.txt', 'noto_cjk_reply.ttf.gz'] or font.testzip() is not None:
                raise ValueError('chinese-font.zip does not contain the expected font and license')
    print(f'Verified {len(bases) * 2} firmware images, {len(voice)} wake models, '
          f'{int(bool(voice))} font ZIP and SHA256SUMS')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('version')
    parser.add_argument('directory', type=Path)
    parser.add_argument('variants', nargs='*', help='omit to require all default variants')
    parser.add_argument('--build-root', type=Path, help='also verify S3 profiles against the local IDF builds')
    args = parser.parse_args()
    try:
        check_assets(args.directory, args.version, args.variants or VARIANTS, args.build_root)
    except (ValueError, OSError, BadZipFile) as exc:
        parser.exit(1, f'{parser.prog}: {exc}\n')


if __name__ == '__main__':
    main()
