# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Prepare locked sources for CI and check that dependency-backed tests ran."""
import hashlib
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zipfile

from generate_component_versions import parse_lock
from test_knx_host import NODE_CASES

ROOT = Path(__file__).resolve().parents[1]
FILES = {
    "esp-sr": ("include/esp32p4/", "src/include/", "model/multinet_model/mn7_cn/"),
    "esp_codec_dev": ("include/", "interface/"),
    "cjson": ("cJSON/cJSON.c", "cJSON/cJSON.h"),
    "esp_lvgl_adapter": ("src/adapter/esp_lv_adapter.c", "src/input/esp_lv_adapter_input_touch.c"),
    "esp_websocket_client": ("esp_websocket_client.c",),
}
# The lock pins the SDK version but has no component_hash for IDF itself.
# SHA-256 of the two unmodified Git blobs from ESP-IDF v6.1.1 (051e4c4eb2).
IDF_FILES = {
    "components/esp_lcd/i2c/esp_lcd_panel_io_i2c.c": "9b917d9bfefb5b6045541907edf9df274fbe3ac3516973eaab04aeead1cc9f27",
    "components/esp_driver_i2c/i2c_master.c": "379fd2327b476647d76f907aca797cd6b0a1d9d28317141dfba16614227ff08e",
}
NATIVE = ("Xiaozhi input calibration:", "Xiaozhi duplex ", "Xiaozhi wake lifecycle ", "Custom wake: ")
PYTHON = (
    "test_flash_storage_check.StorageChecks.test_capture_full_storage_with_stub",
    "test_install_reply_font.InstallerTests.test_lost_reply_does_not_duplicate_successful_chunk",
    "test_pack_xiaozhi_model.WakeModelTests.test_installed_pinned_resource",
    "test_xiaozhi_dialog_policy.AssistantDialogPolicy.test_production_dialog_policy",
    "test_xiaozhi_dialog_policy.AssistantDialogPolicy.test_negative_controls",
    "test_lvgl_adapter_patch.AdapterLockPatchTest.test_cached_component_migration_when_available",
    "test_panel10_touch_i2c.Panel10TouchI2CTest.test_adapter_unknown_scans_hold_cancel_and_require_clean_release",
    "test_panel10_touch_i2c.Panel10TouchI2CTest.test_bsp_timeout_reaches_sdk_and_recovers_after_nack_busy_or_timeout",
    "test_panel10_touch_i2c.Panel10TouchI2CTest.test_touch_registration_lock_cleanup_and_retry",
    "test_websocket_transport.WebSocketTransport.test_faults_and_duplex",
    "test_websocket_transport.WebSocketTransport.test_negative_controls_reproduce_original_failures",
    "test_websocket_transport.WebSocketTransport.test_patch_is_idempotent_and_rejects_unknown_source",
    "test_websocket_transport.WebSocketTransport.test_upgrade_previous_patch",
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


def download(url, target):
    target.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["curl", "--fail", "--silent", "--show-error", "--retry", "3",
                    "--max-time", "240", "--output", target, url], check=True)


def fetch_idf(sdk, version):
    for path, expected in IDF_FILES.items():
        source = sdk / path
        download(f"https://raw.githubusercontent.com/espressif/esp-idf/v{version}/{path}", source)
        if hashlib.sha256(source.read_bytes()).hexdigest() != expected:
            raise ValueError(f"ESP-IDF v{version}: unexpected content for {path}")
        print(f"Verified ESP-IDF v{version} {path}")


def prepare(root):
    target = root / "managed_components"
    sdk = root / "build/ci-idf"
    if target.exists() or sdk.exists():
        raise FileExistsError("CI needs a clean checkout without managed_components or build/ci-idf")
    lock = root / "dependencies.lock.panel10"
    versions = parse_lock(lock)
    locked = lock.read_text(encoding="utf-8")
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        fetch_idf(Path(tmp) / "idf", versions["idf"])
        stage = Path(tmp) / "managed_components"
        archive = Path(tmp) / "component.zip"
        for name in FILES:
            version = versions[f"espressif/{name}"]
            filename = f"espressif__{name}-v{version.replace('~', '_')}.zip"
            url = f"https://components-file.espressif.com/components/espressif/{name}/{version}/{filename}"
            download(url, archive)
            with zipfile.ZipFile(archive) as package:
                extract(package, stage / f"espressif__{name}", name, locked)
            print(f"Verified espressif/{name} {version} against {lock.name}")
        sdk.parent.mkdir(exist_ok=True)
        (Path(tmp) / "idf").rename(sdk)
        stage.rename(target)


def verify_editor(lines):
    # Only the two tests requiring the native worker can defer to the Host job.
    skipped = []
    totals = {}
    for line in lines:
        match = re.fullmatch(r"ok \d+ - (.+) # SKIP(?: .*)?", line)
        if match:
            skipped.append(match[1])
        count = re.fullmatch(r"# (tests|pass|fail|cancelled|skipped|todo) (\d+)", line)
        if count:
            key, value = count.groups()
            if key in totals:
                raise ValueError(f"Duplicate editor TAP count: {key}")
            totals[key] = int(value)
    passed = totals.get("pass", 0)
    if not passed or totals != {"tests": passed + len(skipped), "pass": passed, "fail": 0,
                                "cancelled": 0, "skipped": len(skipped), "todo": 0}:
        raise ValueError(f"Incomplete or unsuccessful editor TAP summary: {totals}")
    if len(skipped) != len(set(skipped)) or not set(skipped) <= set(NODE_CASES.values()):
        raise ValueError(f"Unexpected editor skips: {skipped}")
    print(f"Verified editor TAP summary, {len(skipped)} deferred to KNX Host")


def verify(native, tooling):
    for prefix in NATIVE:
        matches = [line for line in native if line.startswith(prefix) and line.endswith(" passed")]
        if len(matches) != 1:
            raise ValueError(f"Expected one native pass for {prefix}")
    print(f"Verified all {len(NATIVE)} native voice tests")
    # unittest can exit zero when a method or an entire class was skipped.
    if [line for line in tooling if re.match(r"^(OK|FAILED)\b", line)] != ["OK"]:
        raise ValueError("Expected unittest to finish without skips")
    for case in PYTHON:
        if tooling.count(f'{case.rsplit(".", 1)[-1]} ({case}) ... ok') != 1:
            raise ValueError(f"Expected one passing test for {case}")
        print(f"Verified {case}")


if __name__ == "__main__":
    if sys.argv[1:] == ["prepare"]:
        prepare(ROOT)
    elif len(sys.argv) == 5 and sys.argv[1] == "verify":
        verify(*(Path(p).read_text(encoding="utf-8").splitlines() for p in sys.argv[2:4]))
        verify_editor(Path(sys.argv[4]).read_text(encoding="utf-8").splitlines())
    else:
        sys.exit("Usage: ci_regressions.py prepare | verify NATIVE_LOG TOOLING_LOG EDITOR_LOG")
