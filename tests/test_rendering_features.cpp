#include "rendering_features.h"
#include "software_3d.h"
#include "software_canvas.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

static uint32_t fnv1a(const uint32_t *data, size_t count) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < count; ++i) {
        uint32_t word = data[i];
        for (int byte = 0; byte < 4; ++byte) {
            hash ^= (word >> (byte * 8)) & 255u;
            hash *= 16777619u;
        }
    }
    return hash;
}

static uint32_t reference_nearest_texture_sample(const Xbox360TextureSampling &sampling,
        double u, double v, float lod) {
    u = xbox360_texture_wrap_coordinate_double(u, sampling.repeat, sampling.mirrored_repeat);
    v = xbox360_texture_wrap_coordinate_double(v, sampling.repeat, sampling.mirrored_repeat);
    float level_f = sampling.mipmaps ? lod : 0.0f;
    if (level_f != level_f || level_f < 0.0f) level_f = 0.0f;
    const int max_level = sampling.mip_count - 1;
    if (level_f > (float)max_level) level_f = (float)max_level;
    const int level = xbox360_texture_lod_level(level_f, sampling.mip_count, false);
    float rgba[4];
    xbox360_sample_mip_level(sampling.mips[level], u, v, sampling.repeat,
            sampling.mirrored_repeat, false, false, rgba);
    return ((uint32_t)xbox360_float_to_u8(rgba[3]) << 24) |
            ((uint32_t)xbox360_float_to_u8(rgba[0]) << 16) |
            ((uint32_t)xbox360_float_to_u8(rgba[1]) << 8) |
            (uint32_t)xbox360_float_to_u8(rgba[2]);
}

int main() {
    /* Texture flags, mip levels and LOD helpers. */
    assert(xbox360_mipmap_level_size(256, 0) == 256);
    assert(xbox360_mipmap_level_size(256, 1) == 128);
    assert(xbox360_mipmap_level_size(256, 8) == 1);
    assert(xbox360_mipmap_level_size(256, 20) == 1);
    assert(xbox360_mipmap_chain_levels(1) == 1);
    assert(xbox360_mipmap_chain_levels(8) == 4);
    assert(xbox360_mipmap_chain_levels(0) == 0);
    assert(xbox360_texture_lod_level(-1.0f, 4, true) == 0);
    assert(xbox360_texture_lod_level(0.49f, 4, true) == 0);
    assert(xbox360_texture_lod_level(0.51f, 4, true) == 1);
    assert(xbox360_texture_lod_level(1.9f, 4, false) == 1);
    assert(xbox360_texture_lod_level(99.0f, 4, true) == 3);
    assert(xbox360_anisotropic_lod(3.0f, 4.0f, 8) == 1.0f);
    assert(xbox360_anisotropic_lod(3.0f, 16.0f, 4) == 1.0f);
    assert(xbox360_anisotropic_lod(1.0f, 4.0f, 1) == 1.0f);

    /* Mip downsample averages in linear light for sRGB textures. */
    const uint8_t checker_rgba[16] = {
        0, 0, 0, 255, 255, 255, 255, 255,
        255, 255, 255, 255, 0, 0, 0, 255
    };
    uint8_t one_texel[4];
    xbox360_downsample_mip_rgba8(checker_rgba, 2, 2, one_texel, 1, 1, false);
    assert(one_texel[0] == 128 && one_texel[1] == 128 && one_texel[2] == 128 && one_texel[3] == 255);
    xbox360_downsample_mip_rgba8(checker_rgba, 2, 2, one_texel, 1, 1, true);
    assert(one_texel[0] == 188 && one_texel[1] == 188 && one_texel[2] == 188 && one_texel[3] == 255);

    /* Shared sampler: sRGB-aware bilinear filtering, mip levels, trilinear
     * blend and mirrored wrap. */
    const uint8_t black_white[8] = { 0, 0, 0, 255, 255, 255, 255, 255 };
    Xbox360TextureMipLevel bw_level(&black_white[0], 2, 1);
    Xbox360TextureSampling sampling;
    sampling.mips = &bw_level;
    sampling.mip_count = 1;
    sampling.filter = true;
    assert(xbox360_sample_texture_rgba8(sampling, 0.5, 0.5, 0.0f) == 0xFF808080u);
    sampling.srgb_to_linear = true;
    assert(xbox360_sample_texture_rgba8(sampling, 0.5, 0.5, 0.0f) == 0xFFBCBCBCu);
    const uint8_t red_blue[16] = { 0, 0, 255, 255, 255, 0, 0, 255 };
    Xbox360TextureMipLevel mip_levels[2] = {
        Xbox360TextureMipLevel(red_blue, 1, 1),
        Xbox360TextureMipLevel(red_blue + 4, 1, 1)
    };
    Xbox360TextureSampling mip_sampling;
    mip_sampling.mips = mip_levels;
    mip_sampling.mip_count = 2;
    mip_sampling.filter = true;
    mip_sampling.mipmaps = true;
    mip_sampling.trilinear = true;
    assert(xbox360_sample_texture_rgba8(mip_sampling, 0.5, 0.5, 0.5f) == 0xFF800080u);
    mip_sampling.trilinear = false;
    assert(xbox360_sample_texture_rgba8(mip_sampling, 0.5, 0.5, 0.9f) == 0xFF0000FFu);
    mip_sampling.trilinear = true;
    assert(xbox360_sample_texture_rgba8(mip_sampling, 0.5, 0.5, 1.0f) == 0xFFFF0000u);
    mip_sampling.trilinear = false;
    mip_sampling.mirrored_repeat = true;
    Xbox360TextureMipLevel mirror_level(red_blue, 1, 1);
    mip_sampling.mips = &mirror_level;
    mip_sampling.mip_count = 1;
    mip_sampling.mipmaps = false;
    mip_sampling.filter = false;
    assert(xbox360_sample_texture_rgba8(mip_sampling, 1.0, 0.0, 0.0f) == 0xFF0000FFu);

    /* Direct nearest RGBA8 reads must exactly match the float sampler for
     * repeat, mirrored-repeat, clamp and mip-level selection, including UVs
     * on and outside every texture edge. */
    uint8_t nearest_base[3 * 2 * 4];
    uint8_t nearest_mip[4];
    for (int i = 0; i < 6; ++i) {
        nearest_base[i * 4 + 0] = (uint8_t)(i * 31 + 3);
        nearest_base[i * 4 + 1] = (uint8_t)(i * 19 + 7);
        nearest_base[i * 4 + 2] = (uint8_t)(i * 11 + 13);
        nearest_base[i * 4 + 3] = (uint8_t)(i * 37 + 17);
    }
    nearest_mip[0] = 201; nearest_mip[1] = 101;
    nearest_mip[2] = 51; nearest_mip[3] = 151;
    Xbox360TextureMipLevel nearest_levels[2] = {
        Xbox360TextureMipLevel(nearest_base, 3, 2),
        Xbox360TextureMipLevel(nearest_mip, 1, 1)
    };
    const double nearest_uv[] = {
        -3.25, -1.0, -0.25, -0.001, 0.0, 0.1, 0.5, 0.99, 1.0, 1.25, 2.5
    };
    const float nearest_lods[] = { -0.5f, 0.0f, 0.49f, 0.51f, 1.0f, 5.0f };
    for (int wrap = 0; wrap < 3; ++wrap) {
        Xbox360TextureSampling nearest_sampling;
        nearest_sampling.mips = nearest_levels;
        nearest_sampling.mip_count = 2;
        nearest_sampling.mipmaps = true;
        nearest_sampling.trilinear = true; // Nearest filtering still selects one level.
        nearest_sampling.repeat = wrap == 0;
        nearest_sampling.mirrored_repeat = wrap == 1;
        for (size_t lod = 0; lod < sizeof(nearest_lods) / sizeof(nearest_lods[0]); ++lod) {
            for (size_t u = 0; u < sizeof(nearest_uv) / sizeof(nearest_uv[0]); ++u) {
                for (size_t v = 0; v < sizeof(nearest_uv) / sizeof(nearest_uv[0]); ++v) {
                    const uint32_t expected = reference_nearest_texture_sample(
                            nearest_sampling, nearest_uv[u], nearest_uv[v], nearest_lods[lod]);
                    const uint32_t actual = xbox360_sample_texture_rgba8(
                            nearest_sampling, nearest_uv[u], nearest_uv[v], nearest_lods[lod]);
                    assert(actual == expected);
                }
            }
        }
    }

    /* Triangle LOD uses texel footprint and anisotropic major/minor ratio. */
    const float square_uv[3][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f } };
    const float square_screen[3][2] = { { 0.0f, 0.0f }, { 2.0f, 0.0f }, { 0.0f, 2.0f } };
    assert(fabsf(xbox360_texture_triangle_lod(square_uv, square_screen, 512, 512, 1, 0.0f) - 8.0f) < 0.01f);
    const float stretch_screen[3][2] = { { 0.0f, 0.0f }, { 4.0f, 0.0f }, { 0.0f, 1.0f } };
    assert(fabsf(xbox360_texture_triangle_lod(square_uv, stretch_screen, 64, 64, 1, 0.0f) - 6.0f) < 0.01f);
    assert(fabsf(xbox360_texture_triangle_lod(square_uv, stretch_screen, 64, 64, 4, 0.0f) - 4.0f) < 0.01f);

    /* sRGB/linear conversion is monotonic and round-trips mid-tones. */
    assert(xbox360_srgb_to_linear_channel(0.0f) == 0.0f);
    assert(fabsf(xbox360_srgb_to_linear_channel(1.0f) - 1.0f) < 1.0e-6f);
    assert(xbox360_srgb_to_linear_channel(0.5f) < 0.5f);
    for (int i = 0; i <= 255; i += 17) {
        const float srgb = i / 255.0f;
        const float round_trip = xbox360_linear_to_srgb_channel(xbox360_srgb_to_linear_channel(srgb));
        assert(fabsf(round_trip - srgb) < 0.005f);
    }
    assert(xbox360_argb_to_linear(0xFF808080u) == 0xFF373737u);
    assert(xbox360_argb_from_linear(0xFF373737u) == 0xFF808080u);

    /* Emission and alpha scissor. */
    assert(xbox360_apply_emission(0xFF404040u, 0xFFFFFFFFu, 0.0f, XBOX360_EMISSION_ADD, true) == 0xFF404040u);
    assert(xbox360_apply_emission(0xFF000000u, 0xFFFFFFFFu, 1.0f, XBOX360_EMISSION_ADD, true) == 0xFFFFFFFFu);
    assert(xbox360_apply_emission(0xFF808080u, 0xFF808080u, 1.0f, XBOX360_EMISSION_MULTIPLY, true) == 0xFFC0C0C0u);
    assert(xbox360_alpha_scissor_pass(0x80FFFFFFu, 0.5f, true));
    assert(!xbox360_alpha_scissor_pass(0x7FFFFFFFu, 0.5f, true));
    assert(xbox360_alpha_scissor_pass(0x00FFFFFFu, 0.5f, false));
    assert(!xbox360_alpha_scissor_pass(0xFFFFFFFFu, -1.0f, true));

    /* Specular/roughness approximation. */
    /* GGX lobe: peaks at n·h = 1, narrows with roughness, and stays inside
     * [0, 1] so one light cannot exceed its own radiance. */
    assert(xbox360_specular_factor(1.0f, 1.0f, 1.0f, 0.5f, 1.0f) == 1.0f);
    assert(xbox360_specular_factor(0.9f, 1.0f, 1.0f, 0.5f, 1.0f) >
            xbox360_specular_factor(0.5f, 1.0f, 1.0f, 0.5f, 1.0f));
    /* A rougher lobe is wider, so it keeps more energy away from the peak. */
    assert(xbox360_specular_factor(0.7f, 1.0f, 1.0f, 0.2f, 1.0f) <
            xbox360_specular_factor(0.7f, 1.0f, 1.0f, 0.9f, 1.0f));
    assert(xbox360_specular_factor(0.9f, 1.0f, 1.0f, 0.5f, 0.5f) <
            xbox360_specular_factor(0.9f, 1.0f, 1.0f, 0.5f, 1.0f));
    assert(xbox360_specular_factor(0.9f, 0.0f, 1.0f, 0.5f, 1.0f) == 0.0f);
    assert(xbox360_specular_factor(0.9f, 1.0f, 0.0f, 0.5f, 1.0f) == 0.0f);
    assert(xbox360_specular_factor(-1.0f, 1.0f, 1.0f, 0.5f, 1.0f) == 0.0f);
    assert(xbox360_specular_factor(0.5f, 1.0f, 1.0f, 0.5f, 0.0f) == 0.0f);
    assert(xbox360_specular_factor(NAN, 1.0f, 1.0f, 0.5f, 1.0f) == 0.0f);
    assert(xbox360_specular_factor(0.5f, 1.0f, 1.0f, NAN, 1.0f) ==
            xbox360_specular_factor(0.5f, 1.0f, 1.0f, 0.05f, 1.0f));

    /* Sky gradient, fog and water-vapor free environment helpers. */
    const float top[3] = {0.1f, 0.2f, 0.8f};
    const float horizon[3] = {0.8f, 0.7f, 0.6f};
    const float ground_horizon[3] = {0.5f, 0.5f, 0.5f};
    const float ground_bottom[3] = {0.1f, 0.1f, 0.1f};
    float sky[3];
    xbox360_sky_gradient(1.0f, top, horizon, ground_horizon, ground_bottom, sky);
    assert(fabsf(sky[2] - 0.8f) < 1.0e-6f);
    xbox360_sky_gradient(0.0f, top, horizon, ground_horizon, ground_bottom, sky);
    assert(fabsf(sky[0] - 0.8f) < 1.0e-6f);
    xbox360_sky_gradient(-1.0f, top, horizon, ground_horizon, ground_bottom, sky);
    assert(fabsf(sky[0] - 0.1f) < 1.0e-6f);
    assert(xbox360_fog_factor_depth(5.0f, 10.0f, 100.0f, 0.5f) == 0.0f);
    assert(fabsf(xbox360_fog_factor_depth(55.0f, 10.0f, 100.0f, 0.0f) - 0.5f) < 1.0e-6f);
    assert(xbox360_fog_factor_depth(55.0f, 10.0f, 100.0f, 1.0f) < 0.5f);
    assert(xbox360_fog_factor_depth(200.0f, 10.0f, 100.0f, 0.5f) == 1.0f);
    const float fog_color[3] = {0.2f, 0.3f, 0.4f};
    const float scene_color[3] = {1.0f, 0.0f, 0.0f};
    float fogged[3];
    xbox360_apply_fog(scene_color, fog_color, 1.0f, fogged);
    assert(fabsf(fogged[0] - 0.2f) < 1.0e-6f);

    /* Height fog follows pow(smoothstep(min, max, y), curve). */
    assert(xbox360_fog_factor_height(-1.0f, 0.0f, 10.0f, 1.0f) == 0.0f);
    assert(xbox360_fog_factor_height(11.0f, 0.0f, 10.0f, 1.0f) == 1.0f);
    assert(fabsf(xbox360_fog_factor_height(5.0f, 0.0f, 10.0f, 1.0f) - 0.5f) < 1.0e-6f);
    assert(fabsf(xbox360_fog_factor_height(5.0f, 0.0f, 10.0f, 2.0f) - 0.25f) < 1.0e-6f);
    assert(fabsf(xbox360_fog_depth_z(55.0f, 10.0f, 100.0f) - 0.5f) < 1.0e-6f);
    float transmitted_fog[3];
    const float bright_scene[3] = {0.8f, 0.2f, 0.2f};
    xbox360_fog_color_transmit(bright_scene, fog_color, 0.5f, 1.0f, transmitted_fog);
    assert(fabsf(transmitted_fog[0] - 0.5f) < 1.0e-6f);
    assert(fabsf(transmitted_fog[1] - 0.3f) < 1.0e-6f);
    xbox360_fog_color_transmit(bright_scene, fog_color, 1.0f, 1.0f, transmitted_fog);
    assert(fabsf(transmitted_fog[0] - 0.2f) < 1.0e-6f);

    /* 2D skeleton skinning applies S * sum(weight * bone) * S^-1. */
    const float skin_point[2] = {2.0f, 3.0f};
    const float identity_2d[6] = {1, 0, 0, 1, 0, 0};
    const float translate_bone[6] = {1, 0, 0, 1, 10, 20};
    const float bone_list[1][6] = {{1, 0, 0, 1, 10, 20}};
    const int one_bone[4] = {0, 0, 0, 0};
    const float one_weight[4] = {1, 0, 0, 0};
    float skinned_point[2];
    xbox360_skin_canvas_point(skin_point, one_bone, one_weight, 1,
            bone_list, identity_2d, skinned_point);
    assert(fabsf(skinned_point[0] - 12.0f) < 1.0e-5f);
    assert(fabsf(skinned_point[1] - 23.0f) < 1.0e-5f);
    const float two_bones[2][6] = {
        {2, 0, 0, 1, 0, 0}, {1, 0, 0, 1, 5, 0}
    };
    const int two_indices[4] = {0, 1, 0, 0};
    const float two_weights[4] = {0.5f, 0.5f, 0.0f, 0.0f};
    xbox360_skin_canvas_point(skin_point, two_indices, two_weights, 2,
            two_bones, identity_2d, skinned_point);
    assert(fabsf(skinned_point[0] - 5.5f) < 1.0e-5f);
    assert(fabsf(skinned_point[1] - 3.0f) < 1.0e-5f);
    const float scaled_base[6] = {2, 0, 0, 2, 0, 0};
    xbox360_skin_canvas_point(skin_point, one_bone, one_weight, 1,
            &translate_bone, scaled_base, skinned_point);
    assert(fabsf(skinned_point[0] - 22.0f) < 1.0e-5f);
    assert(fabsf(skinned_point[1] - 43.0f) < 1.0e-5f);
    const float zero_weights[4] = {0, 0, 0, 0};
    xbox360_skin_canvas_point(skin_point, one_bone, zero_weights, 1,
            bone_list, identity_2d, skinned_point);
    assert(skinned_point[0] == 2.0f && skinned_point[1] == 3.0f);

    /* Auto exposure averages max linear RGB and adapts/clamps temporal value. */
    const uint32_t exposure_pixels[4] = { 0xFF808080u, 0xFF808080u, 0x00000000u, 0xFF808080u };
    const float exposure_average = xbox360_auto_exposure_scene_average(exposure_pixels, 3);
    assert(fabsf(exposure_average - 0.2158605f) < 1.0e-4f);
    assert(xbox360_auto_exposure_scene_average(nullptr, 4) == 0.0f);
    assert(fabsf(xbox360_auto_exposure_adapt(0.5f, 0.0f, false, 0.05f, 0.2f, 0.5f, 1.0f) - 0.2f) < 1.0e-6f);
    assert(fabsf(xbox360_auto_exposure_adapt(0.2f, 0.1f, true, 0.0f, 8.0f, 1.0f, 0.5f) - 0.15f) < 1.0e-6f);
    assert(fabsf(xbox360_auto_exposure_adapt(0.2f, 0.1f, true, 0.0f, 8.0f, 0.5f, 0.0f) - 0.1f) < 1.0e-6f);
    assert(fabsf(xbox360_auto_exposure_multiplier(2.0f, 0.5f, 0.4f) - 1.6f) < 1.0e-6f);
    assert(xbox360_auto_exposure_multiplier(1.0f, 0.0f, 0.4f) == 40000.0f);
    /* Auto exposure uses the real frame step, with a 60 Hz fallback. */
    assert(fabsf(xbox360_auto_exposure_delta(0.5f / 60.0f) - 0.5f / 60.0f) < 1.0e-7f);
    assert(fabsf(xbox360_auto_exposure_delta(0.0f) - 1.0f / 60.0f) < 1.0e-7f);
    assert(fabsf(xbox360_auto_exposure_delta(-1.0f) - 1.0f / 60.0f) < 1.0e-7f);
    assert(fabsf(xbox360_auto_exposure_delta(sqrtf(-1.0f)) - 1.0f / 60.0f) < 1.0e-7f);
    assert(xbox360_auto_exposure_delta(10.0f) == 0.25f);

    /* Sky panorama unprojection and equirectangular UV mapping mirror the
     * pinned GLES3 copy shader, including the final Z flip and orientation. */
    const float identity[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    float sky_u = -1.0f, sky_v = -1.0f;
    const float forward[3] = {0, 0, -1};
    xbox360_sky_panorama_uv(forward, identity, sky_u, sky_v);
    assert(fabsf(sky_u - 0.0f) < 1.0e-6f);
    assert(fabsf(sky_v - 0.5f) < 1.0e-6f);
    const float up[3] = {0, 1, 0};
    xbox360_sky_panorama_uv(up, identity, sky_u, sky_v);
    assert(fabsf(sky_v) < 1.0e-6f);
    const float down[3] = {0, -1, 0};
    xbox360_sky_panorama_uv(down, identity, sky_u, sky_v);
    assert(fabsf(sky_v - 1.0f) < 1.0e-6f);
    const float right[3] = {1, 0, 0};
    xbox360_sky_panorama_uv(right, identity, sky_u, sky_v);
    assert(fabsf(sky_u - 0.25f) < 1.0e-6f);
    const float left[3] = {-1, 0, 0};
    xbox360_sky_panorama_uv(left, identity, sky_u, sky_v);
    assert(fabsf(sky_u - 0.75f) < 1.0e-6f);
    const float yaw90[3][3] = {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}};
    xbox360_sky_panorama_uv(forward, yaw90, sky_u, sky_v);
    assert(fabsf(sky_u - 0.25f) < 1.0e-6f);
    assert(fabsf(sky_v - 0.5f) < 1.0e-6f);

    const float inverse_projection[4][4] = {
        {1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 0, 0}, {0, 0, -1, 1}
    };
    float ray[3];
    xbox360_sky_ray_from_inverse_projection(inverse_projection, 1.0f, 1.0f, ray);
    const float inverse_sqrt3 = 0.577350269f;
    assert(fabsf(ray[0] - inverse_sqrt3) < 1.0e-5f);
    assert(fabsf(ray[1] - inverse_sqrt3) < 1.0e-5f);
    assert(fabsf(ray[2] + inverse_sqrt3) < 1.0e-5f);
    xbox360_sky_ray_from_inverse_projection(inverse_projection, 0.0f, 0.0f, ray);
    assert(fabsf(ray[0]) < 1.0e-6f);
    assert(fabsf(ray[1]) < 1.0e-6f);
    assert(fabsf(ray[2] + 1.0f) < 1.0e-6f);
    const float inverse_aspect2[4][4] = {
        {2, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 0, 0}, {0, 0, -1, 1}
    };
    xbox360_sky_ray_from_inverse_projection(inverse_aspect2, 1.0f, 0.0f, ray);
    assert(fabsf(ray[0] / ray[2] + 2.0f) < 1.0e-5f);

    /* RGBE9995 sky data is linear HDR: encode it to sRGB bytes before caching.
     * Linear 0.5 becomes sRGB 0xBC; direct byte conversion would be 0x80. */
    const uint32_t rgbe_white = (16u << 27) | (256u << 18) | (256u << 9) | 256u;
    const uint32_t rgbe_half = (15u << 27) | (256u << 18) | (256u << 9) | 256u;
    const uint32_t rgbe_over_one = (16u << 27) | (384u << 18) | (384u << 9) | 384u;
    assert(xbox360_sky_rgbe9995_to_argb(0u) == 0xFF000000u);
    assert(xbox360_sky_rgbe9995_to_argb(rgbe_white) == 0xFFFFFFFFu);
    assert(xbox360_sky_rgbe9995_to_argb(rgbe_half) == 0xFFBCBCBCu);
    assert(xbox360_sky_rgbe9995_to_argb(rgbe_over_one) == 0xFFFFFFFFu);
    /* Energy scales in linear light: half of linear 0.5 (round-tripped through
     * sRGB 0xBC) encodes back to 0x89, not sRGB-space 0x5E. */
    assert(xbox360_sky_apply_energy(xbox360_sky_rgbe9995_to_argb(rgbe_half), 0.5f) ==
            0xFF898989u);
    assert(xbox360_sky_apply_energy(0xFFFFFFFFu, 1.0f) == 0xFFFFFFFFu);
    assert(xbox360_sky_apply_energy(0xFFFFFFFFu, 0.5f) == 0xFFBCBCBCu);
    assert(xbox360_sky_apply_energy(0xFFFFFFFFu, 2.0f) == 0xFFFFFFFFu);
    assert(xbox360_sky_apply_energy(0xFFFFFFFFu, 0.0f) == 0xFF000000u);
    assert(xbox360_sky_apply_energy(0x40010203u, 1.0f) == 0xFF010203u);

    /* Sky ambient averages use linear decoding and sin(theta) row weights. */
    uint8_t weighted_sky[4 * 4];
    for (int i = 0; i < 16; ++i) {
        const bool bright_row = (i / 4 == 1 || i / 4 == 2);
        weighted_sky[i] = bright_row ? 255 : ((i % 4 == 3) ? 255 : 0);
    }
    weighted_sky[3] = weighted_sky[7] = weighted_sky[11] = weighted_sky[15] = 255;
    float sky_average[3];
    assert(xbox360_sky_average_rgba8(weighted_sky, 1, 4, sky_average));
    assert(fabsf(sky_average[0] - 0.70710678f) < 1.0e-4f);
    assert(fabsf(sky_average[1] - 0.70710678f) < 1.0e-4f);
    assert(fabsf(sky_average[2] - 0.70710678f) < 1.0e-4f);
    uint8_t gray_sky[2 * 2 * 4];
    for (int i = 0; i < 16; i += 4) {
        gray_sky[i + 0] = 128;
        gray_sky[i + 1] = 128;
        gray_sky[i + 2] = 128;
        gray_sky[i + 3] = 255;
    }
    assert(xbox360_sky_average_rgba8(gray_sky, 2, 2, sky_average));
    assert(fabsf(sky_average[0] - 0.2158605f) < 1.0e-4f);
    assert(!xbox360_sky_average_rgba8(nullptr, 2, 2, sky_average));
    assert(!xbox360_sky_average_rgba8(gray_sky, 0, 2, sky_average));

    /* Sky ambient mix blends by contribution and scales linear sky by energy. */
    const float ambient_srgb[3] = { 0.2f, 0.4f, 0.6f };
    const float linear_sky[3] = { 0.25f, 1.0f, 0.0f };
    float mixed_ambient[3];
    xbox360_sky_mix_ambient_srgb(ambient_srgb, linear_sky, 1.0f, 0.0f, mixed_ambient);
    assert(fabsf(mixed_ambient[0] - 0.2f) < 1.0e-6f);
    assert(fabsf(mixed_ambient[1] - 0.4f) < 1.0e-6f);
    assert(fabsf(mixed_ambient[2] - 0.6f) < 1.0e-6f);
    xbox360_sky_mix_ambient_srgb(ambient_srgb, linear_sky, 1.0f, 1.0f, mixed_ambient);
    assert(fabsf(mixed_ambient[0] - xbox360_linear_to_srgb_channel(0.25f)) < 1.0e-6f);
    assert(fabsf(mixed_ambient[1] - 1.0f) < 1.0e-6f);
    assert(fabsf(mixed_ambient[2]) < 1.0e-6f);
    xbox360_sky_mix_ambient_srgb(ambient_srgb, linear_sky, 1.0f, 0.5f, mixed_ambient);
    assert(fabsf(mixed_ambient[0] - (0.2f + (xbox360_linear_to_srgb_channel(0.25f) - 0.2f) * 0.5f)) < 1.0e-6f);
    const float white_sky[3] = { 1.0f, 1.0f, 1.0f };
    xbox360_sky_mix_ambient_srgb(ambient_srgb, white_sky, 0.5f, 1.0f, mixed_ambient);
    assert(fabsf(mixed_ambient[0] - xbox360_linear_to_srgb_channel(0.5f)) < 1.0e-6f);
    xbox360_sky_mix_ambient_srgb(ambient_srgb, linear_sky, 1.0f, 2.0f, mixed_ambient);
    assert(fabsf(mixed_ambient[0] - xbox360_linear_to_srgb_channel(0.25f)) < 1.0e-6f);

    /* Godot 3.5.3 GLES3 tonemapping: linear leaves the exposed HDR value,
     * while Reinhard, filmic, ACES and ACES-fitted clamp to [0, 1]. */
    assert(fabsf(xbox360_tonemap_channel(0.5f, XBOX360_TONE_LINEAR, 1.0f, 1.0f) - 0.5f) < 1.0e-6f);
    assert(fabsf(xbox360_tonemap_channel(0.5f, XBOX360_TONE_LINEAR, 2.0f, 4.0f) - 1.0f) < 1.0e-6f);
    assert(fabsf(xbox360_tonemap_channel(2.0f, XBOX360_TONE_LINEAR, 1.0f, 1.0f) - 2.0f) < 1.0e-6f);
    assert(fabsf(xbox360_tonemap_channel(2.0f, XBOX360_TONE_REINHARD, 1.0f, 1.0f) - 1.0f) < 1.0e-6f);
    assert(fabsf(xbox360_tonemap_channel(2.0f, XBOX360_TONE_REINHARD, 1.0f, 4.0f) - (10.0f / 12.0f)) < 1.0e-6f);
    assert(fabsf(xbox360_tonemap_channel(0.5f, XBOX360_TONE_FILMIC, 1.0f, 1.0f) - 0.69360417f) < 1.0e-4f);
    assert(fabsf(xbox360_tonemap_channel(1.0f, XBOX360_TONE_FILMIC, 1.0f, 2.0f) - 0.79379885f) < 1.0e-4f);
    assert(fabsf(xbox360_tonemap_channel(2.0f, XBOX360_TONE_FILMIC, 1.0f, 1.0f) - 1.0f) < 1.0e-6f);
    assert(fabsf(xbox360_tonemap_channel(0.5f, XBOX360_TONE_ACES, 1.0f, 1.0f) - 0.73234506f) < 1.0e-4f);
    assert(fabsf(xbox360_tonemap_channel(0.5f, XBOX360_TONE_ACES_FITTED, 1.0f, 1.0f) - 0.74777069f) < 1.0e-4f);
    assert(fabsf(xbox360_tonemap_channel(0.5f, XBOX360_TONE_ACES, 1.0f, 1.0f) -
            xbox360_tonemap_channel(0.5f, XBOX360_TONE_ACES_FITTED, 1.0f, 1.0f)) > 0.01f);
    assert(xbox360_tonemap_channel(2.0f, XBOX360_TONE_ACES, 1.0f, 1.0f) == 1.0f);
    assert(xbox360_tonemap_channel(2.0f, XBOX360_TONE_ACES_FITTED, 1.0f, 1.0f) == 1.0f);
    const float fitted_input[3] = {0.8f, 0.4f, 0.2f};
    float fitted_output[3];
    xbox360_tonemap_color(fitted_input, XBOX360_TONE_ACES_FITTED, 1.0f, 1.0f, fitted_output);
    assert(fabsf(fitted_output[0] - 0.96183321f) < 1.0e-4f);
    assert(fabsf(fitted_output[1] - 0.66240432f) < 1.0e-4f);
    assert(fabsf(fitted_output[2] - 0.40142745f) < 1.0e-4f);
    float aces_output[3];
    xbox360_tonemap_color(fitted_input, XBOX360_TONE_ACES, 1.0f, 1.0f, aces_output);
    assert(fabsf(aces_output[0] - fitted_output[0]) > 0.01f);
    const float hdr[3] = {0.2f, 0.4f, 0.6f};
    float tonemapped[3];
    xbox360_tonemap_color(hdr, XBOX360_TONE_REINHARD, 1.0f, 1.0f, tonemapped);
    assert(tonemapped[2] > tonemapped[1] && tonemapped[1] > tonemapped[0]);
    const float colorful[3] = {0.8f, 0.2f, 0.2f};
    float adjusted[3];
    xbox360_adjust_color(colorful, 0.5f, 1.0f, 0.0f, adjusted);
    assert(fabsf(adjusted[0] - adjusted[1]) < 1.0e-5f && fabsf(adjusted[1] - adjusted[2]) < 1.0e-5f);
    xbox360_adjust_color(colorful, 0.5f, 1.0f, 1.0f, adjusted);
    assert(fabsf(adjusted[0] - colorful[0]) < 1.0e-6f);

    /* 3D alpha scissor parameter: cut out an alpha=0.25 fragment at 0.5,
     * keep it at 0.25. */
    uint32_t pixels[8 * 8];
    float depth[8 * 8];
    Xbox360Software3D renderer3d;
    renderer3d.configure(pixels, depth, 8, 8);
    for (size_t i = 0; i < 64; ++i) pixels[i] = 0xFF000000u;
    renderer3d.clear_depth();
    const Xbox360Software3DVertex ta(1, 1, 2, 0x40FF0000u);
    const Xbox360Software3DVertex tb(7, 1, 2, 0x40FF0000u);
    const Xbox360Software3DVertex tc(1, 7, 2, 0x40FF0000u);
    assert(!renderer3d.draw_triangle(ta, tb, tc, false, nullptr, 0, 0, true, false, false, 0.5f));
    assert(pixels[3 * 8 + 2] == 0xFF000000u);
    assert(renderer3d.draw_triangle(ta, tb, tc, false, nullptr, 0, 0, true, false, false, 0.2f));
    assert(pixels[3 * 8 + 2] == 0xFFFF0000u);
    assert(fabsf(depth[3 * 8 + 2] - 2.0f) < 0.00001f);

    /* Pure canvas light blend helper: ADD/SUB/MIX/MASK and transparent target
     * alpha follow the GLES3 light-pass blend factors. */
    {
        const float white_light_color[4] = { 1.0f, 0.5f, 0.25f, 1.0f };
        assert(xbox360_canvas_light_blend(0xFF808080u, 0xFF808080u, 0xFFFFFFFFu,
                white_light_color, XBOX360_CANVAS_LIGHT_ADD, false) == 0xFFFFC0A0u);
        assert(xbox360_canvas_light_blend(0xFF808080u, 0xFFFFFFFFu, 0xFFFFFFFFu,
                white_light_color, XBOX360_CANVAS_LIGHT_SUB, false) == 0xFF000140u);
        assert(xbox360_canvas_light_blend(0xFF808080u, 0xFF808080u, 0xFFFFFFFFu,
                white_light_color, XBOX360_CANVAS_LIGHT_MIX, false) == 0xFF804020u);
        assert(xbox360_canvas_light_blend(0xFF808080u, 0xFF808080u, 0xFFFFFFFFu,
                white_light_color, XBOX360_CANVAS_LIGHT_MASK, false) == 0xFF804020u);
        assert(xbox360_canvas_light_blend(0xFF808080u, 0xFF808080u, 0xFFFFFFFFu,
                white_light_color, XBOX360_CANVAS_LIGHT_MIX, true) == 0xFF804020u);
        assert(xbox360_canvas_light_blend(0x80202020u, 0xFF808080u, 0xFFFFFFFFu,
                white_light_color, XBOX360_CANVAS_LIGHT_ADD, true) == 0xFFA06040u);
    }

    /* The software canvas and 3D rasterizer both consume the shared sampler. */
    uint32_t sampler_pixels[8 * 8];
    Xbox360SoftwareCanvas sampler_canvas;
    sampler_canvas.configure(sampler_pixels, 8, 8);
    sampler_canvas.clear(0xFF000000u);
    Xbox360TextureMipLevel bw_sampling_level(&black_white[0], 2, 1);
    Xbox360TextureSampling bw_sampling;
    bw_sampling.mips = &bw_sampling_level;
    bw_sampling.mip_count = 1;
    bw_sampling.filter = true;
    bw_sampling.srgb_to_linear = true;
    sampler_canvas.fill_textured_triangle(
            Xbox360Point(0, 0), Xbox360Point(7, 0), Xbox360Point(0, 7),
            Xbox360Point(0.5f, 0.5f), Xbox360Point(0.5f, 0.5f), Xbox360Point(0.5f, 0.5f),
            black_white, 2, 1, 0xFFFFFFFFu, false, true, false,
            false, 0.0f, 1.0f, 0.0f, 1.0f, &bw_sampling);
    assert(sampler_pixels[1 * 8 + 1] == 0xFFBCBCBCu);
    float sampler_depth[8 * 8];
    uint32_t sampler3d_pixels[8 * 8];
    Xbox360Software3D sampler3d;
    sampler3d.configure(sampler3d_pixels, sampler_depth, 8, 8);
    for (size_t i = 0; i < 64; ++i) sampler3d_pixels[i] = 0xFF000000u;
    sampler3d.clear_depth();
    const Xbox360Software3DVertex st0(1, 1, 2, 0xFFFFFFFFu, 0.5f, 0.5f);
    const Xbox360Software3DVertex st1(7, 1, 2, 0xFFFFFFFFu, 0.5f, 0.5f);
    const Xbox360Software3DVertex st2(1, 7, 2, 0xFFFFFFFFu, 0.5f, 0.5f);
    assert(sampler3d.draw_triangle(st0, st1, st2, false, black_white, 2, 1,
            false, true, false, -1.0f, &bw_sampling));
    assert(sampler3d_pixels[3 * 8 + 2] == 0xFFBCBCBCu);


    /* Godot tangent-space normal map frame: neutral maps preserve the
     * surface normal; red maps point toward the tangent; green follows the
     * handed bitangent and strength blends back toward the geometric normal. */
    {
        const float normal[3] = { 0.0f, 0.0f, 1.0f };
        const float tangent[3] = { 1.0f, 0.0f, 0.0f };
        const float neutral[3] = { 0.5f, 0.5f, 1.0f };
        const float tangent_map[3] = { 1.0f, 0.5f, 1.0f };
        const float bitangent_map[3] = { 0.5f, 1.0f, 1.0f };
        float mapped[3];
        xbox360_apply_tangent_space_normal_map(normal, tangent, 1.0f, neutral, 1.0f, mapped);
        assert(fabsf(mapped[0]) < 0.0001f && fabsf(mapped[1]) < 0.0001f && mapped[2] > 0.999f);
        xbox360_apply_tangent_space_normal_map(normal, tangent, 1.0f, tangent_map, 1.0f, mapped);
        assert(mapped[0] > 0.999f && fabsf(mapped[2]) < 0.0001f);
        xbox360_apply_tangent_space_normal_map(normal, tangent, 1.0f, bitangent_map, 1.0f, mapped);
        assert(mapped[1] > 0.999f && fabsf(mapped[2]) < 0.0001f);
        xbox360_apply_tangent_space_normal_map(normal, tangent, -1.0f, bitangent_map, 1.0f, mapped);
        assert(mapped[1] < -0.999f && fabsf(mapped[2]) < 0.0001f);
        xbox360_apply_tangent_space_normal_map(normal, tangent, 1.0f, tangent_map, 0.5f, mapped);
        assert(mapped[0] > 0.70f && mapped[2] > 0.70f);
        const float skewed_tangent[3] = { 1.0f, 0.0f, 2.0f };
        xbox360_apply_tangent_space_normal_map(normal, skewed_tangent, 1.0f,
                neutral, 1.0f, mapped);
        assert(fabsf(mapped[0]) < 0.0001f && fabsf(mapped[1]) < 0.0001f && mapped[2] > 0.999f);
        const float invalid_tangent[3] = { 0.0f, 0.0f, 1.0f };
        xbox360_apply_tangent_space_normal_map(normal, invalid_tangent, 1.0f,
                tangent_map, 1.0f, mapped);
        assert(fabsf(mapped[0]) < 0.0001f && fabsf(mapped[1]) < 0.0001f && mapped[2] > 0.999f);
    }

    /* Perspective-correct per-fragment normal-map frame interpolation.
     * The interpolated tangent must remain orthogonal to the normalized normal. */
    {
        const float na[3] = {0.0f, 0.0f, 1.0f};
        const float nb[3] = {0.0f, 1.0f, 1.0f};
        const float nc[3] = {1.0f, 0.0f, 1.0f};
        const float ta[3] = {1.0f, 0.0f, 0.0f};
        const float tb[3] = {1.0f, 0.0f, 0.0f};
        const float tc[3] = {0.0f, 1.0f, 0.0f};
        const float wa = 0.2f, wb = 0.3f, wc = 0.5f;
        const float ia = 0.5f, ib = 0.25f, ic = 0.125f;
        const float reciprocal = 1.0f / (wa * ia + wb * ib + wc * ic);
        float normal[3], tangent[3], handedness = 0.0f;
        assert(xbox360_interpolate_normal_map_frame(na, nb, nc, ta, tb, tc,
                1.0f, 1.0f, 1.0f, wa, wb, wc, true, ia, ib, ic,
                reciprocal, normal, tangent, &handedness));
        const float normal_length = sqrtf(normal[0]*normal[0] +
                normal[1]*normal[1] + normal[2]*normal[2]);
        const float tangent_length = sqrtf(tangent[0]*tangent[0] +
                tangent[1]*tangent[1] + tangent[2]*tangent[2]);
        const float dot = normal[0]*tangent[0] + normal[1]*tangent[1] +
                normal[2]*tangent[2];
        assert(fabsf(normal_length - 1.0f) < 1.0e-5f);
        assert(fabsf(tangent_length - 1.0f) < 1.0e-5f);
        assert(fabsf(dot) < 1.0e-5f);
        assert(handedness == 1.0f);
        float linear_normal[3], linear_tangent[3], linear_hand = 0.0f;
        assert(xbox360_interpolate_normal_map_frame(na, nb, nc, ta, tb, tc,
                1.0f, 1.0f, 1.0f, wa, wb, wc, false, 1.0f, 1.0f, 1.0f,
                1.0f, linear_normal, linear_tangent, &linear_hand));
        assert(fabsf(normal[0] - linear_normal[0]) > 0.01f);
        assert(xbox360_interpolate_normal_map_frame(na, nb, nc, ta, tb, tc,
                -1.0f, -1.0f, -1.0f, wa, wb, wc, true, ia, ib, ic,
                reciprocal, normal, tangent, &handedness));
        assert(handedness == -1.0f);
        const float degenerate_normal[3] = {0.0f, 0.0f, 0.0f};
        assert(!xbox360_interpolate_normal_map_frame(degenerate_normal,
                degenerate_normal, degenerate_normal, ta, tb, tc,
                1.0f, 1.0f, 1.0f, wa, wb, wc, false,
                1.0f, 1.0f, 1.0f, 1.0f, normal, tangent, &handedness));
        assert(normal[2] == 1.0f && tangent[0] == 1.0f && handedness == 1.0f);
        assert(!xbox360_interpolate_normal_map_frame(na, nb, nc, ta, tb, tc,
                1.0f, -1.0f, 1.0f, 0.5f, 0.5f, 0.0f, false,
                1.0f, 1.0f, 1.0f, 1.0f, normal, tangent, &handedness));
        assert(normal[2] == 1.0f && tangent[0] == 1.0f && handedness == 1.0f);
        assert(!xbox360_interpolate_normal_map_frame(na, nb, nc, ta, tb, tc,
                1.0f, 1.0f, 1.0f, NAN, wb, wc, false, 1.0f, 1.0f, 1.0f,
                1.0f, normal, tangent, &handedness));
    }

    /* Antialiased line coverage, blend-shape weights and metallic helpers. */
    {
        assert(fabsf(xbox360_line_coverage(3.5f, 2.5f, 0.0f, 2.25f, 7.0f, 2.25f, 1.0f) - 0.75f) < 1.0e-5f);
        assert(fabsf(xbox360_line_coverage(3.5f, 1.5f, 0.0f, 2.25f, 7.0f, 2.25f, 1.0f) - 0.25f) < 1.0e-5f);
        assert(xbox360_line_coverage(3.5f, 3.5f, 0.0f, 2.25f, 7.0f, 2.25f, 1.0f) == 0.0f);
        assert(xbox360_line_coverage(3.5f, 2.25f, 0.0f, 2.25f, 7.0f, 2.25f, 1.0f) == 1.0f);
        assert(xbox360_next_material_pass_index(0, XBOX360_MAX_MATERIAL_PASSES) == 1);
        assert(xbox360_next_material_pass_index(1, XBOX360_MAX_MATERIAL_PASSES) == 2);
        assert(xbox360_next_material_pass_index(2, XBOX360_MAX_MATERIAL_PASSES) == 3);
        assert(xbox360_next_material_pass_index(3, XBOX360_MAX_MATERIAL_PASSES) == -1);
        assert(xbox360_next_material_pass_index(4, XBOX360_MAX_MATERIAL_PASSES) == -1);
        assert(xbox360_next_material_pass_index(-1, XBOX360_MAX_MATERIAL_PASSES) == -1);
        assert(xbox360_next_material_pass_index(0, 0) == -1);
        const float blend_weights[2] = { 0.25f, 0.5f };
        assert(fabsf(xbox360_blend_shape_base_weight(blend_weights, 2,
                XBOX360_BLEND_SHAPE_NORMALIZED) - 0.25f) < 1.0e-6f);
        assert(xbox360_blend_shape_base_weight(blend_weights, 2,
                XBOX360_BLEND_SHAPE_RELATIVE) == 1.0f);
        assert(xbox360_blend_shape_base_weight(nullptr, 2,
                XBOX360_BLEND_SHAPE_NORMALIZED) == 1.0f);
        assert(xbox360_metallic_diffuse_scale(0.0f) == 1.0f);
        assert(xbox360_metallic_diffuse_scale(1.0f) == 0.0f);
        assert(fabsf(xbox360_metallic_specular_tint(0.8f, 1.0f, 0.5f) - 0.8f) < 1.0e-6f);
        assert(fabsf(xbox360_metallic_specular_tint(0.8f, 0.0f, 0.5f) - 0.5f) < 1.0e-6f);
        assert(fabsf(xbox360_metallic_specular_tint(0.8f, 0.5f, 0.5f) - 0.65f) < 1.0e-6f);

        /* Schlick Fresnel and the energy left for diffuse reflection. */
        const float pbr_f0[3] = { 0.04f, 0.5f, 1.0f };
        float pbr_fresnel[3];
        xbox360_pbr_fresnel(1.0f, pbr_f0, pbr_fresnel);
        assert(fabsf(pbr_fresnel[0] - 0.04f) < 1.0e-6f);
        assert(fabsf(pbr_fresnel[1] - 0.5f) < 1.0e-6f);
        assert(pbr_fresnel[2] == 1.0f);
        xbox360_pbr_fresnel(0.0f, pbr_f0, pbr_fresnel);
        for (int i = 0; i < 3; ++i) assert(fabsf(pbr_fresnel[i] - 1.0f) < 1.0e-6f);
        xbox360_pbr_fresnel(0.5f, pbr_f0, pbr_fresnel);
        assert(fabsf(pbr_fresnel[0] - (0.04f + 0.96f * 0.03125f)) < 1.0e-6f);
        xbox360_pbr_fresnel(NAN, pbr_f0, pbr_fresnel);
        assert(pbr_fresnel[0] == 0.04f);
        assert(pbr_fresnel[1] == 0.5f);
        xbox360_pbr_fresnel(0.5f, nullptr, pbr_fresnel);
        assert(pbr_fresnel[0] == 0.04f);

        const float half_fresnel[3] = { 0.5f, 0.5f, 0.5f };
        assert(fabsf(xbox360_pbr_diffuse_weight(0.0f, half_fresnel) - 0.5f) < 1.0e-6f);
        assert(fabsf(xbox360_pbr_diffuse_weight(0.5f, half_fresnel) - 0.25f) < 1.0e-6f);
        assert(xbox360_pbr_diffuse_weight(1.0f, half_fresnel) == 0.0f);
        const float open_fresnel[3] = { 0.0f, 0.0f, 0.0f };
        assert(xbox360_pbr_diffuse_weight(0.0f, open_fresnel) == 1.0f);
        const float nan_fresnel[3] = { NAN, 0.0f, 0.0f };
        assert(xbox360_pbr_diffuse_weight(0.0f, nan_fresnel) == 1.0f);
        assert(xbox360_pbr_diffuse_weight(0.0f, nullptr) == 0.0f);

        /* Specular tint is linear reflectance, so it must not run through the
         * sRGB decoder in xbox360_linear_light_add_term(). */
        Xbox360LinearLightAccum pbr_accum;
        xbox360_linear_light_accumulator_clear(pbr_accum);
        const float white_light[3] = { 1.0f, 1.0f, 1.0f };
        const float half_tint[3] = { 0.5f, 0.5f, 0.5f };
        xbox360_linear_light_add_specular_linear(pbr_accum, white_light, 2.0f,
                half_tint, false);
        assert(fabsf(pbr_accum.specular[0] - 1.0f) < 1.0e-6f);
        xbox360_linear_light_add_specular_linear(pbr_accum, white_light, 2.0f,
                half_tint, true);
        assert(fabsf(pbr_accum.specular[0]) < 1.0e-6f);
        xbox360_linear_light_add_specular_linear(pbr_accum, white_light, NAN,
                half_tint, false);
        assert(fabsf(pbr_accum.specular[0]) < 1.0e-6f);
        xbox360_linear_light_add_specular_linear(pbr_accum, white_light, 1.0f,
                nullptr, false);
        assert(fabsf(pbr_accum.specular[0]) < 1.0e-6f);

        /* Ambient reflection: a constant environment, faded out by roughness. */
        assert(xbox360_pbr_ambient_weight(0.0f) == 1.0f);
        assert(fabsf(xbox360_pbr_ambient_weight(0.25f) - 0.75f) < 1.0e-6f);
        assert(xbox360_pbr_ambient_weight(1.0f) == 0.0f);
        assert(xbox360_pbr_ambient_weight(3.0f) == 0.0f);
        assert(xbox360_pbr_ambient_weight(NAN) == 0.0f);

        Xbox360LinearLightAccum ambient_accum;
        const float view_fresnel[3] = { 0.5f, 0.5f, 0.5f };
        xbox360_linear_light_accumulator_clear(ambient_accum);
        xbox360_linear_light_add_ambient_specular(ambient_accum, white_light,
                view_fresnel, 0.0f);
        assert(fabsf(ambient_accum.specular[0] - 0.5f) < 1.0e-6f);
        assert(ambient_accum.illumination[0] == 0.0f);
        xbox360_linear_light_accumulator_clear(ambient_accum);
        xbox360_linear_light_add_ambient_specular(ambient_accum, white_light,
                view_fresnel, 0.5f);
        assert(fabsf(ambient_accum.specular[0] - 0.25f) < 1.0e-6f);
        xbox360_linear_light_accumulator_clear(ambient_accum);
        xbox360_linear_light_add_ambient_specular(ambient_accum, white_light,
                view_fresnel, 1.0f);
        assert(ambient_accum.specular[0] == 0.0f);
        xbox360_linear_light_add_ambient_specular(ambient_accum, white_light,
                view_fresnel, NAN);
        assert(ambient_accum.specular[0] == 0.0f);
        xbox360_linear_light_add_ambient_specular(ambient_accum, white_light,
                nullptr, 0.0f);
        assert(ambient_accum.specular[0] == 0.0f);
        const float nan_fresnel_channel[3] = { NAN, 0.5f, 0.5f };
        xbox360_linear_light_accumulator_clear(ambient_accum);
        xbox360_linear_light_add_ambient_specular(ambient_accum, white_light,
                nan_fresnel_channel, 0.0f);
        assert(ambient_accum.specular[0] == 0.0f);
        assert(fabsf(ambient_accum.specular[1] - 0.5f) < 1.0e-6f);

        /* Fog ramp sampling: four stops, clamped, NaN-safe. */
        const float fog_ramp[4] = { 0.0f, 0.25f, 0.75f, 1.0f };
        assert(fabsf(xbox360_fog_ramp_sample(fog_ramp, 0.0f) - 0.0f) < 1.0e-6f);
        assert(fabsf(xbox360_fog_ramp_sample(fog_ramp, 1.0f) - 1.0f) < 1.0e-6f);
        assert(fabsf(xbox360_fog_ramp_sample(fog_ramp, 0.5f) - 0.5f) < 1.0e-6f);
        assert(fabsf(xbox360_fog_ramp_sample(fog_ramp, -1.0f) - 0.0f) < 1.0e-6f);
        assert(fabsf(xbox360_fog_ramp_sample(fog_ramp, 2.0f) - 1.0f) < 1.0e-6f);
        assert(xbox360_fog_ramp_sample(fog_ramp, NAN) == 0.0f);
        assert(xbox360_fog_ramp_sample(nullptr, 0.5f) == 0.0f);
        const float nan_ramp[4] = { NAN, 0.25f, 0.75f, 1.0f };
        assert(xbox360_fog_ramp_sample(nan_ramp, 0.0f) == 0.0f);

        /* Normal-map decode: 0..1 RGB to unit tangent normal, NaN-safe. */
        float nm[3];
        xbox360_normal_map_decode(0.5f, 0.5f, 1.0f, nm);
        assert(fabsf(nm[0]) < 1.0e-6f);
        assert(fabsf(nm[1]) < 1.0e-6f);
        assert(fabsf(nm[2] - 1.0f) < 1.0e-6f);
        xbox360_normal_map_decode(1.0f, 0.0f, 0.5f, nm);
        assert(fabsf(nm[0] - 0.70710678f) < 1.0e-5f);
        assert(fabsf(nm[1] + 0.70710678f) < 1.0e-5f);
        assert(fabsf(nm[2]) < 1.0e-6f);
        xbox360_normal_map_decode(NAN, NAN, NAN, nm);
        assert(fabsf(nm[0]) < 1.0e-6f);
        assert(fabsf(nm[1]) < 1.0e-6f);
        assert(fabsf(nm[2] - 1.0f) < 1.0e-6f);
        xbox360_normal_map_decode(0.5f, 0.5f, 0.5f, nm);
        assert(fabsf(nm[0]) < 1.0e-6f);
        assert(fabsf(nm[1]) < 1.0e-6f);
        assert(fabsf(nm[2] - 1.0f) < 1.0e-6f);
        xbox360_normal_map_decode(0.5f, 0.5f, 0.5f, nullptr);

        /* Shadow-map depth helpers: bias, single sample, PCF average. */
        assert(fabsf(xbox360_shadow_depth_bias(0.5f, 0.01f) - 0.49f) < 1.0e-6f);
        assert(fabsf(xbox360_shadow_depth_bias(0.999f, 0.01f) - 0.989f) < 1.0e-6f);
        assert(fabsf(xbox360_shadow_depth_bias(0.001f, -0.01f) - 0.011f) < 1.0e-6f);
        assert(xbox360_shadow_depth_bias(NAN, 0.01f) == 0.0f);
        assert(xbox360_shadow_depth_bias(0.5f, NAN) == 0.5f);
        assert(xbox360_shadow_sample_visibility(0.5f, 0.49f, 0.0f) == 1.0f);
        assert(xbox360_shadow_sample_visibility(0.49f, 0.5f, 0.0f) == 0.0f);
        assert(xbox360_shadow_sample_visibility(0.49f, 0.5f, 0.02f) == 1.0f);
        assert(xbox360_shadow_sample_visibility(NAN, 0.5f, 0.0f) == 1.0f);
        const float shadow_samples[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
        assert(fabsf(xbox360_shadow_pcf_visibility(shadow_samples, 4, 0.49f, 0.0f) - 1.0f) < 1.0e-6f);
        const float mixed_samples[4] = { 0.5f, 0.4f, 0.6f, 0.5f };
        assert(fabsf(xbox360_shadow_pcf_visibility(mixed_samples, 4, 0.5f, 0.0f) - 0.75f) < 1.0e-6f);
        assert(xbox360_shadow_pcf_visibility(nullptr, 4, 0.5f, 0.0f) == 1.0f);
        assert(xbox360_shadow_pcf_visibility(shadow_samples, 0, 0.5f, 0.0f) == 1.0f);
        const float nan_samples[4] = { NAN, 0.5f, 0.5f, 0.5f };
        assert(fabsf(xbox360_shadow_pcf_visibility(nan_samples, 4, 0.5f, 0.0f) - 1.0f) < 1.0e-6f);

        /* Fog colour-ramp RGB sampling: four RGB stops, clamped, NaN-safe. */
        const float fog_color_ramp[4][3] = {
            { 0.0f, 0.0f, 0.0f },
            { 0.25f, 0.5f, 0.75f },
            { 0.75f, 0.5f, 0.25f },
            { 1.0f, 1.0f, 1.0f }
        };
        float fog_rgb[3];
        xbox360_fog_color_ramp_sample(fog_color_ramp, 0.0f, fog_rgb);
        assert(fabsf(fog_rgb[0]) < 1.0e-6f);
        assert(fabsf(fog_rgb[1]) < 1.0e-6f);
        assert(fabsf(fog_rgb[2]) < 1.0e-6f);
        xbox360_fog_color_ramp_sample(fog_color_ramp, 1.0f, fog_rgb);
        assert(fabsf(fog_rgb[0] - 1.0f) < 1.0e-6f);
        assert(fabsf(fog_rgb[1] - 1.0f) < 1.0e-6f);
        assert(fabsf(fog_rgb[2] - 1.0f) < 1.0e-6f);
        xbox360_fog_color_ramp_sample(fog_color_ramp, 0.5f, fog_rgb);
        assert(fabsf(fog_rgb[0] - 0.5f) < 1.0e-6f);
        assert(fabsf(fog_rgb[1] - 0.5f) < 1.0e-6f);
        assert(fabsf(fog_rgb[2] - 0.5f) < 1.0e-6f);
        xbox360_fog_color_ramp_sample(fog_color_ramp, -1.0f, fog_rgb);
        assert(fabsf(fog_rgb[0]) < 1.0e-6f);
        xbox360_fog_color_ramp_sample(fog_color_ramp, 2.0f, fog_rgb);
        assert(fabsf(fog_rgb[0] - 1.0f) < 1.0e-6f);
        xbox360_fog_color_ramp_sample(fog_color_ramp, NAN, fog_rgb);
        assert(fabsf(fog_rgb[0]) < 1.0e-6f);
        assert(fabsf(fog_rgb[1]) < 1.0e-6f);
        assert(fabsf(fog_rgb[2]) < 1.0e-6f);
        xbox360_fog_color_ramp_sample(nullptr, 0.5f, fog_rgb);
        assert(fabsf(fog_rgb[0]) < 1.0e-6f);
        assert(fabsf(fog_rgb[1]) < 1.0e-6f);
        assert(fabsf(fog_rgb[2]) < 1.0e-6f);
        const float nan_color_ramp[4][3] = {
            { NAN, 0.0f, 0.0f }, { 0.25f, 0.5f, 0.75f },
            { 0.75f, 0.5f, 0.25f }, { 1.0f, 1.0f, 1.0f }
        };
        xbox360_fog_color_ramp_sample(nan_color_ramp, 0.0f, fog_rgb);
        assert(fog_rgb[0] == 0.0f);
        xbox360_fog_color_ramp_sample(fog_color_ramp, 0.5f, nullptr);

        /* Sky ARGB helper: linear RGB to an opaque sRGB framebuffer pixel. */
        assert(xbox360_sky_argb_from_linear(0.0f, 0.0f, 0.0f) == 0xFF000000u);
        assert(xbox360_sky_argb_from_linear(1.0f, 1.0f, 1.0f) == 0xFFFFFFFFu);
        assert(xbox360_sky_argb_from_linear(0.5f, 0.5f, 0.5f) == 0xFFBCBCBCu);
        assert(xbox360_sky_argb_from_linear(-1.0f, 2.0f, 0.5f) == 0xFF00FFBCu);
        assert(xbox360_sky_argb_from_linear(NAN, 0.0f, 0.0f) == 0xFF000000u);
        /* FXAA luma helper: Rec. 601 luma from an ARGB pixel. */
        assert(fabsf(xbox360_fxaa_luma(0xFFFFFFFFu) - 1.0f) < 1.0e-6f);
        assert(fabsf(xbox360_fxaa_luma(0xFF000000u)) < 1.0e-6f);
        assert(fabsf(xbox360_fxaa_luma(0xFFFF0000u) - 0.299f) < 1.0e-6f);
        assert(fabsf(xbox360_fxaa_luma(0xFF00FF00u) - 0.587f) < 1.0e-6f);
        assert(fabsf(xbox360_fxaa_luma(0xFF0000FFu) - 0.114f) < 1.0e-6f);
        assert(fabsf(xbox360_fxaa_luma(0xFF123456u) -
                (0x12 / 255.0f * 0.299f + 0x34 / 255.0f * 0.587f +
                 0x56 / 255.0f * 0.114f)) < 1.0e-6f);
        assert(fabsf(xbox360_fxaa_luma(0x00FFFFFFu) - 1.0f) < 1.0e-6f);


        uint32_t aa_pixels[8 * 8];
        Xbox360SoftwareCanvas aa_canvas;
        aa_canvas.configure(aa_pixels, 8, 8);
        aa_canvas.clear(0xFF000000u);
        aa_canvas.draw_antialiased_line(0.0f, 2.25f, 7.0f, 2.25f, 1.0f, 0xFFFFFFFFu);
        assert(aa_pixels[2 * 8 + 3] == 0xFFBFBFBFu);
        assert(aa_pixels[1 * 8 + 3] == 0xFF404040u);
        assert(aa_pixels[3 * 8 + 3] == 0xFF000000u);
        aa_canvas.clear(0xFF808080u);
        aa_canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MUL);
        aa_canvas.put_pixel_coverage(4, 4, 0xFF000000u, 0.5f);
        assert(aa_pixels[4 * 8 + 4] == 0xFF404040u);

        /* Translucent polylines must draw a join once. Straight and sharp-corner
         * joins are checked against the union (nearest-segment) coverage. */
        const Xbox360Point straight_points[3] = {
            Xbox360Point(1.0f, 2.0f), Xbox360Point(4.0f, 2.0f), Xbox360Point(7.0f, 2.0f)
        };
        const uint32_t translucent_colors[3] = { 0x80FFFFFFu, 0x80FFFFFFu, 0x80FFFFFFu };
        aa_canvas.clear(0xFF000000u);
        aa_canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
        aa_canvas.draw_antialiased_gradient_polyline(straight_points, translucent_colors, 3, 2.0f);
        assert(aa_pixels[2 * 8 + 4] == 0xFF808080u);
        const Xbox360Point corner_points[3] = {
            Xbox360Point(1.25f, 1.25f), Xbox360Point(4.5f, 2.25f), Xbox360Point(2.25f, 6.5f)
        };
        aa_canvas.clear(0xFF000000u);
        aa_canvas.draw_antialiased_gradient_polyline(corner_points, translucent_colors, 3, 1.5f);
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                float expected_coverage = 0.0f;
                for (int segment = 0; segment < 2; ++segment) {
                    const Xbox360Point &a = corner_points[segment];
                    const Xbox360Point &b = corner_points[segment + 1];
                    const float coverage = xbox360_line_coverage(x + 0.5f, y + 0.5f,
                            a.x, a.y, b.x, b.y, 1.5f);
                    if (coverage > expected_coverage) expected_coverage = coverage;
                }
                const uint32_t alpha = (uint32_t)(128.0f * expected_coverage + 0.5f);
                const uint32_t expected = expected_coverage > 0.0f ?
                        (0xFF000000u | (alpha << 16) | (alpha << 8) | alpha) : 0xFF000000u;
                assert(aa_pixels[y * 8 + x] == expected);
            }
        }

        /* Antialiased polygon composition: filled quad plus closed AA outline.
         * Interior stays opaque white; outside edge pixels get partial coverage. */
        aa_canvas.clear(0xFF000000u);
        aa_canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
        const Xbox360Point q0(2.0f, 2.0f), q1(6.0f, 2.0f);
        const Xbox360Point q2(6.0f, 6.0f), q3(2.0f, 6.0f);
        aa_canvas.fill_triangle(q0, q1, q2, 0xFFFFFFFFu);
        aa_canvas.fill_triangle(q0, q2, q3, 0xFFFFFFFFu);
        const Xbox360Point outline_points[5] = { q0, q1, q2, q3, q0 };
        const uint32_t outline_colors[5] = {
            0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu
        };
        aa_canvas.draw_antialiased_gradient_polyline(outline_points, outline_colors, 5, 1.0f, true);
        assert(aa_pixels[3 * 8 + 3] == 0xFFFFFFFFu);
        assert(aa_pixels[1 * 8 + 2] == 0xFF808080u);
        assert(aa_pixels[2 * 8 + 1] == 0xFF808080u);
        const float corner_coverage = xbox360_line_coverage(1.5f, 1.5f, 2.0f, 2.0f, 6.0f, 2.0f, 1.0f);
        const uint32_t corner_gray = (uint32_t)(255.0f * corner_coverage + 0.5f);
        assert(aa_pixels[1 * 8 + 1] == (0xFF000000u | (corner_gray << 16) | (corner_gray << 8) | corner_gray));
    }

    /* SSAO, depth of field, glow extraction/blur/blend and ARGB lerp. */
    {
        assert(fabsf(xbox360_ssao_occlusion(5.0f, 4.0f, 2.0f, 0.1f) - 0.45f) < 1.0e-5f);
        assert(xbox360_ssao_occlusion(5.0f, 5.0f, 2.0f, 0.1f) == 0.0f);
        assert(xbox360_ssao_occlusion(5.0f, 10.0f, 2.0f, 0.1f) == 0.0f);
        assert(xbox360_ssao_occlusion(5.0f, 4.0f, 2.0f, 0.1f) > 0.0f);
        assert(xbox360_ssao_occlusion(3.402823466e+38F, 4.0f, 2.0f, 0.1f) == 0.0f);
        assert(xbox360_ssao_bilateral_weight(5.0f, 5.0f, 4.0f) == 1.0f);
        assert(fabsf(xbox360_ssao_bilateral_weight(5.0f, 5.5f, 4.0f) - 0.6f) < 1.0e-6f);
        assert(xbox360_ssao_bilateral_weight(5.0f, 10.0f, 4.0f) == 0.0f);
        assert(xbox360_ssao_bilateral_weight(5.0f, sqrtf(-1.0f), 4.0f) == 1.0f);
        assert(xbox360_ssao_bilateral_weight(0.0f, 5.0f, 4.0f) == 0.0f);
        assert(fabsf(xbox360_ssao_bilateral_weight(5.0f, 7.5f, 0.0f) - 0.5f) < 1.0e-6f);

        /* The blur must not smooth occlusion across a depth discontinuity. */
        {
            float blur_occlusion[5] = { 0.0f, 1.0f, 0.0f, 1.0f, 1.0f };
            float blur_scratch[5];
            const float blur_depths[5] = { 5.0f, 5.0f, 5.0f, 50.0f, 50.0f };
            xbox360_ssao_blur_channel(blur_occlusion, blur_scratch, blur_depths,
                    5, 1, 1, 4.0f);
            assert(fabsf(blur_occlusion[0] - 0.5f) < 1.0e-5f);
            assert(fabsf(blur_occlusion[1] - 1.0f / 3.0f) < 1.0e-5f);
            assert(fabsf(blur_occlusion[2] - 0.5f) < 1.0e-5f);
            assert(fabsf(blur_occlusion[3] - 1.0f) < 1.0e-5f);
            assert(fabsf(blur_occlusion[4] - 1.0f) < 1.0e-5f);
            float copy_occlusion[3] = { 0.25f, 0.5f, 0.75f };
            float copy_scratch[3];
            const float copy_depths[3] = { 2.0f, 2.0f, 2.0f };
            xbox360_ssao_blur_channel(copy_occlusion, copy_scratch, copy_depths,
                    3, 1, 0, 4.0f);
            assert(copy_occlusion[0] == 0.25f && copy_occlusion[2] == 0.75f);
        }

        const float black_ao[3] = { 0.0f, 0.0f, 0.0f };
        const float gray_ao[3] = { 0.5f, 0.5f, 0.5f };
        assert(xbox360_apply_ssao(0xFFFFFFFFu, 0.5f, 1.0f, black_ao) == 0xFF808080u);
        assert(xbox360_apply_ssao(0xFFFFFFFFu, 0.5f, 1.0f, gray_ao) == 0xFFBFBFBFu);

        assert(xbox360_dof_factor(5.0f, 10.0f, 5.0f, true) == 1.0f);
        assert(xbox360_dof_factor(10.0f, 10.0f, 5.0f, true) == 0.0f);
        assert(fabsf(xbox360_dof_factor(7.5f, 10.0f, 5.0f, true) - 0.5f) < 1.0e-5f);
        assert(xbox360_dof_factor(20.0f, 10.0f, 10.0f, false) == 1.0f);
        assert(fabsf(xbox360_dof_factor(15.0f, 10.0f, 10.0f, false) - 0.5f) < 1.0e-5f);
        assert(xbox360_dof_factor(10.0f, 10.0f, 10.0f, false) == 0.0f);
        assert(xbox360_lerp_argb(0xFF000000u, 0xFFFFFFFFu, 0.5f) == 0xFF808080u);

        assert(xbox360_glow_extract(0xFFFFFFFFu, 0.5f, 1.0f) == 0xFFFFFFFFu);
        assert(xbox360_glow_extract(0xFF000000u, 0.5f, 1.0f) == 0u);
        assert(xbox360_glow_extract(0x00000000u, 0.0f, 1.0f) == 0u);
        assert(xbox360_glow_extract(0xFF808080u, 0.4f, 1.0f) != 0u);
        assert(xbox360_glow_extract(0xFFFFFFFFu, 0.5f, 1.0f) ==
                xbox360_glow_extract(0xFFFFFFFFu, 0.5f, 1.0f, 12.0f));
        assert(xbox360_glow_extract(0xFF808080u, 0.4f, 1.0f, 0.75f) ==
                xbox360_glow_extract(0xFF808080u, 0.4f, 1.0f, 12.0f));
        /* A cap at the threshold removes the brightest glow completely. */
        assert(xbox360_glow_extract(0xFFFFFFFFu, 0.5f, 1.0f, 0.5f) == 0u);
        assert(xbox360_glow_extract(0xFFFFFFFFu, 0.5f, 1.0f, sqrtf(-1.0f)) == 0xFFFFFFFFu);
        assert(xbox360_glow_extract(0xFFFFFFFFu, 0.5f, 1.0f, 0.0f) == 0xFFFFFFFFu);
        assert(xbox360_glow_blend(0xFF202020u, 0xFF404040u, 0, 1.0f) == 0xFF606060u);
        assert(xbox360_glow_blend(0xFF202020u, 0xFF404040u, 1, 1.0f) == 0xFF585858u);
        assert(xbox360_glow_blend(0xFF202020u, 0xFF404040u, 3, 1.0f) == 0xFF404040u);
        assert(xbox360_glow_blend(0xFF202020u, 0x00000000u, 3, 1.0f) == 0xFF202020u);
        const uint32_t glow_soft = xbox360_glow_blend(0xFF202020u, 0xFFC0C0C0u, 2, 1.0f);
        assert(((glow_soft >> 16) & 255u) > 0x20u && ((glow_soft >> 16) & 255u) < 0x40u);

        const uint32_t blur_source[5] = {
            0xFF000000u, 0xFF000000u, 0xFFFFFFFFu, 0xFF000000u, 0xFF000000u
        };
        uint32_t blur_dst[5];
        uint32_t blur_temp[5];
        xbox360_box_blur_argb(blur_source, blur_dst, blur_temp, 5, 1, 1);
        assert(blur_dst[0] == 0xFF000000u);
        assert(blur_dst[1] == 0xFF555555u);
        assert(blur_dst[2] == 0xFF555555u);
        assert(blur_dst[3] == 0xFF555555u);
        assert(blur_dst[4] == 0xFF000000u);
        xbox360_box_blur_argb(blur_source, blur_dst, nullptr, 5, 1, 2);
        assert(blur_dst[0] == blur_source[0] && blur_dst[2] == blur_source[2]);
        uint32_t in_place[5] = {
            0xFF000000u, 0xFF000000u, 0xFFFFFFFFu, 0xFF000000u, 0xFF000000u
        };
        xbox360_box_blur_argb(in_place, in_place, blur_temp, 5, 1, 1);
        assert(in_place[0] == 0xFF000000u && in_place[1] == 0xFF555555u);
        assert(in_place[2] == 0xFF555555u && in_place[3] == 0xFF555555u);
        assert(in_place[4] == 0xFF000000u);
    }

    /* CPU FXAA keeps flat pixels and blends a single-pixel staircase edge. */
    {
        const uint32_t flat[9] = {
            0xFF404040u, 0xFF404040u, 0xFF404040u,
            0xFF404040u, 0xFF404040u, 0xFF404040u,
            0xFF404040u, 0xFF404040u, 0xFF404040u
        };
        uint32_t flat_out[9];
        xbox360_apply_fxaa_argb(flat, flat_out, 3, 3);
        for (int i = 0; i < 9; ++i) assert(flat_out[i] == flat[i]);
        const uint32_t edge[9] = {
            0xFF000000u, 0xFF000000u, 0xFFFFFFFFu,
            0xFF000000u, 0xFFFFFFFFu, 0xFFFFFFFFu,
            0xFF000000u, 0xFFFFFFFFu, 0xFFFFFFFFu
        };
        uint32_t edge_out[9];
        xbox360_apply_fxaa_argb(edge, edge_out, 3, 3);
        assert(edge_out[4] == 0xFFC0C0C0u);
        assert(edge_out[0] == 0xFF000000u && edge_out[8] == 0xFFFFFFFFu);
        xbox360_apply_fxaa_argb(nullptr, edge_out, 3, 3);
        xbox360_apply_fxaa_argb(edge, nullptr, 3, 3);
    }

    /* Fog sun scattering matches the GLES3 pow(dot(view, -light), 8) mix. */
    {
        const float dark_fog[3] = { 0.0f, 0.0f, 0.0f };
        const float sun[3] = { 1.0f, 0.5f, 0.25f };
        const float view[3] = { 0.0f, 0.0f, -1.0f };
        const float toward_sun_light[3] = { 0.0f, 0.0f, 1.0f };
        const float away_light[3] = { 0.0f, 0.0f, -1.0f };
        float out[3];
        xbox360_fog_sun_color(dark_fog, sun, view, toward_sun_light, 0.5f, out);
        assert(fabsf(out[0] - 0.5f) < 1.0e-6f);
        assert(fabsf(out[1] - 0.25f) < 1.0e-6f);
        assert(fabsf(out[2] - 0.125f) < 1.0e-6f);
        xbox360_fog_sun_color(dark_fog, sun, view, toward_sun_light, 0.0f, out);
        assert(out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);
        xbox360_fog_sun_color(dark_fog, sun, view, away_light, 1.0f, out);
        assert(out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);
        const float side_light[3] = { 1.0f, 0.0f, 0.0f };
        xbox360_fog_sun_color(dark_fog, sun, view, side_light, 1.0f, out);
        assert(out[0] == 0.0f && out[1] == 0.0f && out[2] == 0.0f);
    }

    /* SSR depth-hit tolerance and fade/fresnel/roughness weighting. */
    {
        assert(xbox360_ssr_depth_hit(5.0f, 5.1f, 0.2f));
        assert(!xbox360_ssr_depth_hit(5.0f, 5.3f, 0.2f));
        assert(!xbox360_ssr_depth_hit(-1.0f, 5.0f, 0.2f));
        assert(!xbox360_ssr_depth_hit(5.0f, 3.0e38f, 0.2f));
        assert(fabsf(xbox360_ssr_weight(0.5f, 0.0f, 1.0f, 0.2f, 0.2f) - 1.0f) < 1.0e-6f);
        assert(xbox360_ssr_weight(0.0f, 0.0f, 1.0f, 0.2f, 0.2f) == 0.0f);
        assert(xbox360_ssr_weight(1.0f, 0.0f, 1.0f, 0.2f, 0.2f) == 0.0f);
        assert(fabsf(xbox360_ssr_weight(0.5f, 0.0f, 0.0f, 0.0f, 0.0f) - 0.05f) < 1.0e-6f);
        assert(xbox360_ssr_weight(0.5f, 1.0f, 1.0f, 0.0f, 0.0f) == 0.0f);
    }

    /* Particle randomness scales parameters down from their base value, and
     * emission randomness jitters evenly spaced emission phases. */
    {
        assert(fabsf(xbox360_particle_randomized_parameter(100.0f, 0.0f, 1.0f) -
                100.0f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_randomized_parameter(100.0f, 0.25f, 1.0f) -
                100.0f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_randomized_parameter(100.0f, 0.25f, 0.0f) -
                75.0f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_randomized_parameter(100.0f, 0.4f, 0.5f) -
                80.0f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_randomized_signed_parameter(100.0f, 0.5f, -1.0f) -
                0.0f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_randomized_signed_parameter(100.0f, 0.5f, 1.0f) -
                100.0f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_degrees_to_radians(180.0f) -
                3.14159265358979323846f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_degrees_to_radians(90.0f) -
                1.57079632679489661923f) < 1.0e-6f);
        assert(xbox360_particle_initial_phase(0, 4, 1.0f, 0.0f, 0.5f) == 0.0f);
        assert(fabsf(xbox360_particle_initial_phase(2, 4, 1.0f, 0.0f, 0.5f) -
                0.5f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_initial_phase(2, 4, 1.0f, 1.0f, 0.0f) -
                0.375f) < 1.0e-6f);
        assert(fabsf(xbox360_particle_initial_phase(2, 4, 1.0f, 1.0f, 1.0f) -
                0.625f) < 1.0e-6f);
        assert(xbox360_particle_initial_phase(0, 4, 0.0f, 1.0f, 1.0f) == 0.0f);

        /* Draw-order permutations: index, shortest remaining life first,
         * farthest view depth first. Ties keep storage order. */
        const float order_lifetimes[4] = { 2.0f, 0.5f, 1.0f, 0.25f };
        const float order_depths[4] = { -1.0f, -5.0f, -3.0f, -5.0f };
        int particle_order[4];
        assert(xbox360_particle_draw_order(XBOX360_PARTICLES_DRAW_INDEX, 4,
                order_lifetimes, order_depths, particle_order) == 4);
        assert(particle_order[0] == 0 && particle_order[1] == 1 &&
                particle_order[2] == 2 && particle_order[3] == 3);
        assert(xbox360_particle_draw_order(XBOX360_PARTICLES_DRAW_LIFETIME, 4,
                order_lifetimes, order_depths, particle_order) == 4);
        assert(particle_order[0] == 3 && particle_order[1] == 1 &&
                particle_order[2] == 2 && particle_order[3] == 0);
        assert(xbox360_particle_draw_order(XBOX360_PARTICLES_DRAW_VIEW_DEPTH, 4,
                order_lifetimes, order_depths, particle_order) == 4);
        assert(particle_order[0] == 1 && particle_order[1] == 3 &&
                particle_order[2] == 2 && particle_order[3] == 0);
        const float nan_order_keys[2] = { sqrtf(-1.0f), 1.0f };
        assert(xbox360_particle_draw_order(XBOX360_PARTICLES_DRAW_LIFETIME, 2,
                nan_order_keys, NULL, particle_order) == 2);
        assert(particle_order[0] == 1 && particle_order[1] == 0);
        assert(xbox360_particle_draw_order(XBOX360_PARTICLES_DRAW_LIFETIME, 2,
                NULL, NULL, particle_order) == 2);
        assert(particle_order[0] == 0 && particle_order[1] == 1);
        assert(xbox360_particle_draw_order(XBOX360_PARTICLES_DRAW_INDEX, 0,
                NULL, NULL, particle_order) == 0);
        assert(xbox360_particle_draw_order(XBOX360_PARTICLES_DRAW_INDEX, 2,
                NULL, NULL, NULL) == 0);
    }

    /* Particle ramps interpolate endpoint colors and scalar curves through
     * the red channel of the same RGBA8 storage. */
    {
        const uint8_t ramp[8] = {
            0u, 10u, 20u, 255u,
            200u, 110u, 60u, 0u
        };
        uint8_t sampled[4] = {};
        xbox360_particle_sample_ramp_rgba8(ramp, 2, 1, 0.0f, sampled);
        assert(sampled[0] == 0u && sampled[1] == 10u && sampled[2] == 20u &&
                sampled[3] == 255u);
        xbox360_particle_sample_ramp_rgba8(ramp, 2, 1, 1.0f, sampled);
        assert(sampled[0] == 200u && sampled[1] == 110u && sampled[2] == 60u &&
                sampled[3] == 0u);
        xbox360_particle_sample_ramp_rgba8(ramp, 2, 1, 0.5f, sampled);
        assert(sampled[0] == 100u && sampled[1] == 60u &&
                sampled[2] == 40u && sampled[3] == 128u);
        assert(fabsf(xbox360_particle_sample_curve_rgba8(ramp, 2, 1, 0.5f) -
                (100.0f / 255.0f)) < 1.0e-6f);
    }

    /* Ring/cylinder emission keeps the inner/outer radial bounds, axis and
     * axial height while sampling radius uniformly by area. */
    {
        const float axis[3] = { 0.0f, 1.0f, 0.0f };
        float point[3] = {};
        xbox360_particle_ring_position(axis, 1.0f, 3.0f, 2.0f,
                0.0f, 0.0f, 0.5f, point);
        const float radius = sqrtf(point[0] * point[0] + point[2] * point[2]);
        assert(fabsf(radius - 1.0f) < 1.0e-6f);
        assert(fabsf(point[1]) < 1.0e-6f);
        xbox360_particle_ring_position(axis, 1.0f, 3.0f, 2.0f,
                1.0f, 0.25f, 1.0f, point);
        const float outer_radius = sqrtf(point[0] * point[0] + point[2] * point[2]);
        assert(fabsf(outer_radius - 3.0f) < 1.0e-6f);
        assert(fabsf(point[1] - 1.0f) < 1.0e-6f);
        const float zero_axis[3] = { 0.0f, 0.0f, 0.0f };
        xbox360_particle_ring_position(zero_axis, 3.0f, 1.0f, 0.0f,
                0.5f, 0.5f, 0.5f, point);
        const float swapped_radius = sqrtf(point[0] * point[0] +
                point[1] * point[1] + point[2] * point[2]);
        assert(swapped_radius >= 1.0f && swapped_radius <= 3.0f);
    }

    /* Particle acceleration combines velocity-aligned, radial and tangential
     * forces with gravity, including safe zero-vector fallbacks. */
    {
        const float position[3] = { 0.0f, 2.0f, 0.0f };
        const float velocity[3] = { 0.0f, 0.0f, 3.0f };
        const float direction[3] = { 1.0f, 0.0f, 0.0f };
        const float gravity[3] = { 0.0f, -9.8f, 0.0f };
        float result[3] = {};
        xbox360_particle_acceleration(position, velocity, direction, gravity,
                2.0f, 3.0f, 4.0f, result);
        assert(fabsf(result[0]) < 1.0e-6f);
        assert(fabsf(result[1] + 6.8f) < 1.0e-6f);
        assert(fabsf(result[2] - 6.0f) < 1.0e-6f);

        const float at_origin[3] = { 0.0f, 0.0f, 0.0f };
        const float stopped[3] = { 0.0f, 0.0f, 0.0f };
        const float zero_gravity[3] = { 0.0f, 0.0f, 0.0f };
        xbox360_particle_acceleration(at_origin, stopped, direction, zero_gravity,
                5.0f, 7.0f, 11.0f, result);
        assert(fabsf(result[0] - 5.0f) < 1.0e-6f);
        assert(result[1] == 0.0f && result[2] == 0.0f);
    }

    /* Point-texture emission selects a bounded row-major index and
     * directed points rotate velocity through Godot's tangent frame. */
    {
        assert(xbox360_particle_point_texture_index(0.0f, 4) == 0);
        assert(xbox360_particle_point_texture_index(0.25f, 4) == 1);
        assert(xbox360_particle_point_texture_index(0.999f, 4) == 3);
        assert(xbox360_particle_point_texture_index(1.0f, 4) == 3);
        assert(xbox360_particle_point_texture_index(-1.0f, 4) == 0);
        assert(xbox360_particle_point_texture_index(0.5f, 0) == -1);

        const float direction[3] = { 1.0f, 0.0f, 0.0f };
        const float forward_normal[3] = { 0.0f, 0.0f, 1.0f };
        const float right_normal[3] = { 1.0f, 0.0f, 0.0f };
        const float zero_normal[3] = { 0.0f, 0.0f, 0.0f };
        float oriented[3] = {};
        xbox360_particle_orient_to_emission_normal(direction, forward_normal, oriented);
        assert(fabsf(oriented[0] - 1.0f) < 1.0e-6f);
        assert(fabsf(oriented[1]) < 1.0e-6f && fabsf(oriented[2]) < 1.0e-6f);
        xbox360_particle_orient_to_emission_normal(direction, right_normal, oriented);
        assert(fabsf(oriented[0]) < 1.0e-6f);
        assert(fabsf(oriented[1] - 1.0f) < 1.0e-6f);
        assert(fabsf(oriented[2]) < 1.0e-6f);
        xbox360_particle_orient_to_emission_normal(direction, zero_normal, oriented);
        assert(fabsf(oriented[0] - 1.0f) < 1.0e-6f);
        assert(fabsf(oriented[1]) < 1.0e-6f && fabsf(oriented[2]) < 1.0e-6f);
        const float normal_scaled[3] = { 0.0f, 0.0f, 2.0f };
        const float direction_z[3] = { 0.0f, 0.0f, 1.0f };
        xbox360_particle_orient_to_emission_normal(direction_z, normal_scaled, oriented);
        assert(fabsf(oriented[0]) < 1.0e-6f && fabsf(oriented[1]) < 1.0e-6f);
        assert(fabsf(oriented[2] - 2.0f) < 1.0e-6f);

        const float normal_2d_up[3] = { 0.0f, 1.0f, 0.0f };
        const float normal_2d_right[3] = { 1.0f, 0.0f, 0.0f };
        xbox360_particle_orient_to_emission_normal_2d(direction, normal_2d_up, oriented);
        assert(fabsf(oriented[0]) < 1.0e-6f);
        assert(fabsf(oriented[1] - 1.0f) < 1.0e-6f && oriented[2] == 0.0f);
        xbox360_particle_orient_to_emission_normal_2d(direction, normal_2d_right, oriented);
        assert(fabsf(oriented[0] - 1.0f) < 1.0e-6f);
        assert(fabsf(oriented[1]) < 1.0e-6f && oriented[2] == 0.0f);
    }

    /* Particle random sequence is deterministic and stays in [0, 1). */
    {
        uint32_t state_a = 1u;
        uint32_t state_b = 1u;
        assert(xbox360_particles_random_u32(state_a) ==
                xbox360_particles_random_u32(state_b));
        for (int i = 0; i < 16; ++i) {
            const float value = xbox360_particles_random01(state_a);
            assert(value >= 0.0f && value < 1.0f);
        }
        uint32_t state_c = 7u;
        uint32_t state_d = 7u;
        for (int i = 0; i < 4; ++i) {
            assert(xbox360_particles_random_u32(state_c) ==
                    xbox360_particles_random_u32(state_d));
        }
    }

    /* Deterministic 2D reference image: a colored quad, alpha-scissor-free
     * 3D scene and canvas operations produce stable FNV-1a digests. */
    uint32_t canvas_pixels[8 * 8];
    Xbox360SoftwareCanvas canvas;
    canvas.configure(canvas_pixels, 8, 8);
    canvas.clear(0xFF101010u);
    canvas.fill_rect(1, 1, 3, 2, 0xFF112233u);
    canvas.fill_rect(2, 2, 2, 3, 0x8000FF00u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
    canvas.fill_rect(5, 5, 2, 2, 0x40204080u);
    assert(canvas_pixels[1 * 8 + 1] == 0xFF112233u);
    assert(canvas_pixels[7 * 8 + 7] == 0xFF101010u);
    const uint32_t canvas_digest = fnv1a(canvas_pixels, 64);
    assert(canvas_digest == 0xC6D5988Du);

    uint32_t scene_pixels[8 * 8];
    float scene_depth[8 * 8];
    Xbox360Software3D scene;
    scene.configure(scene_pixels, scene_depth, 8, 8);
    for (size_t i = 0; i < 64; ++i) scene_pixels[i] = 0xFF000000u;
    scene.clear_depth();
    const Xbox360Software3DVertex s0(0, 0, 2, 0xFFFF0000u);
    const Xbox360Software3DVertex s1(8, 0, 2, 0xFF00FF00u);
    const Xbox360Software3DVertex s2(8, 8, 2, 0xFF0000FFu);
    const Xbox360Software3DVertex s3(0, 8, 2, 0xFFFFFFFFu);
    assert(scene.draw_triangle(s0, s1, s2, false));
    assert(scene.draw_triangle(s0, s2, s3, false));
    const uint32_t scene_digest = fnv1a(scene_pixels, 64);
    assert(scene_digest == 0xC68CCFF5u);

    /* CPU LOD distance selection. */
    const float lod_distances[3] = { 10.0f, 25.0f, 60.0f };
    assert(xbox360_select_lod_level(4.0f, 3, lod_distances, 1.0f) == 0);
    assert(xbox360_select_lod_level(12.0f, 3, lod_distances, 1.0f) == 1);
    assert(xbox360_select_lod_level(40.0f, 3, lod_distances, 1.0f) == 2);
    assert(xbox360_select_lod_level(100.0f, 3, lod_distances, 1.0f) == 2);
    assert(xbox360_select_lod_level(40.0f, 3, lod_distances, 2.0f) == 1);
    assert(xbox360_select_lod_level(-1.0f, 3, lod_distances, 1.0f) == 0);
    assert(xbox360_select_lod_level(40.0f, 1, lod_distances, 1.0f) == 0);
    assert(xbox360_select_lod_level(40.0f, 3, 0, 1.0f) == 0);

    /* 2D normal-map lighting helper. */
    const float neutral_normal[3] = { 0.5f, 0.5f, 1.0f };
    assert(xbox360_canvas_normal_light_factor(neutral_normal, 0.0f, 0.0f, 1.0f, 1.0f) > 0.99f);
    const float right_normal[3] = { 1.0f, 0.5f, 0.5f };
    assert(xbox360_canvas_normal_light_factor(right_normal, 1.0f, 0.0f, 0.0f, 1.0f) > 0.5f);
    const float left_normal[3] = { 0.0f, 0.5f, 0.5f };
    assert(xbox360_canvas_normal_light_factor(left_normal, 1.0f, 0.0f, 0.0f, 1.0f) < 0.5f);
    assert(xbox360_canvas_normal_light_factor(neutral_normal, 0.0f, 0.0f, 1.0f, 0.0f) > 0.99f);
    assert(xbox360_2d_normal_map_light_factor(neutral_normal, 0.0f, 0.0f, 1.0f, 1.0f) > 0.99f);
    assert(xbox360_canvas_normal_map_light_factor(neutral_normal, 0.0f, 0.0f, 1.0f, 1.0f) > 0.99f);

    /* Transparent ordering uses the farthest vertex depth. */
    assert(fabsf(xbox360_transparent_triangle_depth_key(1.0f, 2.0f, 3.0f) - 3.0f) < 1.0e-6f);
    assert(fabsf(xbox360_transparent_triangle_depth_key(5.0f, 5.0f, 5.0f) - 5.0f) < 1.0e-6f);
    assert(fabsf(xbox360_transparent_triangle_depth_key(-1.0f, 0.0f, 1.0f) - 1.0f) < 1.0e-6f);


    /* Particle turbulence force is deterministic and bounded by strength. */
    {
        const float position[3] = { 1.25f, -0.5f, 2.0f };
        float force_a[3] = {};
        float force_b[3] = {};
        xbox360_particle_turbulence_force(position, 0.25f, 2.0f, 3.0f, force_a);
        xbox360_particle_turbulence_force(position, 0.25f, 2.0f, 3.0f, force_b);
        assert(force_a[0] == force_b[0] && force_a[1] == force_b[1] && force_a[2] == force_b[2]);
        for (int i = 0; i < 3; ++i) {
            assert(force_a[i] >= -3.0f && force_a[i] <= 3.0f);
        }
        float zero_force[3] = {};
        xbox360_particle_turbulence_force(position, 0.25f, 2.0f, 0.0f, zero_force);
        assert(zero_force[0] == 0.0f && zero_force[1] == 0.0f && zero_force[2] == 0.0f);
        float null_safe[3] = { 9.0f, 9.0f, 9.0f };
        xbox360_particle_turbulence_force(nullptr, 0.0f, 1.0f, 1.0f, null_safe);
        assert(null_safe[0] == 9.0f && null_safe[1] == 9.0f && null_safe[2] == 9.0f);
    }

    /* MSAA resolve averages samples per channel. */
    {
        const uint32_t samples[4] = { 0xFF000000u, 0xFFFFFFFFu, 0xFF000000u, 0xFFFFFFFFu };
        assert(xbox360_resolve_msaa_samples(samples, 4) == 0xFF808080u);
        const uint32_t single[1] = { 0xFF123456u };
        assert(xbox360_resolve_msaa_samples(single, 1) == 0xFF123456u);
        assert(xbox360_resolve_msaa_samples(nullptr, 4) == 0xFF000000u);
        assert(xbox360_resolve_msaa_samples(samples, 0) == 0xFF000000u);
    }

    /* Transparent triangle depth span and overlap detection. */
    {
        float minimum = 0.0f;
        float maximum = 0.0f;
        xbox360_transparent_triangle_depth_span(1.0f, 2.0f, 3.0f, &minimum, &maximum);
        assert(fabsf(minimum - 1.0f) < 1.0e-6f);
        assert(fabsf(maximum - 3.0f) < 1.0e-6f);
        xbox360_transparent_triangle_depth_span(5.0f, 5.0f, 5.0f, &minimum, &maximum);
        assert(fabsf(minimum - 5.0f) < 1.0e-6f);
        assert(fabsf(maximum - 5.0f) < 1.0e-6f);
        assert(xbox360_transparent_triangles_overlap(1.0f, 3.0f, 2.0f, 4.0f));
        assert(!xbox360_transparent_triangles_overlap(1.0f, 2.0f, 3.0f, 4.0f));
        assert(xbox360_transparent_triangles_overlap(1.0f, 2.0f, 2.0f, 3.0f));
    }

    /* Transparent ordering with screen-space depth planes. Two triangles that
     * overlap in depth but do not intersect are ordered where they overlap, not
     * by their extreme depths. */
    {
        Xbox360TransparentOrderTriangle plane_triangle;
        plane_triangle.x[0] = 0.0f; plane_triangle.y[0] = 0.0f; plane_triangle.depth[0] = 2.0f;
        plane_triangle.x[1] = 10.0f; plane_triangle.y[1] = 0.0f; plane_triangle.depth[1] = 3.0f;
        plane_triangle.x[2] = 0.0f; plane_triangle.y[2] = 10.0f; plane_triangle.depth[2] = 4.0f;
        float plane_a = 0.0f, plane_b = 0.0f, plane_c = 0.0f;
        assert(xbox360_transparent_depth_plane(plane_triangle, &plane_a, &plane_b, &plane_c));
        assert(fabsf(plane_a - 0.1f) < 1.0e-4f);
        assert(fabsf(plane_b - 0.2f) < 1.0e-4f);
        assert(fabsf(plane_c - 2.0f) < 1.0e-4f);
        assert(fabsf(xbox360_transparent_plane_depth(plane_a, plane_b, plane_c, 10.0f, 10.0f) - 5.0f) < 1.0e-3f);
        Xbox360TransparentOrderTriangle degenerate;
        degenerate.x[0] = 0.0f; degenerate.y[0] = 0.0f; degenerate.depth[0] = 1.0f;
        degenerate.x[1] = 1.0f; degenerate.y[1] = 1.0f; degenerate.depth[1] = 2.0f;
        degenerate.x[2] = 2.0f; degenerate.y[2] = 2.0f; degenerate.depth[2] = 3.0f;
        assert(!xbox360_transparent_depth_plane(degenerate, &plane_a, &plane_b, &plane_c));

        /* S is nearer than F over the whole shared area, but its farthest
         * vertex (8) is nearer than F's flat depth (20), so the farthest-vertex
         * key alone would draw S first. */
        Xbox360TransparentOrderTriangle pair[2];
        pair[0].x[0] = 0.0f; pair[0].y[0] = 0.0f; pair[0].depth[0] = 2.0f;
        pair[0].x[1] = 10.0f; pair[0].y[1] = 0.0f; pair[0].depth[1] = 3.0f;
        pair[0].x[2] = 0.0f; pair[0].y[2] = 10.0f; pair[0].depth[2] = 8.0f;
        pair[1].x[0] = 0.0f; pair[1].y[0] = 0.0f; pair[1].depth[0] = 20.0f;
        pair[1].x[1] = 10.0f; pair[1].y[1] = 0.0f; pair[1].depth[1] = 20.0f;
        pair[1].x[2] = 0.0f; pair[1].y[2] = 10.0f; pair[1].depth[2] = 20.0f;
        assert(xbox360_transparent_triangle_depth_relation(pair[1], pair[0]) == 1);
        assert(xbox360_transparent_triangle_depth_relation(pair[0], pair[1]) == -1);
        int pair_order[2] = { 0, 1 };
        assert(xbox360_order_transparent_triangles(pair, 2, pair_order));
        assert(pair_order[0] == 1 && pair_order[1] == 0);
        int swapped_order[2] = { 0, 1 };
        assert(xbox360_order_transparent_triangles(pair, 2, swapped_order));
        assert(swapped_order[0] == 1 && swapped_order[1] == 0);

        /* Coplanar triangles have no depth-plane winner, so submission order
         * stays. Screen-disjoint triangles keep the farthest-vertex order. */
        Xbox360TransparentOrderTriangle coplanar[2];
        for (int i = 0; i < 2; ++i) {
            const float offset = (float)i * 1.0f;
            coplanar[i].x[0] = offset; coplanar[i].y[0] = 0.0f; coplanar[i].depth[0] = 5.0f;
            coplanar[i].x[1] = offset + 10.0f; coplanar[i].y[1] = 0.0f; coplanar[i].depth[1] = 5.0f;
            coplanar[i].x[2] = offset; coplanar[i].y[2] = 10.0f; coplanar[i].depth[2] = 5.0f;
        }
        assert(xbox360_transparent_triangle_depth_relation(coplanar[0], coplanar[1]) == 0);
        int coplanar_order[2] = { 0, 1 };
        assert(xbox360_order_transparent_triangles(coplanar, 2, coplanar_order));
        assert(coplanar_order[0] == 0 && coplanar_order[1] == 1);
        Xbox360TransparentOrderTriangle disjoint[2];
        disjoint[0].x[0] = 0.0f; disjoint[0].y[0] = 0.0f; disjoint[0].depth[0] = 9.0f;
        disjoint[0].x[1] = 10.0f; disjoint[0].y[1] = 0.0f; disjoint[0].depth[1] = 9.0f;
        disjoint[0].x[2] = 0.0f; disjoint[0].y[2] = 10.0f; disjoint[0].depth[2] = 9.0f;
        disjoint[1].x[0] = 50.0f; disjoint[1].y[0] = 0.0f; disjoint[1].depth[0] = 2.0f;
        disjoint[1].x[1] = 60.0f; disjoint[1].y[1] = 0.0f; disjoint[1].depth[1] = 2.0f;
        disjoint[1].x[2] = 50.0f; disjoint[1].y[2] = 10.0f; disjoint[1].depth[2] = 2.0f;
        int disjoint_order[2] = { 0, 1 };
        assert(xbox360_order_transparent_triangles(disjoint, 2, disjoint_order));
        assert(disjoint_order[0] == 0 && disjoint_order[1] == 1);
        assert(xbox360_order_transparent_triangles(nullptr, 2, disjoint_order) == false);
        assert(xbox360_order_transparent_triangles(disjoint, 0, disjoint_order));
    }

    /* 2D canvas batch key groups identical texture/blend/flags. */
    {
        const void *texture = (const void *)0x1234;
        const uint64_t key_a = xbox360_canvas_batch_key(texture, 0, 7u);
        const uint64_t key_b = xbox360_canvas_batch_key(texture, 0, 7u);
        const uint64_t key_c = xbox360_canvas_batch_key(texture, 1, 7u);
        const uint64_t key_d = xbox360_canvas_batch_key((const void *)0x5678, 0, 7u);
        assert(key_a == key_b);
        assert(key_a != key_c);
        assert(key_a != key_d);
    }

    /* Linear-light scaling helper. */
    assert(fabsf(xbox360_linear_light_scale_channel(1.0f, 0.5f) -
            xbox360_linear_to_srgb_channel(0.5f)) < 1.0e-6f);
    assert(fabsf(xbox360_linear_light_scale_channel(0.0f, 2.0f) - 0.0f) < 1.0e-6f);
    assert(fabsf(xbox360_linear_light_scale_channel(0.5f, 0.0f) - 0.0f) < 1.0e-6f);

    /* Linear-light vertex lighting: sRGB inputs decode, diffuse and specular
     * mix in linear, and the result re-encodes for the 8-bit scene buffer. */
    {
        const float half = 0.5f;
        const float albedo[3] = { half, half, half };
        const float white[3] = { 1.0f, 1.0f, 1.0f };
        const float tint[3] = { 1.0f, 1.0f, 1.0f };
        Xbox360LinearLightAccum accum;
        float out[3];

        /* No ambient and no lights stay black. */
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_resolve(albedo, accum, out);
        assert(fabsf(out[0]) < 1.0e-6f);
        assert(fabsf(out[2]) < 1.0e-6f);

        /* Half-grey ambient on half-grey albedo is not the display-space 0.25:
         * the linear product is 0.2140 * 0.2140, which encodes near 0.238. */
        xbox360_linear_light_add_ambient(accum, albedo, 1.0f);
        xbox360_linear_light_resolve(albedo, accum, out);
        const float expected = xbox360_linear_to_srgb_channel(
                xbox360_srgb_to_linear_channel(half) * xbox360_srgb_to_linear_channel(half));
        assert(fabsf(out[0] - expected) < 1.0e-6f);
        assert(fabsf(out[0] - 0.25f) > 0.005f);

        /* A full white light at full diffuse scale returns the albedo. */
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_add_diffuse(accum, white, 1.0f, false);
        xbox360_linear_light_resolve(albedo, accum, out);
        assert(fabsf(out[0] - half) < 1.0e-6f);

        /* Half energy in linear light encodes above the display-space 0.25. */
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_add_diffuse(accum, white, 0.5f, false);
        xbox360_linear_light_resolve(albedo, accum, out);
        assert(out[0] > 0.35f);
        assert(fabsf(out[0] - 0.25f) > 0.05f);

        /* Specular radiance adds in linear light, so one unit saturates. */
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_add_diffuse(accum, white, 1.0f, false);
        xbox360_linear_light_add_specular_linear(accum, white, 1.0f, tint, false);
        xbox360_linear_light_resolve(albedo, accum, out);
        assert(fabsf(out[0] - 1.0f) < 1.0e-6f);

        /* A negative light subtracts, and negative illumination clamps to
         * black instead of wrapping through the encoder. */
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_add_ambient(accum, white, 1.0f);
        xbox360_linear_light_add_diffuse(accum, white, 0.5f, false);
        xbox360_linear_light_add_diffuse(accum, white, 2.0f, true);
        xbox360_linear_light_resolve(albedo, accum, out);
        assert(fabsf(out[0]) < 1.0e-6f);

        /* A zero metallic diffuse scale removes ambient and diffuse light. */
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_add_ambient(accum, white, 0.0f);
        xbox360_linear_light_resolve(albedo, accum, out);
        assert(fabsf(out[0]) < 1.0e-6f);

        /* Non-finite inputs do not propagate: a NaN intensity is ignored and
         * a NaN albedo channel resolves to black. */
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_add_diffuse(accum, white, NAN, false);
        xbox360_linear_light_resolve(albedo, accum, out);
        assert(fabsf(out[0]) < 1.0e-6f);
        const float bad_albedo[3] = { NAN, half, half };
        xbox360_linear_light_accumulator_clear(accum);
        xbox360_linear_light_add_diffuse(accum, white, 1.0f, false);
        xbox360_linear_light_resolve(bad_albedo, accum, out);
        assert(out[0] == 0.0f);
        assert(out[0] == out[0]);
    }
    /* Renderer selection keeps CPU unless GPU is correct and faster. */
    {
        assert(xbox360_select_renderer_backend(0, 1, 1, 10.0f, 5.0f, 1.1f, 5.0f, 0) == XBOX360_RENDERER_CPU);
        assert(xbox360_select_renderer_backend(1, 0, 1, 10.0f, 5.0f, 1.1f, 5.0f, 0) == XBOX360_RENDERER_CPU);
        assert(xbox360_select_renderer_backend(1, 1, 0, 10.0f, 5.0f, 1.1f, 5.0f, 0) == XBOX360_RENDERER_CPU);
        assert(xbox360_select_renderer_backend(1, 1, 1, 10.0f, 9.0f, 1.1f, 5.0f, 0) == XBOX360_RENDERER_GPU);
        assert(xbox360_select_renderer_backend(1, 1, 1, 10.0f, 9.5f, 1.1f, 5.0f, 0) == XBOX360_RENDERER_CPU);
        assert(xbox360_select_renderer_backend(1, 1, 1, 10.0f, 10.4f, 1.1f, 5.0f, 1) == XBOX360_RENDERER_GPU);
        assert(xbox360_select_renderer_backend(1, 1, 1, 10.0f, 10.6f, 1.1f, 5.0f, 1) == XBOX360_RENDERER_CPU);
        assert(xbox360_gpu_speedup_ratio(10.0f, 5.0f) > 1.99f);
        assert(xbox360_gpu_align_size(13, 8) == 16);
        assert(xbox360_gpu_texture_bytes(4, 4, 4, 2) == 80);
    }

    /* S3TC BC1 block decoding. */
    {
        const uint8_t block[8] = { 0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_bc1_block(block, pixels, 16);
        assert(pixels[0] == 255);
        assert(pixels[1] == 0);
        assert(pixels[2] == 0);
        assert(pixels[3] == 255);
    }
    {
        const uint8_t block[8] = { 0x00, 0xF8, 0x00, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_bc1_block(block, pixels, 16);
        /* Index 3 in the two-colour mode is transparent black. */
        assert(pixels[3 * 4 + 3] == 0);
    }


    /* S3TC BC2 (DXT3) block decoding. */
    {
        uint8_t block[16] = {
            0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
            0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0
        };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_bc2_block(block, pixels, 16);
        assert(pixels[0] == 255);
        assert(pixels[1] == 0);
        assert(pixels[2] == 0);
        assert(pixels[3] == 255);
    }
    {
        uint8_t block[16] = {
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0xF8, 0x00, 0xF8, 0xFF, 0xFF, 0xFF, 0xFF
        };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_bc2_block(block, pixels, 16);
        assert(pixels[3] == 0);
    }

    /* S3TC BC3 (DXT5) block decoding. */
    {
        uint8_t block[16] = {
            200, 100, 0, 0, 0, 0, 0, 0,
            0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0
        };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_bc3_block(block, pixels, 16);
        assert(pixels[0] == 255);
        assert(pixels[3] == 200);
    }

    /* S3TC BC4 (RGTC R) block decoding. */
    {
        uint8_t block[8] = { 200, 100, 0, 0, 0, 0, 0, 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_bc4_block(block, pixels, 16);
        assert(pixels[0] == 200);
        assert(pixels[3] == 255);
    }

    /* S3TC BC5 (RGTC RG) block decoding. */
    {
        uint8_t block[16] = {
            200, 100, 0, 0, 0, 0, 0, 0,
            100, 50, 0, 0, 0, 0, 0, 0
        };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_bc5_block(block, pixels, 16);
        assert(pixels[0] == 200);
        assert(pixels[1] == 100);
        assert(pixels[3] == 255);
    }

    /* BC image decoders cover partial 4x4 blocks. */
    {
        uint8_t source[16] = {
            200, 100, 0, 0, 0, 0, 0, 0,
            100, 50, 0, 0, 0, 0, 0, 0
        };
        uint8_t destination[3 * 3 * 4];
        assert(xbox360_decode_bc5_image(source, 3, 3, destination));
        assert(destination[0] == 200);
        assert(destination[1] == 100);
    }


    /* ETC2 RGB8 legacy individual mode decodes a known color. */
    {
        const uint8_t block[8] = { 0x88, 0x44, 0x22, 0x00, 0, 0, 0, 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_etc2_rgb8_block(block, pixels, 16);
        assert(pixels[0] == 138);
        assert(pixels[1] == 70);
        assert(pixels[2] == 36);
        assert(pixels[3] == 255);
    }

    /* ETC1 individual-mode block decodes a known color. */
    {
        const uint8_t block[8] = { 0x88, 0x44, 0x22, 0x00, 0, 0, 0, 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_etc1_block(block, pixels, 16);
        assert(pixels[0] == 138);
        assert(pixels[1] == 70);
        assert(pixels[2] == 36);
        assert(pixels[3] == 255);
    }

    /* ETC1 block decoding keeps alpha opaque. */
    {
        const uint8_t block[8] = { 0xFF, 0xFF, 0xFF, 0x00, 0, 0, 0, 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_etc1_block(block, pixels, 16);
        assert(pixels[0] == 255);
        assert(pixels[1] == 255);
        assert(pixels[2] == 255);
        assert(pixels[3] == 255);
    }


    /* ETC1 block decoding keeps alpha opaque. */
    {
        const uint8_t block[8] = { 0xFF, 0xFF, 0xFF, 0x00, 0, 0, 0, 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_etc1_block(block, pixels, 16);
        assert(pixels[0] == 255);
        assert(pixels[1] == 255);
        assert(pixels[2] == 255);
        assert(pixels[3] == 255);
    }


    /* Signed EAC R11/RG11: signed base codewords, zero-multiplier handling,
     * normalized endpoint clamping, channel packing and partial image blocks. */
    {
        uint8_t positive[8] = { 0, 0x10, 0x92, 0x49, 0x24, 0x92, 0x49, 0x24 };
        uint8_t negative[8] = { 0, 0x10, 0, 0, 0, 0, 0, 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_eac_r11s_block(positive, pixels, 16);
        assert(pixels[0] == 129 && pixels[1] == 0 && pixels[2] == 0 && pixels[3] == 255);
        xbox360_decode_eac_r11s_block(negative, pixels, 16);
        assert(pixels[0] == 125 && pixels[3] == 255);

        uint8_t min_block[8] = { 0x81, 0x10, 0, 0, 0, 0, 0, 0 };
        uint8_t max_block[8] = { 0x7F, 0x10, 0x92, 0x49, 0x24, 0x92, 0x49, 0x24 };
        xbox360_decode_eac_r11s_block(min_block, pixels, 16);
        assert(pixels[0] == 0);
        xbox360_decode_eac_r11s_block(max_block, pixels, 16);
        assert(pixels[0] == 255);

        uint8_t zero_multiplier[8] = { 0, 0x00, 0x92, 0x49, 0x24, 0x92, 0x49, 0x24 };
        xbox360_decode_eac_r11s_block(zero_multiplier, pixels, 16);
        assert(pixels[0] == 128);

        uint8_t rg_block[16];
        memcpy(rg_block, max_block, 8);
        memcpy(rg_block + 8, min_block, 8);
        xbox360_decode_eac_rg11s_block(rg_block, pixels, 16);
        assert(pixels[0] == 255 && pixels[1] == 0 && pixels[2] == 0 && pixels[3] == 255);

        uint8_t cropped[2 * 3 * 4];
        assert(xbox360_decode_eac_r11s_image(positive, 2, 3, cropped));
        assert(cropped[0] == 129 && cropped[(2 * 3 - 1) * 4] == 129);
        assert(xbox360_decode_eac_rg11s_image(rg_block, 2, 3, cropped));
        assert(cropped[0] == 255 && cropped[1] == 0);
        assert(!xbox360_decode_eac_r11s_image(nullptr, 2, 3, cropped));
        assert(!xbox360_decode_eac_rg11s_image(rg_block, 0, 3, cropped));
    }

    /* Particle emission-shape contract: the pinned 3.5.3 enum values and the
     * sphere shell sampling. */
    {
        assert(XBOX360_PARTICLE_EMISSION_POINT == 0);
        assert(XBOX360_PARTICLE_EMISSION_SPHERE == 1);
        assert(XBOX360_PARTICLE_EMISSION_BOX == 2);
        assert(XBOX360_PARTICLE_EMISSION_POINTS == 3);
        assert(XBOX360_PARTICLE_EMISSION_DIRECTED_POINTS == 4);
        assert(XBOX360_PARTICLE_EMISSION_RING == 5);

        float position[3];
        for (int i = 0; i <= 10; ++i) {
            for (int j = 0; j <= 10; ++j) {
                xbox360_particle_sphere_shell_position(2.0f, (float)i / 10.0f,
                        (float)j / 10.0f, position);
                const float length = sqrtf(position[0] * position[0] +
                        position[1] * position[1] + position[2] * position[2]);
                assert(fabsf(length - 2.0f) < 1.0e-4f);
                assert(fabsf(position[2]) <= 2.0f + 1.0e-4f);
            }
        }
        xbox360_particle_sphere_shell_position(0.0f, 0.5f, 0.5f, position);
        assert(position[0] == 0.0f && position[1] == 0.0f && position[2] == 0.0f);
        xbox360_particle_sphere_shell_position(3.0f, NAN, -1.0f, position);
        assert(fabsf(position[0]) < 1.0e-6f && fabsf(position[1]) < 1.0e-6f);
        assert(fabsf(position[2] + 3.0f) < 1.0e-6f);
    }

    /* BC7 / BPTC RGBA: one reference block per mode, the reserved mode, row
     * stride handling and a cropped 5x3 image made of two blocks. Expected
     * pixels were produced by an independent BC7 decoder. */
    {
        static const uint8_t bc7_mode0[16] = {
            0xf3, 0x6e, 0x90, 0x8d, 0xc5, 0x7b, 0xe8, 0xf4,
            0xd6, 0x42, 0xe8, 0xd7, 0xa7, 0x3b, 0x5a, 0x5d
        };
        static const uint32_t bc7_mode0_pixels[16] = {
            0xff74b07bu, 0xff7b29adu, 0xff7b29adu, 0xff759a83u,
            0xff84d6b5u, 0xff54e08fu, 0xff48e286u, 0xff84d6b5u,
            0xff48e286u, 0xff54e08fu, 0xff61dd99u, 0xff78d8acu,
            0xffaa364cu, 0xff7f3d27u, 0xff9c3840u, 0xffb83357u
        };
        static const uint8_t bc7_mode1[16] = {
            0xfa, 0x85, 0x71, 0xae, 0x00, 0x31, 0x0a, 0x65,
            0x7c, 0xfa, 0xbd, 0xe7, 0x93, 0x7d, 0xed, 0x98
        };
        static const uint32_t bc7_mode1_pixels[16] = {
            0xff1809abu, 0xff1809abu, 0xffa455c4u, 0xff1809abu,
            0xff1910c0u, 0xff1a12c7u, 0xffa640d2u, 0xff180bb3u,
            0xffa92ddfu, 0xffad08f9u, 0xffa92ddfu, 0xff1910c0u,
            0xffab1becu, 0xff9f7aaau, 0xffab1becu, 0xff180bb3u
        };
        static const uint8_t bc7_mode2[16] = {
            0x04, 0x53, 0xd1, 0x0f, 0x1e, 0x84, 0xb9, 0xb4,
            0x1e, 0x5b, 0xfe, 0x4d, 0x99, 0x4f, 0x34, 0xfe
        };
        static const uint32_t bc7_mode2_pixels[16] = {
            0xff3f6dc0u, 0xff3f6dc0u, 0xff349bbbu, 0xff29c6b5u,
            0xff29c6b5u, 0xff4a42c6u, 0xff3f6dc0u, 0xff84b531u,
            0xffb8ccefu, 0xff99aff7u, 0xff6bcb2eu, 0xff84b531u,
            0xff7b94ffu, 0xff39f729u, 0xff39f729u, 0xff6bcb2eu
        };
        static const uint8_t bc7_mode3[16] = {
            0xb8, 0x6b, 0x3f, 0xc4, 0x71, 0xea, 0xa2, 0x7b,
            0xdc, 0x3f, 0xd2, 0xe9, 0xc9, 0x66, 0xc4, 0x83
        };
        static const uint32_t bc7_mode3_pixels[16] = {
            0xffb553efu, 0xff8e47b5u, 0xff663b79u, 0xff9d58a5u,
            0xffc61ea6u, 0xffb553efu, 0xff3f2f3fu, 0xffb553efu,
            0xffb23ba6u, 0xff8975a5u, 0xffb23ba6u, 0xff3f2f3fu,
            0xff8e47b5u, 0xff8975a5u, 0xff8975a5u, 0xff9d58a5u
        };
        static const uint8_t bc7_mode4[16] = {
            0x30, 0xb5, 0x0b, 0x72, 0x04, 0x52, 0xf2, 0x8a,
            0x2b, 0xd3, 0x34, 0x42, 0x04, 0xbd, 0x1d, 0xaf
        };
        static const uint32_t bc7_mode4_pixels[16] = {
            0xad411039u, 0xd9851b1du, 0xef202110u, 0xc331162cu,
            0xc364162cu, 0xc320162cu, 0xad311039u, 0xef202110u,
            0xc375162cu, 0xc396162cu, 0xc385162cu, 0xd9851b1du,
            0xc331162cu, 0xd9851b1du, 0xd9521b1du, 0xc375162cu
        };
        static const uint8_t bc7_mode5[16] = {
            0x60, 0xdd, 0x3d, 0x65, 0x38, 0x13, 0xac, 0x26,
            0xe8, 0x95, 0xca, 0xee, 0x46, 0xed, 0x29, 0xc3
        };
        static const uint32_t bc7_mode5_pixels[16] = {
            0xbb762866u, 0xcf764746u, 0xf7ab8704u, 0xf7768704u,
            0xe3766824u, 0xe3096824u, 0xbb3e2866u, 0xcf094746u,
            0xcf764746u, 0xcf3e4746u, 0xe33e6824u, 0xcfab4746u,
            0xf7098704u, 0xcfab4746u, 0xf7ab8704u, 0xcf094746u
        };
        static const uint8_t bc7_mode6[16] = {
            0x40, 0x09, 0x03, 0xcf, 0x0c, 0xf3, 0x09, 0x69,
            0x68, 0x53, 0x31, 0xbc, 0x71, 0x29, 0x38, 0x0d
        };
        static const uint32_t bc7_mode6_pixels[16] = {
            0x3e21d9d0u, 0x5a1fccd8u, 0x3122decdu, 0x4a20d3d4u,
            0x1523ebc5u, 0x3122decdu, 0xa91aaaedu, 0x9c1bafeau,
            0x1523ebc5u, 0x671ec7dbu, 0x801dbce2u, 0x2422e4cau,
            0x731ec1dfu, 0x3122decdu, 0xb61aa4f0u, 0x0824f0c2u
        };
        static const uint8_t bc7_mode7[16] = {
            0x80, 0x4c, 0x5c, 0x67, 0x25, 0x53, 0xd3, 0x04,
            0xc0, 0x2b, 0x06, 0xcc, 0xde, 0x8b, 0x49, 0x07
        };
        static const uint32_t bc7_mode7_pixels[16] = {
            0x5a7e456bu, 0x655d3404u, 0x606d3c37u, 0x345d4df7u,
            0x5a7e456bu, 0x11448b51u, 0x0038aa00u, 0x345d4df7u,
            0x0038aa00u, 0x11448b51u, 0x23516ca6u, 0x23516ca6u,
            0x345d4df7u, 0x0038aa00u, 0x0038aa00u, 0x0038aa00u
        };
        static const uint8_t bc7_reserved[16] = {
            0x00, 0xde, 0x8c, 0xe3, 0x64, 0x32, 0x0a, 0xca,
            0x22, 0xea, 0x62, 0xbe, 0x21, 0x96, 0x26, 0x93
        };
        static const uint8_t *const bc7_blocks[9] = {
            bc7_mode0, bc7_mode1, bc7_mode2, bc7_mode3, bc7_mode4,
            bc7_mode5, bc7_mode6, bc7_mode7, bc7_reserved
        };
        static const uint32_t *const bc7_expected[9] = {
            bc7_mode0_pixels, bc7_mode1_pixels, bc7_mode2_pixels, bc7_mode3_pixels,
            bc7_mode4_pixels, bc7_mode5_pixels, bc7_mode6_pixels, bc7_mode7_pixels,
            nullptr
        };
        uint8_t bc7_pixels[4 * 4 * 4];
        uint32_t argb = 0;
        for (int i = 0; i < 9; ++i) {
            xbox360_decode_bptc_bc7_block(bc7_blocks[i], bc7_pixels, 16);
            if (i == 8) {
                for (int p = 0; p < 16; ++p) assert(bc7_pixels[p * 4 + 3] == 0);
                continue;
            }
            for (int p = 0; p < 16; ++p) {
                argb = ((uint32_t)bc7_pixels[p * 4 + 3] << 24) |
                        ((uint32_t)bc7_pixels[p * 4] << 16) |
                        ((uint32_t)bc7_pixels[p * 4 + 1] << 8) |
                        (uint32_t)bc7_pixels[p * 4 + 2];
                assert(argb == bc7_expected[i][p]);
            }
        }

        /* A destination stride larger than the block keeps rows separated. */
        uint8_t wide[4 * 8 * 4];
        memset(wide, 0x5A, sizeof(wide));
        xbox360_decode_bptc_bc7_block(bc7_mode6, wide, 32);
        argb = ((uint32_t)wide[32 + 3] << 24) | ((uint32_t)wide[32] << 16) |
                ((uint32_t)wide[32 + 1] << 8) | (uint32_t)wide[32 + 2];
        assert(argb == bc7_mode6_pixels[4]);
        assert(wide[16] == 0x5A && wide[28] == 0x5A);

        /* Two blocks make a 5x3 image; the right and bottom edges are cropped. */
        uint8_t bc7_image_source[32];
        memcpy(bc7_image_source, bc7_mode6, 16);
        memcpy(bc7_image_source + 16, bc7_mode1, 16);
        uint8_t bc7_image[5 * 3 * 4];
        assert(xbox360_decode_bptc_bc7_image(bc7_image_source, 5, 3, bc7_image));
        for (int y = 0; y < 3; ++y) {
            for (int x = 0; x < 5; ++x) {
                const int block = x < 4 ? 0 : 1;
                const int texel = y * 4 + (x & 3);
                const uint32_t expected = block == 0 ? bc7_mode6_pixels[texel] : bc7_mode1_pixels[texel];
                const int offset = (y * 5 + x) * 4;
                argb = ((uint32_t)bc7_image[offset + 3] << 24) |
                        ((uint32_t)bc7_image[offset] << 16) |
                        ((uint32_t)bc7_image[offset + 1] << 8) |
                        (uint32_t)bc7_image[offset + 2];
                assert(argb == expected);
            }
        }
        assert(!xbox360_decode_bptc_bc7_image(nullptr, 5, 3, bc7_image));
        assert(!xbox360_decode_bptc_bc7_image(bc7_image_source, 0, 3, bc7_image));
        assert(!xbox360_decode_bptc_bc7_image(bc7_image_source, 5, -1, bc7_image));
    }


    /* Glyph atlas fixture: one atlas cell is sampled through a textured quad,
     * modulation tints it and the clip rectangle cuts the glyph. */
    {
        const int glyph_width = 16;
        const int glyph_height = 8;
        uint32_t glyph_pixels[16 * 8];
        for (int i = 0; i < glyph_width * glyph_height; ++i) glyph_pixels[i] = 0xFF101010u;
        uint8_t atlas[8 * 8 * 4];
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 8; ++x) {
                uint8_t *texel = atlas + (y * 8 + x) * 4;
                texel[0] = 255;
                texel[1] = 255;
                texel[2] = 255;
                texel[3] = x < 4 ? 255 : 0;
            }
        }
        Xbox360SoftwareCanvas glyph_canvas;
        glyph_canvas.configure(glyph_pixels, glyph_width, glyph_height);
        glyph_canvas.set_clip(0, 0, 4, glyph_height);
        const Xbox360Point quad_a(2.0f, 1.0f), quad_b(8.0f, 1.0f);
        const Xbox360Point quad_c(8.0f, 5.0f), quad_d(2.0f, 5.0f);
        glyph_canvas.fill_textured_triangle(quad_a, quad_b, quad_c,
                Xbox360Point(0.0f, 0.0f), Xbox360Point(0.5f, 0.0f), Xbox360Point(0.5f, 0.5f),
                atlas, 8, 8, 0xFF00FF00u);
        glyph_canvas.fill_textured_triangle(quad_a, quad_c, quad_d,
                Xbox360Point(0.0f, 0.0f), Xbox360Point(0.5f, 0.5f), Xbox360Point(0.0f, 0.5f),
                atlas, 8, 8, 0xFF00FF00u);
        assert(glyph_pixels[2 * glyph_width + 3] == 0xFF00FF00u);
        assert(glyph_pixels[2 * glyph_width + 5] == 0xFF101010u);
        assert(glyph_pixels[7 * glyph_width + 2] == 0xFF101010u);
        assert(glyph_pixels[1 * glyph_width + 10] == 0xFF101010u);
    }

    /* 2D Transform2D point application. */
    {
        const float identity[6] = {1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f};
        float x = 0.0f, y = 0.0f;
        xbox360_canvas_transform_point(identity, 2.0f, 3.0f, x, y);
        assert(fabsf(x - 2.0f) < 1.0e-6f);
        assert(fabsf(y - 3.0f) < 1.0e-6f);
        const float translate[6] = {1.0f, 0.0f, 0.0f, 1.0f, 10.0f, 20.0f};
        xbox360_canvas_transform_point(translate, 2.0f, 3.0f, x, y);
        assert(fabsf(x - 12.0f) < 1.0e-6f);
        assert(fabsf(y - 23.0f) < 1.0e-6f);
        const float scale_rotate[6] = {2.0f, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f};
        xbox360_canvas_transform_point(scale_rotate, 1.0f, 1.0f, x, y);
        assert(fabsf(x - 2.0f) < 1.0e-6f);
        assert(fabsf(y - 3.0f) < 1.0e-6f);
        xbox360_canvas_transform_point(nullptr, 7.0f, 8.0f, x, y);
        assert(fabsf(x - 7.0f) < 1.0e-6f);
        assert(fabsf(y - 8.0f) < 1.0e-6f);
    }

    /* Deterministic particle value noise: the integer lattice hashes into
     * [0, 1), the lattice value repeats for the same cell and seed, and the
     * trilinear blend lands on the corner values at integer coordinates. */
    {
        for (int z = -2; z <= 2; ++z) {
            for (int y = -2; y <= 2; ++y) {
                for (int x = -2; x <= 2; ++x) {
                    const float value = xbox360_particle_noise3(x, y, z, 0);
                    assert(value >= 0.0f && value < 1.0f);
                    assert(value == xbox360_particle_noise3(x, y, z, 0));
                }
            }
        }
        /* The seed changes the hash and a different cell changes it too. */
        assert(fabsf(xbox360_particle_noise3(1, 2, 3, 0) -
                xbox360_particle_noise3(1, 2, 3, 7)) > 1.0e-4f);
        assert(fabsf(xbox360_particle_noise3(0, 0, 0, 0) -
                xbox360_particle_noise3(1, 0, 0, 0)) > 1.0e-4f);

        /* Integer coordinates return the corner value, including negatives. */
        for (int z = -1; z <= 1; ++z) {
            for (int y = -1; y <= 1; ++y) {
                for (int x = -1; x <= 1; ++x) {
                    const float corner = xbox360_particle_noise3(x, y, z, 0);
                    assert(fabsf(xbox360_particle_value_noise((float)x, (float)y,
                            (float)z) - corner) < 1.0e-6f);
                }
            }
        }

        /* The midpoint of a cell is the mean of its eight corners. */
        float corner_sum = 0.0f;
        for (int dz = 0; dz <= 1; ++dz)
            for (int dy = 0; dy <= 1; ++dy)
                for (int dx = 0; dx <= 1; ++dx)
                    corner_sum += xbox360_particle_noise3(dx, dy, dz, 0);
        assert(fabsf(xbox360_particle_value_noise(0.5f, 0.5f, 0.5f) -
                corner_sum / 8.0f) < 1.0e-6f);

        /* The blend is bounded by its corners and is smooth near a lattice
         * point, so the force does not jump across a cell edge. */
        const float near_origin = xbox360_particle_value_noise(0.001f, 0.0f, 0.0f);
        const float origin = xbox360_particle_noise3(0, 0, 0, 0);
        assert(fabsf(near_origin - origin) <= 0.002f);
        const float x0 = xbox360_particle_value_noise(0.25f, 0.0f, 0.0f);
        const float x1 = xbox360_particle_value_noise(0.75f, 0.0f, 0.0f);
        const float cell_low = origin < xbox360_particle_noise3(1, 0, 0, 0) ?
                origin : xbox360_particle_noise3(1, 0, 0, 0);
        const float cell_high = origin < xbox360_particle_noise3(1, 0, 0, 0) ?
                xbox360_particle_noise3(1, 0, 0, 0) : origin;
        assert(x0 >= cell_low && x0 <= cell_high);
        assert(x1 >= cell_low && x1 <= cell_high);

        /* The turbulence force reuses the same field, so equal inputs give
         * equal force and a zero strength gives no force at all. */
        const float position[3] = { 1.5f, -2.25f, 0.75f };
        float force_a[3];
        float force_b[3];
        float force_zero[3];
        xbox360_particle_turbulence_force(position, 0.5f, 1.0f, 3.0f, force_a);
        xbox360_particle_turbulence_force(position, 0.5f, 1.0f, 3.0f, force_b);
        xbox360_particle_turbulence_force(position, 0.5f, 1.0f, 0.0f, force_zero);
        for (int axis = 0; axis < 3; ++axis) {
            assert(force_a[axis] == force_b[axis]);
            assert(force_a[axis] >= -3.0f && force_a[axis] <= 3.0f);
            assert(force_zero[axis] == 0.0f);
        }
    }

    /* Non-finite and out-of-int-range coordinates stay defined. */
    {
        const float value = xbox360_particle_value_noise(NAN, 1.0e30f, -INFINITY);
        assert(value >= 0.0f && value < 1.0f);
    }

    return 0;
}
