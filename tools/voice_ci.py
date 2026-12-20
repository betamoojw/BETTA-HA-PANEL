# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Prepare a clean CI checkout and require successful native and Python voice tests."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

from generate_component_versions import parse_lock

ROOT = Path(__file__).resolve().parents[1]
FILES = {
    "esp-sr": ("include/esp32p4/", "src/include/", "model/multinet_model/mn7_cn/"),
    "esp_codec_dev": ("include/", "interface/"),
    "cjson": ("cJSON/cJSON.c", "cJSON/cJSON.h"),
}
NATIVE = ("Xiaozhi input calibration:", "Xiaozhi duplex ", "Xiaozhi wake lifecycle ", "Custom wake: ")
PYTHON = (
    "test_pack_xiaozhi_model.WakeModelTests.test_installed_pinned_resource",
    "test_xiaozhi_dialog_policy.AssistantDialogPolicy.test_production_dialog_policy",
    "test_xiaozhi_dialog_policy.AssistantDialogPolicy.test_negative_controls",
)


def extract(archive, dest, name, locked):
    # The IDF lock hashes every sorted path and its file digest, not the ZIP container.
    digest = hashlib.sha256()
    selected = []
    for path in sorted(archive.namelist()):
        if path.endswith("/"):
            continue
        with archive.open(path) as stream:
            digest.update(path.encode())
            digest.update(hashlib.file_digest(stream, "sha256").hexdigest().encode())
        if path.startswith(FILES[name]):
            selected.append(path)
    if f"\n  espressif/{name}:\n    component_hash: {digest.hexdigest()}\n" not in locked:
        raise ValueError(f"{name}: content does not match dependencies.lock.panel10")
    archive.extractall(dest, members=selected)


def prepare(root):
    target = root / "managed_components"
    if target.exists():
        raise FileExistsError("Voice CI needs a clean checkout without managed_components")
    lock = root / "dependencies.lock.panel10"
    versions = parse_lock(lock)
    locked = lock.read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        stage = Path(tmp) / "managed_components"
        archive = Path(tmp) / "component.zip"
        for name in FILES:
            version = versions[f"espressif/{name}"]
            filename = f"espressif__{name}-v{version.replace('~', '_')}.zip"
            url = f"https://components-file.espressif.com/components/espressif/{name}/{version}/{filename}"
            subprocess.run(["curl", "--fail", "--silent", "--show-error", "--retry", "3",
                            "--max-time", "240", "--output", archive, url], check=True)
            with zipfile.ZipFile(archive) as package:
                extract(package, stage / f"espressif__{name}", name, locked)
            print(f"Verified espressif/{name} {version} against {lock.name}")
        stage.rename(target)


def verify(native, tooling):
    for prefix in NATIVE:
        matches = [line for line in native if line.startswith(prefix) and line.endswith(" passed")]
        if len(matches) != 1:
            raise ValueError(f"Expected one native pass for {prefix}")
    print(f"Verified all {len(NATIVE)} native voice tests")
    # unittest can exit zero when setUpClass or the model resource test skipped.
    for case in PYTHON:
        if tooling.count(f'{case.rsplit(".", 1)[-1]} ({case}) ... ok') != 1:
            raise ValueError(f"Expected one passing test for {case}")
        print(f"Verified {case}")


if __name__ == "__main__":
    if sys.argv[1:] == ["prepare"]:
        prepare(ROOT)
    elif len(sys.argv) == 4 and sys.argv[1] == "verify":
        verify(*(Path(p).read_text(encoding="utf-8").splitlines() for p in sys.argv[2:]))
    else:
        sys.exit("Usage: voice_ci.py prepare | verify NATIVE_LOG TOOLING_LOG")
