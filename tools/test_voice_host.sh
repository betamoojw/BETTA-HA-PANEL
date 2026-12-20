#!/usr/bin/env bash
# SPDX-License-Identifier: LicenseRef-FNCL-1.1
# Copyright (c) 2026 andre68723 -- file added in the andre68723/BETTA-HA-PANEL fork, see docs/release-notes.md
# The two native host suites also run these cases when firmware dependencies are present.
set -eu
cd "$(dirname "$0")/.."
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
# Use the codec's public interface types with injected I2C gain failures.
codec="managed_components/espressif__esp_codec_dev"
if [[ ${1:-} != --if-available || -f "$codec/interface/audio_codec_if.h" ]]; then
  cc -std=c11 -Wall -Wextra -Werror -I main -I tests/simulator/stubs \
    -I "$codec/include" -I "$codec/interface" tests/host/test_xiaozhi_audio_gain.c \
    -o "$out/test_xiaozhi_audio_gain"
  "$out/test_xiaozhi_audio_gain"
fi
# The wake wrapper uses ESP-SR's public types with mocked inference/audio.
sr="managed_components/espressif__esp-sr"
if [[ ${1:-} != --if-available || -d "$sr/include/esp32p4" ]]; then
  cc -std=c11 -Wall -Wextra -Werror -I main \
    -I tests/host/duplex_stubs -I tests/simulator/stubs -I "$sr/include/esp32p4" \
    tests/host/test_xiaozhi_duplex.c -o "$out/test_xiaozhi_duplex"
  "$out/test_xiaozhi_duplex"
  cc -std=gnu11 -Wall -Wextra -Werror -g -I main \
    -I "$sr/include/esp32p4" -I "$sr/src/include" \
    tests/host/test_xiaozhi_wake.c main/xiaozhi/xiaozhi_wake.c \
    -o "$out/test_xiaozhi_wake"
  "$out/test_xiaozhi_wake"
  python3 tools/prepare_custom_wake_model.py --output "$out/custom-wake-model.bin"
  cc -std=gnu11 -Wall -Wextra -Werror -g -I main -I tests/simulator/stubs \
    -I "$sr/include/esp32p4" -I "$sr/src/include" \
    tests/host/test_xiaozhi_custom_wake.c main/xiaozhi/xiaozhi_custom_wake.c \
    -o "$out/test_xiaozhi_custom_wake"
  "$out/test_xiaozhi_custom_wake" "$out/custom-wake-model.bin"
fi
