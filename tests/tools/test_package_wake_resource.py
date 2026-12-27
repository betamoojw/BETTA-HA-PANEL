# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Offline release packaging regressions with synthetic ESP-IDF build outputs."""
import csv
from functools import reduce
import gzip
import hashlib
import json
from operator import xor
import os
from pathlib import Path
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools'))
from check_release_assets import check_assets, check_s3_config

BASH = shutil.which('bash')
VOICE_VARIANTS = ('panel10', 'panel86-v1', 'panel86-v3')
PROJECTS = {
    'panel4': 'betta-ha-panel',
    'panel86-v1': 'betta-ha-panel-86-v1',
    'panel86-v3': 'betta-ha-panel-86-v3',
    'panel10': 'betta-ha-panel-10.1',
    'paneljc': 'betta-ha-panel-jc',
    'paneljc-v2': 'betta-ha-panel-jc-v2',
    'tab5': 'betta-ha-panel-tab5',
    'panels3': 'betta-ha-panel-s3',
    'panels3-ws4': 'betta-ha-panel-s3-ws4',
}
PARTITIONS = {'paneljc': '.paneljc', 'paneljc-v2': '.paneljc', 'tab5': '.tab5', 'panels3': '.panels3', 'panels3-ws4': '.panels3'}
VERSION = 'v0.9.2'
FONT_ZIP = 'chinese-font.zip'
FONT_NAME = 'noto_cjk_reply.ttf.gz'


def s3_config(variant):
    ws4 = variant == 'panels3-ws4'
    return {
        'IDF_TARGET': 'esp32s3', 'APP_PANEL_VARIANT_S3_480': True, 'APP_PANEL_S3_WS4': ws4,
        'ESPTOOLPY_FLASHSIZE_16MB': True, 'PARTITION_TABLE_CUSTOM_FILENAME': 'config/partitions.panels3.csv',
        'ESPTOOLPY_FLASHMODE': 'dio', 'ESPTOOLPY_FLASHFREQ': '80m',
        'BOOTLOADER_APP_ROLLBACK_ENABLE': True, 'SPIRAM_BOOT_INIT': True,
        'ESP_CONSOLE_USB_SERIAL_JTAG': ws4, 'ESP_CONSOLE_UART_DEFAULT': not ws4,
        'SPIRAM_MODE_OCT': True, 'SPIRAM_SPEED_80M': True, 'SPIRAM_XIP_FROM_PSRAM': True,
        'SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY': True, 'ESP_WIFI_CSI_ENABLED': True,
        'ESP_SYSTEM_EVENT_TASK_STACK_SIZE': 4096, 'LCD_RGB_ISR_IRAM_SAFE': True,
        'LCD_RGB_RESTART_IN_VSYNC': False,
    }


def write_s3_config(build, variant):
    directory = build / 'config'
    directory.mkdir(exist_ok=True)
    config = s3_config(variant)
    (directory / 'sdkconfig.json').write_text(json.dumps(config), encoding='utf-8')
    header = ''.join(f'#define CONFIG_{key} {1 if value is True else json.dumps(value)}\n'
                     for key, value in config.items() if value is not False)
    (directory / 'sdkconfig.h').write_text(header, encoding='utf-8')


def write_build(build, variant, *, elf=b'synthetic ELF'):
    project = PROJECTS[variant]
    s3 = variant in ('panels3', 'panels3-ws4')
    if s3:
        write_s3_config(build, variant)
        (build / 'bootloader').mkdir(exist_ok=True)
        (build / 'bootloader/bootloader.bin').write_bytes(esp_image(9))
        digest = hashlib.sha256((build / 'config/sdkconfig.h').read_bytes()).hexdigest()
        marker = b'BETTA-S3-CONFIG:' + digest.encode('ascii') + b'\0'
        elf += marker
    (build / 'project_description.json').write_text(json.dumps({
        'project_version': VERSION, 'target': 'esp32s3' if s3 else 'esp32p4',
        'project_name': project, 'app_bin': f'{project}.bin', 'app_elf': f'{project}.elf',
    }), encoding='utf-8')
    (build / f'{project}.elf').write_bytes(elf)
    image = esp_image(9 if s3 else 18, project, flash_mb=16 if variant in PARTITIONS else 32,
                      elf=elf, extra=marker if s3 else b'')
    (build / f'{project}.bin').write_bytes(image)
    return image


def write_s3_assets(output, variant, app, boot):
    base = f'betta86-ha-panel-{VERSION}-{variant}'
    (output / f'{base}.ota.bin').write_bytes(app)
    factory = boot.ljust(0x8000, b'\xff') + partition_table(variant)
    (output / f'{base}.factory.bin').write_bytes(factory.ljust(0x20000, b'\xff') + app)
    sums = ''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n'
                   for p in output.glob('*.bin'))
    (output / 'SHA256SUMS').write_text(sums, encoding='ascii')


class S3ReleaseConfigTests(unittest.TestCase):
    def test_both_release_profiles_require_csi_and_the_event_stack_preset(self):
        with tempfile.TemporaryDirectory(prefix='betta-s3-release-') as tmp:
            build = Path(tmp)
            path = build / 'config/sdkconfig.json'
            for variant in ('panels3', 'panels3-ws4'):
                config = s3_config(variant)
                write_s3_config(build, variant)
                check_s3_config(build, variant)
                for key, value in (('ESP_WIFI_CSI_ENABLED', False), ('ESP_WIFI_CSI_ENABLED', None),
                                   ('ESP_SYSTEM_EVENT_TASK_STACK_SIZE', 2304)):
                    with self.subTest(variant=variant, key=key, value=value):
                        stale = config.copy()
                        if value is None:
                            del stale[key]
                        else:
                            stale[key] = value
                        path.write_text(json.dumps(stale), encoding='utf-8')
                        with self.assertRaisesRegex(ValueError, f'CONFIG_{key}'):
                            check_s3_config(build, variant)

    def test_release_requires_matching_local_build_even_at_the_same_version(self):
        for variant in ('panels3', 'panels3-ws4'):
            with self.subTest(variant=variant), tempfile.TemporaryDirectory(prefix='betta-s3-release-') as tmp:
                root = Path(tmp)
                output = root / 'dist'
                output.mkdir()
                build = root / variant
                build.mkdir()
                project = PROJECTS[variant]
                image = write_build(build, variant)
                write_s3_assets(output, variant, image, esp_image(9))
                check_assets(output, VERSION, [variant], root)
                # Restore a different compiler header beside an otherwise
                # matching pair. Preserve the original mtime as a cache may.
                header = build / 'config/sdkconfig.h'
                timestamp = header.stat().st_mtime_ns
                header.write_bytes(header.read_bytes() + b'#define CONFIG_OTHER_SETTING 1\n')
                os.utime(header, ns=(timestamp, timestamp))
                with self.assertRaisesRegex(ValueError, 'embedded sdkconfig.h digest mismatch'):
                    check_assets(output, VERSION, [variant], root)
                write_build(build, variant, elf=b'another valid build')
                check_assets(output, VERSION, [variant])  # Merged CI assets have no local builds.
                with self.assertRaisesRegex(ValueError, 'packaged OTA differs'):
                    check_assets(output, VERSION, [variant], root)
                (build / f'{project}.bin').write_bytes(image)
                with self.assertRaisesRegex(ValueError, 'ELF SHA-256'):
                    check_assets(output, VERSION, [variant], root)
                write_build(build, variant)
                header = build / 'config/sdkconfig.h'
                elf_time = (build / f'{project}.elf').stat().st_mtime_ns
                os.utime(header, ns=(elf_time, elf_time + 5_000_000_000))
                with self.assertRaisesRegex(ValueError, 'newer than the ELF'):
                    check_assets(output, VERSION, [variant], root)
                header.write_text(header.read_text().replace('4096', '2304'), encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'sdkconfig.h.*CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE'):
                    check_assets(output, VERSION, [variant], root)
                write_build(build, variant)
                metadata = build / 'project_description.json'
                metadata.write_text(metadata.read_text().replace(f'{project}.bin', '../other.bin'), encoding='utf-8')
                with self.assertRaisesRegex(ValueError, 'project_description.json'):
                    check_assets(output, VERSION, [variant], root)

    def test_factory_requires_a_complete_s3_bootloader_even_without_build_root(self):
        variant = 'panels3'
        with tempfile.TemporaryDirectory(prefix='betta-s3-boot-') as tmp:
            root = Path(tmp)
            build = root / variant
            build.mkdir()
            output = root / 'dist'
            output.mkdir()
            app = write_build(build, variant)
            boot = esp_image(9, second_segment=b'abcd')
            # Keep the digest correct after damaging the XOR checksum.
            bad_xor = boot[:-33] + bytes([boot[-33] ^ 1])
            bad_xor += hashlib.sha256(bad_xor).digest()
            for broken, error in (
                (boot[:24], 'segment length'),
                (boot[:1] + b'\x11' + boot[2:], 'bootloader header'),
                (boot[:23] + b'\0' + boot[24:], 'bootloader header'),
                (boot[:28] + struct.pack('<I', 35) + boot[32:], 'segment length'),
                (boot[:28] + struct.pack('<I', 0x8000) + boot[32:], 'segment length'),
                (boot[:68] + struct.pack('<I', 0x8000) + boot[72:], 'segment length'),
                (bad_xor, 'bootloader checksum'),
                (boot[:-32], 'bootloader digest'),
                (boot[:-1] + bytes([boot[-1] ^ 1]), 'bootloader digest'),
                (boot + b'\x00', 'unexpected data after the bootloader'),
            ):
                with self.subTest(error=error, length=len(broken)):
                    write_s3_assets(output, variant, app, broken)
                    with self.assertRaisesRegex(ValueError, error):
                        check_assets(output, VERSION, [variant])

    def test_local_bootloader_match_allows_only_esptool_flash_header_updates(self):
        def reheader(boot, params):
            updated = boot[:2] + params + boot[4:-32]
            return updated + hashlib.sha256(updated).digest()

        for variant in ('panels3', 'panels3-ws4'):
            with self.subTest(variant=variant), tempfile.TemporaryDirectory(prefix='betta-s3-boot-') as tmp:
                root = Path(tmp)
                output = root / 'dist'
                output.mkdir()
                build = root / variant
                build.mkdir()
                app = write_build(build, variant)
                source = build / 'bootloader/bootloader.bin'
                boot = esp_image(9, extra=b'ABCD')
                # The merged flash parameters are DIO, 16 MiB and 80 MHz.
                source.write_bytes(reheader(boot, b'\x00\x30'))
                write_s3_assets(output, variant, app, boot)
                check_assets(output, VERSION, [variant], root)
                write_s3_assets(output, variant, app, reheader(boot, b'\x02\x40'))
                with self.assertRaisesRegex(ValueError, 'flash parameters disagree'):
                    check_assets(output, VERSION, [variant], root)
                # A different, independently valid image of the same length and chip.
                write_s3_assets(output, variant, app, esp_image(9, extra=b'DCBA'))
                check_assets(output, VERSION, [variant])
                with self.assertRaisesRegex(ValueError, 'packaged bootloader differs'):
                    check_assets(output, VERSION, [variant], root)
                write_s3_assets(output, variant, app, boot)
                source.write_bytes(boot[:-1] + bytes([boot[-1] ^ 1]))
                with self.assertRaisesRegex(ValueError, 'bootloader digest'):
                    check_assets(output, VERSION, [variant], root)


def esp_image(chip, project=None, *, version=VERSION, flash_mb=16, elf=b'synthetic ELF', extra=b'', second_segment=b''):
    header = bytearray(24)
    header[0:2] = b'\xe9\x01'
    header[2] = 2
    header[3] = ((4 if flash_mb == 16 else 5) << 4) | 15
    header[12:14] = chip.to_bytes(2, 'little')
    header[23] = 1
    data = (struct.pack('<I12x32s32s64x32s80x', 0xABCD5432, version.encode(), project.encode(), hashlib.sha256(elf).digest())
            if project else bytes(32))
    data += extra
    image = header + struct.pack('<II', 0x3C000020 if chip == 9 else 0x40000020, len(data)) + data
    if second_segment:
        image[1] = 2
        image += struct.pack('<II', 0x403C8700, len(second_segment)) + second_segment
    image += bytes(15 - len(image) % 16) + bytes([reduce(xor, data + second_segment, 0xEF)])
    return bytes(image) + hashlib.sha256(image).digest()


def partition_table(variant, *, legacy=False):
    types = {'app': 0, 'data': 1}
    subtypes = {'ota_0': 0x10, 'ota_1': 0x11, 'ota': 0, 'factory': 0, 'phy': 1, 'nvs': 2, 'coredump': 3, 'littlefs': 0x83}
    config = ROOT / 'config' / f'partitions{PARTITIONS.get(variant, "")}.csv'
    with config.open(encoding='utf-8') as f:
        rows = list(csv.reader(line for line in f if not line.startswith('#')))
    if legacy:
        # Upstream v0.8.2 (420df764), partitions.s3.csv.
        rows = rows[:3] + list(csv.reader([
            'factory,app,factory,0x20000,0x400000,',
            'ota_0,app,ota_0,0x420000,0x400000,',
            'ota_1,app,ota_1,0x820000,0x400000,',
            'storage,data,littlefs,0xC20000,0x3E0000,',
        ]))
    entries = b''.join(
        struct.pack('<HBBII16sI', 0x50AA, types[kind.strip()], subtypes[subtype.strip()],
                    int(offset, 0), int(size, 0), name.strip().encode(), 0)
        for name, kind, subtype, offset, size, _ in rows
    )
    return (entries + b'\xeb\xeb' + b'\xff' * 14 +
            hashlib.md5(entries, usedforsecurity=False).digest()).ljust(0xC00, b'\xff')


MERGE_STUB = """#!/usr/bin/env python3
from pathlib import Path
import sys

args = Path('flash_args').read_text().splitlines()[1:]
files = {int(offset, 0): Path(name).read_bytes() for offset, name in (line.split() for line in args)}
chip = sys.argv[sys.argv.index('--chip') + 1]
assert min(files) == {'esp32p4': 0x2000, 'esp32s3': 0}[chip]
image = bytearray()
for offset, contents in sorted(files.items()):
    assert len(image) <= offset
    image.extend(b'\\xff' * (offset - len(image)) + contents)
Path(sys.argv[sys.argv.index('-o') + 1]).write_bytes(image)
"""


@unittest.skipUnless(BASH, 'Release packaging requires Bash')
class ReleasePackagingTests(unittest.TestCase):
    def package(self, models, *, corrupt_font=False, corrupt_header=False, inspect=None):
        with tempfile.TemporaryDirectory(prefix='betta-package-test-') as tmp:
            root = Path(tmp).resolve()
            scripts = root / 'scripts'; scripts.mkdir()
            script = scripts / 'package_release.sh'
            script.write_bytes((ROOT / 'scripts/package_release.sh').read_bytes())
            (root / 'tools').mkdir()
            shutil.copy(ROOT / 'tools/check_release_assets.py', root / 'tools')
            has_voice = any(v in VOICE_VARIANTS for v in models)
            if has_voice:
                shutil.copy(ROOT / 'tools/prepare_reply_font.py', root / 'tools')
                fonts = root / 'main/ui/fonts'
                fonts.mkdir(parents=True)
                for name in (FONT_NAME, 'cjk_reply_manifest.json', 'cjk_reply_resource.h', 'NOTO_CJK-OFL.txt'):
                    shutil.copy(ROOT / 'main/ui/fonts' / name, fonts)
                if corrupt_font:
                    (fonts / FONT_NAME).write_bytes(b'invalid')
                if corrupt_header:
                    header = fonts / 'cjk_reply_resource.h'
                    header.write_text(header.read_text().replace('CJK_REPLY_BYTES ', 'CJK_REPLY_BYTES 1'))
            for variant, model in models.items():
                build = root / 'build' / variant; build.mkdir(parents=True)
                project = PROJECTS[variant]
                chip, boot_offset = (9, '0x0') if variant in ('panels3', 'panels3-ws4') else (18, '0x2000')
                flash_mb = 16 if variant in PARTITIONS else 32
                write_build(build, variant)
                bootloader = 'bootloader/bootloader.bin' if chip == 9 else 'bootloader.bin'
                (build / 'flash_args').write_text(f'--flash-mode dio --flash-freq 80m --flash-size {flash_mb}MB\n'
                                                  f'{boot_offset} {bootloader}\n0x8000 partitions.bin\n'
                                                  f'0x20000 {project}.bin\n0xf000 ota-data.bin\n')
                (build / bootloader).write_bytes(esp_image(chip, flash_mb=flash_mb))
                (build / 'partitions.bin').write_bytes(partition_table(variant))
                (build / 'ota-data.bin').write_bytes(b'\xff' * 0x2000)
                if model is not None:
                    (build / 'xiaozhi-custom-wake.bin').write_bytes(model)
            # There are deliberately no managed_components or model generator.
            # Stub only the external image merger and portable SHA CLI.
            bin_dir = root / 'bin'; bin_dir.mkdir()
            helpers = {
                'python3': '#!/bin/sh\nexec ' + shlex.quote(Path(sys.executable).as_posix()) + ' "$@"\n',
                'esptool': MERGE_STUB,
                'shasum': '#!/usr/bin/env python3\nimport hashlib,sys\nfrom pathlib import Path\nfor p in sys.argv[3:]: print(hashlib.sha256(Path(p).read_bytes()).hexdigest()+" *"+p)\n',
            }
            for name, contents in helpers.items():
                helper = bin_dir / name
                helper.write_text(contents, encoding='utf-8', newline='\n'); helper.chmod(0o755)
            out = root / 'release/out' / VERSION
            self.assertTrue(out.resolve().is_relative_to(root))
            # Set PATH after Bash starts: Git Bash can reorder an inherited
            # Windows PATH and otherwise find an installed esptool first.
            launch = ('helpers=$1; '
                      'if command -v cygpath >/dev/null 2>&1; then helpers=$(cygpath -u "$helpers"); fi; '
                      'export PATH="$helpers:$PATH" PYTHON="$helpers/python3"; shift; exec bash "$@"')
            result = subprocess.run([BASH, '-c', launch, 'package-test', str(bin_dir), str(script), VERSION, *models],
                                    capture_output=True, text=True, timeout=30)
            missing = next((v for v in models if v in VOICE_VARIANTS and models[v] is None), None)
            if missing:
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(f'{missing} wake model missing', result.stderr)
                return
            if corrupt_font or corrupt_header:
                self.assertNotEqual(result.returncode, 0)
                error = 'Compressed resource checksum mismatch' if corrupt_font else 'Firmware resource identity differs'
                self.assertIn(error, result.stderr)
                self.assertFalse((out / FONT_ZIP).exists())
                return
            self.assertEqual(result.returncode, 0, result.stderr)
            for variant in models.keys() & {'panels3', 'panels3-ws4'}:
                self.assertIn(f'Verified {variant} sdkconfig:', result.stdout)
            sums = (out / 'SHA256SUMS').read_text().splitlines()
            self.assertCountEqual(sums, [f'{hashlib.sha256(p.read_bytes()).hexdigest()} *{p.name}'
                                         for p in out.iterdir() if p.name != 'SHA256SUMS'])
            for variant, model in models.items():
                artifact = out / f'betta86-ha-panel-{VERSION}-{variant}.wake-model.bin'
                if variant not in VOICE_VARIANTS:
                    self.assertFalse(artifact.exists())
                    continue
                self.assertEqual(artifact.read_bytes(), model)
            self.assertEqual([p.name for p in out.glob('*.zip')], [FONT_ZIP] if has_voice else [])
            if inspect:
                inspect(out)
            if has_voice:
                with ZipFile(out / FONT_ZIP) as archive:
                    self.assertEqual(archive.namelist(), [FONT_NAME, 'NOTO_CJK-OFL.txt'])
                    self.assertEqual(archive.getinfo(FONT_NAME).compress_type, ZIP_STORED)
                    packed = archive.read(FONT_NAME)
                    self.assertEqual(packed, (fonts / FONT_NAME).read_bytes())
                    meta = json.loads((fonts / 'cjk_reply_manifest.json').read_text())
                    self.assertEqual(hashlib.sha256(packed).hexdigest(), meta['gzip_sha256'])
                    raw = gzip.decompress(packed)
                    self.assertEqual(len(raw), meta['bytes'])
                    self.assertEqual(hashlib.sha256(raw).hexdigest(), meta['sha256'])
                    license_text = (fonts / 'NOTO_CJK-OFL.txt').read_text(encoding='utf-8')
                    self.assertEqual(archive.read('NOTO_CJK-OFL.txt'), license_text.encode('utf-8'))
                return hashlib.sha256((out / FONT_ZIP).read_bytes()).hexdigest()

    def test_finished_resource_is_copied_without_current_dependencies(self):
        shared = self.package({**{v: v.encode() for v in VOICE_VARIANTS}, 'panel4': b'stale resource'})
        self.assertEqual(shared, self.package({'panel86-v3': b'current model'}))

    def test_s3_effective_profiles(self):
        def inspect(out):
            builds = out.parents[2] / 'build'
            for variant, key in (
                ('panels3-ws4', 'LCD_RGB_RESTART_IN_VSYNC'),
                ('panels3-ws4', 'APP_PANEL_S3_WS4'),
                ('panels3-ws4', 'ESP_CONSOLE_USB_SERIAL_JTAG'),
                ('panels3-ws4', 'SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY'),
                ('panels3-ws4', 'APP_WS4_RGB_DIAGNOSTICS'),
                ('panels3-ws4', 'BOOTLOADER_APP_ROLLBACK_ENABLE'),
                ('panels3', 'APP_PANEL_S3_WS4'),
                ('panels3', 'LCD_RGB_RESTART_IN_VSYNC'),
                ('panels3', 'ESP_CONSOLE_UART_DEFAULT'),
                ('panels3', 'SPIRAM_MODE_OCT'),
                ('panels3', 'SPIRAM_ALLOW_BSS_SEG_EXTERNAL_MEMORY'),
                ('panels3', 'ESP_SYSTEM_EVENT_TASK_STACK_SIZE'),
                ('panels3', 'ESP_HOSTED'),
            ):
                with self.subTest(variant=variant, key=key):
                    path = builds / variant / 'config/sdkconfig.json'
                    config = s3_config(variant)
                    path.write_text(json.dumps({**config, key: not config.get(key)}))
                    result = subprocess.run([sys.executable, str(ROOT / 'tools/check_release_assets.py'),
                                             VERSION, str(out), 'panels3', 'panels3-ws4', '--build-root', str(builds)],
                                            text=True, capture_output=True, timeout=10)
                    path.write_text(json.dumps(config))
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(f'CONFIG_{key}', result.stderr)

        self.package({'panels3': None, 'panels3-ws4': None}, inspect=inspect)

    def test_release_workflow_and_s3_downloads(self):
        workflow = (ROOT / '.github/workflows/build.yml').read_text(encoding='utf-8')
        variants = re.search(r'variant: \[([^\]]+)\]', workflow).group(1)
        self.assertCountEqual([v.strip() for v in variants.split(',')], PROJECTS)
        self.assertIn('scripts/package_release.sh "$version" "$VARIANT"', workflow)
        guard = "git diff --exit-code HEAD -- 'dependencies.lock*'"
        after_build = workflow.split('scripts/build.sh "$VARIANT" reconfigure build', 1)[1]
        checks = after_build.split('- name: Package and verify release images', 1)[0]
        lock_check, jc = checks.split('- name: Verify JC BC6Z embedding and native C6 byte comparison', 1)
        self.assertIn(guard, lock_check)
        self.assertNotIn('if:', lock_check)
        self.assertIn("if: matrix.variant == 'paneljc' || matrix.variant == 'paneljc-v2'", jc)
        self.assertIn('run: python3 tests/tools/check_jc_c6.py "$VARIANT" "$C6_IMAGE"', jc)
        self.assertNotIn('continue-on-error', jc)
        windows = (ROOT / '.github/workflows/check.yml').read_text(encoding='utf-8')
        self.assertIn(guard, windows.split('./scripts/build.ps1 panel10 reconfigure build', 1)[1])
        self.assertNotIn('CONFIG_LCD_RGB_RESTART_IN_VSYNC', workflow)
        preview, publish = workflow.split('\n  release:\n')
        self.assertNotIn('contents: write', preview)
        self.assertNotIn('gh release create', preview)
        self.assertIn("github.ref == 'refs/heads/main' && !inputs.dry_run", publish)
        notes = subprocess.check_output([BASH, str(ROOT / 'scripts/release_body.sh'), VERSION, 'b256db1'],
                                        encoding='utf-8', timeout=10)
        for variant in ('panels3', 'panels3-ws4'):
            for kind in ('factory', 'ota'):
                self.assertEqual(notes.count(f'betta86-ha-panel-{VERSION}-{variant}.{kind}.bin'), 1)

    def test_complete_release_and_rejection_of_mislabeled_assets(self):
        def inspect(out):
            def verify(*variants):
                return subprocess.run([sys.executable, str(ROOT / 'tools/check_release_assets.py'), VERSION, str(out), *variants],
                                      capture_output=True, text=True, timeout=10)

            result = verify()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('unique', verify('panels3', 'panels3').stderr)
            self.assertIn(f'{2 * len(PROJECTS)} firmware images, 3 wake models, 1 font ZIP', result.stdout)
            manifest = out / 'SHA256SUMS'
            sums = manifest.read_text()
            ota = out / f'betta86-ha-panel-{VERSION}-panels3.ota.bin'
            factory = out / f'betta86-ha-panel-{VERSION}-panels3.factory.bin'
            ws4_ota = out / f'betta86-ha-panel-{VERSION}-panels3-ws4.ota.bin'
            ws4_factory = out / f'betta86-ha-panel-{VERSION}-panels3-ws4.factory.bin'
            p4 = out / f'betta86-ha-panel-{VERSION}-panel4.ota.bin'
            factory_bytes = factory.read_bytes()
            ota.rename(ota.with_suffix('.wrong'))
            self.assertIn('asset set mismatch', verify().stderr)
            ota.with_suffix('.wrong').rename(ota)
            ws4_ota.rename(ws4_ota.with_suffix('.missing'))
            self.assertIn(ws4_ota.name, verify().stderr)
            ws4_ota.with_suffix('.missing').rename(ws4_ota)
            manifest.write_text(sums + sums.splitlines()[0] + '\n')
            self.assertIn('SHA256SUMS does not match', verify().stderr)

            for path, replacement, error in (
                (ota, p4.read_bytes(), 'wrong application chip ID'),
                (ota, factory_bytes, 'expected a standalone ESP application'),
                (ota, ota.read_bytes()[:-1], 'invalid application image digest'),
                (ota, ws4_ota.read_bytes(), 'application must report'),
                (ws4_ota, ota.read_bytes(), 'application must report'),
                (ws4_factory, factory_bytes, 'ota_0 does not contain the matching OTA image'),
                (ota, esp_image(9, PROJECTS['panels3'], version='v0.9.1'), 'application must report'),
                (p4, esp_image(18, PROJECTS['panel10'], flash_mb=32), 'application must report'),
                (factory, esp_image(18) + factory_bytes[len(esp_image(18)):], 'expected chip ID 9 bootloader'),
                (factory, factory_bytes[:0x8000] + partition_table('panel4') + factory_bytes[0x8C00:],
                 'partition layout'),
                (factory, factory_bytes[:0x8000] + partition_table('panels3', legacy=True) + factory_bytes[0x8C00:],
                 'partition layout'),
                (factory, factory_bytes[:0x20000] + esp_image(9, PROJECTS['panels3'], version='v0.9.1'),
                 'ota_0 does not contain the matching OTA image'),
                (factory, factory_bytes + b'\xff', 'unexpected data after the ota_0 application'),
                (factory, factory_bytes.ljust(0x1000001, b'\xff'), 'image exceeds 16 MB flash'),
            ):
                with self.subTest(error=error):
                    original = path.read_bytes()
                    path.write_bytes(replacement)
                    manifest.write_text(sums.replace(hashlib.sha256(original).hexdigest(),
                                                     hashlib.sha256(replacement).hexdigest()))
                    result = verify()
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(error, result.stderr)
                    path.write_bytes(original)
            manifest.write_text(sums)

        self.package({v: v.encode() if v in VOICE_VARIANTS else None for v in PROJECTS}, inspect=inspect)

    def test_non_voice_build_needs_no_font_resources(self):
        self.package({'panels3': b'stale resource'})

    def test_corrupt_shared_font_is_rejected(self):
        self.package({'panel10': b'current model'}, corrupt_font=True)

    def test_mismatched_firmware_font_size_is_rejected(self):
        self.package({'panel10': b'current model'}, corrupt_header=True)

    def test_missing_finished_resource_is_rejected(self):
        for variant in VOICE_VARIANTS:
            with self.subTest(variant=variant):
                self.package({variant: None})
