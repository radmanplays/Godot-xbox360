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
        features = (PORT / "rendering_features.h").read_text(encoding="utf-8")
        canvas = (PORT / "software_canvas.h").read_text(encoding="utf-8")
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        rasterizer_header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("void set_transparent_target(bool p_transparent) { canvas.set_transparent_target(p_transparent); }", rasterizer_header)
        self.assertIn("xbox360_tonemap_aces_curve", features)
        self.assertIn("xbox360_tonemap_aces_fitted_curve", features)
        self.assertNotIn("case XBOX360_TONE_ACES:\n        case XBOX360_TONE_ACES_FITTED:", features)
        self.assertIn("xbox360_canvas_light_blend", features)
        self.assertIn("xbox360_sky_ray_from_inverse_projection", features)
        self.assertIn("xbox360_sky_panorama_uv", features)
        self.assertIn("xbox360_sky_apply_energy", features)
        self.assertIn("xbox360_sky_rgbe9995_to_argb", features)
        self.assertIn("xbox360_sky_average_rgba8", features)
        self.assertIn("xbox360_sky_mix_ambient_srgb", features)
        self.assertIn("environment->ambient_sky_contribution = p_sky_contribution", renderer)
        self.assertIn("get_sky_ambient_linear", renderer)
        self.assertIn("sky_ambient_cache_revision", renderer)
        self.assertIn("xbox360_sky_average_rgba8(base, entry->width, entry->height, average)", renderer)
        self.assertIn("xbox360_sky_mix_ambient_srgb(ambient_srgb, sky_linear", renderer)
        self.assertIn("ambient sky contribution has no usable sky panorama; using ambient colour", renderer)
        self.assertIn("xbox360_sky_argb_from_linear", features)
        self.assertIn("Image::FORMAT_RGBE9995", renderer)
        self.assertIn("source_is_linear_rgbe", renderer)
        self.assertIn("xbox360_sky_rgbe9995_to_argb(rgbe)", renderer)
        self.assertIn("view.sampling.srgb_to_linear = true", renderer)
        self.assertIn("virtual RID sky_create();", rasterizer_header)
        self.assertIn("virtual void sky_set_texture(RID p_sky, RID p_panorama, int p_radiance_size);", rasterizer_header)
        self.assertIn("RasterizerStorageXbox360::sky_create", renderer)
        self.assertIn("RasterizerStorageXbox360::sky_set_texture", renderer)
        self.assertIn("sky->panorama = p_panorama", renderer)
        self.assertIn("sky_owner.owns(p_rid)", renderer)
        self.assertIn("environment->sky = p_sky", renderer)
        self.assertIn("environment->sky_custom_fov = p_scale", renderer)
        self.assertIn("environment->sky_orientation = p_orientation", renderer)
        self.assertIn("RasterizerSceneXbox360::render_sky_background", renderer)
        self.assertIn("storage->sky_get_panorama(p_sky)", renderer)
        self.assertIn("xbox360_sky_ray_from_inverse_projection(inverse_matrix", renderer)
        self.assertIn("xbox360_sky_panorama_uv(world_dir_values, orientation_matrix", renderer)
        self.assertIn("xbox360_sky_apply_energy(sampled, energy)", renderer)
        self.assertIn("sky background has no usable panorama texture; using black", renderer)
        self.assertNotIn("sky environment rendering is unsupported", renderer)
        self.assertIn("scene_xbox360.set_transparent_target(transparent_target)", renderer)
        self.assertIn("environment->background == VS::ENV_BG_SKY", renderer)
        self.assertIn("begin_light_pass", canvas)
        self.assertIn("active_light", canvas)
        self.assertIn("Vector<Xbox360CanvasLightContext> light_contexts", renderer)
        self.assertIn("xbox360_canvas_light_mode_from_shader_source", renderer)
        self.assertIn("texture_normal", renderer)
        self.assertIn("normal_texture_sampling.sampling, uv.x, uv.y", renderer)
        self.assertIn("xbox360_apply_tangent_space_normal_map", renderer)
        self.assertIn("storage->skeleton_get_bone_count(instance->skeleton)", renderer)
        self.assertIn("storage->skeleton_bone_get_transform(instance->skeleton, bone)", renderer)
        self.assertIn("bone_weight_read[vertex * 4 + influence]", renderer)
        self.assertIn("local_position = skin_basis.xform(local_position) + skin_origin", renderer)
        self.assertIn("local_normal = skin_normal_basis.xform(local_normal).normalized()", renderer)
        self.assertIn("skeletal skinning skipped because the mesh bone/weight arrays or attached skeleton are incomplete", renderer)
        rasterizer_header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("RasterizerStorage::MMInterpolator interpolator;", rasterizer_header)
        self.assertIn("return &m->interpolator;", renderer)
        transform3d = renderer.split("::_multimesh_instance_set_transform(", 1)[1].split(
            "void RasterizerStorageXbox360::_multimesh_instance_set_transform_2d", 1)[0]
        transform2d = renderer.split("::_multimesh_instance_set_transform_2d", 1)[1].split(
            "void RasterizerStorageXbox360::_multimesh_instance_set_color", 1)[0]
        instance_color = renderer.split("::_multimesh_instance_set_color", 1)[1].split(
            "void RasterizerStorageXbox360::_multimesh_instance_set_custom_data", 1)[0]
        instance_custom = renderer.split("::_multimesh_instance_set_custom_data", 1)[1].split(
            "RID RasterizerStorageXbox360::_multimesh_get_mesh", 1)[0]
        for setter in (transform3d, transform2d, instance_color, instance_custom):
            self.assertIn("multimesh_set_as_bulk_array_interpolated", setter)
            self.assertIn("m->interpolator._data_curr", setter)
        self.assertIn("multimesh_set_as_bulk_array_interpolated(rid,", renderer)
        self.assertIn("_interpolation_data.notify_free_multimesh(p_rid)", renderer)
        self.assertIn("void RasterizerStorageXbox360::multimesh_set_physics_interpolated", renderer)
        self.assertIn("p_interpolated && !multimesh->interpolator.interpolated", renderer)
        self.assertIn("multimesh->interpolator._data_prev = multimesh->data", renderer)
        self.assertIn("if (tf == VS::MULTIMESH_TRANSFORM_2D) m->interpolator.quality = 0;", renderer)
        self.assertIn("base_alpha_ok && !ci->light_masked", renderer)
        self.assertIn("Vector<Xbox360TextureSamplingView<TextureCacheEntry> > light_views", renderer)
        self.assertIn("Vector<Xbox360CanvasLightContext> light_contexts", renderer)
        self.assertIn("light_views.resize(candidate_light_count)", renderer)
        self.assertNotIn("light_count >= 16", renderer)
        self.assertNotIn("more than 16 lights on one CanvasItem", renderer)
        self.assertIn("draw_antialiased_line", renderer)
        self.assertIn("draw_antialiased_gradient_line", canvas)
        self.assertIn("draw_antialiased_gradient_polyline", canvas)
        self.assertIn("draw_antialiased_gradient_polyline(points.ptr(), colors.ptr()", renderer)
        polygon_case = renderer.split("case Command::TYPE_POLYGON:", 1)[1].split(
            "case Command::TYPE_TRANSFORM:", 1)[0]
        self.assertIn("polygon->antialiasing_use_indices", polygon_case)
        self.assertIn("draw_antialiased_gradient_polyline(outline_points.ptr()", polygon_case)
        self.assertIn("!polygon->antialiasing_use_indices", polygon_case)
        self.assertIn("antialiased textured polygons are unsupported", polygon_case)
        self.assertNotIn("antialiased canvas polygons", polygon_case)
        self.assertIn("put_pixel_coverage", canvas)
        self.assertIn("xbox360_line_coverage", features)
        self.assertIn("line_distance_squared", canvas)
        self.assertIn("mesh_surface_get_blend_shape_arrays", renderer)
        self.assertIn("xbox360_blend_shape_base_weight", renderer)
        self.assertIn("blend_shape_normalized", renderer)
        self.assertIn('StringName("metallic")', renderer)
        self.assertIn("xbox360_metallic_specular_tint", renderer)
        self.assertIn("xbox360_ssao_occlusion", renderer)
        self.assertIn("xbox360_apply_ssao", renderer)
        self.assertIn("xbox360_dof_factor", renderer)
        self.assertIn("xbox360_box_blur_argb", renderer)
        self.assertIn("xbox360_glow_extract", renderer)
        self.assertIn("xbox360_glow_blend", renderer)
        self.assertIn("environment->glow_enabled", renderer)
        self.assertIn("environment->ssao_enabled", renderer)
        self.assertIn("environment->dof_near_enabled", renderer)
        self.assertIn("XBOX360_MAX_MATERIAL_PASSES = 4", features)
        self.assertIn("xbox360_next_material_pass_index", features)
        self.assertIn("material_get_next_pass", rasterizer_header)
        self.assertIn("material_get_next_pass(surface_material)", renderer)
        self.assertIn("xbox360_next_material_pass_index(", renderer)
        self.assertIn("instance->material_overlay.is_valid()", renderer)
        self.assertIn("instance->material_overlay, -1, 0, true, NULL", renderer)
        self.assertNotIn("material_pass < 4", renderer)
        self.assertIn("cyclic material next_pass reference skipped", renderer)
        self.assertIn("material_overlay_pass", renderer)
        self.assertIn("pass_history", renderer)
        self.assertIn("forced_surface >= 0 && surface != forced_surface", renderer)
        self.assertIn('StringName("flags_unshaded")', renderer)
        self.assertIn("material_unshaded", renderer)
        self.assertIn("material_roughness, 1.0f", renderer)
        self.assertIn("postprocess_buffer_a", renderer)
        self.assertIn("postprocess_buffer_b", renderer)
        self.assertNotIn("Vector<uint32_t> glow_source", renderer)
        self.assertNotIn("Vector<uint32_t> glow_temp", renderer)


if __name__ == "__main__":
    unittest.main(verbosity=2)
