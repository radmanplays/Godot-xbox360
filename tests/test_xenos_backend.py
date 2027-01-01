#!/usr/bin/env python3
"""Host regressions for the staged Xenos GPU backend."""

import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port/platform/xbox360"
DEMO = ROOT / "godot-demo"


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

    def test_fence_guard_and_three_slot_ring_contract(self):
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "xenos_fence_guard"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT),
                str(ROOT / "tests/test_xenos_fence_guard.cpp"),
                "-o", str(executable),
            ])
            subprocess.check_call([str(executable)])

        guard = (PORT / "xenos_fence_guard.h").read_text(encoding="utf-8")
        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        rasterizer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("XBOX360_XENOS_FRAME_SLOT_COUNT = 3", guard)
        self.assertIn("Xbox360XenosFenceGuard frame_fences[GPU_FRAME_SLOTS]", header)
        self.assertIn("frame_fences[frame_slot].blocks_gpu_buffer_writes()", source)
        self.assertIn("frame_fences[frame_slot].begin(submitted_fence)", source)
        self.assertIn("resource_lifetime_guard.mark_untracked_submission()", source)
        self.assertIn("resource_lifetime_guard.can_release_resources(can_release_resources)", source)
        self.assertIn("resource_lifetime_guard.reset_after_device_close()", source)
        self.assertIn("slot_fence.is_pending()", source)
        self.assertIn("xsdk_gpu_fence_done(fence)", source)
        self.assertIn("frame_fences[i].reset_after_device_close()", source)
        self.assertIn("xsdk_present_open(XSDK_DISPLAY_720P, 3, 1", rasterizer)
        present = source[source.index("bool Xbox360XenosGpuBackend::present"):
                         source.index("void Xbox360XenosGpuBackend::finalize")]
        self.assertNotIn("xsdk_gpu_wait", present)
        self.assertIn("xsdk_present_end()", rasterizer)

    def test_xenos_gpu_vertex_capacity_is_below_auto_index_limit(self):
        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        self.assertIn("GPU_VERTEX_CAPACITY = 49152", header)
        self.assertLess(49152, 65536)
        self.assertIn("XENOS_VERTEX_STRIDE = 5u * sizeof(uint32_t)", source)
        self.assertIn("GPU_VERTEX_CAPACITY * XENOS_VERTEX_STRIDE", source)

    def test_xenos_packed_colour_uses_sdk_big_endian_ubyte4n_layout(self):
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "xenos_vertex_format"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT),
                str(ROOT / "tests/test_xenos_vertex_format.cpp"),
                "-o", str(executable),
            ])
            subprocess.check_call([str(executable)])

        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        format_header = (PORT / "xenos_vertex_format.h").read_text(encoding="utf-8")
        self.assertIn("uint32_t color_rgba;", header)
        self.assertIn("XENOS_VERTEX_STRIDE = 5u * sizeof(uint32_t)", source)
        self.assertIn("XSDK_VERTEX_UBYTE4N", source)
        self.assertIn("XSDK_COMPONENT_W, XSDK_COMPONENT_Z, XSDK_COMPONENT_Y, XSDK_COMPONENT_X", source)
        self.assertIn("xbox360_xenos_pack_argb_ubyte4n(p_argb)", source)
        self.assertIn("static_assert(sizeof(GpuVertex) == XENOS_VERTEX_STRIDE", source)
        self.assertIn("0xRRGGBBAA", format_header)
        self.assertNotIn("xenos_color_channel", source)

    def test_gpu_scene_rejects_multisampled_render_targets(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn(
            "xbox360_xenos_sample_count_supported((uint32_t)renderer.get_sample_count())",
            source,
        )

    def test_experimental_xenos_path_is_opt_in_outside_the_demo(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        project = (ROOT / "godot-demo/project.godot").read_text(encoding="utf-8")
        self.assertIn(
            'GLOBAL_DEF("rendering/xbox360/experimental_xenos_gpu", false)',
            source,
        )
        self.assertIn("if (gpu_opt_in && !gpu_backend.initialize(width, height))", source)
        self.assertIn("xbox360/experimental_xenos_gpu=true", project)

    def test_basic3d_reports_fps_from_elapsed_sample_time(self):
        script = (DEMO / "scripts/Basic3D.gd").read_text(encoding="utf-8")
        self.assertIn("var average_fps := float(sample_frames) / sample_elapsed", script)
        self.assertIn('fps=%.2f avg_frame_ms=%.2f worst_frame_ms=%.2f', script)
        self.assertNotIn("fps=%d", script)

    def test_basic3d_hardware_scene_is_gpu_eligible_and_y_switches(self):
        scene = (DEMO / "scenes/Basic3D.tscn").read_text(encoding="utf-8")
        script = (DEMO / "scripts/Basic3D.gd").read_text(encoding="utf-8")
        switch_scene = (DEMO / "scenes/SceneSwitchController.tscn").read_text(encoding="utf-8")
        switch_script = (DEMO / "scripts/SceneSwitchController.gd").read_text(encoding="utf-8")
        desktop_switch_script = (DEMO / "scripts/SceneSwitch.gd").read_text(encoding="utf-8")
        os_source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")

        for canvas_node in ('type="CanvasLayer"', 'type="Label"', 'type="Button"'):
            self.assertNotIn(canvas_node, scene)
        self.assertIn("SceneSwitchController.tscn", scene)
        self.assertIn("ambient_light_sky_contribution = 0.0", scene)
        self.assertEqual(scene.count("flags_unshaded = true"), 2)
        self.assertNotIn('type="DirectionalLight"', scene)
        self.assertNotIn("$Hud", script)
        self.assertIn('type="Node"', switch_scene)
        self.assertIn("InputEventJoypadButton", switch_script)
        self.assertIn("set_process_input(true)", switch_script)
        self.assertIn("JOY_XBOX_Y", switch_script)
        self.assertNotIn("event.device == 0", switch_script)
        self.assertIn("event.pressed", switch_script)
        self.assertIn("get_tree().change_scene(next_scene)", switch_script)
        self.assertIn("InputEventJoypadButton", desktop_switch_script)
        self.assertIn("JOY_XBOX_Y", desktop_switch_script)
        self.assertIn("{ INPUT_GAMEPAD_Y, JOY_XBOX_Y }", os_source)
        self.assertIn("XBOX360 PERF:", script)

    def test_software_3d_opaque_flat_fast_path_contract(self):
        source = (PORT / "software_3d.h").read_text(encoding="utf-8")
        self.assertIn("const bool flat_opaque =", source)
        self.assertIn("const float fast_depth_step_x =", source)
        self.assertIn("const float fast_depth_step_y =", source)
        self.assertIn("if (flat_opaque) {", source)
        self.assertIn("target_pixels[offset] = a.color;", source)
        self.assertIn("fast_depth += fast_depth_step_x;", source)

    def test_3d_mesh_clipping_skips_planes_for_in_range_triangles(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("const bool finite_depths =", source)
        self.assertIn("need_near_clip = depth0 < near_distance", source)
        self.assertIn("need_far_clip = depth0 > far_distance", source)
        self.assertIn("if (need_near_clip) {", source)
        self.assertIn("if (need_far_clip) {", source)
        self.assertIn("Xbox360ClipVertex *clipped_vertices = clip_a;", source)
        self.assertIn("clipped_vertices == clip_a ? clip_b : clip_a", source)
        self.assertIn("depth0 < near_distance && depth1 < near_distance && depth2 < near_distance", source)
        self.assertNotIn("int clipped_count = xbox360_clip_depth_plane(clip_a, 3, clip_b", source)

    def test_static_indexed_3d_backfaces_are_culled_before_lighting(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        mesh = source[source.index("void RasterizerSceneXbox360::render_mesh_instance"):
                      source.index("void RasterizerSceneXbox360::render_scene")]
        self.assertIn("const bool pre_cull_static_vertices = cache_projected_vertices", mesh)
        self.assertIn("if (cache_projected_vertices) cached_projected_positions.resize(vertex_count);", mesh)
        self.assertIn("if (pre_cull_static_vertices) {", mesh)
        self.assertIn("!use_skinning && blend_shapes.size() == 0", mesh)
        self.assertIn("get_static_view_position", mesh)
        self.assertIn("pre_depths_finite", mesh)
        self.assertIn("pre_depths_inside", mesh)
        pre_cull = mesh[mesh.index("const bool pre_cull_static_vertices"):
                        mesh.index("prepare_vertex(ia);")]
        self.assertIn("xbox360_software_3d_should_cull(pre_screen_area, material_cull_mode)", pre_cull)
        self.assertIn("vertex_ready.write[source_vertex] |= 2u;", pre_cull)
        self.assertIn("vertex_ready[vertex] & 1u", mesh)
        self.assertIn("vertex_ready.write[vertex] |= 1u;", mesh)
        # Clipped and deforming geometry must continue through the established path.
        self.assertIn("if (need_near_clip) {", mesh)
        self.assertIn("if (need_far_clip) {", mesh)

    def test_indexed_mesh_projection_cache_and_clipped_vertices_are_safe(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        clipper = source[source.index("struct Xbox360ClipVertex"):
                         source.index("static Color xbox360_shade_vertex")]
        mesh = source[source.index("void RasterizerSceneXbox360::render_mesh_instance"):
                      source.index("void RasterizerSceneXbox360::render_scene")]

        self.assertIn("int source_vertex;", clipper)
        self.assertIn("if (output_count < 8) output[output_count++] = b;", clipper)
        self.assertEqual(clipper.count("output[output_count].source_vertex = -1;"), 2)
        self.assertIn("clip_a[0].source_vertex = ia;", mesh)
        self.assertIn("clip_a[1].source_vertex = ib;", mesh)
        self.assertIn("clip_a[2].source_vertex = ic;", mesh)
        self.assertIn("const bool cache_projected_vertices = indices.size() > 0", mesh)
        self.assertIn("cached_projected_positions.resize(vertex_count);", mesh)
        self.assertIn("(vertex_ready[source_vertex] & 2u) == 0u", mesh)
        self.assertIn("vertex_ready.write[source_vertex] |= 2u;", mesh)
        self.assertIn("projection.xform(cv[v]->view_position)", mesh)

    def test_console_scene_profiler_separates_geometry_transparency_resolve_and_post(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("XBOX360 SCENE:", source)
        self.assertIn("geometry_start_ms", source)
        self.assertIn("geometry_ms", source)
        self.assertIn("transparent_start_ms", source)
        self.assertIn("transparent_ms", source)
        self.assertIn("resolve_start_ms", source)
        self.assertIn("resolve_ms", source)
        self.assertIn("post_start_ms", source)
        self.assertIn("post_ms", source)
        self.assertIn("avg_prep_ms", source)
        self.assertIn("avg_geometry_ms", source)
        self.assertIn("worst_geometry_ms", source)
        self.assertIn("avg_transparent_ms", source)
        self.assertIn("avg_resolve_ms", source)
        self.assertIn("avg_post_ms", source)
        self.assertIn("avg_cull_instances", source)
        self.assertIn("avg_transparent_tris", source)
        self.assertIn("gpu_backend && gpu_backend->will_present()", source)

    def test_console_presenter_reports_monotonic_cpu_and_vblank_metrics(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("#include <time.h>", source)
        self.assertIn("clock_gettime(CLOCK_MONOTONIC, &now)", source)
        self.assertIn("XBOX360 PRESENT:", source)
        self.assertIn("xsdk_present_stats(&stats)", source)
        self.assertIn("avg_begin_wait_ms", source)
        self.assertIn("avg_convert_ms", source)
        self.assertIn("avg_upload_ms", source)
        self.assertIn("stats.missed", source)
        self.assertIn("stats.late", source)
        self.assertIn("stats.longest_wait_us", source)
        self.assertIn("now_ms - window_start_ms < 1000.0", source)

    def test_unshaded_3d_skips_normal_transform_and_lighting_cache(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("has_normals && !material_unshaded", source)
        self.assertIn("material_unshaded && !emission_enabled", source)
        self.assertNotIn("cached_view_normals", source)
        self.assertIn("normal_map_active && normal_map_attributes_valid", source)
        self.assertIn("need_normal_attributes = has_normals && !material_unshaded", source)
        self.assertIn("need_tangent_attributes = normal_map_active", source)
        self.assertIn("normal_map_requested && !material_unshaded", source)
        self.assertIn("(normal_map_active || use_alpha_scissor || surface_transparent)", source)
        self.assertIn("Vector3 local_normal = need_normal_attributes ?", source)
        self.assertIn("Vector3 local_tangent = need_tangent_attributes ?", source)
        self.assertIn("if (need_normal_attributes)", source)
        self.assertIn("local_normal = normal_read[vertex]", source)
        self.assertIn("if (need_tangent_attributes)", source)
        self.assertIn("const float model_view_handedness = need_tangent_attributes ?", source)
        self.assertIn("if (need_normal_attributes || need_tangent_attributes)", source)

    def test_gpu_frames_skip_cpu_clear_publish_and_fullscreen_blit(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")

        self.assertIn("bool deferred_cpu_clear_pending = false;", header)
        self.assertIn("bool gpu_screen_blit_deferred = false;", header)
        self.assertIn("void apply_deferred_cpu_clear();", header)
        self.assertIn("bool depth_clear_provided;", header)
        self.assertNotIn("bool cpu_depth_clear_pending;", header)
        self.assertNotIn("bool deferred_depth_clear_pending;", header)
        self.assertNotIn("deferred_depth_clear_pending =", source)

        clear = source[source.index("void RasterizerXbox360::clear_render_target"):
                       source.index("void RasterizerXbox360::blit_render_target_to_screen")]
        self.assertIn("gpu_clear_can_be_deferred", clear)
        self.assertIn("gpu_backend.is_frame_supported()", clear)
        self.assertIn("active_target->msaa_samples <= 1", clear)
        self.assertIn("deferred_cpu_clear_pixels = current_framebuffer;", clear)
        self.assertIn("deferred_cpu_clear_depth = current_depthbuffer;", clear)
        self.assertIn("scene_xbox360.mark_depth_clear_provided();", clear)
        self.assertIn("apply_deferred_cpu_clear()", source)

        self.assertIn("if (!depth_clear_provided) renderer.clear_depth();", source)
        self.assertIn("depth_clear_provided = false;", source)

        flush = source[source.index("void RasterizerXbox360::flush_current_render_target"):
                       source.index("void RasterizerXbox360::configure_current_render_target")]
        self.assertIn("gpu_backend.will_present()", flush)
        self.assertIn("return;", flush)

        callback = source[source.index("void RasterizerXbox360::on_gpu_frame_rejected"):
                          source.index("void RasterizerXbox360::configure_current_render_target")]
        self.assertIn("apply_deferred_cpu_clear()", callback)
        self.assertIn("scene_xbox360.flush_deferred()", callback)
        self.assertIn("blit_was_deferred", callback)

        blit = source[source.index("void RasterizerXbox360::blit_render_target_to_screen"):
                      source.index("void RasterizerXbox360::output_lens_distorted_to_screen")]
        self.assertIn("full_screen_gpu_blit", blit)
        self.assertIn("gpu_screen_blit_deferred = true;", blit)
        self.assertIn("if (full_screen_gpu_blit) {", blit)
        self.assertIn("gpu_screen_blit_deferred = true;", blit)
        self.assertIn("memcpy(framebuffer, target->pixels", blit)
        self.assertIn("RENDER_TARGET_TRANSPARENT", blit)
        self.assertIn("RENDER_TARGET_VFLIP", blit)

        present = source[source.index("void RasterizerXbox360::present_frame"):
                         source.index("void RasterizerXbox360::end_frame")]
        self.assertIn("gpu_backend.present(address)", present)
        self.assertIn("apply_deferred_cpu_clear()", present)
        self.assertIn("scene_xbox360.flush_deferred()", present)
        self.assertIn("memcpy(framebuffer, target->pixels", present)

        acquire_failure = present[present.index("if (!NT_SUCCESS(status))"):
                                  present.index("const double begin_wait_ms")]
        self.assertIn("apply_deferred_cpu_clear()", acquire_failure)
        self.assertIn("scene_xbox360.flush_deferred()", acquire_failure)
        self.assertIn("gpu_screen_blit_deferred = false;", acquire_failure)

        gpu_success = present[present.index("if (gpu_backend.present(address))"):
                              present.index("xsdk_present_end();")]
        self.assertIn("scene_xbox360.discard_deferred();", gpu_success)

    def test_immediate_and_multimesh_can_share_xenos_triangle_stream(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        instance_gate = source[source.index("Immediate geometry and MultiMesh instances"):
                               source.index("if (instance->base_type == VS::INSTANCE_MESH)")]
        self.assertIn("instance->base_type != VS::INSTANCE_IMMEDIATE", instance_gate)
        self.assertIn("instance->base_type != VS::INSTANCE_MULTIMESH", instance_gate)
        self.assertIn("render_mesh_instance(instance, mesh, instance->transform * local_transform", source)

    def test_xenos_stats_are_sampled_without_waiting_and_logged_infrequently(self):
        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        self.assertIn("uint32_t stats_frames;", header)
        self.assertIn("XsdkGpuStats previous_stats;", header)
        self.assertIn("++stats_frames >= 300u", source)
        self.assertIn("xsdk_gpu_stats(&current_stats);", source)
        self.assertIn("XENOS PERF: frames=300", source)
        self.assertIn("bg_drawn=%u bg_reused=%u", source)
        self.assertIn("background_quads_drawn", header)
        self.assertIn("background_quads_reused", header)
        self.assertIn("previous_background_quads_drawn", header)
        self.assertIn("previous_background_quads_reused", header)
        self.assertIn("current_stats.waited_us - previous_stats.waited_us", source)
        self.assertIn("current_stats.system_draws - previous_stats.system_draws", source)
        self.assertIn("previous_stats = current_stats;", source)
        stats = source[source.index("/* Snapshot the xSDK counters each frame"):
                       source.index("/* Three vertex buffers match the three display buffers.")]
        self.assertNotIn("xsdk_gpu_wait", stats)

    def test_xenos_backend_reuses_resolve_clear_when_xam_did_not_draw(self):
        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")

        for token in ("last_system_draws", "last_resolve_clear_color",
                      "frame_background_vertices", "previous_frame_resolved",
                      "reuse_edram_clear_candidate"):
            self.assertIn(token, header)

        begin_frame = source[source.index("void Xbox360XenosGpuBackend::begin_frame()"):
                             source.index("void Xbox360XenosGpuBackend::set_clear_color")]
        self.assertIn("xsdk_gpu_stats(&current_stats);", begin_frame)
        self.assertIn("previous_frame_resolved &&", begin_frame)
        self.assertIn("current_stats.system_draws == last_system_draws", begin_frame)
        self.assertIn("last_system_draws = current_stats.system_draws;", begin_frame)
        self.assertNotIn("xsdk_gpu_wait", begin_frame[begin_frame.index("/* Snapshot"):])

        begin_scene = source[source.index("bool Xbox360XenosGpuBackend::begin_scene"):
                             source.index("bool Xbox360XenosGpuBackend::append_screen_vertex")]
        self.assertIn("xbox360_xenos_can_reuse_resolved_clear(", begin_scene)
        self.assertIn("reuse_edram_clear_candidate", begin_scene)
        reuse_helper = (PORT / "xenos_frame_plan.h").read_text(encoding="utf-8")
        self.assertIn("xbox360_xenos_can_reuse_resolved_clear", reuse_helper)
        self.assertIn("p_scene_background == p_previous_resolve_clear", reuse_helper)
        self.assertIn("p_next_resolve_clear == p_previous_resolve_clear", reuse_helper)
        self.assertIn("frame_background_vertices = can_reuse_clear ? 0u : GPU_BACKGROUND_VERTICES;", begin_scene)
        self.assertIn("frame_background_vertices == 0u || append_background", begin_scene)

        present = source[source.index("bool Xbox360XenosGpuBackend::present"):
                         source.index("void Xbox360XenosGpuBackend::finalize")]
        self.assertIn("frame_plan.can_submit(frame_background_vertices)", present)
        self.assertIn("const uint32_t index_count = frame_plan.vertex_count();", present)
        self.assertIn("vertex_indexer.get_vertex_count()", present)
        self.assertIn("xsdk_gpu_invalidate(xsdk_gpu_address(index_buffers[frame_slot]), index_bytes)", present)
        self.assertIn("xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, index_address", present)
        self.assertIn("index_count - frame_background_vertices, false", present)
        self.assertNotIn("xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST", present)
        self.assertIn("last_resolve_clear_color = clear_color;", present)
        self.assertIn("previous_frame_resolved = true;", present)
        self.assertIn("++background_quads_reused;", present)
        self.assertIn("++background_quads_drawn;", present)

    def test_xenos_backend_deduplicates_vertices_into_indexed_draws(self):
        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        source = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        helper = (PORT / "xenos_index_stream.h").read_text(encoding="utf-8")

        self.assertIn("GPU_HASH_CAPACITY = 131072", header)
        self.assertIn("volatile uint32_t *index_buffers[GPU_FRAME_SLOTS];", header)
        self.assertIn("Xbox360XenosVertexIndexer vertex_indexer;", header)
        self.assertIn("vertex_indexer.find_or_insert(key, vertex_index, inserted)", source)
        self.assertIn("xbox360_xenos_pack_indices_be", source)
        self.assertIn("xsdk_gpu_draw_indexed", source)
        self.assertIn("xsdk_gpu_invalidate(xsdk_gpu_address(index_buffers[frame_slot]), index_bytes)", source)
        self.assertIn("memcmp(keys[index].words, key.words, sizeof(key.words)) == 0", helper)
        self.assertIn("bool find_or_insert", helper)
        self.assertIn("r_inserted = false;", helper)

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
        self.assertIn("frame_plan.begin_frame(frame_slot_ready, GPU_VERTEX_CAPACITY)", source)
        self.assertIn("frame_plan.begin_scene(p_supported && opaque_background)", source)
        self.assertIn("frame_plan.record_clear(p_argb)", source)
        self.assertIn("frame_plan.seal_frame()", source)
        self.assertIn("frame_plan.record_opaque_triangles(first_vertex, 3)", source)
        self.assertIn("void Xbox360XenosGpuBackend::reject_screen_blit()", source)
        self.assertIn("void Xbox360XenosGpuBackend::reject_nested_viewport()", source)
        self.assertIn("void Xbox360XenosGpuBackend::reject_transparent_draw()", source)
        self.assertIn("XBOX360_XENOS_REJECT_COMMAND_CAPACITY", plan)
        self.assertIn("XBOX360_XENOS_COMMAND_OPAQUE_TRIANGLES", plan)
        self.assertIn("frame_plan.can_append(3)", source)
        self.assertIn("frame_plan.can_submit(frame_background_vertices)", source)
        self.assertIn("XBOX360_XENOS_REJECT_SUBMISSION_FAILURE", plan)
        self.assertIn("frame_fences[frame_slot].begin(submitted_fence)", source)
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

    def test_deferred_cpu_clear_fallback_is_host_tested_and_ordered(self):
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "xenos_fallback"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT),
                str(ROOT / "tests/test_xenos_fallback.cpp"),
                "-o", str(executable),
            ])
            subprocess.check_call([str(executable)])

        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        apply_clear = source[source.index("void RasterizerXbox360::apply_deferred_cpu_clear"):
                             source.index("void RasterizerXbox360::on_gpu_frame_rejected")]
        self.assertIn("xbox360_apply_deferred_cpu_clear(", apply_clear)
        self.assertLess(apply_clear.index("xbox360_apply_deferred_cpu_clear("),
                        apply_clear.index("deferred_cpu_clear_pending = false;"))

        callback = source[source.index("void RasterizerXbox360::on_gpu_frame_rejected"):
                          source.index("void RasterizerXbox360::configure_current_render_target")]
        restore = callback.index("apply_deferred_cpu_clear()")
        replay = callback.index("scene_xbox360.flush_deferred()")
        publish = callback.index("render_target_update_texture")
        copy_back = callback.index("memcpy(self->framebuffer, target->pixels")
        self.assertLess(restore, replay)
        self.assertLess(replay, publish)
        self.assertLess(publish, copy_back)
        self.assertIn("self->gpu_screen_blit_deferred = false;", callback)

    def test_fallback_keeps_background_colour_and_clears_empty_frames(self):
        source = (Path(__file__).resolve().parent.parent /
                  "godot-port/platform/xbox360/rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("deferred_background_color = packed;", source)
        flush = source.split("bool RasterizerSceneXbox360::flush_deferred() {")[1]
        self.assertLess(flush.index("= deferred_background_color;"), flush.index("draw_triangle"))
        blit = source.split("void RasterizerXbox360::blit_render_target_to_screen(")[1]
        self.assertLess(blit.index("apply_deferred_cpu_clear();"),
                        blit.index("render_target_update_texture"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
