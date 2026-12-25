#!/usr/bin/env python3
"""Small host-side sanity checks; these do not compile Godot or the xsdk title."""

from pathlib import Path
import ast
import sys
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
            "xsdk_shader_load",
            "xsdk_gpu_set_target",
            "xsdk_gpu_draw",
            "xsdk_gpu_resolve",
            "xsdk_gpu_wait",
            "xsdk_shader_free",
            "xsdk_gpu_free",
            "xsdk_present_open",
            "XamInputGetState",
            "xsdk_present_begin",
            "xsdk_gpu_resolve",
            "xsdk_present_end",
            "xsdk_gpu_close",
        ):
            self.assertIn(token, source)


    def test_bootstrap_submits_a_real_xenos_triangle(self):
        source = (ROOT / "bootstrap/src/main.c").read_text(encoding="utf-8")
        shaders = (ROOT / "bootstrap/src/xenos_triangle_shaders.h").read_text(encoding="utf-8")
        self.assertIn("xsdk_shader_set_vertex_layout", source)
        self.assertIn("xsdk_gpu_set_shaders", source)
        self.assertIn("xsdk_gpu_set_vertices", source)
        self.assertIn("xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, TRIANGLE_VERTEX_COUNT)", source)
        self.assertIn("xsdk_gpu_resolve(address, width, height, DISPLAY_CLEAR_ARGB)", source)
        self.assertIn("triangle_vertex_shader_container", shaders)
        self.assertIn("triangle_pixel_shader_container", shaders)
        self.assertIn("xsdk_gpu_invalidate", source)
        self.assertIn("xsdk_gpu_wait(xsdk_gpu_fence()", source)

    def test_bootstrap_polls_controller_once_per_frame_and_checks_display_size(self):
        source = (ROOT / "bootstrap/src/main.c").read_text(encoding="utf-8")
        self.assertIn("read_controller_buttons(&buttons)", source)
        self.assertIn("if (buttons & INPUT_GAMEPAD_BACK) break", source)
        self.assertIn("if (width == 0 || height == 0)", source)
        self.assertEqual(source.count("XamInputGetState("), 1)

    def test_scsub_works_without_python_file_global(self):
        source_path = ROOT / "godot-port/platform/xbox360/SCsub"
        source = source_path.read_text(encoding="utf-8")
        self.assertNotIn("__file__", source)

        class Node:
            def __init__(self, path):
                self.abspath = path

        class Env(dict):
            def __init__(self):
                super().__init__(XSDK_ROOT="/opt/xsdk")
                self.depends = []
                self.default = []

            def add_program(self, target, files):
                return Node("/repo/bin/godot_xbox360")

            def Dir(self, path):
                assert path == "#platform/xbox360"
                return Node(str(ROOT / "godot-port/platform/xbox360"))

            def File(self, path):
                assert path == "#platform/xbox360/title_metadata.py"
                return Node(str(ROOT / "godot-port/platform/xbox360/title_metadata.py"))

            def Command(self, target, source, command):
                self.command = command
                return Node("/repo/bin/godot_xbox360.xex")

            def Depends(self, target, dependency):
                self.depends.append((target, dependency))

            def Default(self, target):
                self.default.append(target)

        env = Env()
        old_path = list(sys.path)
        metadata_dir = str(ROOT / "godot-port/platform/xbox360")
        try:
            namespace = {"env": env, "Import": lambda name: None}
            exec(compile(source, str(source_path), "exec"), namespace)
            self.assertIn(metadata_dir, namespace["sys"].path)
            self.assertIn("validate_title_metadata", namespace)
        finally:
            sys.path[:] = old_path
        dependencies = [dependency.abspath for _, dependency in env.depends if isinstance(dependency, Node)]
        self.assertIn(str(ROOT / "godot-port/platform/xbox360/title_metadata.py"), dependencies)
        self.assertIn("--title-id", env.command)
        self.assertEqual(len(env.default), 1)

    def test_docs_do_not_claim_completed_engine_port(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8").lower()
        self.assertIn("not a complete graphical export template", readme)
        self.assertIn("software 2d", readme)


if __name__ == "__main__":
    unittest.main(verbosity=2)
