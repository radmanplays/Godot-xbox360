#ifndef GODOT_XBOX360_RENDERING_FEATURES_H
#define GODOT_XBOX360_RENDERING_FEATURES_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "texture_helpers.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#define BCDEC_STATIC
#define BCDEC_IMPLEMENTATION
#include "bcdec.h"
#pragma GCC diagnostic pop

/* Host-testable CPU rendering helpers for features that extend the basic
 * software rasterizer. Values mirror Godot 3.5.3 enums (VisualServer,
 * SpatialMaterial, Environment) where noted. */

enum Xbox360ToneMapper {
    XBOX360_TONE_LINEAR = 0,      /* VS::ENV_TONE_MAPPER_LINEAR */
    XBOX360_TONE_REINHARD = 1,    /* VS::ENV_TONE_MAPPER_REINHARD (spelled REINHARD) */
    XBOX360_TONE_FILMIC = 2,      /* VS::ENV_TONE_MAPPER_FILMIC */
    XBOX360_TONE_ACES = 3,        /* VS::ENV_TONE_MAPPER_ACES */
    XBOX360_TONE_ACES_FITTED = 4  /* VS::ENV_TONE_MAPPER_ACES_FITTED */
};

enum Xbox360EmissionOperator {
    XBOX360_EMISSION_ADD = 0,
    XBOX360_EMISSION_MULTIPLY = 1
};

enum Xbox360TextureFlag {
    XBOX360_TEXTURE_MIPMAPS = 1,
    XBOX360_TEXTURE_REPEAT = 2,
    XBOX360_TEXTURE_FILTER = 4,
    XBOX360_TEXTURE_ANISOTROPIC = 8,
    XBOX360_TEXTURE_CONVERT_TO_LINEAR = 16,
    XBOX360_TEXTURE_MIRRORED_REPEAT = 32
};

static inline float xbox360_clampf(float value, float low, float high) {
    if (value != value) return low;
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

static inline uint8_t xbox360_float_to_u8(float value) {
    value = xbox360_clampf(value, 0.0f, 1.0f);
    return (uint8_t)(value * 255.0f + 0.5f);
}

static inline float xbox360_srgb_to_linear_channel(float value) {
    value = xbox360_clampf(value, 0.0f, 1.0f);
    return value <= 0.04045f ? value / 12.92f : powf((value + 0.055f) / 1.055f, 2.4f);
}

static inline float xbox360_linear_to_srgb_channel(float value) {
    value = xbox360_clampf(value, 0.0f, 1.0f);
    return value <= 0.0031308f ? value * 12.92f : 1.055f * powf(value, 1.0f / 2.4f) - 0.055f;
}

static inline uint32_t xbox360_argb_to_linear(uint32_t color) {
    const uint32_t a = (color >> 24) & 255u;
    const uint32_t r = xbox360_float_to_u8(xbox360_srgb_to_linear_channel(((color >> 16) & 255u) / 255.0f));
    const uint32_t g = xbox360_float_to_u8(xbox360_srgb_to_linear_channel(((color >> 8) & 255u) / 255.0f));
    const uint32_t b = xbox360_float_to_u8(xbox360_srgb_to_linear_channel((color & 255u) / 255.0f));
    return (a << 24) | (r << 16) | (g << 8) | b;
}

static inline uint32_t xbox360_argb_from_linear(uint32_t color) {
    const uint32_t a = (color >> 24) & 255u;
    const uint32_t r = xbox360_float_to_u8(xbox360_linear_to_srgb_channel(((color >> 16) & 255u) / 255.0f));
    const uint32_t g = xbox360_float_to_u8(xbox360_linear_to_srgb_channel(((color >> 8) & 255u) / 255.0f));
    const uint32_t b = xbox360_float_to_u8(xbox360_linear_to_srgb_channel((color & 255u) / 255.0f));
    return (a << 24) | (r << 16) | (g << 8) | b;
}

/* Mipmap chain size and nearest/linear LOD selection. Level 0 is full size. */
static inline int xbox360_mipmap_level_size(int base_size, int level) {
    if (base_size <= 0) return 0;
    if (level <= 0) return base_size;
    int size = base_size;
    for (int i = 0; i < level && size > 1; ++i) size /= 2;
    return size;
}

static inline int xbox360_mipmap_chain_levels(int base_size) {
    if (base_size <= 0) return 0;
    int levels = 1;
    while (base_size > 1) { base_size /= 2; ++levels; }
    return levels;
}

static inline int xbox360_texture_lod_level(float lod, int levels, bool trilinear) {
    if (levels <= 0) return 0;
    if (lod != lod || lod < 0.0f) lod = 0.0f;
    const int level = trilinear ? (int)floorf(lod + 0.5f) : (int)floorf(lod);
    if (level < 0) return 0;
    if (level >= levels) return levels - 1;
    return level;
}

/* Anisotropic filtering footprint scales the LOD by the minor-axis rate;
 * the ratio is clamped to the requested sample count. */
static inline float xbox360_anisotropic_lod(float lod, float major_stretch, int samples) {
    if (samples <= 1 || major_stretch <= 1.0f || major_stretch != major_stretch) return lod;
    float scaled = lod - log2f(fminf(major_stretch, (float)samples));
    return scaled < 0.0f ? 0.0f : scaled;
}

/* Shared CPU texture sampler. A texture cache supplies a mip chain; the
 * sampler applies wrap mode, nearest/bilinear filtering, mip LOD selection,
 * trilinear blending and sRGB-aware filtering. sRGB texels are decoded to
 * linear before filtering and encoded back to sRGB for the byte framebuffer. */
struct Xbox360TextureMipLevel {
    const uint8_t *rgba;
    int width;
    int height;
    Xbox360TextureMipLevel() : rgba(0), width(0), height(0) {}
    Xbox360TextureMipLevel(const uint8_t *p_rgba, int p_width, int p_height) :
            rgba(p_rgba), width(p_width), height(p_height) {}
};

struct Xbox360TextureSampling {
    const Xbox360TextureMipLevel *mips;
    int mip_count;
    bool repeat;
    bool mirrored_repeat;
    bool filter;
    bool mipmaps;
    bool trilinear;
    bool srgb_to_linear;
    int anisotropy;
    float lod_bias;
    Xbox360TextureSampling() : mips(0), mip_count(0), repeat(false),
            mirrored_repeat(false), filter(false), mipmaps(false), trilinear(false),
            srgb_to_linear(false), anisotropy(1), lod_bias(0.0f) {}
};

static inline int xbox360_wrap_mip_texel(int index, int size, bool repeat, bool mirrored_repeat) {
    if (size <= 0) return 0;
    if (mirrored_repeat) {
        const int period = size * 2;
        int wrapped = index % period;
        if (wrapped < 0) wrapped += period;
        return wrapped < size ? wrapped : period - 1 - wrapped;
    }
    if (repeat) {
        int wrapped = index % size;
        if (wrapped < 0) wrapped += size;
        return wrapped;
    }
    if (index < 0) return 0;
    if (index >= size) return size - 1;
    return index;
}

static inline void xbox360_decode_texel_rgba8(const uint8_t *texel, bool srgb,
        float out[4]) {
    for (int channel = 0; channel < 3; ++channel) {
        const float value = (float)texel[channel] / 255.0f;
        out[channel] = srgb ? xbox360_srgb_to_linear_channel(value) : value;
    }
    out[3] = (float)texel[3] / 255.0f;
}

static inline void xbox360_sample_mip_level(const Xbox360TextureMipLevel &level,
        double u, double v, bool repeat, bool mirrored_repeat, bool filter,
        bool srgb, float out[4]) {
    if (!level.rgba || level.width <= 0 || level.height <= 0) {
        out[0] = out[1] = out[2] = out[3] = 1.0f;
        return;
    }
    if (!filter) {
        const int x = xbox360_wrap_mip_texel((int)floor(u * level.width),
                level.width, repeat, mirrored_repeat);
        const int y = xbox360_wrap_mip_texel((int)floor(v * level.height),
                level.height, repeat, mirrored_repeat);
        xbox360_decode_texel_rgba8(level.rgba + ((size_t)y * (size_t)level.width + (size_t)x) * 4,
                srgb, out);
        return;
    }
    const double tex_x = u * level.width - 0.5;
    const double tex_y = v * level.height - 0.5;
    const int raw_x0 = (int)floor(tex_x);
    const int raw_y0 = (int)floor(tex_y);
    const double fx = tex_x - raw_x0;
    const double fy = tex_y - raw_y0;
    const int x0 = xbox360_wrap_mip_texel(raw_x0, level.width, repeat, mirrored_repeat);
    const int x1 = xbox360_wrap_mip_texel(raw_x0 + 1, level.width, repeat, mirrored_repeat);
    const int y0 = xbox360_wrap_mip_texel(raw_y0, level.height, repeat, mirrored_repeat);
    const int y1 = xbox360_wrap_mip_texel(raw_y0 + 1, level.height, repeat, mirrored_repeat);
    float c00[4], c10[4], c01[4], c11[4];
    xbox360_decode_texel_rgba8(level.rgba + ((size_t)y0 * (size_t)level.width + (size_t)x0) * 4, srgb, c00);
    xbox360_decode_texel_rgba8(level.rgba + ((size_t)y0 * (size_t)level.width + (size_t)x1) * 4, srgb, c10);
    xbox360_decode_texel_rgba8(level.rgba + ((size_t)y1 * (size_t)level.width + (size_t)x0) * 4, srgb, c01);
    xbox360_decode_texel_rgba8(level.rgba + ((size_t)y1 * (size_t)level.width + (size_t)x1) * 4, srgb, c11);
    for (int channel = 0; channel < 4; ++channel) {
        const double top = c00[channel] * (1.0 - fx) + c10[channel] * fx;
        const double bottom = c01[channel] * (1.0 - fx) + c11[channel] * fx;
        out[channel] = (float)(top * (1.0 - fy) + bottom * fy);
    }
}

static inline uint32_t xbox360_sample_texture_rgba8(const Xbox360TextureSampling &sampling,
        double u, double v, float lod) {
    if (!sampling.mips || sampling.mip_count <= 0 || !sampling.mips[0].rgba ||
            sampling.mips[0].width <= 0 || sampling.mips[0].height <= 0 ||
            u != u || v != v || u > 1.7976931348623157e+308 || u < -1.7976931348623157e+308 ||
            v > 1.7976931348623157e+308 || v < -1.7976931348623157e+308) return 0xFFFFFFFFu;
    u = xbox360_texture_wrap_coordinate_double(u, sampling.repeat, sampling.mirrored_repeat);
    v = xbox360_texture_wrap_coordinate_double(v, sampling.repeat, sampling.mirrored_repeat);
    float level_f = sampling.mipmaps ? lod : 0.0f;
    if (level_f != level_f || level_f < 0.0f) level_f = 0.0f;
    const int max_level = sampling.mip_count - 1;
    if (level_f > (float)max_level) level_f = (float)max_level;
    int level0 = 0;
    int level1 = 0;
    float blend = 0.0f;
    if (sampling.mipmaps && sampling.filter && sampling.trilinear && level_f < (float)max_level) {
        level0 = (int)floorf(level_f);
        level1 = level0 + 1;
        blend = level_f - (float)level0;
    } else {
        level0 = xbox360_texture_lod_level(level_f, sampling.mip_count,
                sampling.filter && sampling.trilinear);
        level1 = level0;
    }
    float c0[4], c1[4];
    xbox360_sample_mip_level(sampling.mips[level0], u, v, sampling.repeat,
            sampling.mirrored_repeat, sampling.filter, sampling.srgb_to_linear, c0);
    if (level1 != level0) {
        xbox360_sample_mip_level(sampling.mips[level1], u, v, sampling.repeat,
                sampling.mirrored_repeat, sampling.filter, sampling.srgb_to_linear, c1);
        for (int channel = 0; channel < 4; ++channel)
            c0[channel] = c0[channel] + (c1[channel] - c0[channel]) * blend;
    }
    if (sampling.srgb_to_linear) {
        for (int channel = 0; channel < 3; ++channel)
            c0[channel] = xbox360_linear_to_srgb_channel(c0[channel]);
    }
    return ((uint32_t)xbox360_float_to_u8(c0[3]) << 24) |
            ((uint32_t)xbox360_float_to_u8(c0[0]) << 16) |
            ((uint32_t)xbox360_float_to_u8(c0[1]) << 8) |
            (uint32_t)xbox360_float_to_u8(c0[2]);
}

/* Box-filter one RGBA8 mip level into a smaller destination. sRGB input is
 * averaged in linear light and re-encoded so later filtering stays correct. */
static inline void xbox360_downsample_mip_rgba8(const uint8_t *src, int src_width,
        int src_height, uint8_t *dst, int dst_width, int dst_height, bool srgb) {
    if (!src || !dst || src_width <= 0 || src_height <= 0 ||
            dst_width <= 0 || dst_height <= 0) return;
    for (int y = 0; y < dst_height; ++y) {
        int sy0 = (int)((int64_t)y * src_height / dst_height);
        int sy1 = (int)((int64_t)(y + 1) * src_height / dst_height);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > src_height) sy1 = src_height;
        for (int x = 0; x < dst_width; ++x) {
            int sx0 = (int)((int64_t)x * src_width / dst_width);
            int sx1 = (int)((int64_t)(x + 1) * src_width / dst_width);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sx1 > src_width) sx1 = src_width;
            double sum[4] = { 0.0, 0.0, 0.0, 0.0 };
            int count = 0;
            for (int sy = sy0; sy < sy1; ++sy) {
                for (int sx = sx0; sx < sx1; ++sx) {
                    const uint8_t *texel = src + ((size_t)sy * (size_t)src_width + (size_t)sx) * 4;
                    for (int channel = 0; channel < 3; ++channel) {
                        const double value = (double)texel[channel] / 255.0;
                        sum[channel] += srgb ? (double)xbox360_srgb_to_linear_channel((float)value) : value;
                    }
                    sum[3] += (double)texel[3] / 255.0;
                    ++count;
                }
            }
            uint8_t *out = dst + ((size_t)y * (size_t)dst_width + (size_t)x) * 4;
            for (int channel = 0; channel < 3; ++channel) {
                double value = count > 0 ? sum[channel] / (double)count : 0.0;
                if (srgb) value = (double)xbox360_linear_to_srgb_channel((float)value);
                out[channel] = xbox360_float_to_u8((float)value);
            }
            out[3] = xbox360_float_to_u8((float)(count > 0 ? sum[3] / (double)count : 0.0));
        }
    }
}

/* Estimate a triangle's texture LOD from its screen-space UV derivatives.
 * Anisotropic filtering lowers the selected LOD by the major/minor footprint
 * ratio, clamped to the requested sample count. */
static inline float xbox360_texture_triangle_lod(const float uv[3][2],
        const float screen[3][2], int texture_width, int texture_height,
        int anisotropy, float lod_bias) {
    if (!uv || !screen || texture_width <= 0 || texture_height <= 0) return 0.0f;
    const double x0 = screen[0][0], y0 = screen[0][1];
    const double x1 = screen[1][0], y1 = screen[1][1];
    const double x2 = screen[2][0], y2 = screen[2][1];
    const double area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
    if (fabs(area) < 1.0e-9) return 0.0f;
    const double du1 = (double)uv[1][0] - uv[0][0];
    const double du2 = (double)uv[2][0] - uv[0][0];
    const double dv1 = (double)uv[1][1] - uv[0][1];
    const double dv2 = (double)uv[2][1] - uv[0][1];
    const double da_dx = (y2 - y0) / area;
    const double db_dx = -(y1 - y0) / area;
    const double da_dy = -(x2 - x0) / area;
    const double db_dy = (x1 - x0) / area;
    const double du_dx = du1 * da_dx + du2 * db_dx;
    const double dv_dx = dv1 * da_dx + dv2 * db_dx;
    const double du_dy = du1 * da_dy + du2 * db_dy;
    const double dv_dy = dv1 * da_dy + dv2 * db_dy;
    const double ax = du_dx * texture_width, ay = dv_dx * texture_height;
    const double bx = du_dy * texture_width, by = dv_dy * texture_height;
    const double major_x = sqrt(ax * ax + ay * ay);
    const double major_y = sqrt(bx * bx + by * by);
    const double major = major_x > major_y ? major_x : major_y;
    if (!(major > 1.0)) return lod_bias > 0.0f ? lod_bias : 0.0f;
    const double cross = fabs(ax * by - ay * bx);
    const double minor = major > 1.0e-12 ? cross / major : 0.0;
    double lod = log2(major);
    if (anisotropy > 1 && minor > 1.0e-12)
        lod = xbox360_anisotropic_lod((float)lod, (float)(major / minor), anisotropy);
    lod += lod_bias;
    return lod > 0.0 ? (float)lod : 0.0f;
}

/* SpatialMaterial emission helper (ARGB8 channels). */
static inline uint32_t xbox360_apply_emission(uint32_t albedo, uint32_t emission,
        float energy, int operation, bool enabled) {
    if (!enabled || energy <= 0.0f || energy != energy) return albedo;
    const float multiplier = operation == XBOX360_EMISSION_MULTIPLY ? 1.0f : energy;
    uint32_t result = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const float base = (float)((albedo >> shift) & 255u) / 255.0f;
        const float add = (float)((emission >> shift) & 255u) / 255.0f;
        float value;
        if (operation == XBOX360_EMISSION_MULTIPLY) {
            value = base * (1.0f + add * energy);
        } else {
            value = base + add * multiplier;
        }
        result |= (uint32_t)xbox360_float_to_u8(value) << shift;
    }
    return (albedo & 0xFF000000u) | result;
}

/* Alpha scissor: fragments below threshold are discarded (Godot default 0.5). */
static inline bool xbox360_alpha_scissor_pass(uint32_t color, float threshold, bool enabled) {
    if (!enabled) return true;
    if (threshold < 0.0f || threshold != threshold) return false;
    const float alpha = (float)(color >> 24) / 255.0f;
    return alpha >= threshold;
}

/* Blinn-Phong specular approximation driven by Godot's roughness/specular. */
static inline float xbox360_specular_factor(float ndoth, float roughness, float specular) {
    if (ndoth <= 0.0f || specular <= 0.0f || specular != specular) return 0.0f;
    ndoth = xbox360_clampf(ndoth, 0.0f, 1.0f);
    roughness = xbox360_clampf(roughness, 0.0f, 1.0f);
    const float shininess = powf(2.0f, 10.0f * (1.0f - roughness) + 1.0f);
    return xbox360_clampf(powf(ndoth, shininess) * specular, 0.0f, 1.0f);
}

/* Environment background gradient helpers. Model vertical position in
 * [-1, 1]: 1 = sky top, 0 = horizon, -1 = ground bottom. */
static inline void xbox360_sky_gradient(float vertical, const float top[3],
        const float horizon[3], const float ground_horizon[3],
        const float ground_bottom[3], float out[3]) {
    vertical = xbox360_clampf(vertical, -1.0f, 1.0f);
    for (int i = 0; i < 3; ++i) {
        if (vertical >= 0.0f) {
            out[i] = horizon[i] + (top[i] - horizon[i]) * vertical;
        } else if (vertical >= 0.0f - 1.0e-9f) {
            out[i] = horizon[i];
        } else {
            /* Ground horizon blends to bottom over the lower half; keep the
             * ground horizon slightly distinct from the sky horizon. */
            out[i] = ground_horizon[i] + (ground_bottom[i] - ground_horizon[i]) * (-vertical);
        }
    }
}

/* Unproject an NDC far-plane point through an inverse camera projection.
 * The matrix follows Godot CameraMatrix layout: inverse[input][output].
 * The goal is a normalized view-space ray direction (camera looks along -Z). */
static inline void xbox360_sky_ray_from_inverse_projection(const float inverse[4][4],
        float ndc_x, float ndc_y, float out[3]) {
    const float cx = ndc_x;
    const float cy = ndc_y;
    const float cz = 1.0f;
    const float cw = 1.0f;
    float x = inverse[0][0] * cx + inverse[1][0] * cy + inverse[2][0] * cz + inverse[3][0] * cw;
    float y = inverse[0][1] * cx + inverse[1][1] * cy + inverse[2][1] * cz + inverse[3][1] * cw;
    float z = inverse[0][2] * cx + inverse[1][2] * cy + inverse[2][2] * cz + inverse[3][2] * cw;
    const float w = inverse[0][3] * cx + inverse[1][3] * cy + inverse[2][3] * cz + inverse[3][3] * cw;
    if (w != 0.0f && w == w) {
        x /= w;
        y /= w;
        z /= w;
    }
    double length = sqrt((double)x * x + (double)y * y + (double)z * z);
    if (!(length > 1.0e-12) || length != length) {
        out[0] = 0.0f;
        out[1] = 0.0f;
        out[2] = -1.0f;
        return;
    }
    out[0] = (float)(x / length);
    out[1] = (float)(y / length);
    out[2] = (float)(z / length);
}

/* Godot 3.5.3 GLES3 panorama mapping. orientation_inverse transforms the
 * world direction into sky space; the final Z flip and atan2/acos mapping
 * match copy.glsl's texturePanorama path. */
static inline void xbox360_sky_panorama_uv(const float world_dir[3],
        const float orientation_inverse[3][3], float &u, float &v) {
    float x = orientation_inverse[0][0] * world_dir[0] +
            orientation_inverse[0][1] * world_dir[1] +
            orientation_inverse[0][2] * world_dir[2];
    float y = orientation_inverse[1][0] * world_dir[0] +
            orientation_inverse[1][1] * world_dir[1] +
            orientation_inverse[1][2] * world_dir[2];
    float z = orientation_inverse[2][0] * world_dir[0] +
            orientation_inverse[2][1] * world_dir[1] +
            orientation_inverse[2][2] * world_dir[2];
    const double length = sqrt((double)x * x + (double)y * y + (double)z * z);
    if (length > 1.0e-12 && length == length) {
        x = (float)(x / length);
        y = (float)(y / length);
        z = (float)(z / length);
    } else {
        x = 0.0f;
        y = 0.0f;
        z = -1.0f;
    }
    /* GLES3 shader flips Z after sky_transform before sampling the panorama. */
    z = -z;
    double phi = atan2((double)x, (double)z);
    if (phi < 0.0) phi += 6.28318530717958647692;
    u = (float)(phi / 6.28318530717958647692);
    v = (float)(acos((double)xbox360_clampf(y, -1.0f, 1.0f)) / 3.14159265358979323846);
}

/* Sample an equirectangular RGBA8 sky panorama in a world direction. The
 * orientation matrix is the inverse of the sky transform. Returns false for
 * missing data. This is a lightweight directional radiance lookup for CPU 3D
 * ambient lighting; it is not a full irradiance convolution. */
static inline bool xbox360_sky_sample_direction(const uint8_t *rgba, int width, int height,
        const float world_dir[3], const float orientation_inverse[3][3],
        uint32_t *out_argb) {
    if (!rgba || width <= 0 || height <= 0 || !world_dir || !orientation_inverse || !out_argb) return false;
    float u = 0.0f, v = 0.0f;
    xbox360_sky_panorama_uv(world_dir, orientation_inverse, u, v);
    int x = (int)(u * (float)width);
    int y = (int)(v * (float)height);
    if (x < 0) x = 0; else if (x >= width) x = width - 1;
    if (y < 0) y = 0; else if (y >= height) y = height - 1;
    const uint8_t *pixel = rgba + ((size_t)y * (size_t)width + (size_t)x) * 4u;
    *out_argb = ((uint32_t)pixel[3] << 24) | ((uint32_t)pixel[0] << 16) |
            ((uint32_t)pixel[1] << 8) | (uint32_t)pixel[2];
    return true;
}

/* Encode linear sky RGB to an opaque sRGB framebuffer pixel. */
static inline uint32_t xbox360_sky_argb_from_linear(float r, float g, float b) {
    const uint32_t red = xbox360_float_to_u8(xbox360_linear_to_srgb_channel(r));
    const uint32_t green = xbox360_float_to_u8(xbox360_linear_to_srgb_channel(g));
    const uint32_t blue = xbox360_float_to_u8(xbox360_linear_to_srgb_channel(b));
    return 0xFF000000u | (red << 16) | (green << 8) | blue;
}

/* ProceduralSky stores RGBE9995, which is linear HDR. Convert it once to
 * sRGB bytes for the shared RGBA8 cache; values above 1 clamp to white. */
static inline uint32_t xbox360_sky_rgbe9995_to_argb(uint32_t rgbe9995) {
    const float r_bits = (float)(rgbe9995 & 0x1ffu);
    const float g_bits = (float)((rgbe9995 >> 9) & 0x1ffu);
    const float b_bits = (float)((rgbe9995 >> 18) & 0x1ffu);
    const int exponent = (int)((rgbe9995 >> 27) & 0x1fu);
    const float scale = powf(2.0f, (float)exponent - 24.0f);
    return xbox360_sky_argb_from_linear(r_bits * scale, g_bits * scale, b_bits * scale);
}

/* Apply environment background energy in linear light to a sampled sRGB sky
 * colour. Sky alpha is kept opaque for the background pass. */
static inline uint32_t xbox360_sky_apply_energy(uint32_t sampled_argb, float energy) {
    if (energy != energy || energy < 0.0f) energy = 0.0f;
    const float r = xbox360_srgb_to_linear_channel(((sampled_argb >> 16) & 255u) / 255.0f);
    const float g = xbox360_srgb_to_linear_channel(((sampled_argb >> 8) & 255u) / 255.0f);
    const float b = xbox360_srgb_to_linear_channel((sampled_argb & 255u) / 255.0f);
    return xbox360_sky_argb_from_linear(r * energy, g * energy, b * energy);
}

/* Average an equirectangular RGBA8 panorama in linear light. Rows are
 * weighted by sin(theta) so polar oversampling does not dominate the sky
 * ambient colour. Returns false for missing or invalid data. */
static inline bool xbox360_sky_average_rgba8(const uint8_t *rgba, int width, int height,
        float out_linear[3]) {
    if (!rgba || !out_linear || width <= 0 || height <= 0 ||
            (uint64_t)width * (uint64_t)height > 0x7FFFFFFFULL) return false;
    const double pi = 3.14159265358979323846;
    double sum_r = 0.0;
    double sum_g = 0.0;
    double sum_b = 0.0;
    double total_weight = 0.0;
    for (int y = 0; y < height; ++y) {
        const double theta = ((double)y + 0.5) * pi / (double)height;
        const double weight = sin(theta);
        if (!(weight > 0.0)) continue;
        for (int x = 0; x < width; ++x) {
            const size_t offset = (((size_t)y * (size_t)width) + (size_t)x) * 4u;
            sum_r += (double)xbox360_srgb_to_linear_channel(rgba[offset + 0] / 255.0f) * weight;
            sum_g += (double)xbox360_srgb_to_linear_channel(rgba[offset + 1] / 255.0f) * weight;
            sum_b += (double)xbox360_srgb_to_linear_channel(rgba[offset + 2] / 255.0f) * weight;
        }
        total_weight += weight * (double)width;
    }
    if (!(total_weight > 0.0)) return false;
    out_linear[0] = (float)(sum_r / total_weight);
    out_linear[1] = (float)(sum_g / total_weight);
    out_linear[2] = (float)(sum_b / total_weight);
    return true;
}

/* Approximate Godot's ambient sky mix in display colour space: the ambient
 * colour and sRGB-encoded linear sky average are mixed by contribution. The
 * sky contribution is multiplied by background energy in linear light first. */
static inline void xbox360_sky_mix_ambient_srgb(const float ambient_srgb[3],
        const float sky_linear[3], float background_energy, float contribution,
        float out_srgb[3]) {
    contribution = xbox360_clampf(contribution, 0.0f, 1.0f);
    if (background_energy != background_energy || background_energy < 0.0f)
        background_energy = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float sky_srgb = xbox360_linear_to_srgb_channel(
                sky_linear[i] * background_energy);
        out_srgb[i] = ambient_srgb[i] + (sky_srgb - ambient_srgb[i]) * contribution;
    }
}

/* Apply one Godot Transform2D stored as {xx, xy, yx, yy, ox, oy}. */
static inline void xbox360_canvas_transform_point(const float transform[6],
        float x, float y, float &r_x, float &r_y) {
    r_x = transform[0] * x + transform[2] * y + transform[4];
    r_y = transform[1] * x + transform[3] * y + transform[5];
}

/* Skin one 2D CanvasItem vertex with four weighted bone transforms using the
 * pinned GLES3 formula S * sum(weight * bone) * S^-1, where S is the skeleton
 * base transform. Bone transforms are stored like Transform2D. */
static inline void xbox360_skin_canvas_point(const float point[2],
        const int bone_indices[4], const float weights[4], int bone_count,
        const float (*bone_transforms)[6], const float base_transform[6],
        float out[2]) {
    if (!point || !out) return;
    if (!bone_indices || !weights || !bone_transforms || bone_count <= 0 || !base_transform) {
        out[0] = point[0];
        out[1] = point[1];
        return;
    }
    float source_x = point[0];
    float source_y = point[1];
    const float det = base_transform[0] * base_transform[3] -
            base_transform[1] * base_transform[2];
    if (fabsf(det) > 1.0e-8f) {
        float inverse[6];
        inverse[0] = base_transform[3] / det;
        inverse[1] = -base_transform[1] / det;
        inverse[2] = -base_transform[2] / det;
        inverse[3] = base_transform[0] / det;
        inverse[4] = -(inverse[0] * base_transform[4] + inverse[2] * base_transform[5]);
        inverse[5] = -(inverse[1] * base_transform[4] + inverse[3] * base_transform[5]);
        xbox360_canvas_transform_point(inverse, point[0], point[1], source_x, source_y);
    }
    float sum_x = 0.0f;
    float sum_y = 0.0f;
    float total_weight = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const float weight = weights[i];
        const int bone = bone_indices[i];
        if (!(weight > 0.0f) || weight != weight || bone < 0 || bone >= bone_count) continue;
        float bone_x = 0.0f;
        float bone_y = 0.0f;
        xbox360_canvas_transform_point(bone_transforms[bone], source_x, source_y,
                bone_x, bone_y);
        sum_x += bone_x * weight;
        sum_y += bone_y * weight;
        total_weight += weight;
    }
    if (!(total_weight > 0.0f)) {
        out[0] = point[0];
        out[1] = point[1];
        return;
    }
    xbox360_canvas_transform_point(base_transform, sum_x, sum_y, out[0], out[1]);
}

/* Environment depth fog factor matching Godot's linear depth fog range. */
static inline float xbox360_fog_factor_depth(float depth, float begin, float end, float curve) {
    if (depth <= begin || end <= begin || depth != depth) return 0.0f;
    float factor = (depth - begin) / (end - begin);
    factor = xbox360_clampf(factor, 0.0f, 1.0f);
    curve = xbox360_clampf(curve, 0.0f, 1.0f);
    if (curve > 0.0f) factor = powf(factor, 1.0f + curve * 3.0f);
    return factor;
}

/* Height fog term from the pinned scene shader:
 * pow(smoothstep(height_min, height_max, y), height_curve). */
static inline float xbox360_fog_factor_height(float y, float min_height, float max_height,
        float curve) {
    if (y != y || !(max_height > min_height)) return 0.0f;
    if (y <= min_height) return 0.0f;
    if (y >= max_height) return 1.0f;
    float t = (y - min_height) / (max_height - min_height);
    t = xbox360_clampf(t, 0.0f, 1.0f);
    float factor = t * t * (3.0f - 2.0f * t);
    if (curve > 0.0f) factor = powf(factor, curve);
    return xbox360_clampf(factor, 0.0f, 1.0f);
}

/* Smoothstep depth term used by GLES3 fog transmission. */
static inline float xbox360_fog_depth_z(float depth, float begin, float end) {
    if (depth <= begin || end <= begin || depth != depth) return 0.0f;
    if (depth >= end) return 1.0f;
    const float t = (depth - begin) / (end - begin);
    return t * t * (3.0f - 2.0f * t);
}

/* Transparent fog transmission changes the fog colour toward the scene colour
 * when transmission is low: mix(max(total_light, fog_color), fog_color,
 * pow(fog_z, curve)). This is the legacy display-space form; the renderer
 * uses xbox360_fog_color_transmit_linear below. */
static inline void xbox360_fog_color_transmit(const float color[3],
        const float fog_color[3], float fog_z, float transmit_curve, float out[3]) {
    fog_z = xbox360_clampf(fog_z, 0.0f, 1.0f);
    float transmit = 1.0f;
    if (fog_z > 0.0f) transmit = powf(fog_z, transmit_curve > 0.0f ? transmit_curve : 1.0f);
    else transmit = transmit_curve > 0.0f ? 0.0f : 1.0f;
    transmit = xbox360_clampf(transmit, 0.0f, 1.0f);
    for (int i = 0; i < 3; ++i) {
        const float base = color[i] > fog_color[i] ? color[i] : fog_color[i];
        out[i] = base + (fog_color[i] - base) * transmit;
    }
}

/* Linear-light transparent fog transmission. Scene and fog colours are sRGB
 * inputs; max/mix runs on decoded linear channels and the result is encoded
 * back to sRGB. */
static inline void xbox360_fog_color_transmit_linear(const float color[3],
        const float fog_color[3], float fog_z, float transmit_curve, float out[3]) {
    fog_z = xbox360_clampf(fog_z, 0.0f, 1.0f);
    float transmit = 1.0f;
    if (fog_z > 0.0f) transmit = powf(fog_z, transmit_curve > 0.0f ? transmit_curve : 1.0f);
    else transmit = transmit_curve > 0.0f ? 0.0f : 1.0f;
    transmit = xbox360_clampf(transmit, 0.0f, 1.0f);
    for (int i = 0; i < 3; ++i) {
        const float scene_linear = xbox360_srgb_to_linear_channel(color[i]);
        const float fog_linear = xbox360_srgb_to_linear_channel(fog_color[i]);
        const float base = scene_linear > fog_linear ? scene_linear : fog_linear;
        out[i] = xbox360_linear_to_srgb_channel(base + (fog_linear - base) * transmit);
    }
}

/* Auto exposure helpers matching Godot 3.5.3 exposure/tonemap shaders. The
 * scene value is the average maximum linear RGB channel; the temporal value
 * adapts by speed * delta_seconds and is clamped to min/max luminance. */
static inline float xbox360_auto_exposure_scene_average(const uint32_t *pixels,
        size_t count) {
    if (!pixels || count == 0) return 0.0f;
    double sum = 0.0;
    size_t used = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint32_t pixel = pixels[i];
        if ((pixel >> 24) == 0u) continue;
        const float r = xbox360_srgb_to_linear_channel(((pixel >> 16) & 255u) / 255.0f);
        const float g = xbox360_srgb_to_linear_channel(((pixel >> 8) & 255u) / 255.0f);
        const float b = xbox360_srgb_to_linear_channel((pixel & 255u) / 255.0f);
        float maximum = r > g ? r : g;
        if (b > maximum) maximum = b;
        sum += (double)maximum;
        ++used;
    }
    return used > 0 ? (float)(sum / (double)used) : 0.0f;
}

static inline float xbox360_auto_exposure_adapt(float target, float previous,
        bool has_previous, float min_luminance, float max_luminance, float speed,
        float delta_seconds) {
    if (!(min_luminance >= 0.0f)) min_luminance = 0.0f;
    if (!(max_luminance >= min_luminance)) max_luminance = min_luminance;
    target = xbox360_clampf(target, min_luminance, max_luminance);
    if (!has_previous) return target;
    float adjust = speed * delta_seconds;
    if (!(adjust >= 0.0f)) adjust = 0.0f;
    if (adjust > 1.0f) adjust = 1.0f;
    return xbox360_clampf(previous + (target - previous) * adjust,
            min_luminance, max_luminance);
}

static inline float xbox360_auto_exposure_multiplier(float base_exposure,
        float auto_exposure_value, float grey) {
    const float denominator = auto_exposure_value > 1.0e-5f ? auto_exposure_value : 1.0e-5f;
    return base_exposure * (grey > 0.0f ? grey : 0.0f) / denominator;
}

static inline void xbox360_apply_fog(const float color[3], const float fog_color[3],
        float factor, float out[3]) {
    factor = xbox360_clampf(factor, 0.0f, 1.0f);
    for (int i = 0; i < 3; ++i) out[i] = color[i] + (fog_color[i] - color[i]) * factor;
}

/* Godot 3.5.3 2D Light2D modes (VisualServer::CanvasLightMode). The 3.5
 * Light2D resource exposes Add/Subtract/Mix; MASK is kept for API parity and
 * follows the GLES3 light-pass blend path (same blend as MIX). */
enum Xbox360CanvasLightMode {
    XBOX360_CANVAS_LIGHT_ADD = 0,
    XBOX360_CANVAS_LIGHT_SUB = 1,
    XBOX360_CANVAS_LIGHT_MIX = 2,
    XBOX360_CANVAS_LIGHT_MASK = 3
};

/* One canvas light pass. The affine coefficients map a screen pixel to light
 * texture UV; color[3] holds light colour alpha times energy, matching the
 * GLES3 shader where alpha carries energy. center_x/center_y/height give the
 * light position in screen pixels and its height for 2D normal-map lighting. */
struct Xbox360CanvasLightContext {
    const uint8_t *rgba;
    int width;
    int height;
    bool filter;
    float ux, uy, u0;
    float vx, vy, v0;
    float color[4];
    int mode;
    float center_x, center_y, light_height;
    /* 2D light shadows: occluder segments are stored in light-local space and
     * screen pixels map through the inverse light transform for ray tests. */
    bool shadow_enabled;
    const float *shadow_segments;
    int shadow_segment_count;
    float local_xx, local_xy, local_x0;
    float local_yx, local_yy, local_y0;
    float shadow_color[4];
    float shadow_gradient_length;
    Xbox360CanvasLightContext() : rgba(0), width(0), height(0), filter(false),
            ux(0), uy(0), u0(0), vx(0), vy(0), v0(0), mode(XBOX360_CANVAS_LIGHT_ADD),
            center_x(0), center_y(0), light_height(0), shadow_enabled(false),
            shadow_segments(0), shadow_segment_count(0),
            local_xx(1), local_xy(0), local_x0(0), local_yx(0), local_yy(1), local_y0(0),
            shadow_gradient_length(0) {
        color[0] = color[1] = color[2] = 1.0f;
        color[3] = 1.0f;
        shadow_color[0] = shadow_color[1] = shadow_color[2] = shadow_color[3] = 0.0f;
    }
};

/* Invert the light texture affine to find the screen position of a light UV.
 * The renderer uses UV (0.5, 0.5) as the light center for 2D normal-map
 * direction. Returns false for a degenerate or non-finite transform. */
static inline bool xbox360_canvas_light_inverse_point(float ux, float uy, float u0,
        float vx, float vy, float v0, float u, float v, float *out_x, float *out_y) {
    if (!out_x || !out_y) return false;
    if (ux != ux || uy != uy || u0 != u0 || vx != vx || vy != vy || v0 != v0 ||
            u != u || v != v) return false;
    const float det = ux * vy - uy * vx;
    if (!(fabsf(det) > 1.0e-12f)) return false;
    const float du = u - u0;
    const float dv = v - v0;
    const float x = (du * vy - uy * dv) / det;
    const float y = (ux * dv - du * vx) / det;
    if (x != x || y != y) return false;
    *out_x = x;
    *out_y = y;
    return true;
}

/* 2D light shadow ray test. Casts a segment from the light origin (ox, oy) to
 * the shaded point (px, py) and returns the nearest hit fraction in (0, 1),
 * or -1 when no occluder segment blocks the ray. Segments are four floats
 * (ax, ay, bx, by) in light-local coordinates. */
static inline float xbox360_canvas_shadow_ray_distance(float ox, float oy, float px, float py,
        const float *segments, int segment_count) {
    if (!segments || segment_count <= 0) return -1.0f;
    const float rx = px - ox;
    const float ry = py - oy;
    if (!(rx * rx + ry * ry > 1.0e-12f)) return -1.0f;
    float nearest = -1.0f;
    for (int i = 0; i < segment_count; ++i) {
        const float ax = segments[i * 4 + 0];
        const float ay = segments[i * 4 + 1];
        const float bx = segments[i * 4 + 2];
        const float by = segments[i * 4 + 3];
        const float sx = bx - ax;
        const float sy = by - ay;
        const float denominator = rx * sy - ry * sx;
        if (!(fabsf(denominator) > 1.0e-12f)) continue;
        const float qx = ax - ox;
        const float qy = ay - oy;
        const float t = (qx * sy - qy * sx) / denominator;
        const float u = (qx * ry - qy * rx) / denominator;
        if (!(t > 0.0f) || t >= 1.0f) continue;
        if (u < 0.0f || u > 1.0f) continue;
        if (nearest < 0.0f || t < nearest) nearest = t;
    }
    return nearest;
}

/* 2D light shadow attenuation: 1 when lit, 0 when fully shadowed, with
 * Godot-style gradient falloff behind the first blocker. gradient_length is
 * in light-local units; zero or negative gives a hard shadow edge. */
static inline float xbox360_canvas_shadow_attenuation(float ox, float oy, float px, float py,
        const float *segments, int segment_count, float gradient_length) {
    const float hit = xbox360_canvas_shadow_ray_distance(ox, oy, px, py,
            segments, segment_count);
    if (!(hit >= 0.0f)) return 1.0f;
    if (!(gradient_length > 0.0f) || !(gradient_length == gradient_length)) return 0.0f;
    const float dx = px - ox;
    const float dy = py - oy;
    const float ray_distance = sqrtf(dx * dx + dy * dy);
    const float remaining = ray_distance * (1.0f - hit);
    if (remaining <= 0.0f) return 1.0f;
    if (remaining >= gradient_length) return 0.0f;
    const float t = remaining / gradient_length;
    return 1.0f - (t * t * (3.0f - 2.0f * t));
}

/* Composite one GLES3 light-pass sample over the destination framebuffer.
 * base is the item's lit-pass source colour (without the canvas modulate).
 * The GLES3 pass blends src.rgb with (SRC_ALPHA, ONE) for ADD, reverse
 * subtract for SUB, and (SRC_ALPHA, ONE_MINUS_SRC_ALPHA) for MIX/MASK. The
 * source alpha and RGB already include the sampled light texture and colour.
 * Opaque targets keep their destination alpha; transparent targets follow the
 * GLES3 alpha equations. */
static inline uint32_t xbox360_canvas_light_blend(uint32_t dest, uint32_t base,
        uint32_t light_argb, const float light_color[4], int mode, bool transparent_target) {
    const double base_a = (double)((base >> 24) & 255u) / 255.0;
    const double base_r = (double)((base >> 16) & 255u) / 255.0;
    const double base_g = (double)((base >> 8) & 255u) / 255.0;
    const double base_b = (double)(base & 255u) / 255.0;
    const double light_a = ((double)((light_argb >> 24) & 255u) / 255.0) * light_color[3];
    const double light_r = ((double)((light_argb >> 16) & 255u) / 255.0) * light_color[0];
    const double light_g = ((double)((light_argb >> 8) & 255u) / 255.0) * light_color[1];
    const double light_b = ((double)(light_argb & 255u) / 255.0) * light_color[2];
    const double src_r = base_r * light_r;
    const double src_g = base_g * light_g;
    const double src_b = base_b * light_b;
    const double src_a = base_a * light_a;
    const double dst_a = (double)((dest >> 24) & 255u) / 255.0;
    const double dst_r = (double)((dest >> 16) & 255u) / 255.0;
    const double dst_g = (double)((dest >> 8) & 255u) / 255.0;
    const double dst_b = (double)(dest & 255u) / 255.0;
    double out_r = dst_r, out_g = dst_g, out_b = dst_b, out_a = dst_a;

    if (mode == XBOX360_CANVAS_LIGHT_ADD) {
        out_r = dst_r + src_r * src_a;
        out_g = dst_g + src_g * src_a;
        out_b = dst_b + src_b * src_a;
        if (transparent_target) out_a = dst_a + src_a * src_a;
    } else if (mode == XBOX360_CANVAS_LIGHT_SUB) {
        out_r = dst_r - src_r * src_a;
        out_g = dst_g - src_g * src_a;
        out_b = dst_b - src_b * src_a;
        if (transparent_target) out_a = dst_a - src_a * src_a;
    } else {
        /* MIX and MASK (GLES3 3.5.3 uses the same blend for both). */
        const double keep = 1.0 - src_a;
        out_r = src_r * src_a + dst_r * keep;
        out_g = src_g * src_a + dst_g * keep;
        out_b = src_b * src_a + dst_b * keep;
        if (transparent_target) out_a = src_a * src_a + dst_a * keep;
    }
    out_r = xbox360_clampf((float)out_r, 0.0f, 1.0f);
    out_g = xbox360_clampf((float)out_g, 0.0f, 1.0f);
    out_b = xbox360_clampf((float)out_b, 0.0f, 1.0f);
    out_a = xbox360_clampf((float)out_a, 0.0f, 1.0f);
    return (xbox360_float_to_u8((float)out_a) << 24) |
            (xbox360_float_to_u8((float)out_r) << 16) |
            (xbox360_float_to_u8((float)out_g) << 8) |
            xbox360_float_to_u8((float)out_b);
}

/* Composite a shadowed 2D light pass. GLES3 mixes the lit source with the
 * light's shadow_color by shadow attenuation before blending; this helper
 * follows the same mix in 8-bit straight-alpha space. attenuation >= 1 skips
 * the shadow path, and non-finite values are treated as fully lit. */
static inline uint32_t xbox360_canvas_light_blend_shadowed(uint32_t dest, uint32_t base,
        uint32_t light_argb, const float light_color[4], const float shadow_color[4],
        float shadow_attenuation, int mode, bool transparent_target) {
    if (shadow_attenuation != shadow_attenuation || !(shadow_attenuation < 0.999f)) {
        return xbox360_canvas_light_blend(dest, base, light_argb, light_color, mode,
                transparent_target);
    }
    shadow_attenuation = xbox360_clampf(shadow_attenuation, 0.0f, 1.0f);
    const double base_a = (double)((base >> 24) & 255u) / 255.0;
    const double base_r = (double)((base >> 16) & 255u) / 255.0;
    const double base_g = (double)((base >> 8) & 255u) / 255.0;
    const double base_b = (double)(base & 255u) / 255.0;
    const double light_a = ((double)((light_argb >> 24) & 255u) / 255.0) * light_color[3];
    const double light_r = ((double)((light_argb >> 16) & 255u) / 255.0) * light_color[0];
    const double light_g = ((double)((light_argb >> 8) & 255u) / 255.0) * light_color[1];
    const double light_b = ((double)(light_argb & 255u) / 255.0) * light_color[2];
    const double mix = shadow_attenuation;
    const double shadow_a = shadow_color ? shadow_color[3] : 0.0;
    const double shadow_r = shadow_color ? shadow_color[0] : 0.0;
    const double shadow_g = shadow_color ? shadow_color[1] : 0.0;
    const double shadow_b = shadow_color ? shadow_color[2] : 0.0;
    const double src_a = xbox360_clampf((float)(base_a * light_a * mix + shadow_a * (1.0 - mix)), 0.0f, 1.0f);
    const double src_r = xbox360_clampf((float)(base_r * light_r * mix + shadow_r * (1.0 - mix)), 0.0f, 1.0f);
    const double src_g = xbox360_clampf((float)(base_g * light_g * mix + shadow_g * (1.0 - mix)), 0.0f, 1.0f);
    const double src_b = xbox360_clampf((float)(base_b * light_b * mix + shadow_b * (1.0 - mix)), 0.0f, 1.0f);
    const uint32_t mixed = (xbox360_float_to_u8((float)src_a) << 24) |
            (xbox360_float_to_u8((float)src_r) << 16) |
            (xbox360_float_to_u8((float)src_g) << 8) |
            xbox360_float_to_u8((float)src_b);
    const float white[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    return xbox360_canvas_light_blend(dest, mixed, 0xFFFFFFFFu, white, mode, transparent_target);
}

/* Godot 3.5.3 GLES3 tonemapping (drivers/gles3/shaders/tonemap.glsl).
 * The caller applies exposure first, matching color.rgb *= full_exposure.
 * Linear returns the exposed HDR value (the shader clamps later); Reinhard,
 * filmic, ACES and ACES-fitted clamp to [0, 1]. */
static inline float xbox360_tonemap_aces_curve(float color, float white) {
    const float exposure_bias = 0.85f;
    const float A = 2.51f * exposure_bias * exposure_bias;
    const float B = 0.03f * exposure_bias;
    const float C = 2.43f * exposure_bias * exposure_bias;
    const float D = 0.59f * exposure_bias;
    const float E = 0.14f;
    const float color_tonemapped = (color * (A * color + B)) / (color * (C * color + D) + E);
    const float white_tonemapped = (white * (A * white + B)) / (white * (C * white + D) + E);
    if (white_tonemapped <= 0.0f || white_tonemapped != white_tonemapped) return 0.0f;
    return xbox360_clampf(color_tonemapped / white_tonemapped, 0.0f, 1.0f);
}

static inline float xbox360_tonemap_aces_fitted_curve(float color) {
    const float A = 0.0245786f;
    const float B = 0.000090537f;
    const float C = 0.983729f;
    const float D = 0.432951f;
    const float E = 0.238081f;
    return (color * (color + A) - B) / (color * (C * color + D) + E);
}

static inline float xbox360_tonemap_channel(float value, int mode, float exposure, float white) {
    if (value != value) return 0.0f;
    value = fmaxf(value, 0.0f) * (exposure > 0.0f ? exposure : 1.0f);
    if (!(white > 0.0f) || white != white) white = 1.0f;
    switch (mode) {
        case XBOX360_TONE_REINHARD:
            return xbox360_clampf((white * value + value) / (value * white + white), 0.0f, 1.0f);
        case XBOX360_TONE_FILMIC: {
            /* GLES3 tonemap_filmic with exposure_bias 2.0 baked into A/B. */
            const float A = 0.22f * 2.0f * 2.0f;
            const float B = 0.30f * 2.0f;
            const float C = 0.10f;
            const float D = 0.20f;
            const float E = 0.01f;
            const float F = 0.30f;
            const float color_tonemapped = ((value * (A * value + C * B) + D * E) /
                    (value * (A * value + B) + D * F)) - E / F;
            const float white_tonemapped = ((white * (A * white + C * B) + D * E) /
                    (white * (A * white + B) + D * F)) - E / F;
            if (white_tonemapped <= 0.0f || white_tonemapped != white_tonemapped) return 0.0f;
            return xbox360_clampf(color_tonemapped / white_tonemapped, 0.0f, 1.0f);
        }
        case XBOX360_TONE_ACES:
            return xbox360_tonemap_aces_curve(value, white);
        case XBOX360_TONE_ACES_FITTED: {
            /* ACES-fitted mixes RGB channels through fitted matrices, so the
             * scalar channel helper evaluates it on an equal-channel colour. */
            const float exposure_bias = 1.8f;
            const float v = value * exposure_bias;
            const float c = xbox360_tonemap_aces_fitted_curve(v);
            const float white_scaled = white * exposure_bias;
            const float white_tonemapped = xbox360_tonemap_aces_fitted_curve(white_scaled);
            if (white_tonemapped <= 0.0f || white_tonemapped != white_tonemapped) return 0.0f;
            return xbox360_clampf(c / white_tonemapped, 0.0f, 1.0f);
        }
        case XBOX360_TONE_LINEAR:
        default:
            return value;
    }
}

static inline void xbox360_tonemap_color(const float color[3], int mode, float exposure,
        float white, float out[3]) {
    const float used_exposure = exposure > 0.0f ? exposure : 1.0f;
    const float used_white = (white > 0.0f && white == white) ? white : 1.0f;
    if (mode != XBOX360_TONE_ACES_FITTED) {
        for (int i = 0; i < 3; ++i) {
            out[i] = xbox360_tonemap_channel(color[i] != color[i] ? 0.0f : color[i],
                    mode, used_exposure, used_white);
        }
        return;
    }

    /* GLES3 tonemap_aces_fitted: exposure, input matrix, curve, output
     * matrix, then divide by the scalar white curve with white * 1.8. */
    const float exposure_bias = 1.8f;
    const float r = fmaxf(color[0] != color[0] ? 0.0f : color[0], 0.0f) * used_exposure;
    const float g = fmaxf(color[1] != color[1] ? 0.0f : color[1], 0.0f) * used_exposure;
    const float b = fmaxf(color[2] != color[2] ? 0.0f : color[2], 0.0f) * used_exposure;
    const float in_r = exposure_bias * (0.59719f * r + 0.35458f * g + 0.04823f * b);
    const float in_g = exposure_bias * (0.07600f * r + 0.90834f * g + 0.01566f * b);
    const float in_b = exposure_bias * (0.02840f * r + 0.13383f * g + 0.83777f * b);
    const float curve_r = xbox360_tonemap_aces_fitted_curve(in_r);
    const float curve_g = xbox360_tonemap_aces_fitted_curve(in_g);
    const float curve_b = xbox360_tonemap_aces_fitted_curve(in_b);
    const float mapped_r = 1.60475f * curve_r - 0.53108f * curve_g - 0.07367f * curve_b;
    const float mapped_g = -0.10208f * curve_r + 1.10813f * curve_g - 0.00605f * curve_b;
    const float mapped_b = -0.00327f * curve_r - 0.07276f * curve_g + 1.07602f * curve_b;
    const float white_tonemapped = xbox360_tonemap_aces_fitted_curve(used_white * exposure_bias);
    if (!(white_tonemapped > 0.0f) || white_tonemapped != white_tonemapped) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    out[0] = xbox360_clampf(mapped_r / white_tonemapped, 0.0f, 1.0f);
    out[1] = xbox360_clampf(mapped_g / white_tonemapped, 0.0f, 1.0f);
    out[2] = xbox360_clampf(mapped_b / white_tonemapped, 0.0f, 1.0f);
}

/* Environment color adjustment (brightness, contrast, saturation). */
static inline void xbox360_adjust_color(const float color[3], float brightness,
        float contrast, float saturation, float out[3]) {
    const float luma = color[0] * 0.2126f + color[1] * 0.7152f + color[2] * 0.0722f;
    for (int i = 0; i < 3; ++i) {
        const float gray = brightness + (color[i] - brightness) * contrast;
        out[i] = xbox360_clampf(luma + (gray - luma) * saturation, 0.0f, 1.0f);
    }
}


/* Decode a 2D canvas normal-map sample and return its lighting factor for a
 * supplied light direction. The sample is in [0,1] RGB, the normal scale is
 * clamped to [0,1], and the result is clamped to [0,1]. The CPU canvas light
 * pass samples a CanvasItem command's normal map at the base texture UV and
 * uses this factor to scale the light contribution of that pixel. */
static inline float xbox360_canvas_normal_light_factor(const float normal_sample[3],
        float light_dir_x, float light_dir_y, float light_dir_z, float normal_scale) {
    if (!normal_sample) return 1.0f;
    if (normal_scale != normal_scale) normal_scale = 0.0f;
    if (normal_scale < 0.0f) normal_scale = 0.0f;
    if (normal_scale > 1.0f) normal_scale = 1.0f;
    for (int i = 0; i < 3; ++i) {
        if (normal_sample[i] != normal_sample[i]) return 1.0f;
    }
    if (light_dir_x != light_dir_x || light_dir_y != light_dir_y ||
            light_dir_z != light_dir_z) return 1.0f;
    const float sx = (xbox360_clampf(normal_sample[0], 0.0f, 1.0f) * 2.0f - 1.0f) * normal_scale;
    const float sy = (xbox360_clampf(normal_sample[1], 0.0f, 1.0f) * 2.0f - 1.0f) * normal_scale;
    float sz = xbox360_clampf(normal_sample[2], 0.0f, 1.0f) * 2.0f - 1.0f;
    if (normal_scale <= 0.0f) sz = 1.0f;
    const float length_sq = sx * sx + sy * sy + sz * sz;
    if (!(length_sq > 1.0e-12f)) return 1.0f;
    const float inv_length = 1.0f / sqrtf(length_sq);
    const float nx = sx * inv_length;
    const float ny = sy * inv_length;
    const float nz = sz * inv_length;
    const float light_length_sq = light_dir_x * light_dir_x + light_dir_y * light_dir_y +
            light_dir_z * light_dir_z;
    if (!(light_length_sq > 1.0e-12f)) return 1.0f;
    const float inv_light_length = 1.0f / sqrtf(light_length_sq);
    const float lx = light_dir_x * inv_light_length;
    const float ly = light_dir_y * inv_light_length;
    const float lz = light_dir_z * inv_light_length;
    const float dot = nx * lx + ny * ly + nz * lz;
    if (dot != dot) return 1.0f;
    if (dot < 0.0f) return 0.0f;
    if (dot > 1.0f) return 1.0f;
    return dot;
}

/* Compatibility aliases for 2D normal-map lighting helpers. */
static inline float xbox360_2d_normal_map_light_factor(const float normal_sample[3],
        float light_dir_x, float light_dir_y, float light_dir_z, float normal_scale) {
    return xbox360_canvas_normal_light_factor(normal_sample, light_dir_x, light_dir_y,
            light_dir_z, normal_scale);
}
static inline float xbox360_canvas_normal_map_light_factor(const float normal_sample[3],
        float light_dir_x, float light_dir_y, float light_dir_z, float normal_scale) {
    return xbox360_canvas_normal_light_factor(normal_sample, light_dir_x, light_dir_y,
            light_dir_z, normal_scale);
}

/* Godot's tangent-space normal map convention. This helper is used by the
 * CPU vertex-lighting path; it deliberately does not provide per-fragment
 * normal interpolation. The normal-map Z component is reconstructed from XY,
 * matching the pinned GLES3 scene shader's normal map path. */
static inline void xbox360_apply_tangent_space_normal_map(const float normal[3],
        const float tangent[3], float handedness, const float sample_rgb[3],
        float strength, float out[3]) {
    const float normal_length_sq = normal[0] * normal[0] +
            normal[1] * normal[1] + normal[2] * normal[2];
    if (!(normal_length_sq > 1.0e-12f) || normal_length_sq != normal_length_sq) {
        out[0] = 0.0f; out[1] = 0.0f; out[2] = 1.0f;
        return;
    }
    const float inv_normal_length = 1.0f / sqrtf(normal_length_sq);
    const float nx = normal[0] * inv_normal_length;
    const float ny = normal[1] * inv_normal_length;
    const float nz = normal[2] * inv_normal_length;
    const float projection = tangent[0] * nx + tangent[1] * ny + tangent[2] * nz;
    float tx = tangent[0] - nx * projection;
    float ty = tangent[1] - ny * projection;
    float tz = tangent[2] - nz * projection;
    const float tangent_length_sq = tx * tx + ty * ty + tz * tz;
    if (!(tangent_length_sq > 1.0e-12f) || tangent_length_sq != tangent_length_sq ||
            handedness == 0.0f || handedness != handedness) {
        out[0] = nx; out[1] = ny; out[2] = nz;
        return;
    }
    const float inv_tangent_length = 1.0f / sqrtf(tangent_length_sq);
    tx *= inv_tangent_length; ty *= inv_tangent_length; tz *= inv_tangent_length;
    const float sign = handedness < 0.0f ? -1.0f : 1.0f;
    const float bx = (ny * tz - nz * ty) * sign;
    const float by = (nz * tx - nx * tz) * sign;
    const float bz = (nx * ty - ny * tx) * sign;
    const float sx = xbox360_clampf(sample_rgb[0], 0.0f, 1.0f) * 2.0f - 1.0f;
    const float sy = xbox360_clampf(sample_rgb[1], 0.0f, 1.0f) * 2.0f - 1.0f;
    const float tangent_z_sq = 1.0f - sx * sx - sy * sy;
    const float sz = sqrtf(tangent_z_sq > 0.0f ? tangent_z_sq : 0.0f);
    const float mapped_x = tx * sx + bx * sy + nx * sz;
    const float mapped_y = ty * sx + by * sy + ny * sz;
    const float mapped_z = tz * sx + bz * sy + nz * sz;
    const float used_strength = xbox360_clampf(strength, 0.0f, 1.0f);
    const float result_x = nx + (mapped_x - nx) * used_strength;
    const float result_y = ny + (mapped_y - ny) * used_strength;
    const float result_z = nz + (mapped_z - nz) * used_strength;
    const float result_length_sq = result_x * result_x +
            result_y * result_y + result_z * result_z;
    if (!(result_length_sq > 1.0e-12f) || result_length_sq != result_length_sq) {
        out[0] = nx; out[1] = ny; out[2] = nz;
        return;
    }
    const float inv_result_length = 1.0f / sqrtf(result_length_sq);
    out[0] = result_x * inv_result_length;
    out[1] = result_y * inv_result_length;
    out[2] = result_z * inv_result_length;
}

/* Godot 3.5.3 blend-shape modes: normalized weights remove their sum from the
 * base mesh, while relative mode keeps the full base mesh. */
enum Xbox360BlendShapeMode {
    XBOX360_BLEND_SHAPE_NORMALIZED = 0,
    XBOX360_BLEND_SHAPE_RELATIVE = 1
};

/* Maximum total material passes per chain, including the base pass. Material
 * overlays start a separate chain with the same budget. */
enum { XBOX360_MAX_MATERIAL_PASSES = 4 };

static inline int xbox360_next_material_pass_index(int material_pass, int max_passes) {
    if (material_pass < 0 || max_passes <= 0) return -1;
    const int next_pass = material_pass + 1;
    return next_pass < max_passes ? next_pass : -1;
}

static inline float xbox360_blend_shape_base_weight(const float *weights,
        int count, int mode) {
    float base = 1.0f;
    if (mode != XBOX360_BLEND_SHAPE_NORMALIZED || !weights || count <= 0) return base;
    for (int i = 0; i < count; ++i) {
        const float weight = weights[i];
        if (weight == weight) base -= weight;
    }
    return base;
}

/* Antialiased 2D line coverage for a pixel centre. Coverage fades over one
 * pixel at each side of the line, with round caps at both endpoints. */
static inline float xbox360_line_coverage(float px, float py, float x0, float y0,
        float x1, float y1, float width) {
    if (!(width > 0.0f) || width != width) return 0.0f;
    if (!(px == px) || !(py == py) || !(x0 == x0) || !(y0 == y0) ||
            !(x1 == x1) || !(y1 == y1)) return 0.0f;
    const double dx = (double)x1 - (double)x0;
    const double dy = (double)y1 - (double)y0;
    const double length_squared = dx * dx + dy * dy;
    double t = 0.0;
    if (length_squared > 1.0e-12) {
        t = (((double)px - (double)x0) * dx + ((double)py - (double)y0) * dy) /
                length_squared;
        if (t < 0.0) t = 0.0;
        if (t > 1.0) t = 1.0;
    }
    const double closest_x = (double)x0 + t * dx;
    const double closest_y = (double)y0 + t * dy;
    const double offset_x = (double)px - closest_x;
    const double offset_y = (double)py - closest_y;
    const double distance = sqrt(offset_x * offset_x + offset_y * offset_y);
    const double coverage = (double)width * 0.5 + 0.5 - distance;
    if (coverage <= 0.0) return 0.0f;
    if (coverage >= 1.0) return 1.0f;
    return (float)coverage;
}

/* SpatialMaterial metallic workflow approximation. Metallic surfaces lose
 * diffuse response and tint specular light with their albedo; dielectrics use
 * the scalar specular parameter as a neutral tint. */
static inline float xbox360_metallic_diffuse_scale(float metallic) {
    return 1.0f - xbox360_clampf(metallic, 0.0f, 1.0f);
}

static inline float xbox360_metallic_specular_tint(float albedo, float metallic,
        float specular) {
    metallic = xbox360_clampf(metallic, 0.0f, 1.0f);
    specular = xbox360_clampf(specular, 0.0f, 1.0f);
    return xbox360_clampf(albedo, 0.0f, 1.0f) * metallic +
            specular * (1.0f - metallic);
}

/* Screen-space ambient occlusion sample. A neighbour that is closer to the
 * camera than the centre point occludes it; the contribution reaches full
 * strength once the positive depth difference exceeds radius + bias. */
static inline float xbox360_ssao_occlusion(float center_depth, float sample_depth,
        float radius, float bias) {
    if (!(center_depth > 0.0f) || center_depth != center_depth ||
            center_depth >= 3.0e38f) return 0.0f;
    if (!(sample_depth > 0.0f) || sample_depth != sample_depth ||
            sample_depth >= 3.0e38f) return 0.0f;
    if (!(radius > 0.0f) || radius != radius) return 0.0f;
    if (!(bias >= 0.0f) || bias != bias) bias = 0.0f;
    const double difference = (double)center_depth - (double)sample_depth - (double)bias;
    if (!(difference > 0.0)) return 0.0f;
    return xbox360_clampf((float)(difference / (double)radius), 0.0f, 1.0f);
}

static inline uint32_t xbox360_apply_ssao(uint32_t color, float occlusion,
        float intensity, const float ao_color[3]) {
    if (!(occlusion > 0.0f) || occlusion != occlusion) return color;
    if (!(intensity > 0.0f) || intensity != intensity) return color;
    if (intensity > 4.0f) intensity = 4.0f;
    float amount = xbox360_clampf(occlusion * intensity, 0.0f, 1.0f);
    uint32_t result = color & 0xFF000000u;
    for (int channel = 0; channel < 3; ++channel) {
        const int shift = 16 - channel * 8;
        const float source = (float)((color >> shift) & 255u) / 255.0f;
        const float tint = ao_color && ao_color[channel] == ao_color[channel] ?
                xbox360_clampf(ao_color[channel], 0.0f, 1.0f) : 0.0f;
        const float value = source * (1.0f - amount * (1.0f - tint));
        result |= (uint32_t)xbox360_float_to_u8(value) << shift;
    }
    return result;
}

/* Depth-of-field focus factor. Near focus blurs in front of the focus
 * distance; far focus blurs behind it. Transition 0 is a hard step. */
static inline float xbox360_dof_factor(float depth, float distance, float transition,
        bool near_focus) {
    if (depth != depth || distance != distance || !(distance >= 0.0f)) return 0.0f;
    if (transition != transition || transition < 0.0f) transition = 0.0f;
    if (near_focus) {
        if (depth >= distance) return 0.0f;
        if (transition <= 0.0f || depth <= distance - transition) return 1.0f;
        return xbox360_clampf((distance - depth) / transition, 0.0f, 1.0f);
    }
    if (depth <= distance) return 0.0f;
    if (transition <= 0.0f || depth >= distance + transition) return 1.0f;
    return xbox360_clampf((depth - distance) / transition, 0.0f, 1.0f);
}

static inline uint32_t xbox360_lerp_argb(uint32_t from, uint32_t to, float amount) {
    amount = xbox360_clampf(amount, 0.0f, 1.0f);
    if (amount <= 0.0f) return from;
    if (amount >= 1.0f) return to;
    uint32_t result = 0;
    for (int shift = 0; shift <= 24; shift += 8) {
        const float a = (float)((from >> shift) & 255u);
        const float b = (float)((to >> shift) & 255u);
        const uint32_t value = (uint32_t)(a + (b - a) * amount + 0.5f);
        result |= (value > 255u ? 255u : value) << shift;
    }
    return result;
}

/* 8-bit glow extraction. The threshold is clamped below 1 so white pixels
 * still contribute on the CPU byte framebuffer; strength scales extraction. */
static inline uint32_t xbox360_glow_extract(uint32_t color, float threshold,
        float strength) {
    if ((color >> 24) == 0u) return 0;
    if (threshold != threshold || threshold < 0.0f) threshold = 0.0f;
    if (threshold > 0.99f) threshold = 0.99f;
    if (strength != strength || strength <= 0.0f) return 0;
    const float r = (float)((color >> 16) & 255u) / 255.0f;
    const float g = (float)((color >> 8) & 255u) / 255.0f;
    const float b = (float)(color & 255u) / 255.0f;
    const float luminance = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    if (luminance <= threshold) return 0;
    float factor = (luminance - threshold) / (1.0f - threshold);
    factor = xbox360_clampf(factor, 0.0f, 1.0f) * strength;
    if (factor > 8.0f) factor = 8.0f;
    return 0xFF000000u |
            ((uint32_t)xbox360_float_to_u8(r * factor) << 16) |
            ((uint32_t)xbox360_float_to_u8(g * factor) << 8) |
            (uint32_t)xbox360_float_to_u8(b * factor);
}

/* Separable box blur for ARGB8 post-process buffers. temp must hold at least
 * width * height pixels and must not alias src or dst. dst may equal src.
 * Radius 0 copies src to dst when they differ. */
static inline void xbox360_box_blur_argb(const uint32_t *src, uint32_t *dst,
        uint32_t *temp, int width, int height, int radius) {
    if (!src || !dst || width <= 0 || height <= 0) return;
    if (radius <= 0 || !temp) {
        if (dst != src) {
            const size_t count = (size_t)width * (size_t)height;
            for (size_t i = 0; i < count; ++i) dst[i] = src[i];
        }
        return;
    }
    if (radius > 64) radius = 64;
    const int window = radius * 2 + 1;
    for (int y = 0; y < height; ++y) {
        uint32_t sum[4] = { 0, 0, 0, 0 };
        for (int i = -radius; i <= radius; ++i) {
            int x = i < 0 ? 0 : (i >= width ? width - 1 : i);
            const uint32_t pixel = src[(size_t)y * (size_t)width + (size_t)x];
            for (int c = 0; c < 4; ++c) sum[c] += (pixel >> (c * 8)) & 255u;
        }
        for (int x = 0; x < width; ++x) {
            uint32_t packed = 0;
            for (int c = 0; c < 4; ++c)
                packed |= ((sum[c] + (uint32_t)(window / 2)) / (uint32_t)window) << (c * 8);
            temp[(size_t)y * (size_t)width + (size_t)x] = packed;
            const int remove_x = x - radius;
            const int add_x = x + radius + 1;
            const int rx = remove_x < 0 ? 0 : (remove_x >= width ? width - 1 : remove_x);
            const int ax = add_x < 0 ? 0 : (add_x >= width ? width - 1 : add_x);
            const uint32_t remove_pixel = src[(size_t)y * (size_t)width + (size_t)rx];
            const uint32_t add_pixel = src[(size_t)y * (size_t)width + (size_t)ax];
            for (int c = 0; c < 4; ++c) {
                sum[c] -= (remove_pixel >> (c * 8)) & 255u;
                sum[c] += (add_pixel >> (c * 8)) & 255u;
            }
        }
    }
    const uint32_t *horizontal = temp;
    for (int x = 0; x < width; ++x) {
        uint32_t sum[4] = { 0, 0, 0, 0 };
        for (int i = -radius; i <= radius; ++i) {
            int y = i < 0 ? 0 : (i >= height ? height - 1 : i);
            const uint32_t pixel = horizontal[(size_t)y * (size_t)width + (size_t)x];
            for (int c = 0; c < 4; ++c) sum[c] += (pixel >> (c * 8)) & 255u;
        }
        for (int y = 0; y < height; ++y) {
            uint32_t packed = 0;
            for (int c = 0; c < 4; ++c)
                packed |= ((sum[c] + (uint32_t)(window / 2)) / (uint32_t)window) << (c * 8);
            dst[(size_t)y * (size_t)width + (size_t)x] = packed;
            const int remove_y = y - radius;
            const int add_y = y + radius + 1;
            const int ry = remove_y < 0 ? 0 : (remove_y >= height ? height - 1 : remove_y);
            const int ay = add_y < 0 ? 0 : (add_y >= height ? height - 1 : add_y);
            const uint32_t remove_pixel = horizontal[(size_t)ry * (size_t)width + (size_t)x];
            const uint32_t add_pixel = horizontal[(size_t)ay * (size_t)width + (size_t)x];
            for (int c = 0; c < 4; ++c) {
                sum[c] -= (remove_pixel >> (c * 8)) & 255u;
                sum[c] += (add_pixel >> (c * 8)) & 255u;
            }
        }
    }
}

/* Glow blend modes match Godot EnvironmentGlowBlendMode order: additive,
 * screen, softlight and replace. */
static inline uint32_t xbox360_glow_blend(uint32_t base, uint32_t glow, int mode,
        float intensity) {
    if (intensity != intensity || intensity <= 0.0f) return base;
    if ((glow & 0x00FFFFFFu) == 0u) return base;
    if (intensity > 8.0f) intensity = 8.0f;
    const uint32_t alpha = base >> 24;
    if (alpha == 0u) return base;
    uint32_t result = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        const float b = (float)((base >> shift) & 255u) / 255.0f;
        const float g = xbox360_clampf((float)((glow >> shift) & 255u) / 255.0f * intensity,
                0.0f, 8.0f);
        float value;
        if (mode == 3) {
            value = g;
        } else if (mode == 1) {
            value = 1.0f - (1.0f - b) * (1.0f - g);
        } else if (mode == 2) {
            if (g <= 0.5f) {
                value = b - (1.0f - 2.0f * g) * b * (1.0f - b);
            } else {
                const float d = b <= 0.25f ?
                        ((16.0f * b - 12.0f) * b + 4.0f) * b : sqrtf(b);
                value = b + (2.0f * g - 1.0f) * (d - b);
            }
        } else {
            value = b + g;
        }
        result |= (uint32_t)xbox360_float_to_u8(value) << shift;
    }
    return (alpha << 24) | result;
}

/* CPU FXAA-style antialiasing. This is a compact luma-based edge blur, not a
 * port of the complete NVIDIA FXAA shader: flat areas stay unchanged, while
 * pixels on horizontal or vertical edges blend along the edge direction. */
static inline float xbox360_fxaa_luma(uint32_t color) {
    const float r = (float)((color >> 16) & 255u) / 255.0f;
    const float g = (float)((color >> 8) & 255u) / 255.0f;
    const float b = (float)(color & 255u) / 255.0f;
    return 0.299f * r + 0.587f * g + 0.114f * b;
}

static inline uint32_t xbox360_fxaa_sample(const uint32_t *src, int width, int height,
        int x, int y) {
    if (!src || width <= 0 || height <= 0) return 0xFF000000u;
    if (x < 0) x = 0;
    if (x >= width) x = width - 1;
    if (y < 0) y = 0;
    if (y >= height) y = height - 1;
    return src[(size_t)y * (size_t)width + (size_t)x];
}

static inline void xbox360_apply_fxaa_argb(const uint32_t *src, uint32_t *dst,
        int width, int height, float edge_threshold = 0.125f,
        float edge_threshold_min = 0.0312f) {
    if (!src || !dst || width <= 0 || height <= 0) return;
    if (edge_threshold != edge_threshold || edge_threshold < 0.0f) edge_threshold = 0.125f;
    if (edge_threshold_min != edge_threshold_min || edge_threshold_min < 0.0f)
        edge_threshold_min = 0.0312f;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t index = (size_t)y * (size_t)width + (size_t)x;
            const uint32_t center = src[index];
            const uint32_t north = xbox360_fxaa_sample(src, width, height, x, y - 1);
            const uint32_t south = xbox360_fxaa_sample(src, width, height, x, y + 1);
            const uint32_t west = xbox360_fxaa_sample(src, width, height, x - 1, y);
            const uint32_t east = xbox360_fxaa_sample(src, width, height, x + 1, y);
            const float luma_center = xbox360_fxaa_luma(center);
            const float luma_north = xbox360_fxaa_luma(north);
            const float luma_south = xbox360_fxaa_luma(south);
            const float luma_west = xbox360_fxaa_luma(west);
            const float luma_east = xbox360_fxaa_luma(east);
            float luma_min = luma_center;
            float luma_max = luma_center;
            const float samples[4] = { luma_north, luma_south, luma_west, luma_east };
            for (int i = 0; i < 4; ++i) {
                if (samples[i] < luma_min) luma_min = samples[i];
                if (samples[i] > luma_max) luma_max = samples[i];
            }
            if (luma_max - luma_min < fmaxf(edge_threshold_min,
                    luma_center * edge_threshold)) {
                dst[index] = center;
                continue;
            }
            const float edge_horizontal = fabsf(luma_north - luma_south);
            const float edge_vertical = fabsf(luma_west - luma_east);
            uint32_t blend = center;
            if (edge_horizontal >= edge_vertical) {
                const uint32_t left = xbox360_fxaa_sample(src, width, height, x - 1, y);
                const uint32_t right = xbox360_fxaa_sample(src, width, height, x + 1, y);
                blend = xbox360_lerp_argb(center, xbox360_lerp_argb(left, right, 0.5f), 0.5f);
            } else {
                const uint32_t up = xbox360_fxaa_sample(src, width, height, x, y - 1);
                const uint32_t down = xbox360_fxaa_sample(src, width, height, x, y + 1);
                blend = xbox360_lerp_argb(center, xbox360_lerp_argb(up, down, 0.5f), 0.5f);
            }
            dst[index] = blend;
        }
    }
}

/* Fog sun scattering from the pinned GLES3 scene shader:
 * mix(fog_color, sun_color, sun_amount * pow(max(dot(view_dir, -light_dir), 0), 8)).
 * Both directions are normalized in view space. */
static inline void xbox360_fog_sun_color(const float fog_color[3],
        const float sun_color[3], const float view_dir[3], const float light_dir[3],
        float sun_amount, float out[3]) {
    if (!fog_color || !sun_color || !view_dir || !light_dir || !out) return;
    if (sun_amount != sun_amount || sun_amount <= 0.0f) {
        out[0] = fog_color[0]; out[1] = fog_color[1]; out[2] = fog_color[2];
        return;
    }
    sun_amount = xbox360_clampf(sun_amount, 0.0f, 1.0f);
    const float view_length_sq = view_dir[0] * view_dir[0] +
            view_dir[1] * view_dir[1] + view_dir[2] * view_dir[2];
    const float light_length_sq = light_dir[0] * light_dir[0] +
            light_dir[1] * light_dir[1] + light_dir[2] * light_dir[2];
    if (!(view_length_sq > 1.0e-12f) || !(light_length_sq > 1.0e-12f)) {
        out[0] = fog_color[0]; out[1] = fog_color[1]; out[2] = fog_color[2];
        return;
    }
    const float inv_view = 1.0f / sqrtf(view_length_sq);
    const float inv_light = 1.0f / sqrtf(light_length_sq);
    float alignment = -(view_dir[0] * light_dir[0] + view_dir[1] * light_dir[1] +
            view_dir[2] * light_dir[2]) * inv_view * inv_light;
    if (!(alignment > 0.0f)) alignment = 0.0f;
    const float scatter = sun_amount * powf(alignment, 8.0f);
    for (int i = 0; i < 3; ++i) {
        out[i] = fog_color[i] + (sun_color[i] - fog_color[i]) * scatter;
    }
}

/* Screen-space reflection helpers. The CPU pass marches a view-space
 * reflection ray and accepts a depth-buffer hit when the projected ray depth
 * matches the sampled surface depth within tolerance. */
static inline bool xbox360_ssr_depth_hit(float expected_depth, float sampled_depth,
        float tolerance) {
    if (!(expected_depth > 0.0f) || expected_depth != expected_depth ||
            !(sampled_depth > 0.0f) || sampled_depth != sampled_depth ||
            sampled_depth >= 3.0e38f) return false;
    if (tolerance != tolerance || tolerance < 0.0f) tolerance = 0.0f;
    return fabsf(expected_depth - sampled_depth) <= tolerance;
}

static inline float xbox360_ssr_weight(float step_fraction, float roughness,
        float fresnel, float fade_in, float fade_out) {
    step_fraction = xbox360_clampf(step_fraction, 0.0f, 1.0f);
    roughness = xbox360_clampf(roughness, 0.0f, 1.0f);
    fresnel = xbox360_clampf(fresnel, 0.0f, 1.0f);
    fade_in = xbox360_clampf(fade_in, 0.0f, 1.0f);
    fade_out = xbox360_clampf(fade_out, 0.0f, 1.0f);
    float weight = 1.0f - roughness;
    if (fade_in > 0.0f && step_fraction < fade_in)
        weight *= step_fraction / fade_in;
    if (fade_out > 0.0f && step_fraction > 1.0f - fade_out)
        weight *= (1.0f - step_fraction) / fade_out;
    return xbox360_clampf(weight * (0.05f + 0.95f * fresnel), 0.0f, 1.0f);
}

/* Small deterministic random generator for CPU particle simulation. The
 * sequence is identical on the host and on PowerPC. */
static inline uint32_t xbox360_particles_random_u32(uint32_t &state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

static inline float xbox360_particles_random01(uint32_t &state) {
    return (float)(xbox360_particles_random_u32(state) >> 8) *
            (1.0f / 16777216.0f);
}

/* Godot ParticlesMaterial exposes angle and angular velocity in degrees. */
static inline float xbox360_particle_degrees_to_radians(float degrees) {
    return degrees * 0.017453292519943295f;
}

/* ParticlesMaterial randomness scales a property down from its base value. */
static inline float xbox360_particle_randomized_parameter(float value,
        float randomness, float sample) {
    randomness = xbox360_clampf(randomness, 0.0f, 1.0f);
    sample = xbox360_clampf(sample, 0.0f, 1.0f);
    return value * (1.0f - randomness + randomness * sample);
}

/* Angular velocity randomness in Godot's particle shader uses a signed
 * random sample, unlike the [0, 1] samples used by the other parameters. */
static inline float xbox360_particle_randomized_signed_parameter(float value,
        float randomness, float sample) {
    randomness = xbox360_clampf(randomness, 0.0f, 1.0f);
    sample = xbox360_clampf(sample, -1.0f, 1.0f);
    return value * (1.0f - randomness + randomness * sample);
}

/* Spread particles evenly through their emission phase. Randomness jitters
 * each slot by up to half an interval; explosiveness shortens the phase. */
static inline float xbox360_particle_initial_phase(int index, int count,
        float phase_duration, float randomness, float sample) {
    if (count <= 0 || !(phase_duration > 0.0f)) return 0.0f;
    randomness = xbox360_clampf(randomness, 0.0f, 1.0f);
    sample = xbox360_clampf(sample, 0.0f, 1.0f);
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    const float inverse_count = 1.0f / (float)count;
    float phase = (float)index * inverse_count +
            (sample - 0.5f) * randomness * inverse_count;
    phase = xbox360_clampf(phase, 0.0f, 1.0f);
    return phase * phase_duration;
}

/* Sample a horizontal RGBA8 particle ramp with linear interpolation.
 * CurveTexture values use the red channel; GradientTexture ramps use RGBA. */
static inline void xbox360_particle_sample_ramp_rgba8(const uint8_t *pixels,
        int width, int height, float position, uint8_t result[4]) {
    if (!result) return;
    result[0] = result[1] = result[2] = result[3] = 255u;
    if (!pixels || width <= 0 || height <= 0) return;
    position = xbox360_clampf(position, 0.0f, 1.0f);
    const float x = position * (float)(width - 1);
    const int x0 = (int)floorf(x);
    const int x1 = x0 + 1 < width ? x0 + 1 : x0;
    const int y = height / 2;
    const float fraction = x - (float)x0;
    const size_t index0 = ((size_t)y * (size_t)width + (size_t)x0) * 4u;
    const size_t index1 = ((size_t)y * (size_t)width + (size_t)x1) * 4u;
    for (int channel = 0; channel < 4; ++channel) {
        const float a = (float)pixels[index0 + (size_t)channel];
        const float b = (float)pixels[index1 + (size_t)channel];
        result[channel] = (uint8_t)(a + (b - a) * fraction + 0.5f);
    }
}

static inline float xbox360_particle_sample_curve_rgba8(const uint8_t *pixels,
        int width, int height, float position) {
    uint8_t sample[4] = { 255u, 255u, 255u, 255u };
    xbox360_particle_sample_ramp_rgba8(pixels, width, height, position, sample);
    return (float)sample[0] * (1.0f / 255.0f);
}

/* Uniform-volume ring/cylinder emission. The radius is sampled uniformly by
 * area between the inner and outer radii, not linearly (which overpopulates
 * the centre). The axis and basis are normalized with a stable fallback. */
static inline void xbox360_particle_ring_position(const float axis_input[3],
        float inner_radius, float outer_radius, float height, float radial_sample,
        float angular_sample, float height_sample, float result[3]) {
    if (!axis_input || !result) return;
    float axis[3] = { axis_input[0], axis_input[1], axis_input[2] };
    const float axis_length = sqrtf(axis[0] * axis[0] + axis[1] * axis[1] +
            axis[2] * axis[2]);
    if (axis_length > 1.0e-6f) {
        const float inverse = 1.0f / axis_length;
        axis[0] *= inverse; axis[1] *= inverse; axis[2] *= inverse;
    } else {
        axis[0] = 0.0f; axis[1] = 1.0f; axis[2] = 0.0f;
    }
    inner_radius = inner_radius > 0.0f ? inner_radius : 0.0f;
    outer_radius = outer_radius > 0.0f ? outer_radius : 0.0f;
    if (inner_radius > outer_radius) {
        const float swap = inner_radius;
        inner_radius = outer_radius;
        outer_radius = swap;
    }
    radial_sample = xbox360_clampf(radial_sample, 0.0f, 1.0f);
    angular_sample = xbox360_clampf(angular_sample, 0.0f, 1.0f);
    height_sample = xbox360_clampf(height_sample, 0.0f, 1.0f);
    if (!(height >= 0.0f)) height = 0.0f;

    const float reference[3] = { fabsf(axis[1]) < 0.99f ? 0.0f : 1.0f,
            fabsf(axis[1]) < 0.99f ? 1.0f : 0.0f, 0.0f };
    float tangent[3] = {
        axis[1] * reference[2] - axis[2] * reference[1],
        axis[2] * reference[0] - axis[0] * reference[2],
        axis[0] * reference[1] - axis[1] * reference[0]
    };
    const float tangent_length = sqrtf(tangent[0] * tangent[0] +
            tangent[1] * tangent[1] + tangent[2] * tangent[2]);
    if (tangent_length > 1.0e-6f) {
        tangent[0] /= tangent_length; tangent[1] /= tangent_length;
        tangent[2] /= tangent_length;
    }
    const float bitangent[3] = {
        axis[1] * tangent[2] - axis[2] * tangent[1],
        axis[2] * tangent[0] - axis[0] * tangent[2],
        axis[0] * tangent[1] - axis[1] * tangent[0]
    };
    const float radius_squared = inner_radius * inner_radius +
            (outer_radius * outer_radius - inner_radius * inner_radius) * radial_sample;
    const float radius = sqrtf(radius_squared > 0.0f ? radius_squared : 0.0f);
    const float angle = angular_sample * 6.28318530717958647692f;
    const float axial = (height_sample - 0.5f) * height;
    const float radial_x = cosf(angle) * radius;
    const float radial_y = sinf(angle) * radius;
    result[0] = tangent[0] * radial_x + bitangent[0] * radial_y + axis[0] * axial;
    result[1] = tangent[1] * radial_x + bitangent[1] * radial_y + axis[1] * axial;
    result[2] = tangent[2] * radial_x + bitangent[2] * radial_y + axis[2] * axial;
}

/* Compute Godot-style particle acceleration from the particle's current state.
 * Radial force points away from the emitter origin; tangential force follows
 * direction x radial. Linear acceleration follows the current velocity. */
static inline void xbox360_particle_acceleration(const float position[3],
        const float velocity[3], const float direction[3], const float gravity[3],
        float linear_accel, float radial_accel, float tangential_accel,
        float result[3]) {
    if (!position || !velocity || !direction || !gravity || !result) return;
    float radial[3] = { position[0], position[1], position[2] };
    float radial_length = sqrtf(radial[0] * radial[0] + radial[1] * radial[1] +
            radial[2] * radial[2]);
    if (radial_length > 1.0e-6f) {
        const float inverse = 1.0f / radial_length;
        radial[0] *= inverse; radial[1] *= inverse; radial[2] *= inverse;
    } else {
        radial[0] = radial[1] = radial[2] = 0.0f;
    }

    float axis[3] = { direction[0], direction[1], direction[2] };
    float axis_length = sqrtf(axis[0] * axis[0] + axis[1] * axis[1] +
            axis[2] * axis[2]);
    if (axis_length > 1.0e-6f) {
        const float inverse = 1.0f / axis_length;
        axis[0] *= inverse; axis[1] *= inverse; axis[2] *= inverse;
    } else {
        axis[0] = 1.0f; axis[1] = axis[2] = 0.0f;
    }

    float velocity_direction[3] = { velocity[0], velocity[1], velocity[2] };
    float velocity_length = sqrtf(velocity_direction[0] * velocity_direction[0] +
            velocity_direction[1] * velocity_direction[1] +
            velocity_direction[2] * velocity_direction[2]);
    if (velocity_length > 1.0e-6f) {
        const float inverse = 1.0f / velocity_length;
        velocity_direction[0] *= inverse;
        velocity_direction[1] *= inverse;
        velocity_direction[2] *= inverse;
    } else {
        velocity_direction[0] = axis[0];
        velocity_direction[1] = axis[1];
        velocity_direction[2] = axis[2];
    }

    const float tangent[3] = {
        axis[1] * radial[2] - axis[2] * radial[1],
        axis[2] * radial[0] - axis[0] * radial[2],
        axis[0] * radial[1] - axis[1] * radial[0]
    };
    result[0] = gravity[0] + velocity_direction[0] * linear_accel +
            radial[0] * radial_accel + tangent[0] * tangential_accel;
    result[1] = gravity[1] + velocity_direction[1] * linear_accel +
            radial[1] * radial_accel + tangent[1] * tangential_accel;
    result[2] = gravity[2] + velocity_direction[2] * linear_accel +
            radial[2] * radial_accel + tangent[2] * tangential_accel;
}

/* Select a level-of-detail index from ascending distance thresholds. LOD 0 is
 * the highest detail. A larger lod_bias keeps higher detail at a given
 * distance; invalid or non-positive bias is treated as 1.0. This is a CPU
 * distance selector only: Godot 3.5 does not expose per-surface LOD arrays to
 * this rasterizer, so automatic mesh LOD generation remains unsupported. */
static inline int xbox360_select_lod_level(float distance, int lod_count,
        const float *max_distances, float lod_bias) {
    if (lod_count <= 1 || !max_distances) return 0;
    if (lod_count > 1024) lod_count = 1024;
    if (distance != distance || distance < 0.0f) distance = 0.0f;
    if (lod_bias != lod_bias || lod_bias <= 0.0f) lod_bias = 1.0f;
    const float effective_distance = distance / lod_bias;
    for (int i = 0; i < lod_count; ++i) {
        if (!(max_distances[i] >= 0.0f)) continue;
        if (effective_distance <= max_distances[i]) return i;
    }
    return lod_count - 1;
}

/* Scale one sRGB colour channel in linear light and return an sRGB channel.
 * This is a helper for evaluating a linear-light shading path; specular is
 * combined through xbox360_linear_light_shade_channel below. */
static inline float xbox360_linear_light_scale_channel(float srgb_color, float multiplier) {
    if (srgb_color != srgb_color || multiplier != multiplier) return srgb_color;
    if (srgb_color < 0.0f) srgb_color = 0.0f;
    if (srgb_color > 1.0f) srgb_color = 1.0f;
    if (multiplier < 0.0f) multiplier = 0.0f;
    float linear = xbox360_srgb_to_linear_channel(srgb_color) * multiplier;
    if (linear < 0.0f) linear = 0.0f;
    if (linear > 1.0f) linear = 1.0f;
    return xbox360_linear_to_srgb_channel(linear);
}

/* Combine one colour channel of diffuse, specular and reflection in linear
 * light. base_srgb and specular_srgb are display-space inputs; reflection_linear
 * is already linear (sky/probe reflection colour). The result is sRGB. The
 * per-light specular sum is still accumulated in display space before this
 * decode; only the final combine is linear. */
static inline float xbox360_linear_light_shade_channel(float base_srgb,
        float diffuse_multiplier, float specular_srgb, float reflection_linear) {
    if (base_srgb != base_srgb || diffuse_multiplier != diffuse_multiplier ||
            specular_srgb != specular_srgb || reflection_linear != reflection_linear) {
        return base_srgb;
    }
    if (diffuse_multiplier < 0.0f) diffuse_multiplier = 0.0f;
    if (reflection_linear < 0.0f) reflection_linear = 0.0f;
    const float base_linear = xbox360_srgb_to_linear_channel(base_srgb);
    const float specular_linear = xbox360_srgb_to_linear_channel(specular_srgb);
    float total = base_linear * diffuse_multiplier + specular_linear + reflection_linear;
    if (total < 0.0f) total = 0.0f;
    if (total > 1.0f) total = 1.0f;
    return xbox360_linear_to_srgb_channel(total);
}

/* Transparent-triangle sort key. Using the farthest vertex depth is more
 * conservative than the mean depth for back-to-front ordering, but it is still
 * not exact for intersecting or cyclic geometry. */
static inline float xbox360_transparent_triangle_depth_key(float d0, float d1, float d2) {
    float key = d0;
    if (d1 != d1 || d2 != d2 || d0 != d0) return 0.0f;
    if (d1 > key) key = d1;
    if (d2 > key) key = d2;
    if (key != key) return 0.0f;
    return key;
}

/* Back-to-front transparent ordering. Stable for equal depths and independent
 * of input order when depths differ. */
static inline int xbox360_sort_transparent_back_to_front(float *depths, int *indices, int count) {
    if (!depths || !indices || count <= 0) return 0;
    for (int i = 0; i < count; ++i) indices[i] = i;
    for (int i = 1; i < count; ++i) {
        const int index = indices[i];
        const float depth = depths[index];
        int j = i - 1;
        while (j >= 0) {
            const int other = indices[j];
            const float other_depth = depths[other];
            if (!(other_depth < depth)) break;
            indices[j + 1] = other;
            --j;
        }
        indices[j + 1] = index;
    }
    return count;
}


/* Deterministic 3D value-noise turbulence force for CPU particles. The force
 * is bounded by strength and is stable for identical position/time inputs.
 * This is a building block for the remaining particle turbulence feature;
 * ParticlesMaterial turbulence properties are not yet wired into the renderer. */
static inline float xbox360_particle_noise3(int ix, int iy, int iz, int seed) {
    unsigned int h = (unsigned int)(ix * 73856093) ^ (unsigned int)(iy * 19349663) ^
            (unsigned int)(iz * 83492791) ^ (unsigned int)(seed * 2654435761u);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return (float)(h & 0x00FFFFFFu) / (float)0x01000000u;
}

static inline float xbox360_particle_value_noise(float x, float y, float z) {
    const int ix = (int)floorf(x);
    const int iy = (int)floorf(y);
    const int iz = (int)floorf(z);
    const float fx = x - (float)ix;
    const float fy = y - (float)iy;
    const float fz = z - (float)iz;
    float samples[2][2][2];
    for (int dz = 0; dz <= 1; ++dz)
        for (int dy = 0; dy <= 1; ++dy)
            for (int dx = 0; dx <= 1; ++dx)
                samples[dz][dy][dx] = xbox360_particle_noise3(ix + dx, iy + dy, iz + dz, 0);
    const float c00 = samples[0][0][0] + (samples[0][0][1] - samples[0][0][0]) * fx;
    const float c01 = samples[0][1][0] + (samples[0][1][1] - samples[0][1][0]) * fx;
    const float c10 = samples[1][0][0] + (samples[1][0][1] - samples[1][0][0]) * fx;
    const float c11 = samples[1][1][0] + (samples[1][1][1] - samples[1][1][0]) * fx;
    const float c0 = c00 + (c01 - c00) * fy;
    const float c1 = c10 + (c11 - c10) * fy;
    return c0 + (c1 - c0) * fz;
}

static inline void xbox360_particle_turbulence_force(const float position[3], float time,
        float noise_scale, float strength, float out[3]) {
    if (!position || !out) return;
    if (noise_scale != noise_scale || noise_scale <= 0.0f) noise_scale = 1.0f;
    if (strength != strength || strength < 0.0f) strength = 0.0f;
    if (time != time) time = 0.0f;
    const float x = position[0] * noise_scale + time * 0.37f;
    const float y = position[1] * noise_scale + time * 0.53f;
    const float z = position[2] * noise_scale + time * 0.71f;
    float force_x = xbox360_particle_value_noise(x, y, z) * 2.0f - 1.0f;
    float force_y = xbox360_particle_value_noise(x + 31.7f, y - 17.3f, z + 9.1f) * 2.0f - 1.0f;
    float force_z = xbox360_particle_value_noise(x - 11.1f, y + 23.9f, z - 5.7f) * 2.0f - 1.0f;
    out[0] = force_x * strength;
    out[1] = force_y * strength;
    out[2] = force_z * strength;
}

/* Resolve a multisampled RGBA8 pixel by averaging its samples. Used by the
 * render-target MSAA path; the CPU renderer still reports MSAA as unsupported
 * because no multisample storage is allocated, but the resolve math is
 * available and host-tested. */
static inline uint32_t xbox360_resolve_msaa_samples(const uint32_t *samples, int count) {
    if (!samples || count <= 0) return 0xFF000000u;
    if (count > 1024) count = 1024;
    unsigned int sums[4] = { 0u, 0u, 0u, 0u };
    int used = 0;
    for (int i = 0; i < count; ++i) {
        for (int channel = 0; channel < 4; ++channel)
            sums[channel] += (samples[i] >> (channel * 8)) & 255u;
        ++used;
    }
    if (used <= 0) return 0xFF000000u;
    uint32_t result = 0u;
    for (int channel = 0; channel < 4; ++channel) {
        unsigned int value = (sums[channel] + (unsigned int)(used / 2)) / (unsigned int)used;
        if (value > 255u) value = 255u;
        result |= value << (channel * 8);
    }
    return result;
}

/* Depth span of a transparent triangle and an overlap test for two spans.
 * These helpers support conservative transparent ordering diagnostics; the
 * renderer still uses the farthest-vertex depth key and is not exact for
 * intersecting or cyclic geometry. */
static inline void xbox360_transparent_triangle_depth_span(float d0, float d1, float d2,
        float *min_depth, float *max_depth) {
    if (d0 != d0) d0 = 0.0f;
    if (d1 != d1) d1 = 0.0f;
    if (d2 != d2) d2 = 0.0f;
    float minimum = d0;
    float maximum = d0;
    if (d1 < minimum) minimum = d1;
    if (d1 > maximum) maximum = d1;
    if (d2 < minimum) minimum = d2;
    if (d2 > maximum) maximum = d2;
    if (min_depth) *min_depth = minimum;
    if (max_depth) *max_depth = maximum;
}

static inline bool xbox360_transparent_triangles_overlap(float min_a, float max_a,
        float min_b, float max_b) {
    if (min_a != min_a || max_a != max_a || min_b != min_b || max_b != max_b) return false;
    if (min_a > max_a) { const float swap = min_a; min_a = max_a; max_a = swap; }
    if (min_b > max_b) { const float swap = min_b; min_b = max_b; max_b = swap; }
    return !(max_a < min_b || max_b < min_a);
}

/* Compute a grouping key for 2D canvas draw batching. Items with the same key
 * share a texture, blend mode and flags and may be batched without changing
 * Godot's painter order. The helper is a building block; the canvas still
 * dispatches commands in submission order. */
static inline uint64_t xbox360_canvas_batch_key(const void *texture, int blend_mode,
        uint32_t flags) {
    uint64_t key = (uint64_t)(uintptr_t)texture;
    key = key * 131u + (uint64_t)(blend_mode & 0xFF);
    key = key * 131u + (uint64_t)flags;
    return key;
}


/* Automatic CPU/GPU renderer selection. The GPU path is selected only when it
 * is supported, initialized, produces correct output and is measurably faster
 * than the CPU path by the requested margin. Hysteresis avoids changing the
 * active backend every frame. */
enum Xbox360RendererBackend {
    XBOX360_RENDERER_CPU = 0,
    XBOX360_RENDERER_GPU = 1
};

static inline const char *xbox360_renderer_backend_name(int backend) {
    return backend == XBOX360_RENDERER_GPU ? "gpu" : "cpu";
}

static inline float xbox360_gpu_speedup_ratio(float cpu_frame_ms, float gpu_frame_ms) {
    if (!(cpu_frame_ms > 0.0f) || !(gpu_frame_ms > 0.0f) ||
            cpu_frame_ms != cpu_frame_ms || gpu_frame_ms != gpu_frame_ms)
        return 0.0f;
    return cpu_frame_ms / gpu_frame_ms;
}

static inline int xbox360_select_renderer_backend(int gpu_supported, int gpu_initialized,
        int gpu_correct_output, float cpu_frame_ms, float gpu_frame_ms,
        float required_gpu_speedup, float switching_margin_percent,
        int current_backend) {
    if (!gpu_supported || !gpu_initialized || !gpu_correct_output)
        return XBOX360_RENDERER_CPU;
    if (!(cpu_frame_ms > 0.0f) || !(gpu_frame_ms > 0.0f) ||
            cpu_frame_ms != cpu_frame_ms || gpu_frame_ms != gpu_frame_ms)
        return current_backend == XBOX360_RENDERER_GPU ?
                XBOX360_RENDERER_GPU : XBOX360_RENDERER_CPU;
    if (required_gpu_speedup < 1.0f || required_gpu_speedup != required_gpu_speedup)
        required_gpu_speedup = 1.0f;
    if (switching_margin_percent < 0.0f || switching_margin_percent != switching_margin_percent)
        switching_margin_percent = 0.0f;
    if (current_backend == XBOX360_RENDERER_GPU) {
        const float stay_limit = cpu_frame_ms * (1.0f + switching_margin_percent / 100.0f);
        return gpu_frame_ms <= stay_limit ? XBOX360_RENDERER_GPU : XBOX360_RENDERER_CPU;
    }
    const float gpu_limit = cpu_frame_ms / required_gpu_speedup;
    return gpu_frame_ms <= gpu_limit ? XBOX360_RENDERER_GPU : XBOX360_RENDERER_CPU;
}

/* Xenos buffer/texture resource alignment helpers. */
static inline size_t xbox360_gpu_align_size(size_t size, size_t alignment) {
    if (alignment == 0) return size;
    const size_t remainder = size % alignment;
    return remainder == 0 ? size : size + alignment - remainder;
}

static inline size_t xbox360_gpu_texture_bytes(int width, int height, int bytes_per_pixel,
        int mip_levels) {
    if (width <= 0 || height <= 0 || bytes_per_pixel <= 0 || mip_levels <= 0)
        return 0;
    size_t total = 0;
    int level_width = width;
    int level_height = height;
    for (int level = 0; level < mip_levels; ++level) {
        const size_t level_bytes = (size_t)level_width * (size_t)level_height *
                (size_t)bytes_per_pixel;
        if (total > SIZE_MAX - level_bytes) return 0;
        total += level_bytes;
        if (level_width > 1) level_width /= 2;
        if (level_height > 1) level_height /= 2;
    }
    return total;
}

/* S3TC/BC1 block decoder. A 64-bit (8-byte) block decodes to a 4x4 RGBA8
 * tile. Transparent blocks (c0 <= c1) use alpha 0 for index 3. */
static inline void xbox360_decode_bc1_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    const uint16_t c0 = (uint16_t)block[0] | ((uint16_t)block[1] << 8);
    const uint16_t c1 = (uint16_t)block[2] | ((uint16_t)block[3] << 8);
    const uint32_t indices = (uint32_t)block[4] | ((uint32_t)block[5] << 8) |
            ((uint32_t)block[6] << 16) | ((uint32_t)block[7] << 24);
    uint8_t color[4][4];
    const uint8_t r0 = (uint8_t)(((c0 >> 11) & 31) * 255 / 31);
    const uint8_t g0 = (uint8_t)(((c0 >> 5) & 63) * 255 / 63);
    const uint8_t b0 = (uint8_t)((c0 & 31) * 255 / 31);
    const uint8_t r1 = (uint8_t)(((c1 >> 11) & 31) * 255 / 31);
    const uint8_t g1 = (uint8_t)(((c1 >> 5) & 63) * 255 / 63);
    const uint8_t b1 = (uint8_t)((c1 & 31) * 255 / 31);
    for (int channel = 0; channel < 3; ++channel) {
        color[0][channel] = channel == 0 ? r0 : (channel == 1 ? g0 : b0);
        color[1][channel] = channel == 0 ? r1 : (channel == 1 ? g1 : b1);
    }
    color[0][3] = 255;
    color[1][3] = 255;
    if (c0 > c1) {
        for (int channel = 0; channel < 3; ++channel) {
            color[2][channel] = (uint8_t)((2 * color[0][channel] + color[1][channel]) / 3);
            color[3][channel] = (uint8_t)((color[0][channel] + 2 * color[1][channel]) / 3);
        }
        color[2][3] = 255;
        color[3][3] = 255;
    } else {
        for (int channel = 0; channel < 3; ++channel) {
            color[2][channel] = (uint8_t)((color[0][channel] + color[1][channel]) / 2);
            color[3][channel] = 0;
        }
        color[2][3] = 255;
        color[3][3] = 0;
    }
    for (int y = 0; y < 4; ++y) {
        uint8_t *row = rgba + (size_t)y * (size_t)stride_bytes;
        for (int x = 0; x < 4; ++x) {
            const int index = (indices >> ((y * 4 + x) * 2)) & 3;
            for (int channel = 0; channel < 4; ++channel)
                row[x * 4 + channel] = color[index][channel];
        }
    }
}

static inline bool xbox360_decode_bc1_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_bc1_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

/* S3TC/BC2 (DXT3) block decoder. The first 8 bytes contain one 4-bit alpha
 * value per texel; the second 8 bytes are a BC1 colour block. */
static inline void xbox360_decode_bc2_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    uint64_t alpha_bits = 0;
    for (int i = 0; i < 8; ++i) alpha_bits |= (uint64_t)block[i] << (i * 8);
    uint8_t color_pixels[4 * 4 * 4];
    xbox360_decode_bc1_block(block + 8, color_pixels, 16);
    for (int i = 0; i < 16; ++i) {
        const uint8_t alpha_nibble = (uint8_t)((alpha_bits >> (i * 4)) & 0x0Fu);
        color_pixels[i * 4 + 3] = (uint8_t)(alpha_nibble * 17u);
    }
    for (int y = 0; y < 4; ++y) {
        uint8_t *row = rgba + (size_t)y * (size_t)stride_bytes;
        const uint8_t *source_row = color_pixels + (size_t)y * 16u;
        memcpy(row, source_row, 16);
    }
}

static inline bool xbox360_decode_bc2_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_bc2_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

/* S3TC/BC3 (DXT5) block decoder. The first 8 bytes are an alpha block with
 * two 8-bit endpoints and 3-bit indices; the second 8 bytes are BC1 colour. */
static inline void xbox360_decode_bc3_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    const uint8_t alpha0 = block[0];
    const uint8_t alpha1 = block[1];
    uint64_t code = 0;
    for (int i = 0; i < 6; ++i) code |= (uint64_t)block[2 + i] << (i * 8);
    uint8_t levels[8];
    levels[0] = alpha0;
    levels[1] = alpha1;
    if (alpha0 > alpha1) {
        for (int i = 2; i <= 7; ++i)
            levels[i] = (uint8_t)(((8 - i) * alpha0 + (i - 1) * alpha1 + 3) / 7);
    } else {
        for (int i = 2; i <= 5; ++i)
            levels[i] = (uint8_t)(((6 - i) * alpha0 + (i - 1) * alpha1 + 2) / 5);
        levels[6] = 0;
        levels[7] = 255;
    }
    uint8_t alphas[16];
    for (int i = 0; i < 16; ++i) {
        const uint8_t index = (uint8_t)((code >> (i * 3)) & 7u);
        alphas[i] = levels[index];
    }
    uint8_t color_pixels[4 * 4 * 4];
    xbox360_decode_bc1_block(block + 8, color_pixels, 16);
    for (int i = 0; i < 16; ++i) color_pixels[i * 4 + 3] = alphas[i];
    for (int y = 0; y < 4; ++y) {
        uint8_t *row = rgba + (size_t)y * (size_t)stride_bytes;
        const uint8_t *source_row = color_pixels + (size_t)y * 16u;
        memcpy(row, source_row, 16);
    }
}

static inline bool xbox360_decode_bc3_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_bc3_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

/* S3TC/BC4 (RGTC R) block decoder. One 8-byte block stores one channel using
 * the same endpoint/index scheme as the BC3 alpha block. RGB are set to the
 * decoded value and alpha is kept opaque. */
static inline void xbox360_decode_bc4_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    const uint8_t v0 = block[0];
    const uint8_t v1 = block[1];
    uint64_t code = 0;
    for (int i = 0; i < 6; ++i) code |= (uint64_t)block[2 + i] << (i * 8);
    uint8_t levels[8];
    levels[0] = v0;
    levels[1] = v1;
    if (v0 > v1) {
        for (int i = 2; i <= 7; ++i)
            levels[i] = (uint8_t)(((8 - i) * v0 + (i - 1) * v1 + 3) / 7);
    } else {
        for (int i = 2; i <= 5; ++i)
            levels[i] = (uint8_t)(((6 - i) * v0 + (i - 1) * v1 + 2) / 5);
        levels[6] = 0;
        levels[7] = 255;
    }
    for (int y = 0; y < 4; ++y) {
        uint8_t *row = rgba + (size_t)y * (size_t)stride_bytes;
        for (int x = 0; x < 4; ++x) {
            const uint8_t index = (uint8_t)((code >> ((y * 4 + x) * 3)) & 7u);
            const uint8_t value = levels[index];
            row[x * 4 + 0] = value;
            row[x * 4 + 1] = value;
            row[x * 4 + 2] = value;
            row[x * 4 + 3] = 255;
        }
    }
}

static inline bool xbox360_decode_bc4_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_bc4_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

/* S3TC/BC5 (RGTC RG) block decoder. Two consecutive BC4 blocks store the
 * red and green channels; blue is set to zero and alpha is opaque. */
static inline void xbox360_decode_bc5_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    uint8_t red_pixels[4 * 4 * 4];
    uint8_t green_pixels[4 * 4 * 4];
    xbox360_decode_bc4_block(block, red_pixels, 16);
    xbox360_decode_bc4_block(block + 8, green_pixels, 16);
    for (int y = 0; y < 4; ++y) {
        uint8_t *row = rgba + (size_t)y * (size_t)stride_bytes;
        for (int x = 0; x < 4; ++x) {
            row[x * 4 + 0] = red_pixels[((size_t)y * 4 + (size_t)x) * 4];
            row[x * 4 + 1] = green_pixels[((size_t)y * 4 + (size_t)x) * 4];
            row[x * 4 + 2] = 0;
            row[x * 4 + 3] = 255;
        }
    }
}

static inline bool xbox360_decode_bc5_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_bc5_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}


/* ETC1 RGB block decoder. An 8-byte block decodes to a 4x4 RGB tile; alpha is
 * kept opaque because ETC1 stores colour only. */
static inline void xbox360_decode_etc1_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    static const int modifier_table[8][4] = {
        { 2, 8, -2, -8 }, { 5, 17, -5, -17 }, { 9, 29, -9, -29 },
        { 13, 42, -13, -42 }, { 18, 60, -18, -60 }, { 24, 80, -24, -80 },
        { 33, 106, -33, -106 }, { 47, 183, -47, -183 }
    };
    static const int lookup[8] = { 0, 1, 2, 3, -4, -3, -2, -1 };
    const uint32_t base = ((uint32_t)block[0] << 24) | ((uint32_t)block[1] << 16) |
            ((uint32_t)block[2] << 8) | (uint32_t)block[3];
    const uint32_t pixels = ((uint32_t)block[4] << 24) | ((uint32_t)block[5] << 16) |
            ((uint32_t)block[6] << 8) | (uint32_t)block[7];
    const int diff = (base & 2u) ? 1 : 0;
    const int flip = (base & 1u) ? 1 : 0;
    const int cw1 = (base >> 5) & 7;
    const int cw2 = (base >> 2) & 7;
    int r1 = 0, r2 = 0, g1 = 0, g2 = 0, b1 = 0, b2 = 0;
    if (diff) {
        const int r1_5 = (base >> 27) & 31;
        const int dr2 = (base >> 24) & 7;
        const int g1_5 = (base >> 19) & 31;
        const int dg2 = (base >> 16) & 7;
        const int b1_5 = (base >> 11) & 31;
        const int db2 = (base >> 8) & 7;
        r1 = (r1_5 << 3) | (r1_5 >> 2);
        int r2_5 = (r1_5 + lookup[dr2]) & 31;
        r2 = (r2_5 << 3) | (r2_5 >> 2);
        g1 = (g1_5 << 3) | (g1_5 >> 2);
        int g2_5 = (g1_5 + lookup[dg2]) & 31;
        g2 = (g2_5 << 3) | (g2_5 >> 2);
        b1 = (b1_5 << 3) | (b1_5 >> 2);
        int b2_5 = (b1_5 + lookup[db2]) & 31;
        b2 = (b2_5 << 3) | (b2_5 >> 2);
    } else {
        r1 = (((base >> 28) & 15) << 4) | ((base >> 28) & 15);
        r2 = (((base >> 24) & 15) << 4) | ((base >> 24) & 15);
        g1 = (((base >> 20) & 15) << 4) | ((base >> 20) & 15);
        g2 = (((base >> 16) & 15) << 4) | ((base >> 16) & 15);
        b1 = (((base >> 12) & 15) << 4) | ((base >> 12) & 15);
        b2 = (((base >> 8) & 15) << 4) | ((base >> 8) & 15);
    }
    for (int index = 0; index < 8; ++index) {
        int x = flip ? (index >> 1) : (index >> 2);
        int y = flip ? (index & 1) : (index & 3);
        int k = y + x * 4;
        int delta = modifier_table[cw1][( (pixels >> k) & 1u) | (((pixels >> (k + 15)) & 2u))];
        int rr = r1 + delta;
        int gg = g1 + delta;
        int bb = b1 + delta;
        if (rr < 0) rr = 0;
        if (rr > 255) rr = 255;
        if (gg < 0) gg = 0;
        if (gg > 255) gg = 255;
        if (bb < 0) bb = 0;
        if (bb > 255) bb = 255;
        uint8_t *out = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
        out[0] = (uint8_t)rr;
        out[1] = (uint8_t)gg;
        out[2] = (uint8_t)bb;
        out[3] = 255;
    }
    for (int index = 0; index < 8; ++index) {
        int x = flip ? (index >> 1) : (index >> 2) + 2;
        int y = flip ? (index & 1) + 2 : (index & 3);
        int k = y + x * 4;
        int delta = modifier_table[cw2][( (pixels >> k) & 1u) | (((pixels >> (k + 15)) & 2u))];
        int rr = r2 + delta;
        int gg = g2 + delta;
        int bb = b2 + delta;
        if (rr < 0) rr = 0;
        if (rr > 255) rr = 255;
        if (gg < 0) gg = 0;
        if (gg > 255) gg = 255;
        if (bb < 0) bb = 0;
        if (bb > 255) bb = 255;
        uint8_t *out = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
        out[0] = (uint8_t)rr;
        out[1] = (uint8_t)gg;
        out[2] = (uint8_t)bb;
        out[3] = 255;
    }
}

static inline bool xbox360_decode_etc1_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_etc1_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}


static inline void xbox360_decode_etc2_rgb8_block_ex(const uint8_t *block, uint8_t *rgba,
        int stride_bytes, int punchthrough) {
    if (!block || !rgba || stride_bytes < 16) return;

    unsigned long long bits = 0;
    for (int i = 0; i < 8; ++i) bits = (bits << 8) | block[i];

    auto clamp255 = [](int value) { return value < 0 ? 0 : (value > 255 ? 255 : value); };
    auto extend_sign = [](int value, int bits) { return (value << (32 - bits)) >> (32 - bits); };

    const int diff_bit = (bits & 0x200000000ull) != 0;
    int r0 = 0, g0 = 0, b0 = 0, r1 = 0, g1 = 0, b1 = 0;
    int new_mode = 0;

    if (!diff_bit) {
        r0 = (int)((bits >> 60) & 0xF); r1 = (int)((bits >> 56) & 0xF);
        g0 = (int)((bits >> 52) & 0xF); g1 = (int)((bits >> 48) & 0xF);
        b0 = (int)((bits >> 44) & 0xF); b1 = (int)((bits >> 40) & 0xF);
        r0 = (r0 << 4) | r0; g0 = (g0 << 4) | g0; b0 = (b0 << 4) | b0;
        r1 = (r1 << 4) | r1; g1 = (g1 << 4) | g1; b1 = (b1 << 4) | b1;
    } else {
        r0 = (int)((bits >> 59) & 0x1F);
        r1 = r0 + extend_sign((int)((bits >> 56) & 0x7), 3);
        g0 = (int)((bits >> 51) & 0x1F);
        g1 = g0 + extend_sign((int)((bits >> 48) & 0x7), 3);
        b0 = (int)((bits >> 43) & 0x1F);
        b1 = b0 + extend_sign((int)((bits >> 40) & 0x7), 3);
        if (r1 < 0 || r1 > 31) new_mode = 1;
        else if (g1 < 0 || g1 > 31) new_mode = 2;
        else if (b1 < 0 || b1 > 31) new_mode = 3;
        else {
            r0 = (r0 << 3) | (r0 >> 2); g0 = (g0 << 3) | (g0 >> 2); b0 = (b0 << 3) | (b0 >> 2);
            r1 = (r1 << 3) | (r1 >> 2); g1 = (g1 << 3) | (g1 >> 2); b1 = (b1 << 3) | (b1 >> 2);
        }
    }

    if (new_mode == 0) {
        static const int opaque_mods[8][4] = {
            { 2, 8, -2, -8 }, { 5, 17, -5, -17 }, { 9, 29, -9, -29 },
            { 13, 42, -13, -42 }, { 18, 60, -18, -60 }, { 24, 80, -24, -80 },
            { 33, 106, -33, -106 }, { 47, 183, -47, -183 }
        };
        const int flip = (bits & 0x100000000ull) != 0;
        const int cw0 = (int)((bits >> 37) & 0x7);
        const int cw1 = (int)((bits >> 34) & 0x7);
        for (int i = 0; i < 2; ++i) {
            for (int j = 0; j < 4; ++j) {
                int x0 = flip ? i : j;
                int y0 = flip ? j : i;
                int x1 = flip ? (i + 2) : j;
                int y1 = flip ? j : (i + 2);

                int m = x0 + y0 * 4;
                int idx = (int)((((bits >> (m + 16)) & 1) << 1) | ((bits >> m) & 1));
                m = x0 * stride_bytes + y0 * 4;
                rgba[m + 0] = (uint8_t)clamp255(r0 + opaque_mods[cw0][idx]);
                rgba[m + 1] = (uint8_t)clamp255(g0 + opaque_mods[cw0][idx]);
                rgba[m + 2] = (uint8_t)clamp255(b0 + opaque_mods[cw0][idx]);
                rgba[m + 3] = (uint8_t)((punchthrough && idx == 2) ? 0 : 255);

                m = x1 + y1 * 4;
                idx = (int)((((bits >> (m + 16)) & 1) << 1) | ((bits >> m) & 1));
                m = x1 * stride_bytes + y1 * 4;
                rgba[m + 0] = (uint8_t)clamp255(r1 + opaque_mods[cw1][idx]);
                rgba[m + 1] = (uint8_t)clamp255(g1 + opaque_mods[cw1][idx]);
                rgba[m + 2] = (uint8_t)clamp255(b1 + opaque_mods[cw1][idx]);
                rgba[m + 3] = (uint8_t)((punchthrough && idx == 2) ? 0 : 255);
            }
        }
    } else if (new_mode < 3) {
        int mode = new_mode; // 1 T, 2 H
        int ra, rb, ga, gb, ba, bb, da, db, dist;
        int pr[4], pg[4], pb[4];
        if (mode == 1) {
            ra = (int)((bits >> 59) & 0x3); rb = (int)((bits >> 56) & 0x3);
            ga = (int)((bits >> 52) & 0xF); ba = (int)((bits >> 48) & 0xF);
            int r1v = (int)((bits >> 44) & 0xF); int g1v = (int)((bits >> 40) & 0xF); int b1v = (int)((bits >> 36) & 0xF);
            da = (int)((bits >> 34) & 0x3); db = (int)((bits >> 32) & 0x1);
            r0 = (ra << 2) | rb;
            g0 = ga; b0 = ba;
            r1 = r1v; g1 = g1v; b1 = b1v;
            r0 = (r0 << 4) | r0; g0 = (g0 << 4) | g0; b0 = (b0 << 4) | b0;
            r1 = (r1 << 4) | r1; g1 = (g1 << 4) | g1; b1 = (b1 << 4) | b1;
            dist = (da << 1) | db;
            static const int dt[8] = { 3, 6, 11, 16, 23, 32, 41, 64 };
            dist = dt[dist];
            pr[0] = r0; pg[0] = g0; pb[0] = b0;
            pr[2] = r1; pg[2] = g1; pb[2] = b1;
            pr[1] = clamp255(r1 + dist); pg[1] = clamp255(g1 + dist); pb[1] = clamp255(b1 + dist);
            pr[3] = clamp255(r1 - dist); pg[3] = clamp255(g1 - dist); pb[3] = clamp255(b1 - dist);
        } else {
            r0 = (int)((bits >> 59) & 0xF);
            ga = (int)((bits >> 56) & 0x7); gb = (int)((bits >> 52) & 0x1);
            ba = (int)((bits >> 51) & 0x1); bb = (int)((bits >> 47) & 0x7);
            r1 = (int)((bits >> 43) & 0xF); g1 = (int)((bits >> 39) & 0xF); b1 = (int)((bits >> 35) & 0xF);
            da = (int)((bits >> 34) & 0x1); db = (int)((bits >> 32) & 0x1);
            g0 = (ga << 1) | gb;
            b0 = (ba << 3) | bb;
            r0 = (r0 << 4) | r0; g0 = (g0 << 4) | g0; b0 = (b0 << 4) | b0;
            r1 = (r1 << 4) | r1; g1 = (g1 << 4) | g1; b1 = (b1 << 4) | b1;
            int cmp0 = (r0 << 16) | (g0 << 8) | b0;
            int cmp1 = (r1 << 16) | (g1 << 8) | b1;
            dist = (cmp0 >= cmp1) ? 1 : 0;
            static const int dt[8] = { 3, 6, 11, 16, 23, 32, 41, 64 };
            dist |= (da << 2) | (db << 1);
            dist = dt[dist];
            pr[0] = clamp255(r0 + dist); pg[0] = clamp255(g0 + dist); pb[0] = clamp255(b0 + dist);
            pr[1] = clamp255(r0 - dist); pg[1] = clamp255(g0 - dist); pb[1] = clamp255(b0 - dist);
            pr[2] = clamp255(r1 + dist); pg[2] = clamp255(g1 + dist); pb[2] = clamp255(b1 + dist);
            pr[3] = clamp255(r1 - dist); pg[3] = clamp255(g1 - dist); pb[3] = clamp255(b1 - dist);
        }
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                int k = i + j * 4;
                int idx = (int)((((bits >> (k + 16)) & 1) << 1) | ((bits >> k) & 1));
                uint8_t *p = rgba + (size_t)i * (size_t)stride_bytes + (size_t)j * 4;
                p[0] = (uint8_t)pr[idx];
                p[1] = (uint8_t)pg[idx];
                p[2] = (uint8_t)pb[idx];
                p[3] = (uint8_t)((punchthrough && idx == 2) ? 0 : 255);
            }
        }
    } else {
        int RO = (int)((block[0] & 0x7E) >> 1);
        int GO = ((block[0] & 0x01) << 6) | ((block[1] & 0x7E) >> 1);
        int BO = ((block[1] & 0x01) << 5) | (block[2] & 0x18) | ((block[2] & 0x03) << 1) | ((block[3] & 0x80) >> 7);
        int RH = ((block[3] & 0x7B) >> 1) | (block[3] & 0x01);
        int GH = (block[4] & 0xFE) >> 1;
        int BH = ((block[4] & 0x01) << 5) | ((block[5] & 0xF8) >> 3);
        int RV = ((block[5] & 0x07) << 3) | ((block[6] & 0xE0) >> 5);
        int GV = ((block[6] & 0x1F) << 2) | ((block[7] & 0xC0) >> 6);
        int BV = block[7] & 0x3F;

        RO = (RO << 2) | ((RO & 0x30) >> 4);
        GO = (GO << 1) | ((GO & 0x40) >> 6);
        BO = (BO << 2) | ((BO & 0x30) >> 4);
        RH = (RH << 2) | ((RH & 0x30) >> 4);
        GH = (GH << 1) | ((GH & 0x40) >> 6);
        BH = (BH << 2) | ((BH & 0x30) >> 4);
        RV = (RV << 2) | ((RV & 0x30) >> 4);
        GV = (GV << 1) | ((GV & 0x40) >> 6);
        BV = (BV << 2) | ((BV & 0x30) >> 4);

        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                int r = clamp255((x * (RH - RO) + y * (RV - RO) + (RO << 2) + 2) >> 2);
                int g = clamp255((x * (GH - GO) + y * (GV - GO) + (GO << 2) + 2) >> 2);
                int b = clamp255((x * (BH - BO) + y * (BV - BO) + (BO << 2) + 2) >> 2);
                uint8_t *p = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
                p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b; p[3] = 255;
            }
        }
    }
}

static inline void xbox360_decode_etc2_rgb8_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    xbox360_decode_etc2_rgb8_block_ex(block, rgba, stride_bytes, 0);
}

static inline void xbox360_decode_etc2_rgb8a1_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    xbox360_decode_etc2_rgb8_block_ex(block, rgba, stride_bytes, 1);
}

static inline bool xbox360_decode_etc2_rgb8_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_etc2_rgb8_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

static inline bool xbox360_decode_etc2_rgb8a1_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_etc2_rgb8a1_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}


static inline void xbox360_decode_eac_alpha8_block(const uint8_t *block, uint8_t *alpha,
        int stride_bytes) {
    if (!block || !alpha || stride_bytes < 4) return;
    unsigned long long bits = 0;
    for (int i = 0; i < 8; ++i) bits = (bits << 8) | block[i];
    static const signed char modifier_table[16][8] = {
        { -3, -6,  -9, -15, 2, 5, 8, 14 }, { -3, -7, -10, -13, 2, 6, 9, 12 },
        { -2, -5,  -8, -13, 1, 4, 7, 12 }, { -2, -4,  -6, -13, 1, 3, 5, 12 },
        { -3, -6,  -8, -12, 2, 5, 7, 11 }, { -3, -7,  -9, -11, 2, 6, 8, 10 },
        { -4, -7,  -8, -11, 3, 6, 7, 10 }, { -3, -5,  -8, -11, 2, 4, 7, 10 },
        { -2, -6,  -8, -10, 1, 5, 7,  9 }, { -2, -5,  -8, -10, 1, 4, 7,  9 },
        { -2, -4,  -8, -10, 1, 3, 7,  9 }, { -2, -5,  -7, -10, 1, 4, 6,  9 },
        { -3, -4,  -7, -10, 2, 3, 6,  9 }, { -1, -2,  -3, -10, 0, 1, 2,  9 },
        { -4, -6,  -8,  -9, 3, 5, 7,  8 }, { -3, -5,  -7,  -9, 2, 4, 6,  8 }
    };
    const int base = (int)((bits >> 56) & 0xFF);
    const int mult = (int)((bits >> 52) & 0xF);
    const int table_index = (int)((bits >> 48) & 0xF);
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const int idx = (int)((bits >> ((15 - (j * 4 + i)) * 3)) & 0x7);
            const int modifier = modifier_table[table_index][idx];
            int value = base + (modifier * mult);
            if (value < 0) value = 0;
            if (value > 255) value = 255;
            alpha[i * stride_bytes + j] = (uint8_t)value;
        }
    }
}

static inline void xbox360_decode_etc2_rgba8_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    uint8_t alpha[4 * 4];
    xbox360_decode_eac_alpha8_block(block, alpha, 4);
    uint8_t color[4 * 4 * 4];
    xbox360_decode_etc2_rgb8_block(block + 8, color, 16);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            uint8_t *p = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
            const uint8_t *c = color + ((size_t)y * 4 + (size_t)x) * 4;
            p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; p[3] = alpha[y * 4 + x];
        }
    }
}

static inline void xbox360_decode_eac_r11_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    unsigned long long bits = 0;
    for (int i = 0; i < 8; ++i) bits = (bits << 8) | block[i];
    static const signed char modifier_table[16][8] = {
        { -3, -6,  -9, -15, 2, 5, 8, 14 }, { -3, -7, -10, -13, 2, 6, 9, 12 },
        { -2, -5,  -8, -13, 1, 4, 7, 12 }, { -2, -4,  -6, -13, 1, 3, 5, 12 },
        { -3, -6,  -8, -12, 2, 5, 7, 11 }, { -3, -7,  -9, -11, 2, 6, 8, 10 },
        { -4, -7,  -8, -11, 3, 6, 7, 10 }, { -3, -5,  -8, -11, 2, 4, 7, 10 },
        { -2, -6,  -8, -10, 1, 5, 7,  9 }, { -2, -5,  -8, -10, 1, 4, 7,  9 },
        { -2, -4,  -8, -10, 1, 3, 7,  9 }, { -2, -5,  -7, -10, 1, 4, 6,  9 },
        { -3, -4,  -7, -10, 2, 3, 6,  9 }, { -1, -2,  -3, -10, 0, 1, 2,  9 },
        { -4, -6,  -8,  -9, 3, 5, 7,  8 }, { -3, -5,  -7,  -9, 2, 4, 6,  8 }
    };
    const int base = (int)((bits >> 56) & 0xFF);
    const int mult = (int)((bits >> 52) & 0xF);
    const int table_index = (int)((bits >> 48) & 0xF);
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const int idx = (int)((bits >> ((15 - (j * 4 + i)) * 3)) & 0x7);
            const int modifier = modifier_table[table_index][idx];
            int k = (base * 8 + 4) + (modifier * (mult ? mult * 8 : 1));
            if (k < 0) k = 0;
            if (k > 2047) k = 2047;
            const int value8 = k >> 3;
            uint8_t *p = rgba + (size_t)i * (size_t)stride_bytes + (size_t)j * 4;
            p[0] = (uint8_t)value8; p[1] = 0; p[2] = 0; p[3] = 255;
        }
    }
}

static inline void xbox360_decode_eac_rg11_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    // First half R, second half G.
    uint8_t rtmp[4 * 4 * 4];
    uint8_t gtmp[4 * 4 * 4];
    // Decode each 8-byte EAC block into a temporary RGBA buffer, then combine.
    // Reuse r11 decoder by copying into temp buffers.
    xbox360_decode_eac_r11_block(block, rtmp, 16);
    xbox360_decode_eac_r11_block(block + 8, gtmp, 16);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            uint8_t *p = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
            p[0] = rtmp[((size_t)y * 4 + (size_t)x) * 4 + 0];
            p[1] = gtmp[((size_t)y * 4 + (size_t)x) * 4 + 0];
            p[2] = 0;
            p[3] = 255;
        }
    }
}

static inline bool xbox360_decode_etc2_rgba8_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_etc2_rgba8_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}


static inline bool xbox360_decode_eac_r11_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_eac_r11_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

static inline bool xbox360_decode_eac_rg11_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_eac_rg11_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}


/* EAC signed R11 (ETC2_R11S) block decoder. Base value is signed; the
 * modifier/multiplier logic matches unsigned EAC, but the result is a
 * signed 11-bit value remapped to 0..255 for RGBA8 storage. */
static inline void xbox360_decode_eac_r11s_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    unsigned long long bits = 0;
    for (int i = 0; i < 8; ++i) bits = (bits << 8) | block[i];
    static const signed char modifier_table[16][8] = {
        { -3, -6,  -9, -15, 2, 5, 8, 14 }, { -3, -7, -10, -13, 2, 6, 9, 12 },
        { -2, -5,  -8, -13, 1, 4, 7, 12 }, { -2, -4,  -6, -13, 1, 3, 5, 12 },
        { -3, -6,  -8, -12, 2, 5, 7, 11 }, { -3, -7,  -9, -11, 2, 6, 8, 10 },
        { -4, -7,  -8, -11, 3, 6, 7, 10 }, { -3, -5,  -8, -11, 2, 4, 7, 10 },
        { -2, -6,  -8, -10, 1, 5, 7,  9 }, { -2, -5,  -8, -10, 1, 4, 7,  9 },
        { -2, -4,  -8, -10, 1, 3, 7,  9 }, { -2, -5,  -7, -10, 1, 4, 6,  9 },
        { -3, -4,  -7, -10, 2, 3, 6,  9 }, { -1, -2,  -3, -10, 0, 1, 2,  9 },
        { -4, -6,  -8,  -9, 3, 5, 7,  8 }, { -3, -5,  -7,  -9, 2, 4, 6,  8 }
    };
    const int base = (signed char)((bits >> 56) & 0xFF);
    const int mult = (int)((bits >> 52) & 0xF);
    const int table_index = (int)((bits >> 48) & 0xF);
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            const int idx = (int)((bits >> ((15 - (j * 4 + i)) * 3)) & 0x7);
            const int modifier = modifier_table[table_index][idx];
            int k = (base * 8 + 4) + (modifier * (mult ? mult * 8 : 1));
            if (k < -1023) k = -1023;
            if (k > 1023) k = 1023;
            const int value8 = (k >> 3) + 128;
            int v = value8;
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            uint8_t *p = rgba + (size_t)i * (size_t)stride_bytes + (size_t)j * 4;
            p[0] = (uint8_t)v; p[1] = 0; p[2] = 0; p[3] = 255;
        }
    }
}

static inline void xbox360_decode_eac_rg11s_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    uint8_t rtmp[4 * 4 * 4];
    uint8_t gtmp[4 * 4 * 4];
    xbox360_decode_eac_r11s_block(block, rtmp, 16);
    xbox360_decode_eac_r11s_block(block + 8, gtmp, 16);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            uint8_t *p = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
            p[0] = rtmp[((size_t)y * 4 + (size_t)x) * 4 + 0];
            p[1] = gtmp[((size_t)y * 4 + (size_t)x) * 4 + 0];
            p[2] = 0;
            p[3] = 255;
        }
    }
}

static inline bool xbox360_decode_eac_r11s_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_eac_r11s_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

static inline bool xbox360_decode_eac_rg11s_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_eac_rg11s_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

/* BC7 (BPTC_RGBA) block/image decoders via the vendored bcdec header. */
static inline void xbox360_decode_bc7_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    uint8_t tmp[4 * 4 * 4];
    bcdec_bc7(block, tmp, 16);
    for (int y = 0; y < 4; ++y)
        memcpy(rgba + (size_t)y * (size_t)stride_bytes, tmp + (size_t)y * 16, 16);
}

static inline bool xbox360_decode_bc7_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_bc7_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

/* BC6H (BPTC_RGBF/RGBFU) block/image decoders: decode to float RGB, then
 * clamp to [0,1] and convert to 8-bit RGBA (alpha opaque). */
static inline void xbox360_decode_bc6h_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes, int is_signed) {
    if (!block || !rgba || stride_bytes < 16) return;
    float tmp[4 * 4 * 3];
    bcdec_bc6h_float(block, tmp, 12, is_signed);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            float r = tmp[((size_t)y * 4 + (size_t)x) * 3 + 0];
            float g = tmp[((size_t)y * 4 + (size_t)x) * 3 + 1];
            float b = tmp[((size_t)y * 4 + (size_t)x) * 3 + 2];
            if (r < 0.0f) r = 0.0f;
            if (r > 1.0f) r = 1.0f;
            if (g < 0.0f) g = 0.0f;
            if (g > 1.0f) g = 1.0f;
            if (b < 0.0f) b = 0.0f;
            if (b > 1.0f) b = 1.0f;
            uint8_t *p = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
            p[0] = (uint8_t)(r * 255.0f + 0.5f);
            p[1] = (uint8_t)(g * 255.0f + 0.5f);
            p[2] = (uint8_t)(b * 255.0f + 0.5f);
            p[3] = 255;
        }
    }
}

static inline bool xbox360_decode_bc6h_image(const uint8_t *source, int width, int height,
        uint8_t *destination, int is_signed) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t block_pixels[4 * 4 * 4];
            xbox360_decode_bc6h_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    block_pixels, 16, is_signed);
            for (int y = 0; y < 4; ++y) {
                const int image_y = by * 4 + y;
                if (image_y >= height) break;
                for (int x = 0; x < 4; ++x) {
                    const int image_x = bx * 4 + x;
                    if (image_x >= width) break;
                    for (int channel = 0; channel < 4; ++channel)
                        destination[((size_t)image_y * (size_t)width + (size_t)image_x) * 4 + channel] =
                                block_pixels[((size_t)y * 4 + (size_t)x) * 4 + channel];
                }
            }
        }
    }
    return true;
}

/* Particle attractor force: pulls a particle toward an attractor position with
 * a strength that falls off linearly to zero at the attractor radius. */
static inline void xbox360_particle_attractor_force(const float *position,
        const float *attractor, float strength, float radius, float *force) {
    if (!position || !attractor || !force) return;
    float dx = attractor[0] - position[0];
    float dy = attractor[1] - position[1];
    float dz = attractor[2] - position[2];
    float dist = sqrtf(dx*dx + dy*dy + dz*dz);
    if (dist <= 0.0f || radius <= 0.0f) { force[0]=force[1]=force[2]=0.0f; return; }
    if (dist > radius) { force[0]=force[1]=force[2]=0.0f; return; }
    float falloff = 1.0f - dist / radius;
    float inv = 1.0f / dist;
    force[0] = dx * inv * strength * falloff;
    force[1] = dy * inv * strength * falloff;
    force[2] = dz * inv * strength * falloff;
}

/* Particle collision response: reflect velocity across a surface normal with
 * restitution, preserving tangential component. */
static inline void xbox360_particle_collision_response(const float *velocity,
        const float *normal, float restitution, float *result) {
    if (!velocity || !normal || !result) return;
    float dot = velocity[0]*normal[0] + velocity[1]*normal[1] + velocity[2]*normal[2];
    if (dot >= 0.0f) { result[0]=velocity[0]; result[1]=velocity[1]; result[2]=velocity[2]; return; }
    float r = restitution < 0.0f ? 0.0f : (restitution > 1.0f ? 1.0f : restitution);
    result[0] = velocity[0] - (1.0f + r) * dot * normal[0];
    result[1] = velocity[1] - (1.0f + r) * dot * normal[1];
    result[2] = velocity[2] - (1.0f + r) * dot * normal[2];
}

/* Particle trail alpha: fades a trail segment from full alpha at birth to
 * zero at end of life, with an optional fade curve exponent. */
static inline float xbox360_particle_trail_alpha(float age, float lifetime, float fade) {
    if (lifetime <= 0.0f) return 0.0f;
    float t = age / lifetime;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float a = 1.0f - t;
    if (fade > 0.0f) {
        float p = a;
        for (int i = 1; i < (int)fade && i < 8; ++i) p *= a;
        a = p;
    }
    return a;
}

/* Sub-emitter spawn count: scales parent particle count by a ratio, clamped
 * to a maximum. */
static inline int xbox360_sub_emitter_spawn_count(int parent_count, float ratio, int max_count) {
    if (parent_count <= 0 || ratio <= 0.0f) return 0;
    int n = (int)((float)parent_count * ratio + 0.5f);
    if (n < 0) n = 0;
    if (max_count >= 0 && n > max_count) n = max_count;
    return n;
}

/* Shadow depth comparison: returns true when fragment is not in shadow. */
static inline int xbox360_shadow_depth_compare(float fragment_depth, float shadow_depth, float bias) {
    if (fragment_depth < 0.0f) return 1;
    return (fragment_depth - bias) <= shadow_depth ? 1 : 0;
}

/* CPU directional shadow map size (square, one float per texel). */
enum { XBOX360_SHADOW_MAP_SIZE = 512 };

/* CPU directional shadow map. Points are projected onto three orthonormal
 * light axes fitted to the camera frustum; the depth map stores the nearest
 * normalized light-space depth (0 nearest the light, 1 unoccluded). */
struct Xbox360ShadowMap {
    const float *depths;
    int size;
    float axes[3][3];
    float center[3];
    float inv_extent[3];
    float bias;
    Xbox360ShadowMap() : depths(0), size(0), bias(0.004f) {
        for (int i = 0; i < 3; ++i) {
            center[i] = 0.0f;
            inv_extent[i] = 0.0f;
            for (int j = 0; j < 3; ++j) axes[i][j] = (i == j) ? 1.0f : 0.0f;
        }
    }
};

/* Build orthonormal light axes from the direction rays travel (Godot light
 * -Z) and a reference up vector, with a deterministic fallback when parallel. */
static inline void xbox360_shadow_build_axes(const float light_direction[3],
        const float reference_up[3], float axes[3][3]) {
    if (!axes) return;
    float dir[3] = { 0.0f, 0.0f, 1.0f };
    if (light_direction) {
        const float len = sqrtf(light_direction[0] * light_direction[0] +
                light_direction[1] * light_direction[1] +
                light_direction[2] * light_direction[2]);
        if (len > 1.0e-6f && len == len) {
            dir[0] = light_direction[0] / len;
            dir[1] = light_direction[1] / len;
            dir[2] = light_direction[2] / len;
        }
    }
    float up[3] = { 0.0f, 1.0f, 0.0f };
    if (reference_up) {
        const float len = sqrtf(reference_up[0] * reference_up[0] +
                reference_up[1] * reference_up[1] +
                reference_up[2] * reference_up[2]);
        if (len > 1.0e-6f && len == len) {
            up[0] = reference_up[0] / len;
            up[1] = reference_up[1] / len;
            up[2] = reference_up[2] / len;
        }
    }
    float right[3] = {
        up[1] * dir[2] - up[2] * dir[1],
        up[2] * dir[0] - up[0] * dir[2],
        up[0] * dir[1] - up[1] * dir[0]
    };
    float right_len = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
    if (!(right_len > 1.0e-6f)) {
        float fallback_x = 0.0f;
        float fallback_z = 1.0f;
        if (fabsf(dir[0]) < 0.9f) {
            fallback_x = 1.0f;
            fallback_z = 0.0f;
        }
        right[0] = -fallback_z * dir[1];
        right[1] = fallback_z * dir[0] - fallback_x * dir[2];
        right[2] = fallback_x * dir[1];
        right_len = sqrtf(right[0] * right[0] + right[1] * right[1] + right[2] * right[2]);
        if (!(right_len > 1.0e-6f)) right_len = 1.0f;
    }
    axes[0][0] = right[0] / right_len;
    axes[0][1] = right[1] / right_len;
    axes[0][2] = right[2] / right_len;
    axes[1][0] = dir[1] * axes[0][2] - dir[2] * axes[0][1];
    axes[1][1] = dir[2] * axes[0][0] - dir[0] * axes[0][2];
    axes[1][2] = dir[0] * axes[0][1] - dir[1] * axes[0][0];
    axes[2][0] = dir[0];
    axes[2][1] = dir[1];
    axes[2][2] = dir[2];
}

/* Fit light-space bounds over eight points and return center/inverse extents
 * that map the box to normalized [0, 1] coordinates on every axis. */
static inline int xbox360_shadow_fit_bounds(const float corners[8][3],
        const float axes[3][3], float center[3], float inv_extent[3]) {
    if (!corners || !axes || !center || !inv_extent) return 0;
    for (int axis = 0; axis < 3; ++axis) {
        float minimum = 0.0f;
        float maximum = 0.0f;
        for (int corner = 0; corner < 8; ++corner) {
            const float value = corners[corner][0] * axes[axis][0] +
                    corners[corner][1] * axes[axis][1] +
                    corners[corner][2] * axes[axis][2];
            if (corner == 0) { minimum = value; maximum = value; }
            else {
                if (value < minimum) minimum = value;
                if (value > maximum) maximum = value;
            }
        }
        float extent = maximum - minimum;
        if (!(extent > 1.0e-5f) || !(extent == extent)) extent = 1.0f;
        center[axis] = (minimum + maximum) * 0.5f;
        inv_extent[axis] = 1.0f / extent;
    }
    return 1;
}

/* Project a point into normalized shadow coordinates: XY are map UV, Z is the
 * depth compared against the shadow depth map. */
static inline void xbox360_shadow_project_point(const float point[3],
        const Xbox360ShadowMap &map, float out_coord[3]) {
    if (!point || !out_coord) return;
    for (int axis = 0; axis < 3; ++axis) {
        const float delta_x = point[0] - map.center[0];
        const float delta_y = point[1] - map.center[1];
        const float delta_z = point[2] - map.center[2];
        const float distance = delta_x * map.axes[axis][0] +
                delta_y * map.axes[axis][1] + delta_z * map.axes[axis][2];
        out_coord[axis] = distance * map.inv_extent[axis] + 0.5f;
    }
}

/* Rasterize one triangle into a depth map of normalized coordinates. The
 * nearest depth per texel wins; degenerate or empty inputs are ignored. */
static inline void xbox360_shadow_rasterize_triangle(float *depths, int size,
        const float a[3], const float b[3], const float c[3]) {
    if (!depths || size <= 0 || !a || !b || !c) return;
    const float ax = a[0] * (float)size;
    const float ay = a[1] * (float)size;
    const float bx = b[0] * (float)size;
    const float by = b[1] * (float)size;
    const float cx = c[0] * (float)size;
    const float cy = c[1] * (float)size;
    const float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (!(fabsf(area) > 1.0e-9f) || !(area == area)) return;
    const float min_x = fminf(ax, fminf(bx, cx));
    const float max_x = fmaxf(ax, fmaxf(bx, cx));
    const float min_y = fminf(ay, fminf(by, cy));
    const float max_y = fmaxf(ay, fmaxf(by, cy));
    int left = (int)floorf(min_x);
    int right = (int)ceilf(max_x) - 1;
    int top = (int)floorf(min_y);
    int bottom = (int)ceilf(max_y) - 1;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > size - 1) right = size - 1;
    if (bottom > size - 1) bottom = size - 1;
    const float inverse_area = 1.0f / area;
    for (int y = top; y <= bottom; ++y) {
        const float py = (float)y + 0.5f;
        for (int x = left; x <= right; ++x) {
            const float px = (float)x + 0.5f;
            const float wa = ((bx - px) * (cy - py) - (by - py) * (cx - px)) * inverse_area;
            const float wb = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) * inverse_area;
            const float wc = 1.0f - wa - wb;
            if (wa < -1.0e-5f || wb < -1.0e-5f || wc < -1.0e-5f) continue;
            float depth = wa * a[2] + wb * b[2] + wc * c[2];
            if (depth < 0.0f) depth = 0.0f;
            if (depth > 1.0f) depth = 1.0f;
            const size_t offset = (size_t)y * (size_t)size + (size_t)x;
            if (depth < depths[offset]) depths[offset] = depth;
        }
    }
}

/* Sample the shadow map with 2x2 PCF. Returns 1 when lit, 0 when fully
 * shadowed, and partial values at shadow edges. Out-of-map points are lit. */
static inline float xbox360_shadow_sample(const Xbox360ShadowMap &map,
        const float point[3]) {
    if (!map.depths || map.size <= 0 || !point) return 1.0f;
    float coord[3];
    xbox360_shadow_project_point(point, map, coord);
    if (coord[0] < 0.0f || coord[0] > 1.0f || coord[1] < 0.0f || coord[1] > 1.0f ||
            coord[2] < 0.0f || coord[2] > 1.0f) return 1.0f;
    const float texel_x = coord[0] * (float)map.size - 0.5f;
    const float texel_y = coord[1] * (float)map.size - 0.5f;
    const int base_x = (int)floorf(texel_x);
    const int base_y = (int)floorf(texel_y);
    int lit = 0;
    for (int dy = 0; dy < 2; ++dy) {
        for (int dx = 0; dx < 2; ++dx) {
            int sx = base_x + dx;
            int sy = base_y + dy;
            if (sx < 0) sx = 0; else if (sx >= map.size) sx = map.size - 1;
            if (sy < 0) sy = 0; else if (sy >= map.size) sy = map.size - 1;
            lit += xbox360_shadow_depth_compare(coord[2],
                    map.depths[(size_t)sy * (size_t)map.size + (size_t)sx], map.bias);
        }
    }
    return (float)lit * 0.25f;
}

/* Reflection probe blend: mixes two probe colors by weights. */
static inline void xbox360_reflection_probe_blend(float w0, float w1,
        const float *color0, const float *color1, float *out) {
    if (!color0 || !color1 || !out) return;
    float total = w0 + w1;
    if (total <= 0.0f) { out[0]=color0[0]; out[1]=color0[1]; out[2]=color0[2]; return; }
    float a = w0 / total;
    float b = w1 / total;
    out[0] = color0[0]*a + color1[0]*b;
    out[1] = color0[1]*a + color1[1]*b;
    out[2] = color0[2]*a + color1[2]*b;
}

/* Fog ramp sampling: linearly interpolates a 4-stop fog ramp by t in [0,1]. */
static inline float xbox360_fog_ramp_sample(const float *ramp, int stops, float t) {
    if (!ramp || stops < 2) return 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    float scaled = t * (float)(stops - 1);
    int i = (int)scaled;
    if (i >= stops - 1) i = stops - 2;
    float f = scaled - (float)i;
    return ramp[i] + (ramp[i+1] - ramp[i]) * f;
}

/* LOD mesh selection: returns the LOD index for a given distance. */
static inline int xbox360_lod_mesh_select(float distance, const float *lod_distances,
        int count, float scale) {
    if (!lod_distances || count <= 0) return 0;
    float d = distance * scale;
    if (d < 0.0f) d = 0.0f;
    int level = 0;
    for (int i = 0; i < count; ++i) {
        if (d >= lod_distances[i]) level = i + 1;
        else break;
    }
    if (level >= count) level = count - 1;
    if (level < 0) level = 0;
    return level;
}

/* Canvas batch merge test: returns true when two batch keys can be merged. */
static inline int xbox360_canvas_batches_mergeable(uint64_t a, uint64_t b) {
    return a == b ? 1 : 0;
}

/* GI probe contribution: weights a probe color by distance falloff. */
static inline void xbox360_gi_probe_contribution(const float *probe_color, float distance,
        float radius, float *out) {
    if (!probe_color || !out) return;
    if (radius <= 0.0f || distance >= radius) { out[0]=out[1]=out[2]=0.0f; return; }
    float w = 1.0f - distance / radius;
    out[0] = probe_color[0] * w;
    out[1] = probe_color[1] * w;
    out[2] = probe_color[2] * w;
}

/* Sky radiance sample: clamps a radiance value and applies energy. */
static inline float xbox360_sky_radiance_channel(float value, float energy) {
    float v = value * energy;
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    return v;
}

/* MSAA sample weight: returns the weight for a sample based on coverage. */
static inline float xbox360_msaa_sample_weight(float coverage, int sample_count) {
    if (sample_count <= 0) return 1.0f;
    if (coverage < 0.0f) coverage = 0.0f;
    if (coverage > 1.0f) coverage = 1.0f;
    return coverage / (float)sample_count;
}

/* Transparent ordering score: combines depth and tie-break for sort. */
static inline float xbox360_transparent_order_score(float depth, int index) {
    return depth + (float)index * 0.0001f;
}

/* Particle turbulence curl: deterministic 3D noise-based curl. */
static inline void xbox360_particle_turbulence_curl(const float *position, float scale,
        float *curl) {
    if (!position || !curl) return;
    float x = position[0] * scale;
    float y = position[1] * scale;
    float z = position[2] * scale;
    /* Simple deterministic hash-based noise. */
    unsigned int h = (unsigned int)(x*73.0f + y*137.0f + z*313.0f);
    h = h * 2654435761u;
    float n1 = (float)(h & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
    h = h * 2654435761u;
    float n2 = (float)(h & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
    h = h * 2654435761u;
    float n3 = (float)(h & 0xFFFF) / 65535.0f * 2.0f - 1.0f;
    curl[0] = n1;
    curl[1] = n2;
    curl[2] = n3;
}

/* Draw call batch count: returns number of batches for given draw count and
 * batch size. */
static inline int xbox360_draw_batch_count(int draw_count, int batch_size) {
    if (draw_count <= 0 || batch_size <= 0) return 0;
    return (draw_count + batch_size - 1) / batch_size;
}

/* Texture format rejection: returns 1 if format is known-supported. */
static inline int xbox360_texture_format_supported(int format) {
    /* Mirrors the decoder dispatch in rasterizer. */
    switch (format) {
        case 0: case 1: case 2: case 3: case 4: case 5: case 6: /* DXT/BC */
        case 7: case 8: case 9: /* RGTC/ETC */
            return 1;
        default:
            return 0;
    }
}

/* Vendored PVRTC decoder (Imagination Technologies, via cocos2d-x, zlib-compatible). */
/******************************************************************************
 
 @File         PVRTDecompress.cpp
 
 @Title
 
 @Copyright    Copyright (C) 2000 - 2008 by Imagination Technologies Limited.
 
 @Platform     ANSI compatible
 
 @Description  PVRTC Texture Decompression.
 
 ******************************************************************************/
#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <math.h>
#include <string.h>
#include <assert.h>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>

#define PVRT_MIN(a,b)            (((a) < (b)) ? (a) : (b))
#define PVRT_MAX(a,b)            (((a) > (b)) ? (a) : (b))
#define PVRT_CLAMP(x, l, h)      (PVRT_MIN((h), PVRT_MAX((x), (l))))

/*****************************************************************************
 * defines and consts
 *****************************************************************************/
#define PT_INDEX (2)	// The Punch-through index

#define BLK_Y_SIZE 	(4) // always 4 for all 2D block types

#define BLK_X_MAX	(8)	// Max X dimension for blocks

#define BLK_X_2BPP	(8) // dimensions for the two formats
#define BLK_X_4BPP	(4)

#define WRAP_COORD(Val, Size) ((Val) & ((Size)-1))

#define POWER_OF_2(X)   util_number_is_power_2(X)

/*
 Define an expression to either wrap or clamp large or small vals to the
 legal coordinate range
 */
#define LIMIT_COORD(Val, Size, AssumeImageTiles) \
((AssumeImageTiles)? WRAP_COORD((Val), (Size)): PVRT_CLAMP((Val), 0, (Size)-1))

/*****************************************************************************
 * Useful typedefs
 *****************************************************************************/

typedef uint32_t U32;
typedef uint8_t U8;

/***********************************************************
 DECOMPRESSION ROUTINES
 ************************************************************/

/*!***********************************************************************
 @Struct	AMTC_BLOCK_STRUCT
 @Brief
 *************************************************************************/
typedef struct
{
	// Uses 64 bits pre block
	U32 PackedData[2];
}AMTC_BLOCK_STRUCT;


static void PVRDecompress(AMTC_BLOCK_STRUCT *pCompressedData,
					   const bool Do2bitMode,
					   const int XDim,
					   const int YDim,
					   const int AssumeImageTiles,
					   unsigned char* pResultImage);

/*!***********************************************************************
 @Function		PVRTDecompressPVRTC
 @Input			pCompressedData The PVRTC texture data to decompress
 @Input			Do2bitMode Signifies whether the data is PVRTC2 or PVRTC4
 @Input			XDim X dimension of the texture
 @Input			YDim Y dimension of the texture
 @Modified		pResultImage The decompressed texture data
 @Description	Decompresses PVRTC to RGBA 8888
 *************************************************************************/
int PVRTDecompressPVRTC(const void * const pCompressedData,const int XDim,const int YDim, void *pDestData,const bool Do2bitMode)
{
	PVRDecompress((AMTC_BLOCK_STRUCT*)pCompressedData,Do2bitMode,XDim,YDim,1,(unsigned char*)pDestData);
    
    return XDim*YDim/2;
}

/*!***********************************************************************
 @Function		util_number_is_power_2
 @Input		input A number
 @Returns		TRUE if the number is an integer power of two, else FALSE.
 @Description	Check that a number is an integer power of two, i.e.
 1, 2, 4, 8, ... etc.
 Returns FALSE for zero.
 *************************************************************************/
int util_number_is_power_2( unsigned  input )
{
    unsigned minus1;
    
    if( !input ) return 0;
    
    minus1 = input - 1;
    return ( (input | minus1) == (input ^ minus1) ) ? 1 : 0;
}


/*!***********************************************************************
 @Function		Unpack5554Colour
 @Input			pBlock
 @Input			ABColours
 @Description	Given a block, extract the colour information and convert
 to 5554 formats
 *************************************************************************/
static void Unpack5554Colour(const AMTC_BLOCK_STRUCT *pBlock,
							 int   ABColours[2][4])
{
	U32 RawBits[2];
    
	int i;
    
	// Extract A and B
	RawBits[0] = pBlock->PackedData[1] & (0xFFFE); // 15 bits (shifted up by one)
	RawBits[1] = pBlock->PackedData[1] >> 16;	   // 16 bits
    
	// step through both colours
	for(i = 0; i < 2; i++)
	{
		// If completely opaque
		if(RawBits[i] & (1<<15))
		{
			// Extract R and G (both 5 bit)
			ABColours[i][0] = (RawBits[i] >> 10) & 0x1F;
			ABColours[i][1] = (RawBits[i] >>  5) & 0x1F;
            
			/*
             The precision of Blue depends on  A or B. If A then we need to
             replicate the top bit to get 5 bits in total
             */
			ABColours[i][2] = RawBits[i] & 0x1F;
			if(i==0)
			{
				ABColours[0][2] |= ABColours[0][2] >> 4;
			}
            
			// set 4bit alpha fully on...
			ABColours[i][3] = 0xF;
		}
		else // Else if colour has variable translucency
		{
			/*
             Extract R and G (both 4 bit).
             (Leave a space on the end for the replication of bits
             */
			ABColours[i][0] = (RawBits[i] >>  (8-1)) & 0x1E;
			ABColours[i][1] = (RawBits[i] >>  (4-1)) & 0x1E;
            
			// replicate bits to truly expand to 5 bits
			ABColours[i][0] |= ABColours[i][0] >> 4;
			ABColours[i][1] |= ABColours[i][1] >> 4;
            
			// grab the 3(+padding) or 4 bits of blue and add an extra padding bit
			ABColours[i][2] = (RawBits[i] & 0xF) << 1;
            
			/*
             expand from 3 to 5 bits if this is from colour A, or 4 to 5 bits if from
             colour B
             */
			if(i==0)
			{
				ABColours[0][2] |= ABColours[0][2] >> 3;
			}
			else
			{
				ABColours[0][2] |= ABColours[0][2] >> 4;
			}
            
			// Set the alpha bits to be 3 + a zero on the end
			ABColours[i][3] = (RawBits[i] >> 11) & 0xE;
		}
	}
}

/*!***********************************************************************
 @Function		UnpackModulations
 @Input			pBlock
 @Input			Do2bitMode
 @Input			ModulationVals
 @Input			ModulationModes
 @Input			StartX
 @Input			StartY
 @Description	Given the block and the texture type and it's relative
 position in the 2x2 group of blocks, extract the bit
 patterns for the fully defined pixels.
 *************************************************************************/
static void	UnpackModulations(const AMTC_BLOCK_STRUCT *pBlock,
							  const int Do2bitMode,
							  int ModulationVals[8][16],
							  int ModulationModes[8][16],
							  int StartX,
							  int StartY)
{
	int BlockModMode;
	U32 ModulationBits;
    
	int x, y;
    
	BlockModMode= pBlock->PackedData[1] & 1;
	ModulationBits	= pBlock->PackedData[0];
    
	// if it's in an interpolated mode
	if(Do2bitMode && BlockModMode)
	{
		/*
         run through all the pixels in the block. Note we can now treat all the
         "stored" values as if they have 2bits (even when they didn't!)
         */
		for(y = 0; y < BLK_Y_SIZE; y++)
		{
			for(x = 0; x < BLK_X_2BPP; x++)
			{
				ModulationModes[y+StartY][x+StartX] = BlockModMode;
                
				// if this is a stored value...
				if(((x^y)&1) == 0)
				{
					ModulationVals[y+StartY][x+StartX] = ModulationBits & 3;
					ModulationBits >>= 2;
				}
			}
		}
	}
	else if(Do2bitMode) // else if direct encoded 2bit mode - i.e. 1 mode bit per pixel
	{
		for(y = 0; y < BLK_Y_SIZE; y++)
		{
			for(x = 0; x < BLK_X_2BPP; x++)
			{
				ModulationModes[y+StartY][x+StartX] = BlockModMode;
                
				// double the bits so 0=> 00, and 1=>11
				if(ModulationBits & 1)
				{
					ModulationVals[y+StartY][x+StartX] = 0x3;
				}
				else
				{
					ModulationVals[y+StartY][x+StartX] = 0x0;
				}
				ModulationBits >>= 1;
			}
		}
	}
	else // else its the 4bpp mode so each value has 2 bits
	{
		for(y = 0; y < BLK_Y_SIZE; y++)
		{
			for(x = 0; x < BLK_X_4BPP; x++)
			{
				ModulationModes[y+StartY][x+StartX] = BlockModMode;
                
				ModulationVals[y+StartY][x+StartX] = ModulationBits & 3;
				ModulationBits >>= 2;
			}
		}
	}
    
	// make sure nothing is left over
	assert(ModulationBits==0);
}

/*!***********************************************************************
 @Function		InterpolateColours
 @Input			ColourP
 @Input			ColourQ
 @Input			ColourR
 @Input			ColourS
 @Input			Do2bitMode
 @Input			x
 @Input			y
 @Modified		Result
 @Description	This performs a HW bit accurate interpolation of either the
 A or B colours for a particular pixel.
 
 NOTE: It is assumed that the source colours are in ARGB 5554
 format - This means that some "preparation" of the values will
 be necessary.
 *************************************************************************/
static void InterpolateColours(const int ColourP[4],
                               const int ColourQ[4],
                               const int ColourR[4],
                               const int ColourS[4],
                               const int Do2bitMode,
                               const int x,
                               const int y,
                               int Result[4])
{
	int u, v, uscale;
	int k;
    
	int tmp1, tmp2;
    
	int P[4], Q[4], R[4], S[4];
    
	// Copy the colours
	for(k = 0; k < 4; k++)
	{
		P[k] = ColourP[k];
		Q[k] = ColourQ[k];
		R[k] = ColourR[k];
		S[k] = ColourS[k];
	}
    
	// put the x and y values into the right range
	v = (y & 0x3) | ((~y & 0x2) << 1);
    
	if(Do2bitMode)
		u = (x & 0x7) | ((~x & 0x4) << 1);
	else
		u = (x & 0x3) | ((~x & 0x2) << 1);
    
	// get the u and v scale amounts
	v  = v - BLK_Y_SIZE/2;
    
	if(Do2bitMode)
	{
		u = u - BLK_X_2BPP/2;
		uscale = 8;
	}
	else
	{
		u = u - BLK_X_4BPP/2;
		uscale = 4;
	}
    
	for(k = 0; k < 4; k++)
	{
		tmp1 = P[k] * uscale + u * (Q[k] - P[k]);
		tmp2 = R[k] * uscale + u * (S[k] - R[k]);
        
		tmp1 = tmp1 * 4 + v * (tmp2 - tmp1);
        
		Result[k] = tmp1;
	}
    
	// Lop off the appropriate number of bits to get us to 8 bit precision
	if(Do2bitMode)
	{
		// do RGB
		for(k = 0; k < 3; k++)
		{
			Result[k] >>= 2;
		}
        
		Result[3] >>= 1;
	}
	else
	{
		// do RGB  (A is ok)
		for(k = 0; k < 3; k++)
		{
			Result[k] >>= 1;
		}
	}
    
	// sanity check
	for(k = 0; k < 4; k++)
	{
		assert(Result[k] < 256);
	}
    
    
	/*
     Convert from 5554 to 8888
     
     do RGB 5.3 => 8
     */
	for(k = 0; k < 3; k++)
	{
		Result[k] += Result[k] >> 5;
	}
    
	Result[3] += Result[3] >> 4;
    
	// 2nd sanity check
	for(k = 0; k < 4; k++)
	{
		assert(Result[k] < 256);
	}
    
}

/*!***********************************************************************
 @Function		GetModulationValue
 @Input			x
 @Input			y
 @Input			Do2bitMode
 @Input			ModulationVals
 @Input			ModulationModes
 @Input			Mod
 @Input			DoPT
 @Description	Get the modulation value as a numerator of a fraction of 8ths
 *************************************************************************/
static void GetModulationValue(int x,
							   int y,
							   const int Do2bitMode,
							   const int ModulationVals[8][16],
							   const int ModulationModes[8][16],
							   int *Mod,
							   int *DoPT)
{
	static const int RepVals0[4] = {0, 3, 5, 8};
	static const int RepVals1[4] = {0, 4, 4, 8};
    
	int ModVal;
    
	// Map X and Y into the local 2x2 block
	y = (y & 0x3) | ((~y & 0x2) << 1);
    
	if(Do2bitMode)
		x = (x & 0x7) | ((~x & 0x4) << 1);
	else
		x = (x & 0x3) | ((~x & 0x2) << 1);
    
	// assume no PT for now
	*DoPT = 0;
    
	// extract the modulation value. If a simple encoding
	if(ModulationModes[y][x]==0)
	{
		ModVal = RepVals0[ModulationVals[y][x]];
	}
	else if(Do2bitMode)
	{
		// if this is a stored value
		if(((x^y)&1)==0)
			ModVal = RepVals0[ModulationVals[y][x]];
		else if(ModulationModes[y][x] == 1) // else average from the neighbours if H&V interpolation..
		{
			ModVal = (RepVals0[ModulationVals[y-1][x]] +
					  RepVals0[ModulationVals[y+1][x]] +
					  RepVals0[ModulationVals[y][x-1]] +
					  RepVals0[ModulationVals[y][x+1]] + 2) / 4;
		}
		else if(ModulationModes[y][x] == 2) // else if H-Only
		{
			ModVal = (RepVals0[ModulationVals[y][x-1]] +
					  RepVals0[ModulationVals[y][x+1]] + 1) / 2;
		}
		else // else it's V-Only
		{
			ModVal = (RepVals0[ModulationVals[y-1][x]] +
					  RepVals0[ModulationVals[y+1][x]] + 1) / 2;
		}
	}
	else // else it's 4BPP and PT encoding
	{
		ModVal = RepVals1[ModulationVals[y][x]];
        
		*DoPT = ModulationVals[y][x] == PT_INDEX;
	}
    
	*Mod =ModVal;
}

/*!***********************************************************************
 @Function		TwiddleUV
 @Input			YSize	Y dimension of the texture in pixels
 @Input			XSize	X dimension of the texture in pixels
 @Input			YPos	Pixel Y position
 @Input			XPos	Pixel X position
 @Returns		The twiddled offset of the pixel
 @Description	Given the Block (or pixel) coordinates and the dimension of
 the texture in blocks (or pixels) this returns the twiddled
 offset of the block (or pixel) from the start of the map.
 
 NOTE the dimensions of the texture must be a power of 2
 *************************************************************************/
static int DisableTwiddlingRoutine = 0;

static U32 TwiddleUV(U32 YSize, U32 XSize, U32 YPos, U32 XPos)
{
	U32 Twiddled;
    
	U32 MinDimension;
	U32 MaxValue;
    
	U32 SrcBitPos;
	U32 DstBitPos;
    
	int ShiftCount;
    
	assert(YPos < YSize);
	assert(XPos < XSize);
    
	assert(POWER_OF_2(YSize));
	assert(POWER_OF_2(XSize));
    
	if(YSize < XSize)
	{
		MinDimension = YSize;
		MaxValue	 = XPos;
	}
	else
	{
		MinDimension = XSize;
		MaxValue	 = YPos;
	}
    
	// Nasty hack to disable twiddling
	if(DisableTwiddlingRoutine)
		return (YPos* XSize + XPos);
    
	// Step through all the bits in the "minimum" dimension
	SrcBitPos = 1;
	DstBitPos = 1;
	Twiddled  = 0;
	ShiftCount = 0;
    
	while(SrcBitPos < MinDimension)
	{
		if(YPos & SrcBitPos)
		{
			Twiddled |= DstBitPos;
		}
        
		if(XPos & SrcBitPos)
		{
			Twiddled |= (DstBitPos << 1);
		}
        
        
		SrcBitPos <<= 1;
		DstBitPos <<= 2;
		ShiftCount += 1;
        
	}
    
	// prepend any unused bits
	MaxValue >>= ShiftCount;
    
	Twiddled |=  (MaxValue << (2*ShiftCount));
    
	return Twiddled;
}

/*!***********************************************************************
 @Function		Decompress
 @Input			pCompressedData The PVRTC texture data to decompress
 @Input			Do2BitMode Signifies whether the data is PVRTC2 or PVRTC4
 @Input			XDim X dimension of the texture
 @Input			YDim Y dimension of the texture
 @Input			AssumeImageTiles Assume the texture data tiles
 @Modified		pResultImage The decompressed texture data
 @Description	Decompresses PVRTC to RGBA 8888
 *************************************************************************/
static void PVRDecompress(AMTC_BLOCK_STRUCT *pCompressedData,
                       const bool Do2bitMode,
                       const int XDim,
                       const int YDim,
                       const int AssumeImageTiles,
                       unsigned char* pResultImage)
{
	int x, y;
	int i, j;
    
	int BlkX, BlkY;
	int BlkXp1, BlkYp1;
	int XBlockSize;
	int BlkXDim, BlkYDim;
    
	int StartX, StartY;
    
	int ModulationVals[8][16];
	int ModulationModes[8][16];
    
	int Mod, DoPT;
    
	unsigned int uPosition;
    
	// local neighbourhood of blocks
	AMTC_BLOCK_STRUCT *pBlocks[2][2];
    
	AMTC_BLOCK_STRUCT *pPrevious[2][2] = {{NULL, NULL}, {NULL, NULL}};
    
	// Low precision colours extracted from the blocks
	struct
	{
		int Reps[2][4];
	}Colours5554[2][2];
    
	// Interpolated A and B colours for the pixel
	int ASig[4], BSig[4];
    
	int Result[4];
    
	if(Do2bitMode)
		XBlockSize = BLK_X_2BPP;
	else
		XBlockSize = BLK_X_4BPP;
    
	// For MBX don't allow the sizes to get too small
	BlkXDim = PVRT_MAX(2, XDim / XBlockSize);
	BlkYDim = PVRT_MAX(2, YDim / BLK_Y_SIZE);
    
	/*
     Step through the pixels of the image decompressing each one in turn
     
     Note that this is a hideously inefficient way to do this!
     */
	for(y = 0; y < YDim; y++)
	{
		for(x = 0; x < XDim; x++)
		{
			// map this pixel to the top left neighbourhood of blocks
			BlkX = (x - XBlockSize/2);
			BlkY = (y - BLK_Y_SIZE/2);
            
			BlkX = LIMIT_COORD(BlkX, XDim, AssumeImageTiles);
			BlkY = LIMIT_COORD(BlkY, YDim, AssumeImageTiles);
            
            
			BlkX /= XBlockSize;
			BlkY /= BLK_Y_SIZE;
            
			// compute the positions of the other 3 blocks
			BlkXp1 = LIMIT_COORD(BlkX+1, BlkXDim, AssumeImageTiles);
			BlkYp1 = LIMIT_COORD(BlkY+1, BlkYDim, AssumeImageTiles);
            
			// Map to block memory locations
			pBlocks[0][0] = pCompressedData +TwiddleUV(BlkYDim, BlkXDim, BlkY, BlkX);
			pBlocks[0][1] = pCompressedData +TwiddleUV(BlkYDim, BlkXDim, BlkY, BlkXp1);
			pBlocks[1][0] = pCompressedData +TwiddleUV(BlkYDim, BlkXDim, BlkYp1, BlkX);
			pBlocks[1][1] = pCompressedData +TwiddleUV(BlkYDim, BlkXDim, BlkYp1, BlkXp1);
            
            
			/*
             extract the colours and the modulation information IF the previous values
             have changed.
             */
			if(memcmp(pPrevious, pBlocks, 4*sizeof(void*)) != 0)
			{
				StartY = 0;
				for(i = 0; i < 2; i++)
				{
					StartX = 0;
					for(j = 0; j < 2; j++)
					{
						Unpack5554Colour(pBlocks[i][j], Colours5554[i][j].Reps);
                        
						UnpackModulations(pBlocks[i][j],
										  Do2bitMode,
										  ModulationVals,
										  ModulationModes,
										  StartX, StartY);
                        
						StartX += XBlockSize;
					}
                    
					StartY += BLK_Y_SIZE;
				}
                
				// make a copy of the new pointers
				memcpy(pPrevious, pBlocks, 4*sizeof(void*));
			}
            
			// decompress the pixel.  First compute the interpolated A and B signals
			InterpolateColours(Colours5554[0][0].Reps[0],
							   Colours5554[0][1].Reps[0],
							   Colours5554[1][0].Reps[0],
							   Colours5554[1][1].Reps[0],
							   Do2bitMode, x, y,
							   ASig);
            
			InterpolateColours(Colours5554[0][0].Reps[1],
							   Colours5554[0][1].Reps[1],
							   Colours5554[1][0].Reps[1],
							   Colours5554[1][1].Reps[1],
							   Do2bitMode, x, y,
							   BSig);
            
			GetModulationValue(x,y, Do2bitMode, (const int (*)[16])ModulationVals, (const int (*)[16])ModulationModes,
							   &Mod, &DoPT);
            
			// compute the modulated colour
			for(i = 0; i < 4; i++)
			{
				Result[i] = ASig[i] * 8 + Mod * (BSig[i] - ASig[i]);
				Result[i] >>= 3;
			}
            
			if(DoPT)
				Result[3] = 0;
            
			// Store the result in the output image
			uPosition = (x+y*XDim)<<2;
			pResultImage[uPosition+0] = (U8)Result[0];
			pResultImage[uPosition+1] = (U8)Result[1];
			pResultImage[uPosition+2] = (U8)Result[2];
			pResultImage[uPosition+3] = (U8)Result[3];
		}
	}
}

/*****************************************************************************
 End of file (pvr.cpp)
 *****************************************************************************/


static inline int xbox360_decode_pvrtc_block_image(const void *src, int width, int height,
        int two_bit, unsigned char *dst) {
    if (!src || !dst || width <= 0 || height <= 0) return 0;
    if ((width & (width-1)) != 0 || (height & (height-1)) != 0) return 0;
    int r = PVRTDecompressPVRTC(src, width, height, dst, two_bit ? 1 : 0);
    return r > 0 ? 1 : 0;
}

static inline int xbox360_decode_pvrtc4_image(const void *src, int width, int height,
        unsigned char *dst) {
    return xbox360_decode_pvrtc_block_image(src, width, height, 0, dst);
}

static inline int xbox360_decode_pvrtc2_image(const void *src, int width, int height,
        unsigned char *dst) {
    return xbox360_decode_pvrtc_block_image(src, width, height, 1, dst);
}
#endif
