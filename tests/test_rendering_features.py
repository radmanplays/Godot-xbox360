#!/usr/bin/env python3
"""Compile and run deterministic CPU rendering feature/reference-image tests."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port/platform/xbox360"


class RenderingFeatureTests(unittest.TestCase):
    def test_helpers_alpha_scissor_ordering_and_reference_digests(self):
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "rendering_features"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_rendering_features.cpp"), "-o", str(exe),
            ])
            subprocess.check_call([str(exe)])

    def test_rendering_helper_source_wiring(self):
        source = (PORT / "software_3d.h").read_text(encoding="utf-8")
        self.assertIn("alpha_scissor", source)
        self.assertIn("rendering_features.h", (ROOT / "tests/test_rendering_features.cpp").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
