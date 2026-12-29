#!/usr/bin/env python3
"""Compile and smoke-run host rasterizer microbenchmarks with a small frame count."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port/platform/xbox360"


class BenchmarkSmokeTests(unittest.TestCase):
    def run_benchmark(self, source, frames="2"):
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / Path(source).stem
            subprocess.check_call([
                "c++", "-O2", "-DNDEBUG", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests" / source), "-o", str(exe),
            ])
            output = subprocess.check_output([str(exe), frames], text=True, timeout=60)
            self.assertIn("ms/frame", output)
            self.assertIn("FPS", output)
            return output

    def test_software_3d_benchmark_smoke(self):
        output = self.run_benchmark("bench_software_3d.cpp")
        self.assertIn("1280x720", output)

    def test_software_canvas_benchmark_smoke(self):
        output = self.run_benchmark("bench_software_canvas.cpp")
        self.assertIn("1280x720", output)
        self.assertIn("framebuffer bytes", output)

    def test_nearest_texture_sampler_benchmark_smoke(self):
        output = self.run_benchmark("bench_texture_sampling.cpp")
        self.assertIn("nearest RGBA8 sampler", output)
        self.assertIn("generic", output)
        self.assertIn("samples/s", output)


if __name__ == "__main__":
    unittest.main(verbosity=2)
