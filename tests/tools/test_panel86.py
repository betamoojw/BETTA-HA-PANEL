# SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
"""Exercise ETH-2RO audio, LCD identification, network identity, provisioning and pre-write OTA paths on the host."""
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PANEL86_BSP = "third_party/waveshare__esp32_p4_wifi6_touch_lcd_4b"
sys.path.insert(0, str(ROOT / "tools"))
from check_simulator_fields import function_body
from apply_component_patches import PATCHES


def functions(path, names):
    source = (ROOT / "main" / path).read_text(encoding="utf-8")
    result = []
    for name in names:
        match = re.search(r"^(?:static )?[\w *]+\b" + name + r"\([^;{}]*\)\s*(?=\{)", source, re.MULTILINE)
        if not match:
            raise ValueError(f"No definition for {name} in {path}")
        result.append(match.group() + function_body(source, match.group()))
    return "\n".join(result)


class Panel86Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.cc = shlex.split(os.environ.get("CC", "cc"))
        if not shutil.which(cls.cc[0]):
            raise unittest.SkipTest("Provide a host C compiler (CC)")

    def run_c(self, fixture, units, flags=(), files=(), args=(), stub_headers=(), snippets=None):
        with tempfile.TemporaryDirectory(prefix="betta-eth2ro-") as tmp:
            temp = Path(tmp)
            (temp / "firmware.inc").write_text("\n".join(functions(p, f) for p, f in units), encoding="utf-8")
            for name, code in (snippets or {}).items():
                (temp / name).write_text(code, encoding="utf-8")
            for name in stub_headers:
                header = temp / name
                header.parent.mkdir(parents=True, exist_ok=True)
                header.write_text("/* SDK calls are supplied by the host fixture. */\n", encoding="utf-8")
            exe = temp / ("test.exe" if os.name == "nt" else "test")
            subprocess.run([*self.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", *flags,
                            "-I", tmp, "-I", "tests/host/storage_stubs", "-I", "tests/host/stubs", "-I", "main",
                            "tests/host/" + fixture, *files, "-o", str(exe)], cwd=ROOT, check=True)
            subprocess.run([str(exe), *args], cwd=ROOT, check=True, timeout=15)

    def test_mdns_conflict_label(self):
        # Exercise the same writes as the locked component, including 9 -> 10.
        writes = [args[1] for component, path, _, _, args, *_ in PATCHES
                  if component == "espressif__mdns" and path == "mdns_receive.c"]
        first, increment = writes
        self.run_c("test_mdns_conflict.c", [], snippets={"first.inc": first, "increment.inc": increment})

    def test_sdio_pre_init_timeout(self):
        # Compile the exact before/after blocks without needing the IDF component cache on CI.
        patches = [args for _, path, label, _, args, *_ in PATCHES
                   if path.endswith("/eh_host_bus_sdio.c") and label.startswith("panel86-v1:")]
        read, = [pair for pair in patches if "sdio_read_regs" in pair[0]]
        write, = [pair for pair in patches if "sdio_start_write_thread" in pair[0]]
        for name, panel86, early, timeout, return_on_timeout in (
            ("upstream", 1, 1, 5000, 1),
            ("v1", 1, 1, 5000, 1),
            ("v3", 1, 0, 5000, 1),
            ("other-p4", 0, 1, 5000, 1),
            ("unbounded", 1, 1, 0, 1),
            ("other-policy", 1, 1, 5000, 0),
        ):
            with self.subTest(case=name):
                source = 0 if name == "upstream" else 1
                flags = (f"-DCONFIG_APP_PANEL_86_ETH_2RO={panel86}", f"-DCONFIG_ESP32P4_SELECTS_REV_LESS_V3={early}",
                         f"-DCONFIG_ESP_HOSTED_HOST_CP_BRINGUP_TIMEOUT_MS={timeout}",
                         f"-DEH_HOST_PORT_CP_BRINGUP_ON_TIMEOUT_NONE={return_on_timeout}",
                         f"-DEXPECT_RECOVERY={int(name == 'v1')}", f"-DEXPECT_WRITER_EXIT={int(name in ('v1', 'unbounded', 'other-policy'))}")
                self.run_c("test_panel86_sdio.c", [("net/wifi_mgr.c", ["wifi_mgr_connect_hosted"])],
                           flags=flags, snippets={"read.inc": read[source], "write.inc": write[source]})

    def test_provisioning_and_route_changes(self):
        units = [
            ("net/eth_mgr.c", ["eth_mgr_link_up", "eth_mgr_link_mode", "eth_mgr_has_ip", "eth_mgr_netif"]),
            ("net/net_mgr.c", ["net_mgr_active_netif", "net_mgr_is_connected", "net_mgr_sync_default_route"]),
            ("net/eth_mgr.c", ["eth_event"]),
            ("net/wifi_mgr.c", ["wifi_station_ready", "wifi_station_received_ip", "wifi_event_handler"]),
            ("net/network_service.c", ["network_service_provisioning_required", "network_service_local_management_ready"]),
            ("app_main.c", ["app_finish_provisioning"]),
        ]
        self.run_c("test_panel86_provisioning.c", units)

    def test_bounded_network_trial(self):
        units = [("net/network_service.c", [
            "station_expected", "configure_station", "apply_profiles", "network_service_busy",
            "confirmable", "forget_trial", "network_trial_step",
            "network_service_prepare", "network_service_release", "network_service_confirm",
            "network_service_finish", "network_service_cancel",
        ]), ("settings/runtime_settings.c", ["runtime_settings_has_wifi"]),
            ("api/api_settings.c", ["send_json", "network_management_error", "send_network_trial_reply", "handle_network_control"])]
        self.run_c("test_network_trial.c", units, flags=("-DAPP_NETWORK_WIFI=1",), stub_headers=("cJSON.h",))

    def test_ipv4_client_and_dns(self):
        units = [("net/ipv4_client.c", [
            "clear_interface_dns", "ipv4_client_apply", "ipv4_client_forget_lease",
            "select_route", "ipv4_client_sync_route", "lwip_hook_dns_external_resolve",
        ])]
        self.run_c("test_ipv4_client.c", units)

    def test_panel86_dns_hook_config(self):
        # A saved NONE choice overrides the new Kconfig default on an incremental build.
        kconfig = (ROOT / "main/Kconfig.projbuild").read_text(encoding="utf-8")
        ethernet = kconfig.split("\nconfig APP_ETHERNET_IP101\n")[1].split("\nconfig ", 1)[0]
        self.assertIn("select LWIP_HOOK_DNS_EXTERNAL_RESOLVE_SELECT_CUSTOM if APP_PANEL_86_ETH_2RO", ethernet)
        cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        start = cmake.index('if(_PV_SUFFIX MATCHES "^-86-v[13]$")', cmake.index("project(${_PROJECT_NAME})"))
        end = cmake.index("\nendif()", start) + len("\nendif()")
        common = ["APP_PANEL_86_ETH_2RO", "APP_PANEL_VARIANT_4INCH_720", "APP_ETHERNET_IP101",
                  "SPIRAM_MODE_HEX", "ESPTOOLPY_FLASHSIZE_32MB", "LWIP_SNTP_STARTUP_DELAY"]
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp, "panel86.cmake")
            script.write_text(cmake[start:end], encoding="utf-8")
            for rev, speed in ((1, 200), (3, 250)):
                defaults = (ROOT / f"config/sdkconfig.defaults.panel86.v{rev}").read_text().splitlines()
                for setting in ("LWIP_SNTP_MAXIMUM_STARTUP_DELAY=1000", "LWIP_DNS_MAX_HOST_IP=2"):
                    self.assertIn("CONFIG_" + setting, defaults)
                cmd = ["cmake", f"-D_PV_SUFFIX=-86-v{rev}", *(f"-DCONFIG_{key}=ON" for key in common),
                       f"-DCONFIG_ESP_REV_MIN_FULL={rev}00", f"-DCONFIG_ESP_REV_MAX_FULL={rev}99",
                       f"-DCONFIG_SPIRAM_SPEED_{speed}M=ON", "-DCONFIG_LWIP_SNTP_MAX_SERVERS=1",
                       "-DCONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY=1000", "-DCONFIG_LWIP_DNS_MAX_HOST_IP=2",
                       "-DCONFIG_LWIP_HOOK_DNS_EXT_RESOLVE_CUSTOM=ON"]
                subprocess.run([*cmd, "-P", script], check=True)
                for option in ("HOOK_DNS_EXT_RESOLVE_CUSTOM=OFF", "SNTP_STARTUP_DELAY=OFF",
                               "SNTP_MAXIMUM_STARTUP_DELAY=5000", "DNS_MAX_HOST_IP=1", "SNTP_MAX_SERVERS=2"):
                    with self.subTest(rev=rev, stale=option):
                        stale = subprocess.run([*cmd, "-DCONFIG_LWIP_" + option, "-P", script],
                                               capture_output=True, text=True)
                        self.assertNotEqual(stale.returncode, 0)
                        self.assertIn("custom lwIP DNS hook" if option.startswith("HOOK") else "boot SNTP", stale.stderr)

    def test_sntp_route_and_boot_wait(self):
        units = [("net/net_mgr.c", ["net_mgr_connection_changed"]),
                 ("net/time_sync.c", ["time_sync_refresh_route", "time_sync_wait_for_sync"])]
        for board in (0, 1):
            self.run_c("test_time_sync.c", units, flags=("-Itests/knx/stubs/network", f"-DCONFIG_APP_PANEL_86_ETH_2RO={board}"),
                       stub_headers=("cJSON.h", "sdkconfig.h"))

    def test_sntp_boot_pool_failover(self):
        self.run_c("test_panel86_sntp.c", [("net/time_sync.c", ["time_sync_wait_for_sync"])],
                   flags=("-DCONFIG_APP_PANEL_86_ETH_2RO=1", "-DCONFIG_LWIP_SNTP_MAXIMUM_STARTUP_DELAY=1000"),
                   stub_headers=("esp_log.h", "pthread.h", "lwip/apps/sntp.h", "lwip/dns.h", "lwip/sys.h",
                                 "lwip/tcpip.h", "lwip/timeouts.h"))

    def test_device_identity_mac(self):
        units = [("net/net_mgr.c", ["net_mgr_active_netif"]),
                 ("net/wifi_mgr.c", ["wifi_mgr_get_sta_mac"]),
                 ("net/mqtt_mgr.c", ["mqtt_mgr_get_device_id"])]
        for board, flags in {
            "eth2ro": ("-DCONFIG_ESP_HOSTED=1", "-DCONFIG_APP_ETHERNET_IP101=1"),
            "hosted-wifi": ("-DCONFIG_ESP_HOSTED=1",),
            "native-wifi": ("-DSOC_WIFI_SUPPORTED=1",),
        }.items():
            with self.subTest(board=board):
                self.run_c("test_device_identity_mac.c", units, flags=flags,
                           stub_headers=("esp_mac.h", "esp_netif.h", "soc/soc_caps.h", "net/wifi_mgr.h"))
                print(f"Device MAC identity passed ({board})", flush=True)

    def test_boot_network_status(self):
        units = [
            ("ui/ui_boot_splash.c", ["ui_boot_splash_network_init_text", "ui_boot_splash_set_network_connected"]),
            ("ui/ui_wifi_setup_screen.c", ["ui_wifi_setup_screen_show"]),
            ("app_main.c", ["app_show_wifi_setup_screen"]),
        ]
        for ethernet in (False, True):
            with self.subTest(ethernet=ethernet):
                flags = ["-DAPP_NETWORK_ETHERNET=0"]
                if ethernet:
                    flags = ["-DAPP_NETWORK_ETHERNET=1"]
                self.run_c("test_boot_network_status.c", units, flags=flags, files=("main/net/wifi_qr.c",))

    def test_repeated_lcd_id_reads(self):
        self.run_c("test_panel86_lcd_probe.c", [])

    def test_assistant_and_chime_speaker_ownership(self):
        units = [("xiaozhi/xiaozhi_audio.c", [
            "xiaozhi_codec_i2s_disable", "reserve_speaker", "xiaozhi_audio_allow_chimes", "open_speaker", "xiaozhi_audio_open",
            "xiaozhi_audio_chime", "xiaozhi_audio_mic", "xiaozhi_audio_read", "xiaozhi_audio_write",
            "xiaozhi_audio_output_audible", "xiaozhi_audio_close",
        ])]
        self.run_c("test_panel86_audio.c", units, flags=["-pthread", "-DCONFIG_APP_PANEL_86_ETH_2RO=1"],
                   files=["main/drivers/audio_out.c"])

    def test_panel10_wake_dialog_codec_reopen(self):
        # Function extraction alone would miss a board guard around the codec redirect.
        cmake = (ROOT / "main/CMakeLists.txt").read_text(encoding="utf-8")
        start = cmake.index("idf_component_optional_requires(PRIVATE 78__esp-opus")
        end = cmake.index("idf_component_get_property(sr_dir", start)
        with tempfile.TemporaryDirectory() as tmp:
            script = Path(tmp, "codec.cmake")
            script.write_text("""
set(CONFIG_APP_PANEL_VARIANT_10INCH_1280 ON)
set(CONFIG_APP_FEATURE_VOICE_ASSISTANT ON)
function(idf_component_optional_requires)
endfunction()
function(idf_component_get_property var component property)
    set(${var} ${component} PARENT_SCOPE)
endfunction()
function(target_compile_definitions target scope definition)
    set(redirect "${target};${scope};${definition}" PARENT_SCOPE)
endfunction()
""" + cmake[start:end] + """
if(NOT redirect STREQUAL "espressif__esp_codec_dev;PRIVATE;i2s_channel_disable=xiaozhi_codec_i2s_disable")
    message(FATAL_ERROR "Panel10 codec stop guard missing or misdirected")
endif()
""", encoding="utf-8")
            subprocess.run(["cmake", "-P", str(script)], check=True)
        self.run_c("test_panel86_audio.c", [("xiaozhi/xiaozhi_audio.c", [
            "xiaozhi_codec_i2s_disable", "open_speaker", "xiaozhi_audio_open", "xiaozhi_audio_mic",
            "xiaozhi_audio_read", "xiaozhi_audio_output_audible", "xiaozhi_audio_close",
        ])], flags=["-DCONFIG_APP_PANEL_VARIANT_10INCH_1280=1"])

    def test_lcd_probe_transfers(self):
        self.run_c("test_panel86_lcd_transport.c", [], flags=["-I", PANEL86_BSP + "/priv_include"],
                   stub_headers=["driver/gpio.h", "esp_lcd_panel_io_interface.h", "esp_log.h", "esp_timer.h", "freertos/FreeRTOS.h",
                                 "freertos/task.h", "hal/mipi_dsi_ll.h"])

    def test_jd9365da_factory_commands_and_dpi(self):
        self.run_c("test_panel86_jd9365da.c", [], flags=["-I", PANEL86_BSP + "/priv_include"],
                   files=["main/util/sha256_soft.c"],
                   stub_headers=["esp_lcd_mipi_dsi.h", "esp_check.h", "esp_lcd_panel_commands.h",
                                 "esp_lcd_panel_interface.h", "esp_lcd_panel_ops.h",
                                 "freertos/FreeRTOS.h", "freertos/task.h"])

    def test_lcd_driver_selection(self):
        board = "../" + PANEL86_BSP + "/esp32_p4_wifi6_touch_lcd_4b.c"
        for autodetect in (False, True):
            with self.subTest(autodetect=autodetect):
                names = ["release_panel86_handles", "probe_panel86_lcd"] if autodetect else []
                flags = ["-DPANEL86_LCD_AUTODETECT=1"] if autodetect else []
                self.run_c("test_panel86_lcd_selection.c", [(board, [*names, "bsp_display_new_with_handles"])],
                           flags=flags)

    def test_lcd_driver_build_targets(self):
        # Evaluate the BSP's actual CMake target registration for each 4B board.
        with tempfile.TemporaryDirectory(prefix="betta-panel86-cmake-") as tmp:
            script = Path(tmp, "check.cmake")
            script.write_text("""
cmake_minimum_required(VERSION 3.16)
set(IDF_VERSION_MAJOR 6)
set(IDF_VERSION_MINOR 1)
set(COMPONENT_LIB bsp)
function(idf_component_register)
endfunction()
function(target_link_libraries)
endfunction()
function(target_compile_definitions)
    set(definitions ${ARGN} PARENT_SCOPE)
endfunction()
function(target_sources)
    set(sources ${ARGN} PARENT_SCOPE)
endfunction()
include("${BSP}")
foreach(entry IN ITEMS PANEL86_LCD_AUTODETECT=1 panel86_lcd_probe_hw.c panel86_jd9365da.c)
    if(entry IN_LIST definitions OR entry IN_LIST sources)
        if(NOT EXPECT)
            message(FATAL_ERROR "unexpected ${entry}")
        endif()
    elseif(EXPECT)
        message(FATAL_ERROR "missing ${entry}")
    endif()
endforeach()
""", encoding="utf-8")
            for board, eth, v1 in [("panel4", False, True), ("panel86-v1", True, True), ("panel86-v3", True, False)]:
                with self.subTest(board=board):
                    subprocess.run(["cmake", f"-DBSP={(ROOT / PANEL86_BSP / 'CMakeLists.txt').as_posix()}",
                                    f"-DCONFIG_APP_PANEL_86_ETH_2RO={int(eth)}",
                                    f"-DCONFIG_ESP32P4_SELECTS_REV_LESS_V3={int(v1)}",
                                    f"-DEXPECT={int(board == 'panel86-v1')}", "-P", str(script)], check=True)

    def test_ota_identity_before_first_write(self):
        # Optional local run against all three real BINs after a firmware build.
        folder = os.environ.get("PANEL86_IMAGE_DIR")
        projects = [("panel4", "betta-ha-panel"), ("panel86-v1", "betta-ha-panel-86-v1"),
                    ("panel86-v3", "betta-ha-panel-86-v3")]
        images = [str(Path(folder, variant, project + ".bin")) for variant, project in projects] if folder else []
        units = [("api/api_ota.c", ["ota_stream_bind_release_digest", "ota_stream_check_capabilities", "ota_stream_validate_header", "ota_stream_begin",
                                   "ota_stream_write_checked", "api_ota_start_url", "api_ota_start_auto_url",
                                   "ota_manual_capability_change"])]
        files = ["main/util/ota_chip_rev.c", "main/util/sha256_soft.c", "main/util/ota_capabilities.c"]
        base = ["-DCONFIG_IDF_FIRMWARE_CHIP_ID=18"]
        for profile, options in {
            "panel4-remote-off": (),
            "panel4-default": ("APP_REMOTE_DISPLAY",),
            "lcd-x-ethernet": ("APP_ETHERNET_IP101", "APP_FEATURE_AMBIENT_CAMERA", "APP_PANEL_VARIANT_10INCH_1280",
                               "APP_REMOTE_DISPLAY", "APP_FEATURE_VOICE_ASSISTANT"),
        }.items():
            with self.subTest(profile=profile):
                self.run_c("test_panel86_ota.c", units, flags=[*base, *(f"-DCONFIG_{o}=1" for o in options)],
                           files=files, args=images)


if __name__ == "__main__":
    unittest.main()
