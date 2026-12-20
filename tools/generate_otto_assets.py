# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723
"""Prepare pinned Otto 1.4.0 GIFs; embed maintained assets without Pillow at build time."""
import argparse
import hashlib
from io import BytesIO
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'main/ui/assets/otto'
REVISION = '4279001383c2b1a39ed0457b14759e7c87537941'


def prepare(source):
    from PIL import Image, ImageSequence
    ASSETS.mkdir(parents=True, exist_ok=True)
    manifest = {'component': 'txp666/otto-emoji-gif-component', 'version': '1.4.0',
                'revision': REVISION, 'size': 96, 'assets': {}}
    palette = bytes([v for i in range(16) for v in [i * 17] * 3] + [0, 0, 0] * 16)
    for path in sorted((source / 'gifs').glob('*.gif')):
        frames, durations = [], []
        with Image.open(path) as gif:
            for frame in ImageSequence.Iterator(gif):
                durations.append(frame.info.get('duration', 80))
                frame = frame.convert('L').resize((96, 96), Image.Resampling.LANCZOS)
                indexed = frame.point(lambda value: round(value / 17))
                compact = Image.frombytes('P', indexed.size, indexed.tobytes())
                compact.putpalette(palette)
                frames.append(compact)
        target = ASSETS / path.name
        frames[0].save(target, save_all=True, append_images=frames[1:], duration=durations,
                       loop=0, disposal=1, optimize=True, palette=palette, transparency=16)
        manifest['assets'][path.stem] = {
            'source_sha256': hashlib.sha256(path.read_bytes()).hexdigest(),
            'sha256': hashlib.sha256(target.read_bytes()).hexdigest(),
            'duration_ms': sum(durations)}
    if len(manifest['assets']) != 21:
        raise ValueError('Expected all 21 upstream expressions')
    (ASSETS / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    (ASSETS / 'LICENSE').write_bytes((source / 'LICENSE').read_bytes())


def compact_codes(data):
    """Renumber Pillow's LZW codes for the pinned 32-entry palette, preserving the dictionary."""
    # Literal indices stay 0..31. Clear, end and dictionary entries move down by 256 - 32.
    stream = int.from_bytes(data, 'little')
    offset = output = bits = count = 0
    while offset < len(data) * 8:
        width = min((257 + count).bit_length(), 12)
        code = (stream >> offset) & ((1 << width) - 1)
        offset += width
        if offset > len(data) * 8 or 32 <= code < 256 or code > 257 + count:
            raise ValueError('Unexpected Otto GIF code')
        output |= (code if code < 32 else code - 224) << bits
        bits += min((33 + count).bit_length(), 12)
        if code == 257:
            return output.to_bytes((bits + 7) // 8, 'little')
        count = 0 if code == 256 else count + 1
    raise ValueError('Missing Otto GIF end code')


def compact_gif(data):
    """Change only the LZW minimum code size and frame streams of the verified Otto GIFs."""
    source = BytesIO(data)

    def blocks():
        while length := source.read(1):
            if not length[0]:
                return
            yield source.read(length[0])
        raise ValueError('Unterminated Otto GIF data')

    output = bytearray(source.read(13 + 32 * 3))
    if not output.startswith(b'GIF89a') or output[10:11] != b'\x84':
        raise ValueError('Expected the Otto global palette')
    while marker := source.read(1):
        output += marker
        if marker == b';':
            return bytes(output)
        if marker == b'!':
            # Copy extension blocks, including loop count, transparency and frame delays.
            output += source.read(1)
            for block in blocks():
                output.append(len(block))
                output += block
            output.append(0)
            continue
        descriptor = source.read(9)
        if marker != b',' or len(descriptor) != 9 or descriptor[8] & 0x80 or source.read(1) != b'\x08':
            raise ValueError('Expected a global-palette frame with 8-bit minimum code size')
        output += descriptor + b'\x05'
        frame = compact_codes(b''.join(blocks()))
        for start in range(0, len(frame), 255):
            block = frame[start:start + 255]
            output.append(len(block))
            output += block
        output.append(0)
    raise ValueError('Missing Otto GIF trailer')


def embed(target, compact=False):
    manifest = json.loads((ASSETS / 'manifest.json').read_text(encoding='utf-8'))
    lines = ['/* Generated Otto assets, MIT, Copyright (c) 2025 小鹏. See assets/otto/LICENSE. */',
             '#include "xiaozhi/xiaozhi_emoji.h"', '#include <string.h>']
    for name, meta in manifest['assets'].items():
        data = (ASSETS / (name + '.gif')).read_bytes()
        if hashlib.sha256(data).hexdigest() != meta['sha256']:
            raise ValueError('Asset checksum mismatch: ' + name)
        if compact:
            data = compact_gif(data)
        lines.append(f'static const unsigned char data_{name}[] = {{')
        lines.extend(','.join(f'0x{b:02x}' for b in data[i:i+16]) + ',' for i in range(0, len(data), 16))
        lines.append('};')
        lines.append(f'static const lv_image_dsc_t img_{name} = {{.header = {{.magic=LV_IMAGE_HEADER_MAGIC, '
                     f'.cf=LV_COLOR_FORMAT_RAW, .w=96, .h=96}}, .data_size=sizeof(data_{name}), .data=data_{name}}};')
    lines.append('const lv_image_dsc_t *xiaozhi_otto_asset(const char *name) {')
    for name in manifest['assets']:
        lines.append(f'    if (name && !strcmp(name, "{name}")) return &img_{name};')
    lines.extend(['    return &img_neutral;', '}'])
    output = '\n'.join(lines) + '\n'
    if not target.exists() or target.read_text(encoding='utf-8') != output:
        target.write_text(output, encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, help='Extracted, pinned upstream component')
    parser.add_argument('--embed', type=Path, help='Generate build-only C arrays')
    parser.add_argument('--compact', action='store_true', help='Use 5-bit GIF codes for the 32-entry palette')
    args = parser.parse_args()
    if args.source:
        prepare(args.source)
    if args.embed:
        embed(args.embed, args.compact)
