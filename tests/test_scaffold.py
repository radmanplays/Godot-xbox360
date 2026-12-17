#!/usr/bin/env python3
"""Small host-side sanity checks; these do not compile Godot or the xsdk title."""

from pathlib import Path
import ast
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ScaffoldTests(unittest.TestCase):
    def test_build_entrypoints_exist(self):
        self.assertTrue((ROOT / "scripts/build_bootstrap.sh").is_file())
        self.assertTrue((ROOT / "scripts/get_godot_source.sh").is_file())
        self.assertTrue((ROOT / "bootstrap/CMakeLists.txt").is_file())
        self.assertTrue((ROOT / "bootstrap/src/main.c").is_file())

    def test_detector_is_syntactically_valid(self):
        path = ROOT / "godot-port/platform/xbox360/detect.py"
        source = path.read_text(encoding="utf-8")
        ast.parse(source)
        namespace = {}
        exec(compile(source, str(path), "exec"), namespace)
        self.assertTrue(callable(namespace["can_build"]))
        self.assertIn("Xbox 360", namespace["get_name"]())

    def test_bootstrap_has_expected_xsdk_steps(self):
        source = (ROOT / "bootstrap/src/main.c").read_text(encoding="utf-8")
        for token in (
            "xsdk_gpu_open",
            "xsdk_present_open",
            "XamInputGetState",
            "xsdk_present_begin",
            "xsdk_gpu_resolve",
            "xsdk_present_end",
            "xsdk_gpu_close",
        ):
            self.assertIn(token, source)

    def test_bootstrap_polls_controller_once_per_frame_and_checks_display_size(self):
        source = (ROOT / "bootstrap/src/main.c").read_text(encoding="utf-8")
        self.assertIn("read_controller_buttons(&buttons)", source)
        self.assertIn("if (buttons & INPUT_GAMEPAD_BACK) break", source)
        self.assertIn("if (width == 0 || height == 0)", source)
        self.assertEqual(source.count("XamInputGetState("), 1)

    def test_docs_do_not_claim_completed_engine_port(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8").lower()
        self.assertIn("not a complete graphical export template", readme)
        self.assertIn("software 2d", readme)


if __name__ == "__main__":
    unittest.main(verbosity=2)
