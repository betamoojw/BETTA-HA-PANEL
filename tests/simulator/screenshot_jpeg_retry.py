# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Drive the native JPEG handler with Pillow in place of the P4 encoder."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image


def check(exe, folder):
    def run(mode, *args):
        subprocess.run(
            [exe, "1280", "800", mode, "flip", "dark_v2", "matte", *args],
            cwd=folder, env={**os.environ, "SDL_VIDEODRIVER": "dummy"}, check=True,
        )

    # Both runs use the same explicit LCD clock sample. The native BMP test
    # compares the captured pixels to a separate full LVGL overlay snapshot.
    run("--bmp-regression", "screen.bmp")
    with Image.open(folder / "screen.bmp") as bmp:
        screen = bmp.convert("RGB")
    screen.save(folder / "reference.jpg", quality=90, subsampling=0)
    for i in range(50):
        band = screen.crop((0, i * 16, 1280, (i + 1) * 16))
        band.save(folder / f"{i}.jpg", quality=90, subsampling=0)

    run("--jpeg-retry")
    if (folder / "input.bgr").read_bytes() != screen.tobytes("raw", "BGR"):
        raise ValueError("JPEG retry encoder input differs from the flip overlay")
    with Image.open(folder / "response.jpg") as result, Image.open(folder / "reference.jpg") as reference:
        result.load()
        if result.format != "JPEG" or result.size != (1280, 800) or result.tobytes() != reference.tobytes():
            raise ValueError("Decoded HTTP response differs from the full-frame reference JPEG")
    print("1280 x 800 JPEG retry response decoded: every flip-overlay pixel matches the reference JPEG")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="betta-jpeg-retry-") as tmp:
        check(str(Path(sys.argv[1]).resolve()), Path(tmp))
