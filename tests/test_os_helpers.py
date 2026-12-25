#!/usr/bin/env python3
"""Host checks for resource-path mapping and TLS/socket error helpers."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port/platform/xbox360"


class OsHelperTests(unittest.TestCase):
    def test_resource_path_and_tls_error_helpers(self):
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "os_helpers"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_os_helpers.cpp"), "-o", str(exe),
            ])
            subprocess.check_call([str(exe)])

    def test_os_xbox360_overrides_unsupported_desktop_services(self):
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        for declaration in (
            "shell_open(String p_uri)",
            "get_screen_count() const",
            "get_screen_size(int p_screen = -1) const",
            "get_screen_dpi(int p_screen = -1) const",
            "get_screen_refresh_rate(int p_screen = -1) const",
            "get_power_state()",
            "has_virtual_keyboard() const",
            "native_video_play(",
            "set_cwd(const String &p_cwd)",
            "is_userfs_persistent() const",
            "is_keep_screen_on() const",
            "set_ime_active(const bool p_active)",
            "get_ime_text() const",
            "get_screen_orientation() const",
            "is_window_fullscreen() const",
            "is_window_resizable() const",
            "get_model_name() const",
            "get_unique_id() const",
            "vibrate_handheld(int p_duration_ms = 500)",
        ):
            self.assertIn(declaration, header)
        for definition in (
            "OS_Xbox360::shell_open",
            "OS_Xbox360::get_screen_count",
            "OS_Xbox360::get_power_state",
            "OS_Xbox360::has_virtual_keyboard",
            "OS_Xbox360::native_video_play",
            "OS_Xbox360::set_cwd",
            "OS_Xbox360::is_userfs_persistent",
            "OS_Xbox360::is_keep_screen_on",
            "OS_Xbox360::set_ime_active",
            "OS_Xbox360::get_screen_orientation",
            "OS_Xbox360::is_window_fullscreen",
            "OS_Xbox360::is_window_resizable",
            "OS_Xbox360::get_unique_id",
        ):
            self.assertIn(definition, source)
        self.assertIn("return user_data_mounted;", source)
        self.assertIn("ERR_UNAVAILABLE", source)


if __name__ == "__main__":
    unittest.main(verbosity=2)
