#!/usr/bin/env python3
"""Host tests for per-export XEX title metadata repackaging."""
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from xex_metadata import build_xex, inspect_xex  # noqa: E402


class XexMetadataPatchTests(unittest.TestCase):
    def compile_tool(self, temp):
        tool = Path(temp) / "xex_metadata_tool"
        subprocess.check_call([
            "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
            "-I", str(ROOT / "godot-port/platform/xbox360"),
            str(ROOT / "tests/xex_metadata_tool.cpp"), "-o", str(tool),
        ])
        return tool

    def test_patches_id_name_version_and_rebuilds_digests(self):
        with tempfile.TemporaryDirectory() as temp:
            tool = self.compile_tool(temp)
            template = Path(temp) / "template.xex"
            output = Path(temp) / "patched.xex"
            template.write_bytes(build_xex("474F4432", "Godot Xbox 360", "0.1.0.0", pages=3))
            subprocess.check_call([
                str(tool), str(template), str(output),
                "1234abcd", "My Project", "2.3.456.7",
            ])
            metadata = inspect_xex(output.read_bytes(), verify=True)
            self.assertEqual(metadata["title_id"], "1234ABCD")
            self.assertEqual(metadata["title_id_field"], "1234ABCD")
            self.assertEqual(metadata["title_name"], "My Project")
            self.assertEqual(metadata["title_version"], "2.3.456.7")
            self.assertEqual(metadata["pages"], 3)

    def test_longer_and_shorter_names_keep_recorded_lengths_consistent(self):
        with tempfile.TemporaryDirectory() as temp:
            tool = self.compile_tool(temp)
            template = Path(temp) / "template.xex"
            template.write_bytes(build_xex("474F4432", "Godot Xbox 360", "0.1.0.0"))
            for name in ("A", "A Much Longer Project Name For Isolation", "Godot Xbox 360"):
                output = Path(temp) / "patched.xex"
                subprocess.check_call([
                    str(tool), str(template), str(output), "AABBCCDD", name, "1.0.0.0",
                ])
                metadata = inspect_xex(output.read_bytes(), verify=True)
                self.assertEqual(metadata["title_name"], name)
                self.assertEqual(metadata["database_length"], 102 + len(name))

    def test_invalid_metadata_and_unpatched_image_are_rejected(self):
        with tempfile.TemporaryDirectory() as temp:
            tool = self.compile_tool(temp)
            template = Path(temp) / "template.xex"
            output = Path(temp) / "patched.xex"
            template.write_bytes(build_xex("474F4432", "Godot Xbox 360", "0.1.0.0"))
            for args in (
                ("bad-id", "Game", "1.0.0.0"),
                ("474F4432", "", "1.0.0.0"),
                ("474F4432", "Game", "16.0.0.0"),
                ("474F4432", "Game", "1.0.0"),
            ):
                result = subprocess.run([str(tool), str(template), str(output), *args],
                                        capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertTrue(result.stderr.strip())

    def test_cli_inspect_command_reports_built_fixture(self):
        with tempfile.TemporaryDirectory() as temp:
            fixture = Path(temp) / "fixture.xex"
            subprocess.check_call([
                sys.executable, str(ROOT / "scripts/xex_metadata.py"), "build", str(fixture),
                "--title-id", "00ABCDEF", "--title-name", "Fixture", "--title-version", "3.2.1.0",
            ])
            result = subprocess.check_output([
                sys.executable, str(ROOT / "scripts/xex_metadata.py"), "inspect", str(fixture),
            ], text=True)
            metadata = json.loads(result)
            self.assertEqual(metadata["title_id"], "00ABCDEF")
            self.assertEqual(metadata["title_name"], "Fixture")
            self.assertEqual(metadata["title_version"], "3.2.1.0")


if __name__ == "__main__":
    unittest.main(verbosity=2)
