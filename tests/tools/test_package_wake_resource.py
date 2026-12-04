# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Release packaging uses each finished wake model and one verified shared font."""
import gzip
import hashlib
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest
from zipfile import ZIP_STORED, ZipFile

ROOT = Path(__file__).resolve().parents[2]
BASH = shutil.which('bash')
VOICE_VARIANTS = ('panel10', 'panel86-v1', 'panel86-v3')
FONT_ZIP = 'chinese-font.zip'
FONT_NAME = 'noto_cjk_reply.ttf.gz'


@unittest.skipUnless(BASH, 'Release packaging requires Bash')
class VoiceResourcePackagingTests(unittest.TestCase):
    def package(self, models, *, corrupt_font=False, corrupt_header=False, diagnostic_marker=None):
        with tempfile.TemporaryDirectory(prefix='betta-package-test-') as tmp:
            root = Path(tmp).resolve()
            scripts = root / 'scripts'; scripts.mkdir()
            script = scripts / 'package_release.sh'
            script.write_bytes((ROOT / 'scripts/package_release.sh').read_bytes())
            has_voice = any(v in VOICE_VARIANTS for v in models)
            if has_voice:
                (root / 'tools').mkdir()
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
                description = {'project_version': 'test', 'target': 'esp32p4', 'app_bin': 'app.bin'}
                (build / 'project_description.json').write_text(json.dumps(description))
                (build / 'flash_args').write_text('0x20000 app.bin\n')
                image = b'app'
                if diagnostic_marker and variant == 'panel10':
                    image += b'\xff\0' + diagnostic_marker + b'\0'
                (build / 'app.bin').write_bytes(image)
                if model is not None:
                    (build / 'xiaozhi-custom-wake.bin').write_bytes(model)
            # There are deliberately no managed_components or model generator.
            # Stub only the external image merger and portable SHA CLI.
            bin_dir = root / 'bin'; bin_dir.mkdir()
            helpers = {
                'python3': '#!/bin/sh\nexec ' + shlex.quote(Path(sys.executable).as_posix()) + ' "$@"\n',
                'esptool': '#!/usr/bin/env python3\nfrom pathlib import Path\nimport sys\nPath(sys.argv[sys.argv.index("-o")+1]).write_bytes(b"factory")\n',
                'shasum': '#!/usr/bin/env python3\nimport hashlib,sys\nfrom pathlib import Path\nfor p in sys.argv[3:]: print(hashlib.sha256(Path(p).read_bytes()).hexdigest()+"  "+p)\n',
            }
            for name, contents in helpers.items():
                helper = bin_dir / name
                helper.write_text(contents, encoding='utf-8', newline='\n'); helper.chmod(0o755)
            out = root / 'release/out/test'
            self.assertTrue(out.resolve().is_relative_to(root))
            if diagnostic_marker:
                out.mkdir(parents=True)
                (out / 'SHA256SUMS').write_bytes(b'previous release')
            # Set PATH after Bash starts: Git Bash can reorder an inherited
            # Windows PATH and otherwise find an installed esptool first.
            launch = ('helpers=$1; '
                      'if command -v cygpath >/dev/null 2>&1; then helpers=$(cygpath -u "$helpers"); fi; '
                      'export PATH="$helpers:$PATH"; shift; exec bash "$@"')
            result = subprocess.run([BASH, '-c', launch, 'package-test', str(bin_dir), str(script), 'test', *models],
                                    capture_output=True, text=True, timeout=30)
            if diagnostic_marker:
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('Panel10 camera diagnostic image rejected', result.stderr)
                self.assertEqual(list(out.iterdir()), [out / 'SHA256SUMS'])
                self.assertEqual((out / 'SHA256SUMS').read_bytes(), b'previous release')
                return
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
            sums = (out / 'SHA256SUMS').read_text().splitlines()
            self.assertCountEqual(sums, [f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}'
                                         for p in out.iterdir() if p.name != 'SHA256SUMS'])
            for variant, model in models.items():
                artifact = out / f'betta86-ha-panel-test-{variant}.wake-model.bin'
                if variant not in VOICE_VARIANTS:
                    self.assertFalse(artifact.exists())
                    continue
                self.assertEqual(artifact.read_bytes(), model)
            self.assertEqual([p.name for p in out.glob('*.zip')], [FONT_ZIP] if has_voice else [])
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

    def test_non_voice_build_needs_no_font_resources(self):
        self.package({'panel4': b'stale resource'})

    def test_panel10_diagnostic_rejected_before_replacing_any_assets(self):
        for marker in (b'Panel10 camera diagnostic image', b'cam_diag'):
            with self.subTest(marker=marker):
                self.package({'panel4': None, 'panel10': b'current model'}, diagnostic_marker=marker)

    def test_corrupt_shared_font_is_rejected(self):
        self.package({'panel10': b'current model'}, corrupt_font=True)

    def test_mismatched_firmware_font_size_is_rejected(self):
        self.package({'panel10': b'current model'}, corrupt_header=True)

    def test_missing_finished_resource_is_rejected(self):
        for variant in VOICE_VARIANTS:
            with self.subTest(variant=variant):
                self.package({variant: None})
