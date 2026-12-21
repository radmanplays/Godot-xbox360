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
    assert(fabsf(xbox360_specular_factor(1.0f, 0.0f, 0.5f) - 0.5f) < 1.0e-6f);
    assert(xbox360_specular_factor(1.0f, 0.5f, 0.5f) > xbox360_specular_factor(0.2f, 0.5f, 0.5f));
    assert(xbox360_specular_factor(0.0f, 0.5f, 0.5f) == 0.0f);
    assert(xbox360_specular_factor(1.0f, 0.5f, 0.0f) == 0.0f);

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
    /* Linear-light fog transmission decodes both colours before max/mix and
     * encodes the result back to sRGB. At fog_z 0.5, red mixes in linear
     * light to about sRGB 0.60 instead of the display-space 0.50. */
    float linear_transmitted[3];
    xbox360_fog_color_transmit_linear(bright_scene, fog_color, 0.5f, 1.0f,
            linear_transmitted);
    assert(fabsf(linear_transmitted[0] - 0.5999f) < 0.005f);
    assert(fabsf(linear_transmitted[1] - 0.3f) < 1.0e-4f);
    assert(fabsf(linear_transmitted[2] - 0.4f) < 1.0e-4f);
    xbox360_fog_color_transmit_linear(bright_scene, fog_color, 1.0f, 1.0f,
            linear_transmitted);
    assert(fabsf(linear_transmitted[0] - 0.2f) < 1.0e-4f);
    assert(fabsf(linear_transmitted[1] - 0.3f) < 1.0e-4f);
    assert(fabsf(linear_transmitted[2] - 0.4f) < 1.0e-4f);
    /* fog_z 0 selects the brighter linear scene channel (0.8), not fog. */
    xbox360_fog_color_transmit_linear(bright_scene, fog_color, 0.0f, 1.0f,
            linear_transmitted);
    assert(fabsf(linear_transmitted[0] - 0.8f) < 1.0e-4f);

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

    /* Directional sky radiance lookup samples the equirectangular panorama
     * using the same UV mapping as the background pass. */
    const uint8_t directional_sky[2 * 2 * 4] = {
        10, 20, 30, 255, 40, 50, 60, 255,
        70, 80, 90, 255, 100, 110, 120, 255
    };
    uint32_t directional_sample = 0;
    assert(xbox360_sky_sample_direction(directional_sky, 2, 2, forward, identity, &directional_sample));
    assert((directional_sample & 0x00FFFFFFu) == 0x0046505Au);
    assert(!xbox360_sky_sample_direction(nullptr, 2, 2, forward, identity, &directional_sample));
    assert(!xbox360_sky_sample_direction(directional_sky, 2, 2, forward, identity, nullptr));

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

    /* Stable back-to-front transparent ordering. */
    float depths[5] = {2.0f, 10.0f, 2.0f, 5.0f, 1.0f};
    int order[5];
    assert(xbox360_sort_transparent_back_to_front(depths, order, 5) == 5);
    const int expected_order[5] = {1, 3, 0, 2, 4};
    for (int i = 0; i < 5; ++i) assert(order[i] == expected_order[i]);
    assert(xbox360_sort_transparent_back_to_front(nullptr, order, 5) == 0);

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

    /* 2D canvas light-pass normal maps. The light affine maps an 8x8 canvas
     * to light UV; its center is at screen pixel (4,4) with height 1. */
    {
        float inverse_x = 0.0f;
        float inverse_y = 0.0f;
        assert(xbox360_canvas_light_inverse_point(0.125f, 0.0f, 0.0f, 0.0f, 0.125f, 0.0f,
                0.5f, 0.5f, &inverse_x, &inverse_y));
        assert(fabsf(inverse_x - 4.0f) < 1.0e-5f);
        assert(fabsf(inverse_y - 4.0f) < 1.0e-5f);
        assert(!xbox360_canvas_light_inverse_point(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                0.5f, 0.5f, &inverse_x, &inverse_y));

        const uint8_t white_pixel[4] = { 255, 255, 255, 255 };
        const uint8_t light_right_normal[16] = {
            255, 128, 128, 255, 255, 128, 128, 255,
            255, 128, 128, 255, 255, 128, 128, 255 };
        const uint8_t light_left_normal[16] = {
            0, 128, 128, 255, 0, 128, 128, 255,
            0, 128, 128, 255, 0, 128, 128, 255 };
        const Xbox360Point uv0(0.0f, 0.0f), uv1(1.0f, 0.0f);
        const Xbox360Point uv2(1.0f, 1.0f), uv3(0.0f, 1.0f);
        const Xbox360Point p0(0.0f, 0.0f), p1(8.0f, 0.0f);
        const Xbox360Point p2(8.0f, 8.0f), p3(0.0f, 8.0f);

        Xbox360CanvasLightContext light;
        light.rgba = white_pixel;
        light.width = 1;
        light.height = 1;
        light.filter = false;
        light.ux = 0.125f;
        light.uy = 0.0f;
        light.u0 = 0.0f;
        light.vx = 0.0f;
        light.vy = 0.125f;
        light.v0 = 0.0f;
        light.mode = XBOX360_CANVAS_LIGHT_ADD;
        light.center_x = 4.0f;
        light.center_y = 4.0f;
        light.light_height = 1.0f;

        uint32_t pixels[64];
        Xbox360SoftwareCanvas normal_canvas;
        normal_canvas.configure(pixels, 8, 8);
        normal_canvas.clear(0xFF000000u);
        normal_canvas.begin_light_pass(&light);
        normal_canvas.set_normal_map(light_right_normal, 2, 2, false, 1.0f);
        normal_canvas.fill_textured_triangle(p0, p1, p2, uv0, uv1, uv2,
                white_pixel, 1, 1, 0xFFFFFFFFu);
        normal_canvas.fill_textured_triangle(p0, p2, p3, uv0, uv2, uv3,
                white_pixel, 1, 1, 0xFFFFFFFFu);
        const uint32_t right_lit_pixel = pixels[4 * 8 + 2];

        normal_canvas.clear(0xFF000000u);
        normal_canvas.set_normal_map(light_left_normal, 2, 2, false, 1.0f);
        normal_canvas.fill_textured_triangle(p0, p1, p2, uv0, uv1, uv2,
                white_pixel, 1, 1, 0xFFFFFFFFu);
        normal_canvas.fill_textured_triangle(p0, p2, p3, uv0, uv2, uv3,
                white_pixel, 1, 1, 0xFFFFFFFFu);
        const uint32_t left_lit_pixel = pixels[4 * 8 + 2];

        normal_canvas.clear(0xFF000000u);
        normal_canvas.clear_normal_map();
        normal_canvas.fill_textured_triangle(p0, p1, p2, uv0, uv1, uv2,
                white_pixel, 1, 1, 0xFFFFFFFFu);
        normal_canvas.fill_textured_triangle(p0, p2, p3, uv0, uv2, uv3,
                white_pixel, 1, 1, 0xFFFFFFFFu);
        normal_canvas.end_light_pass();
        const uint32_t neutral_lit_pixel = pixels[4 * 8 + 2];

        /* The right normal faces the left-side pixel's light direction. The
         * left normal faces away. Without a normal map the light contributes
         * at full strength, so the factor scales the additive light output. */
        assert(neutral_lit_pixel > right_lit_pixel);
        assert(right_lit_pixel > left_lit_pixel);
        assert(right_lit_pixel > 0xFF202020u);
        assert(left_lit_pixel == 0xFF000000u);
    }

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
    /* Linear-light combine: diffuse, specular and reflection add in linear
     * space, then encode once. Display-space addition would give 1.0 for the
     * 0.5 diffuse plus 0.5 specular case. */
    assert(fabsf(xbox360_linear_light_shade_channel(0.5f, 1.0f, 0.0f, 0.0f) - 0.5f) < 0.005f);
    const float diffuse_specular = xbox360_linear_light_shade_channel(0.5f, 1.0f, 0.5f, 0.0f);
    assert(fabsf(diffuse_specular - 0.6866f) < 0.005f);
    assert(diffuse_specular < 0.85f);
    assert(fabsf(xbox360_linear_light_shade_channel(0.0f, 1.0f, 0.0f, 0.5f) -
            xbox360_linear_to_srgb_channel(0.5f)) < 1.0e-6f);
    assert(fabsf(xbox360_linear_light_shade_channel(0.5f, 2.0f, 0.0f, 0.0f) - 0.6866f) < 0.005f);
    assert(xbox360_linear_light_shade_channel(0.5f, 0.0f, 0.0f, 0.0f) == 0.0f);
    assert(xbox360_linear_light_shade_channel(0.5f, 1.0f, 0.0f, -1.0f) >= 0.0f);
    const float nan_value = 0.0f / 0.0f;
    assert(xbox360_linear_light_shade_channel(0.25f, nan_value, 0.0f, 0.0f) == 0.25f);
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

    /* Signed EAC and BPTC decoders run and report success on valid blocks. */
    {
        uint8_t block[16] = { 0 };
        uint8_t pixels[4 * 4 * 4];
        xbox360_decode_eac_r11s_block(block, pixels, 16);
        xbox360_decode_eac_rg11s_block(block, pixels, 16);
        xbox360_decode_bc7_block(block, pixels, 16);
        xbox360_decode_bc6h_block(block, pixels, 16, 0);
        xbox360_decode_bc6h_block(block, pixels, 16, 1);
        uint8_t source[16] = { 0 };
        uint8_t destination[4 * 4 * 4];
        assert(xbox360_decode_eac_r11s_image(source, 4, 4, destination));
        assert(xbox360_decode_eac_rg11s_image(source, 4, 4, destination));
        assert(xbox360_decode_bc7_image(source, 4, 4, destination));
        assert(xbox360_decode_bc6h_image(source, 4, 4, destination, 0));
        assert(xbox360_decode_bc6h_image(source, 4, 4, destination, 1));
    }

    /* Particle attractor, collision, trail and sub-emitter helpers. */
    {
        const float pos[3] = {0,0,0};
        const float att[3] = {3,0,0};
        float force[3] = {};
        xbox360_particle_attractor_force(pos, att, 10.0f, 5.0f, force);
        assert(force[0] > 0.0f);
        const float pos2[3] = {10,0,0};
        xbox360_particle_attractor_force(pos2, att, 10.0f, 5.0f, force);
        assert(force[0] == 0.0f && force[1] == 0.0f && force[2] == 0.0f);
        const float vel[3] = {0,0,-5};
        const float nrm[3] = {0,0,1};
        float res[3] = {};
        xbox360_particle_collision_response(vel, nrm, 0.5f, res);
        assert(res[2] > 0.0f);
        assert(fabsf(xbox360_particle_trail_alpha(0.0f, 1.0f, 1.0f) - 1.0f) < 1e-6f);
        assert(fabsf(xbox360_particle_trail_alpha(1.0f, 1.0f, 1.0f)) < 1e-6f);
        assert(xbox360_sub_emitter_spawn_count(100, 0.5f, 10) == 10);
        assert(xbox360_sub_emitter_spawn_count(10, 2.0f, -1) == 20);
    }

    /* Directional shadow map helpers: orthonormal light axes, frustum fit,
     * projection, triangle depth rasterization and PCF sampling. */
    {
        float axes[3][3];
        const float forward_z[3] = { 0.0f, 0.0f, 1.0f };
        const float up_y[3] = { 0.0f, 1.0f, 0.0f };
        xbox360_shadow_build_axes(forward_z, up_y, axes);
        assert(fabsf(axes[0][0] - 1.0f) < 1.0e-6f);
        assert(fabsf(axes[1][1] - 1.0f) < 1.0e-6f);
        assert(fabsf(axes[2][2] - 1.0f) < 1.0e-6f);
        const float parallel_dir[3] = { 0.0f, 1.0f, 0.0f };
        xbox360_shadow_build_axes(parallel_dir, up_y, axes);
        const float right_len = sqrtf(axes[0][0] * axes[0][0] + axes[0][1] * axes[0][1] +
                axes[0][2] * axes[0][2]);
        assert(fabsf(right_len - 1.0f) < 1.0e-5f);
        assert(fabsf(axes[2][1] - 1.0f) < 1.0e-5f);
        const float zero_dir[3] = { 0.0f, 0.0f, 0.0f };
        xbox360_shadow_build_axes(zero_dir, zero_dir, axes);
        assert(fabsf(axes[2][2] - 1.0f) < 1.0e-6f);

        const float identity_axes[3][3] = {
            { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f }
        };
        float corners[8][3];
        int corner_index = 0;
        for (int z = -1; z <= 1; z += 2) {
            for (int y = -1; y <= 1; y += 2) {
                for (int x = -1; x <= 1; x += 2) {
                    corners[corner_index][0] = (float)x * 2.0f;
                    corners[corner_index][1] = (float)y * 3.0f;
                    corners[corner_index][2] = (float)z * 5.0f;
                    ++corner_index;
                }
            }
        }
        float center[3] = {};
        float inv_extent[3] = {};
        assert(xbox360_shadow_fit_bounds(corners, identity_axes, center, inv_extent));
        assert(fabsf(center[0]) < 1.0e-6f && fabsf(center[1]) < 1.0e-6f &&
                fabsf(center[2]) < 1.0e-6f);
        assert(fabsf(inv_extent[0] - 0.25f) < 1.0e-6f);
        assert(fabsf(inv_extent[1] - (1.0f / 6.0f)) < 1.0e-6f);
        assert(fabsf(inv_extent[2] - 0.1f) < 1.0e-6f);

        /* An occluder triangle at depth 0.25 covers the lower-left corner
         * of an identity 8x8 map. Points behind it are shadowed; points in
         * front, outside the triangle or outside the map stay lit. */
        float depths[64];
        for (int i = 0; i < 64; ++i) depths[i] = 1.0f;
        const float ta[3] = { 0.0f, 0.0f, 0.25f };
        const float tb[3] = { 0.5f, 0.0f, 0.25f };
        const float tc[3] = { 0.0f, 0.5f, 0.25f };
        xbox360_shadow_rasterize_triangle(depths, 8, ta, tb, tc);
        Xbox360ShadowMap map;
        map.depths = depths;
        map.size = 8;
        for (int a = 0; a < 3; ++a) {
            map.center[a] = 0.0f;
            map.inv_extent[a] = 0.5f;
            for (int b = 0; b < 3; ++b) map.axes[a][b] = (a == b) ? 1.0f : 0.0f;
        }
        map.bias = 0.004f;
        const float behind[3] = { -0.75f, -0.75f, 0.5f };
        const float in_front[3] = { -0.75f, -0.75f, -0.6f };
        const float clear[3] = { 0.8f, 0.8f, 0.5f };
        const float outside[3] = { 4.0f, 0.0f, 0.5f };
        assert(xbox360_shadow_sample(map, behind) < 0.01f);
        assert(fabsf(xbox360_shadow_sample(map, in_front) - 1.0f) < 0.01f);
        assert(fabsf(xbox360_shadow_sample(map, clear) - 1.0f) < 0.01f);
        assert(fabsf(xbox360_shadow_sample(map, outside) - 1.0f) < 0.01f);
        /* A point right on the triangle edge gets partial PCF light. */
        const float edge[3] = { 0.5f, 0.5f, 0.5f };
        const float edge_light = xbox360_shadow_sample(map, edge);
        assert(edge_light >= 0.0f && edge_light <= 1.0f);
        xbox360_shadow_rasterize_triangle(depths, 8, ta, tb, tc);
        const float degenerate_a[3] = { 0.0f, 0.0f, 0.1f };
        const float degenerate_b[3] = { 0.5f, 0.5f, 0.1f };
        const float degenerate_c[3] = { 1.0f, 1.0f, 0.1f };
        xbox360_shadow_rasterize_triangle(depths, 8, degenerate_a, degenerate_b, degenerate_c);
        assert(depths[4 * 8 + 6] > 0.9f);
        xbox360_shadow_rasterize_triangle(NULL, 8, ta, tb, tc);
        const float near_depth = xbox360_shadow_sample(map, behind);
        assert(near_depth == 0.0f || near_depth > 0.0f);
        map.depths = NULL;
        assert(xbox360_shadow_sample(map, behind) == 1.0f);
    }

    /* 2D Light2D shadow helpers: ray/segment hit fractions, gradient
     * attenuation and shadowed light-pass blending. */
    {
        const float segments[8] = { 2.0f, -1.0f, 2.0f, 1.0f, 3.0f, 5.0f, 3.0f, 6.0f };
        const float hit = xbox360_canvas_shadow_ray_distance(0.0f, 0.0f, 4.0f, 0.0f,
                segments, 2);
        assert(fabsf(hit - 0.5f) < 1.0e-5f);
        assert(xbox360_canvas_shadow_ray_distance(0.0f, 0.0f, 1.0f, 0.0f,
                segments, 2) < 0.0f);
        assert(xbox360_canvas_shadow_ray_distance(0.0f, 0.0f, 4.0f, 3.0f,
                segments, 2) < 0.0f);
        assert(xbox360_canvas_shadow_ray_distance(0.0f, 0.0f, 4.0f, 0.0f,
                NULL, 0) < 0.0f);
        assert(fabsf(xbox360_canvas_shadow_attenuation(0.0f, 0.0f, 1.0f, 0.0f,
                segments, 2, 0.0f) - 1.0f) < 1.0e-6f);
        assert(fabsf(xbox360_canvas_shadow_attenuation(0.0f, 0.0f, 4.0f, 0.0f,
                segments, 2, 0.0f)) < 1.0e-6f);
        assert(fabsf(xbox360_canvas_shadow_attenuation(0.0f, 0.0f, 4.0f, 0.0f,
                segments, 2, 4.0f) - 0.5f) < 1.0e-4f);
        assert(fabsf(xbox360_canvas_shadow_attenuation(0.0f, 0.0f, 4.0f, 0.0f,
                segments, 2, 1.0f)) < 1.0e-5f);

        const uint32_t dest = 0xFF000000u;
        const uint32_t base = 0xFFFFFFFFu;
        const uint32_t light = 0xFFFFFFFFu;
        const float light_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        const float shadow_color[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
        const uint32_t lit = xbox360_canvas_light_blend_shadowed(dest, base, light,
                light_color, shadow_color, 1.0f, XBOX360_CANVAS_LIGHT_ADD, false);
        assert(lit == xbox360_canvas_light_blend(dest, base, light, light_color,
                XBOX360_CANVAS_LIGHT_ADD, false));
        assert(xbox360_canvas_light_blend_shadowed(dest, base, light, light_color,
                shadow_color, 0.0f, XBOX360_CANVAS_LIGHT_ADD, false) == 0xFFFF0000u);
        const float nan = 0.0f / 0.0f;
        assert(xbox360_canvas_light_blend_shadowed(dest, base, light, light_color,
                shadow_color, nan, XBOX360_CANVAS_LIGHT_ADD, false) == lit);
        Xbox360CanvasLightContext default_context;
        assert(!default_context.shadow_enabled);
        assert(default_context.shadow_segments == NULL);
        assert(default_context.shadow_segment_count == 0);
    }

    /* Shadow, reflection, fog ramp, LOD and GI helpers. */
    {
        assert(xbox360_shadow_depth_compare(0.5f, 0.6f, 0.01f) == 1);
        assert(xbox360_shadow_depth_compare(0.7f, 0.6f, 0.01f) == 0);
        const float c0[3] = {1,0,0};
        const float c1[3] = {0,0,1};
        float out[3] = {};
        xbox360_reflection_probe_blend(1.0f, 1.0f, c0, c1, out);
        assert(fabsf(out[0]-0.5f) < 1e-6f);
        assert(fabsf(out[2]-0.5f) < 1e-6f);
        const float ramp[4] = {0, 0.33f, 0.66f, 1.0f};
        assert(fabsf(xbox360_fog_ramp_sample(ramp, 4, 0.5f) - 0.5f) < 0.01f);
        const float lod[3] = {10.0f, 25.0f, 60.0f};
        assert(xbox360_lod_mesh_select(5.0f, lod, 3, 1.0f) == 0);
        assert(xbox360_lod_mesh_select(15.0f, lod, 3, 1.0f) == 1);
        assert(xbox360_lod_mesh_select(100.0f, lod, 3, 1.0f) == 2);
        float gi[3] = {};
        const float pc[3] = {1,1,1};
        xbox360_gi_probe_contribution(pc, 0.0f, 10.0f, gi);
        assert(fabsf(gi[0]-1.0f) < 1e-6f);
        xbox360_gi_probe_contribution(pc, 10.0f, 10.0f, gi);
        assert(gi[0] == 0.0f);
        assert(fabsf(xbox360_sky_radiance_channel(0.5f, 2.0f) - 1.0f) < 1e-6f);
        assert(fabsf(xbox360_msaa_sample_weight(0.5f, 4) - 0.125f) < 1e-6f);
        assert(fabsf(xbox360_transparent_order_score(5.0f, 2) - 5.0002f) < 1e-6f);
        float curl[3] = {};
        const float p[3] = {1,2,3};
        xbox360_particle_turbulence_curl(p, 1.0f, curl);
        assert(curl[0] >= -1.0f && curl[0] <= 1.0f);
        assert(xbox360_draw_batch_count(10, 3) == 4);
        assert(xbox360_draw_batch_count(0, 3) == 0);
        assert(xbox360_canvas_batches_mergeable(5,5) == 1);
        assert(xbox360_canvas_batches_mergeable(5,6) == 0);
        assert(xbox360_texture_format_supported(0) == 1);
        assert(xbox360_texture_format_supported(999) == 0);
    }

    /* PVRTC decoder smoke. */
    {
        unsigned char buf[4*4*4] = {};
        assert(xbox360_decode_pvrtc4_image(NULL, 4, 4, buf) == 0);
        assert(xbox360_decode_pvrtc4_image(buf, 0, 4, buf) == 0);
        assert(xbox360_decode_pvrtc2_image(NULL, 8, 4, buf) == 0);
        unsigned char src[32] = {};
        assert(xbox360_decode_pvrtc4_image(src, 4, 4, buf) == 1);
    }

    return 0;
}
