#!/usr/bin/env python3
"""Host regressions for the staged Xenos GPU backend."""

import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port/platform/xbox360"


class XenosBackendTests(unittest.TestCase):
    def test_api_neutral_gpu_device_frame_transaction(self):
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "xbox360_gpu_device"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT),
                str(ROOT / "tests/test_xbox360_gpu_device.cpp"),
                "-o", str(executable),
            ])
            subprocess.check_call([str(executable)])

        header = (PORT / "xbox360_gpu_device.h").read_text(encoding="utf-8")
        for forbidden in ("VkInstance", "VkDevice", "VkQueue", "XsdkGpu", "xsdk_gpu_"):
            self.assertNotIn(forbidden, header)
        self.assertIn("submit_and_present()", header)
        self.assertIn("abort_frame()", header)
        self.assertIn("FEATURE_OPAQUE_TRIANGLES", header)

    def test_frame_plan_capacity_and_rejection_contract(self):
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "xenos_frame_plan"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT),
                str(ROOT / "tests/test_xenos_frame_plan.cpp"),
                "-o", str(executable),
            ])
            subprocess.check_call([str(executable)])

    def test_fence_guard_blocks_buffer_reuse_and_cpu_fallback_until_completion(self):
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "xenos_fence_guard"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT),
                str(ROOT / "tests/test_xenos_fence_guard.cpp"),
                "-o", str(executable),
            ])
            subprocess.check_call([str(executable)])

        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        self.assertIn('#include "xenos_fence_guard.h"', header)
        self.assertIn("Xbox360XenosFenceGuard fence_guard", header)
        self.assertIn("fence_guard.blocks_gpu_buffer_writes()", source)
        self.assertIn("fence_guard.blocks_cpu_fallback_upload()", source)
        self.assertIn("if (fence_guard.is_pending())", source)
        self.assertIn("fence_guard.complete()", source)
        self.assertIn("void Xbox360XenosGpuBackend::device_closed()", source)
        self.assertIn("fence_guard.reset_after_device_close()", source)
        self.assertNotIn("pending_gpu_work", source)
        self.assertNotIn("pending_fence", source)

    def test_renderer_records_viewport_blit_canvas_and_transparency_rejections(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("gpu_backend.reject_nested_viewport()", source)
        self.assertIn("gpu_backend.reject_screen_blit()", source)
        self.assertIn("gpu_backend->reject_transparent_draw()", source)
        self.assertIn("gpu_backend->reject_canvas_item()", source)

    def test_runtime_backend_uses_the_tested_frame_plan(self):
        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        plan = (PORT / "xenos_frame_plan.h").read_text(encoding="utf-8")

        self.assertIn('#include "xenos_frame_plan.h"', header)
        self.assertIn("Xbox360XenosFramePlan frame_plan", header)
        self.assertIn("frame_plan.begin_frame(initialized, GPU_VERTEX_CAPACITY)", source)
        self.assertIn("frame_plan.begin_scene(p_supported && opaque_background)", source)
        self.assertIn("frame_plan.record_clear(p_argb)", source)
        self.assertIn("frame_plan.seal_frame()", source)
        self.assertIn("frame_plan.record_opaque_triangles(first_vertex, 3)", source)
        self.assertIn("void Xbox360XenosGpuBackend::reject_screen_blit()", source)
        self.assertIn("void Xbox360XenosGpuBackend::reject_nested_viewport()", source)
        self.assertIn("void Xbox360XenosGpuBackend::reject_transparent_draw()", source)
        self.assertIn("XBOX360_XENOS_REJECT_COMMAND_CAPACITY", plan)
        self.assertIn("XBOX360_XENOS_COMMAND_OPAQUE_TRIANGLES", plan)
        self.assertIn("frame_plan.begin_scene(p_supported && opaque_background)", source)
        self.assertIn("frame_plan.can_append(3)", source)
        self.assertIn("frame_plan.can_submit(GPU_BACKGROUND_VERTICES)", source)
        self.assertIn("frame_plan.reject(XBOX360_XENOS_REJECT_SUBMISSION_FAILURE)", source)
        self.assertIn("frame_plan.record_canvas_item()", source)
        self.assertIn("void Xbox360XenosGpuBackend::reject_canvas_item()", source)
        for reason in ("CANVAS_ITEM", "SCREEN_BLIT", "NESTED_VIEWPORT", "TRANSPARENT_DRAW"):
            self.assertIn("XBOX360_XENOS_REJECT_%s" % reason, plan)
            self.assertIn("bool record_%s(" % reason.lower(), plan)
        self.assertNotIn("bool frame_supported;", header + source)
        self.assertNotIn("scene_started =", source)

        for token in (
            "xsdk_gpu_invalidate",
            "xsdk_gpu_set_depth_stencil",
            "xsdk_gpu_set_shaders",
            "xsdk_gpu_set_vertices",
            "xsdk_gpu_draw",
            "xsdk_gpu_resolve",
            "xsdk_gpu_fence",
            "xsdk_gpu_wait",
        ):
            self.assertIn(token, source)

        for token in (
            "XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE",
            "XBOX360_XENOS_REJECT_VERTEX_CAPACITY",
            "XBOX360_XENOS_REJECT_INVALID_ORDER",
            "XBOX360_XENOS_REJECT_MISSING_CLEAR",
            "bool can_submit",
            "((vertex_count_value - p_background_vertex_count) % 3u) == 0u",
        ):
            self.assertIn(token, plan)


if __name__ == "__main__":
    unittest.main(verbosity=2)
