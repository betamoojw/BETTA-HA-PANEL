# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Check the exact release asset set and the identities of the shipped ESP images."""
import argparse
from functools import reduce
import hashlib
import json
from operator import xor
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
S3_BOOT_LIMIT = 0x8000  # The S3 partition table begins here.
S3_FLASH_MODES = {'qio': 0, 'qout': 1, 'dio': 2, 'dout': 3}
S3_FLASH_FREQS = {'40m': 0, '26m': 1, '20m': 2, '80m': 15}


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


def s3_bootloader(data, asset, *, merged=False):
    """Verify an unsigned ESP-IDF S3 bootloader and strip only Factory gap padding."""
    if (not 24 <= len(data) <= S3_BOOT_LIMIT or data[0] != 0xE9 or data[12:14] != b'\x09\x00'
            or not 1 <= data[1] <= 16 or data[23] != 1):
        raise ValueError(f'{asset}: invalid S3 bootloader header')
    if data[2] not in S3_FLASH_MODES.values() or (data[3] & 0x0F) not in S3_FLASH_FREQS.values():
        raise ValueError(f'{asset}: invalid S3 bootloader flash parameters')

    offset, checksum = 24, 0xEF
    for _ in range(data[1]):
        if offset + 8 > len(data):
            raise ValueError(f'{asset}: truncated bootloader segment header')
        _, size = struct.unpack_from('<II', data, offset)
        offset += 8
        if size % 4 or offset + size > len(data):
            raise ValueError(f'{asset}: invalid bootloader segment length')
        checksum = reduce(xor, data[offset:offset + size], checksum)
        offset += size
    if offset == 24 + 8 * data[1]:
        raise ValueError(f'{asset}: empty bootloader')

    # The XOR of the segment payloads occupies the final byte of a 16-byte block.
    digest_at = (offset // 16 + 1) * 16
    end = digest_at + 32
    if end > len(data) or data[digest_at - 1] != checksum:
        raise ValueError(f'{asset}: missing or invalid bootloader checksum')
    if hashlib.sha256(data[:digest_at]).digest() != data[digest_at:end]:
        raise ValueError(f'{asset}: invalid bootloader digest')
    if len(data) != end and (not merged or data[end:] != b'\xff' * (len(data) - end)):
        raise ValueError(f'{asset}: unexpected data after the bootloader')
    return data[:end]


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
    if s3:
        boot = s3_bootloader(factory[:S3_BOOT_LIMIT], factory_name, merged=True)
    app_offset, slot_size = check_partitions(factory, flash_mb, factory_name, s3=s3)
    if len(app) > slot_size or factory[app_offset:app_offset + len(app)] != app:
        raise ValueError(f'{factory_name}: ota_0 does not contain the matching OTA image')
    if s3 and len(factory) != app_offset + len(app):
        raise ValueError(f'{factory_name}: unexpected data after the ota_0 application')
    return app, boot


def check_s3_config(build, variant):
    """Check IDF's effective configuration and the corresponding compiler macros."""
    config = json.loads((build / 'config/sdkconfig.json').read_text(encoding='utf-8'))
    if not isinstance(config, dict):
        raise ValueError(f'{variant}: invalid sdkconfig.json')
    mode = config.get('ESPTOOLPY_FLASHMODE')
    freq = config.get('ESPTOOLPY_FLASHFREQ')
    if not isinstance(mode, str) or mode not in S3_FLASH_MODES:
        raise ValueError(f'{variant}: invalid CONFIG_ESPTOOLPY_FLASHMODE')
    if not isinstance(freq, str) or freq not in S3_FLASH_FREQS:
        raise ValueError(f'{variant}: invalid CONFIG_ESPTOOLPY_FLASHFREQ')
    ws4 = variant == 'panels3-ws4'
    expected = {
        'IDF_TARGET': 'esp32s3',
        'APP_PANEL_VARIANT_S3_480': True,
        'APP_PANEL_S3_WS4': ws4,
        'ESPTOOLPY_FLASHSIZE_16MB': True,
        'ESPTOOLPY_FLASHMODE': mode,
        'ESPTOOLPY_FLASHFREQ': freq,
        'PARTITION_TABLE_CUSTOM_FILENAME': 'config/partitions.panels3.csv',
        'BOOTLOADER_APP_ROLLBACK_ENABLE': True,
        'SPIRAM_BOOT_INIT': True,
        'SPIRAM_MODE_OCT': True,
        'SPIRAM_SPEED_80M': True,
        'SPIRAM_XIP_FROM_PSRAM': True,
        'SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY': True,
        'ESP_WIFI_CSI_ENABLED': True,
        'ESP_SYSTEM_EVENT_TASK_STACK_SIZE': 4096,
        'ESP_CONSOLE_USB_SERIAL_JTAG': ws4,
        'ESP_CONSOLE_UART_DEFAULT': not ws4,
        'LCD_RGB_ISR_IRAM_SAFE': True,
        'LCD_RGB_RESTART_IN_VSYNC': False,
    }
    for key, value in expected.items():
        actual = config.get(key)
        if type(actual) is not type(value) or actual != value:
            raise ValueError(f'{variant}: expected CONFIG_{key}={value}, got {actual}')
    for key in ('APP_WS4_RGB_DIAGNOSTICS', 'ESP_HOSTED', 'APP_FEATURE_VOICE_ASSISTANT'):
        if config.get(key):
            raise ValueError(f'{variant}: disable CONFIG_{key} for release')
        expected[key] = False

    # Kconfig omits disabled booleans from the C header and emits enabled ones as 1.
    header = (build / 'config/sdkconfig.h').read_text(encoding='utf-8')
    defines = {}
    for line in header.splitlines():
        if line.startswith('#define CONFIG_'):
            key, _, value = line.removeprefix('#define CONFIG_').partition(' ')
            defines[key] = value.strip()
    for key, value in expected.items():
        literal = None if value is False else '1' if value is True else json.dumps(value)
        if defines.get(key) != literal:
            raise ValueError(f'{variant}: sdkconfig.h disagrees with sdkconfig.json for CONFIG_{key}')
    return bytes((S3_FLASH_MODES[mode], 0x40 | S3_FLASH_FREQS[freq]))


def check_s3_build(build, variant, version, app, boot):
    """Match the checked profile, bootloader, application and ELF to the packaged bytes."""
    flash_params = check_s3_config(build, variant)
    source = build / 'bootloader/bootloader.bin'
    local = s3_bootloader(source.read_bytes(), source)
    # esptool merge-bin rewrites only SPI bytes 2 and 3 and the appended digest.
    # Validate both digests independently and allow only the configured SPI values.
    if boot[2:4] != flash_params:
        raise ValueError(f'{variant}: bootloader flash parameters disagree with sdkconfig')
    if boot[:2] != local[:2] or boot[4:-32] != local[4:-32]:
        raise ValueError(f'{variant}: packaged bootloader differs from {source}')
    project = VARIANTS[variant][0]
    metadata = json.loads((build / 'project_description.json').read_text(encoding='utf-8'))
    expected = {
        'target': 'esp32s3', 'project_name': project, 'project_version': version,
        'app_bin': f'{project}.bin', 'app_elf': f'{project}.elf',
    }
    if not isinstance(metadata, dict) or any(metadata.get(key) != value for key, value in expected.items()):
        raise ValueError(f'{variant}: project_description.json must describe {project} {version} for esp32s3')
    # Use local filenames only. Archived build directories retain their original
    # absolute paths in project_description.json after relocation.
    binary = build / expected['app_bin']
    elf = build / expected['app_elf']
    if binary.read_bytes() != app:
        raise ValueError(f'{variant}: packaged OTA differs from {binary}')
    with elf.open('rb') as f:
        # esp_app_desc_t.app_elf_sha256 is 144 bytes into the first segment.
        if hashlib.file_digest(f, 'sha256').digest() != app[176:208]:
            raise ValueError(f'{variant}: OTA ELF SHA-256 does not match {elf}')
    if (build / 'config/sdkconfig.h').stat().st_mtime_ns > elf.stat().st_mtime_ns:
        raise ValueError(f'{variant}: sdkconfig.h is newer than the ELF, rebuild before packaging')
    # Timestamps can change when restoring a cache. A mutually consistent old
    # ELF and BIN must still match the compiler header of this build.
    digest = hashlib.sha256((build / 'config/sdkconfig.h').read_bytes()).hexdigest()
    marker = b'BETTA-S3-CONFIG:' + digest.encode('ascii') + b'\0'
    if marker not in app or marker not in elf.read_bytes():
        raise ValueError(f'{variant}: embedded sdkconfig.h digest mismatch, rebuild before packaging')
    console = 'USB Serial/JTAG' if variant == 'panels3-ws4' else 'UART'
    print(f'Verified {variant} sdkconfig: {console}, octal PSRAM 80 MHz, '
          'RGB restart at every VSYNC disabled, matching bootloader, OTA and ELF')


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
        app, boot = check_image_pair(directory, base, variant, version)
        if build_root is not None and variant in ('panels3', 'panels3-ws4'):
            check_s3_build(build_root / variant, variant, version, app, boot)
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
    parser.add_argument('--build-root', type=Path,
                        help='also verify S3 profiles, bootloaders, applications and ELFs against local IDF builds')
    args = parser.parse_args()
    try:
        check_assets(args.directory, args.version, args.variants or VARIANTS, args.build_root)
    except (ValueError, OSError, BadZipFile) as exc:
        parser.exit(1, f'{parser.prog}: {exc}\n')


if __name__ == '__main__':
    main()
