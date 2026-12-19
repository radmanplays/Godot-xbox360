#ifndef GODOT_XBOX360_RENDERING_FEATURES_H
#define GODOT_XBOX360_RENDERING_FEATURES_H
#include <math.h>
#include <stdint.h>
#include "texture_helpers.h"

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

/* Environment depth fog factor matching Godot's linear depth fog range. */
static inline float xbox360_fog_factor_depth(float depth, float begin, float end, float curve) {
    if (depth <= begin || end <= begin || depth != depth) return 0.0f;
    float factor = (depth - begin) / (end - begin);
    factor = xbox360_clampf(factor, 0.0f, 1.0f);
    curve = xbox360_clampf(curve, 0.0f, 1.0f);
    if (curve > 0.0f) factor = powf(factor, 1.0f + curve * 3.0f);
    return factor;
}

static inline void xbox360_apply_fog(const float color[3], const float fog_color[3],
        float factor, float out[3]) {
    factor = xbox360_clampf(factor, 0.0f, 1.0f);
    for (int i = 0; i < 3; ++i) out[i] = color[i] + (fog_color[i] - color[i]) * factor;
}

/* Godot Environment tonemapping approximations on linear HDR channels. */
static inline float xbox360_tonemap_channel(float value, int mode, float exposure, float white) {
    if (value != value) return 0.0f;
    value = fmaxf(value, 0.0f) * (exposure > 0.0f ? exposure : 1.0f);
    switch (mode) {
        case XBOX360_TONE_REINHARD:
            return value / (1.0f + value);
        case XBOX360_TONE_FILMIC: {
            /* Uncharted 2 style approximation, then clamp. */
            const float a = 0.15f, b = 0.50f, c = 0.10f, d = 0.20f, e = 0.02f, f = 0.30f;
            const float result = ((value * (a * value + c * b) + d * e) /
                    (value * (a * value + b) + d * f)) - e / f;
            const float white_scale = ((white * (a * white + c * b) + d * e) /
                    (white * (a * white + b) + d * f)) - e / f;
            return white_scale > 0.0f ? result / white_scale : result;
        }
        case XBOX360_TONE_ACES:
        case XBOX360_TONE_ACES_FITTED: {
            /* Narkowicz ACES fit, matching the sRGB-ish output range. */
            const float x = value * 0.6f;
            const float result = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
            return xbox360_clampf(result, 0.0f, 1.0f);
        }
        case XBOX360_TONE_LINEAR:
        default:
            if (white > 0.0f && white != 1.0f) return value / white;
            return value;
    }
}

static inline void xbox360_tonemap_color(const float color[3], int mode, float exposure,
        float white, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = xbox360_tonemap_channel(color[i], mode, exposure, white);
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

#endif
