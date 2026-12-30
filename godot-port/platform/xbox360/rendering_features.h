#ifndef GODOT_XBOX360_RENDERING_FEATURES_H
#define GODOT_XBOX360_RENDERING_FEATURES_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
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

/* 8-bit sRGB to linear-table. Every constant is the same value that
 * xbox360_srgb_to_linear_channel(byte / 255.0f) returns, so sampling results
 * do not change; it only removes a powf call per colour channel per texel,
 * which is the hottest conversion in the texture and post-process paths. */
static inline float xbox360_srgb_byte_to_linear(uint32_t byte) {
    static const float table[256] = {
0.0f,0.000303526991f,0.000607053982f,0.000910580973f,0.00121410796f,0.00151763496f,0.00182116195f,0.00212468882f,
0.00242821593f,0.00273174304f,0.00303526991f,0.00334653561f,0.00367650692f,0.00402471703f,0.00439144205f,0.00477695325f,
0.00518151699f,0.00560539169f,0.00604883255f,0.00651209103f,0.00699541019f,0.00749903172f,0.00802319217f,0.00856812485f,
0.00913405698f,0.00972121768f,0.010329823f,0.0109600937f,0.0116122449f,0.012286487f,0.0129830306f,0.0137020806f,
0.0144438436f,0.0152085144f,0.0159962922f,0.0168073755f,0.0176419523f,0.0185002182f,0.0193823613f,0.0202885624f,
0.0212190095f,0.0221738834f,0.0231533647f,0.0241576303f,0.0251868572f,0.0262412224f,0.0273208916f,0.0284260381f,
0.0295568332f,0.0307134409f,0.0318960287f,0.0331047624f,0.0343398079f,0.0356013142f,0.036889445f,0.0382043645f,
0.0395462364f,0.0409151986f,0.0423114114f,0.0437350273f,0.045186203f,0.0466650836f,0.048171822f,0.0497065634f,
0.0512694679f,0.0528606549f,0.0544802807f,0.0561284944f,0.0578054339f,0.0595112406f,0.061246071f,0.0630100295f,
0.0648032799f,0.0666259527f,0.068478182f,0.0703601092f,0.0722718611f,0.0742135793f,0.0761853904f,0.0781874284f,
0.0802198276f,0.0822827145f,0.0843762159f,0.0865004659f,0.0886556059f,0.0908417329f,0.093058981f,0.0953074843f,
0.0975873619f,0.0998987406f,0.102241747f,0.104616493f,0.107023112f,0.109461717f,0.111932434f,0.114435382f,
0.116970673f,0.119538434f,0.122138798f,0.124771841f,0.127437696f,0.13013649f,0.132868335f,0.135633349f,
0.138431624f,0.141263306f,0.144128487f,0.147027284f,0.149959803f,0.152926162f,0.155926466f,0.158960864f,
0.1620294f,0.165132225f,0.168269396f,0.171441093f,0.174647391f,0.177888408f,0.181164235f,0.18447499f,
0.187820762f,0.191201672f,0.194617808f,0.198069304f,0.201556236f,0.205078706f,0.20863685f,0.212230727f,
0.215860531f,0.219526231f,0.223227978f,0.226965889f,0.23074007f,0.234550655f,0.238397658f,0.242281199f,
0.246201396f,0.25015837f,0.254152179f,0.258182913f,0.262250721f,0.266355664f,0.270497859f,0.274677366f,
0.278894335f,0.283148795f,0.287440896f,0.291770697f,0.296138316f,0.300543845f,0.304987371f,0.309468955f,
0.313988745f,0.318546832f,0.323143244f,0.327778131f,0.332451582f,0.337163657f,0.341914445f,0.346704096f,
0.351532698f,0.356400251f,0.361306876f,0.366252691f,0.371237785f,0.376262218f,0.381326109f,0.386429518f,
0.391572565f,0.396755308f,0.401977867f,0.407240301f,0.412542701f,0.417885154f,0.423267752f,0.428690553f,
0.434153706f,0.439657241f,0.445201248f,0.450785846f,0.456411064f,0.462077051f,0.467783839f,0.473531544f,
0.479320228f,0.48514998f,0.491020888f,0.496933043f,0.502886593f,0.50888145f,0.514917791f,0.520995677f,
0.527115226f,0.533276498f,0.539479613f,0.545724571f,0.55201149f,0.55834049f,0.56471163f,0.571124911f,
0.577580512f,0.584078491f,0.590618908f,0.597201884f,0.603827417f,0.610495627f,0.617206633f,0.623960435f,
0.630757213f,0.637596965f,0.644479752f,0.651405692f,0.658374846f,0.665387332f,0.672443211f,0.679542542f,
0.686685443f,0.693871915f,0.701102018f,0.708375931f,0.715693653f,0.723055243f,0.730460882f,0.737910569f,
0.745404363f,0.752942324f,0.760524631f,0.768151283f,0.775822341f,0.783537924f,0.791298032f,0.799102843f,
0.806952357f,0.814846694f,0.822785854f,0.830769956f,0.838799119f,0.846873283f,0.854992688f,0.863157272f,
0.871367216f,0.87962234f,0.887923181f,0.896269381f,0.904661357f,0.913098693f,0.921582043f,0.930110872f,
0.938685894f,0.947306573f,0.955973506f,0.964686275f,0.973445475f,0.982250571f,0.991102219f,1.0f,
    };
    return table[byte & 255u];
}

static inline float xbox360_linear_to_srgb_channel(float value) {
    value = xbox360_clampf(value, 0.0f, 1.0f);
    return value <= 0.0031308f ? value * 12.92f : 1.055f * powf(value, 1.0f / 2.4f) - 0.055f;
}

static inline uint32_t xbox360_argb_to_linear(uint32_t color) {
    const uint32_t a = (color >> 24) & 255u;
    const uint32_t r = xbox360_float_to_u8(xbox360_srgb_byte_to_linear((color >> 16) & 255u));
    const uint32_t g = xbox360_float_to_u8(xbox360_srgb_byte_to_linear((color >> 8) & 255u));
    const uint32_t b = xbox360_float_to_u8(xbox360_srgb_byte_to_linear(color & 255u));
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
        /* sRGB sources use the byte table; a texel channel already has 8 bits,
         * so the table value equals the powf conversion without the call. */
        out[channel] = srgb ? xbox360_srgb_byte_to_linear(texel[channel]) :
                (float)texel[channel] / 255.0f;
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
    /* Nearest, non-sRGB sampling needs no float channel decode/encode:
     * a single RGBA8 texel already is the final ARGB framebuffer colour.
     * Keep wrap and mip selection identical to the general sampler. */
    if (!sampling.filter && !sampling.srgb_to_linear && level0 == level1) {
        const Xbox360TextureMipLevel &level = sampling.mips[level0];
        const int x = xbox360_wrap_mip_texel((int)floor(u * level.width),
                level.width, sampling.repeat, sampling.mirrored_repeat);
        const int y = xbox360_wrap_mip_texel((int)floor(v * level.height),
                level.height, sampling.repeat, sampling.mirrored_repeat);
        const uint8_t *texel = level.rgba +
                ((size_t)y * (size_t)level.width + (size_t)x) * 4u;
        return ((uint32_t)texel[3] << 24) | ((uint32_t)texel[0] << 16) |
                ((uint32_t)texel[1] << 8) | (uint32_t)texel[2];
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
/* GGX/Trowbridge-Reitz specular for the vertex-lit material path. `ndotl` and
 * `ndotv` gate the lobe at grazing angles, `roughness` widens it and `specular`
 * is the F0 reflectance. The result is the n·l-scaled lobe clamped to 1, so it
 * stays below the light radiance for the white-furnace case. */
static inline float xbox360_specular_factor(float ndoth, float ndotl, float ndotv,
        float roughness, float specular) {
    if (!(specular > 0.0f) || specular != specular) return 0.0f;
    if (!(ndoth == ndoth) || !(ndotl == ndotl) || !(ndotv == ndotv)) return 0.0f;
    ndoth = xbox360_clampf(ndoth, 0.0f, 1.0f);
    ndotl = xbox360_clampf(ndotl, 0.0f, 1.0f);
    ndotv = xbox360_clampf(ndotv, 0.0f, 1.0f);
    if (ndoth <= 0.0f || ndotl <= 0.0f || ndotv <= 0.0f) return 0.0f;
    roughness = xbox360_clampf(roughness, 0.05f, 1.0f);
    const float alpha = roughness * roughness;
    const float alpha_squared = alpha * alpha;
    const float denominator = ndoth * ndoth * (alpha_squared - 1.0f) + 1.0f;
    const float distribution = alpha_squared /
            (3.14159265358979f * denominator * denominator + 1.0e-20f);
    const float k = (roughness + 1.0f) * (roughness + 1.0f) * 0.125f;
    const float lobe = distribution * ndotl /
            (4.0f * (ndotl * (1.0f - k) + k) * (ndotv * (1.0f - k) + k));
    const float fresnel = specular + (1.0f - specular) * powf(1.0f - ndoth, 5.0f);
    return xbox360_clampf(lobe * fresnel, 0.0f, 1.0f);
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

/* Apply one Godot Transform2D stored as {xx, xy, yx, yy, ox, oy}. A missing
 * transform leaves the point unchanged. */
static inline void xbox360_canvas_transform_point(const float transform[6],
        float x, float y, float &r_x, float &r_y) {
    if (!transform) {
        r_x = x;
        r_y = y;
        return;
    }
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
 * pow(fog_z, curve)). The CPU path applies this in display colour space. */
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
        const float r = xbox360_srgb_byte_to_linear((pixel >> 16) & 255u);
        const float g = xbox360_srgb_byte_to_linear((pixel >> 8) & 255u);
        const float b = xbox360_srgb_byte_to_linear(pixel & 255u);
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

/* Frame step for auto-exposure adaptation. A missing, zero or invalid frame
 * delta falls back to 60 Hz. The step is capped so one long hitch cannot
 * swing the exposure in a single frame. */
static inline float xbox360_auto_exposure_delta(float frame_delta) {
    if (!(frame_delta > 0.0f) || frame_delta != frame_delta) return 1.0f / 60.0f;
    if (frame_delta > 0.25f) return 0.25f;
    return frame_delta;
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
 * GLES3 shader where alpha carries energy. */
struct Xbox360CanvasLightContext {
    const uint8_t *rgba;
    int width;
    int height;
    bool filter;
    float ux, uy, u0;
    float vx, vy, v0;
    float color[4];
    int mode;
    Xbox360CanvasLightContext() : rgba(0), width(0), height(0), filter(false),
            ux(0), uy(0), u0(0), vx(0), vy(0), v0(0), mode(XBOX360_CANVAS_LIGHT_ADD) {
        color[0] = color[1] = color[2] = 1.0f;
        color[3] = 1.0f;
    }
};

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
 * clamped to [0,1], and the result is clamped to [0,1]. This is a CPU helper
 * only; 2D canvas items still report normal maps as unsupported because the
 * per-pixel base UV and item-to-light direction are not threaded through the
 * canvas put_pixel path. */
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

/* Schlick Fresnel for the vertex-lit PBR approximation. `f0` holds the linear
 * reflectance at normal incidence for each colour channel: albedo for metals,
 * the scalar specular value for dielectrics. The result boosts reflectance at
 * grazing angles and stays within [0, 1] per channel. A non-finite `ndoth`
 * copies `f0` unchanged instead of producing a NaN tint. */
static inline void xbox360_pbr_fresnel(float ndoth, const float f0[3],
        float fresnel[3]) {
    if (!f0 || !fresnel) return;
    float angle = ndoth;
    const bool valid_angle = angle == angle;
    if (valid_angle) angle = xbox360_clampf(angle, 0.0f, 1.0f);
    const float grazing = valid_angle ? powf(1.0f - angle, 5.0f) : 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float base = xbox360_clampf(f0[i], 0.0f, 1.0f);
        fresnel[i] = valid_angle ? base + (1.0f - base) * grazing : base;
    }
}

/* Energy left for the diffuse lobe after specular reflection. Metals lose
 * their diffuse response, and the average Fresnel reflectance is removed from
 * dielectric diffuse so diffuse plus specular cannot exceed the incoming
 * light. Non-finite Fresnel channels count as zero reflectance. */
static inline float xbox360_pbr_diffuse_weight(float metallic,
        const float fresnel[3]) {
    if (!fresnel) return 0.0f;
    float reflectance = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float value = fresnel[i];
        if (value == value) reflectance += xbox360_clampf(value, 0.0f, 1.0f);
    }
    reflectance = xbox360_clampf(reflectance / 3.0f, 0.0f, 1.0f);
    return xbox360_clampf(1.0f - xbox360_clampf(metallic, 0.0f, 1.0f),
            0.0f, 1.0f) * (1.0f - reflectance);
}

/* Weight for the ambient reflection term. A mirror-smooth surface keeps the
 * full ambient reflectance and a fully rough surface keeps none. This stands
 * in for prefiltered environment maps, which the port does not have. */
static inline float xbox360_pbr_ambient_weight(float roughness) {
    if (!(roughness == roughness)) return 0.0f;
    return 1.0f - xbox360_clampf(roughness, 0.0f, 1.0f);
}

/* Shadow-map depth helpers. These are the CPU-side building blocks for a
 * future shadow pass: a bias keeps acne down, and a small PCF average softens
 * the edge. Full shadow-map rendering (light-space transforms, depth targets,
 * cascades) is still open. */
static inline float xbox360_shadow_depth_bias(float fragment_depth, float bias) {
    if (!(fragment_depth == fragment_depth)) return 0.0f;
    if (!(bias == bias)) bias = 0.0f;
    float result = fragment_depth - bias;
    if (result < 0.0f) result = 0.0f;
    if (result > 1.0f) result = 1.0f;
    return result;
}

static inline float xbox360_shadow_sample_visibility(float shadow_depth,
        float fragment_depth, float bias) {
    if (!(shadow_depth == shadow_depth) || !(fragment_depth == fragment_depth)) return 1.0f;
    const float biased = xbox360_shadow_depth_bias(fragment_depth, bias);
    if (shadow_depth + 1.0e-5f >= biased) return 1.0f;
    return 0.0f;
}

static inline float xbox360_shadow_pcf_visibility(const float *samples,
        int sample_count, float fragment_depth, float bias) {
    if (!samples || sample_count <= 0) return 1.0f;
    float visible = 0.0f;
    int used = 0;
    for (int i = 0; i < sample_count; ++i) {
        if (!(samples[i] == samples[i])) continue;
        visible += xbox360_shadow_sample_visibility(samples[i], fragment_depth, bias);
        ++used;
    }
    if (used == 0) return 1.0f;
    return visible / (float)used;
}

/* Normal-map helpers. Godot 3.5 decodes normal-map RGB as tangent-space
 * normals in [-1,1]. This helper converts 0..1 RGB to a unit tangent-space
 * normal, with NaN and zero-length guards. The renderer currently applies
 * decoded normals at vertices; per-fragment sampling remains separate work. */
static inline void xbox360_normal_map_decode(float r, float g, float b, float out_normal[3]) {
    if (!out_normal) return;
    if (!(r == r)) r = 0.5f;
    if (!(g == g)) g = 0.5f;
    if (!(b == b)) b = 1.0f;
    if (r < 0.0f) r = 0.0f;
    if (r > 1.0f) r = 1.0f;
    if (g < 0.0f) g = 0.0f;
    if (g > 1.0f) g = 1.0f;
    if (b < 0.0f) b = 0.0f;
    if (b > 1.0f) b = 1.0f;
    const float x = r * 2.0f - 1.0f;
    const float y = g * 2.0f - 1.0f;
    const float z = b * 2.0f - 1.0f;
    const float len = sqrtf(x * x + y * y + z * z);
    if (len <= 0.0f || !(len == len)) {
        out_normal[0] = 0.0f;
        out_normal[1] = 0.0f;
        out_normal[2] = 1.0f;
        return;
    }
    out_normal[0] = x / len;
    out_normal[1] = y / len;
    out_normal[2] = z / len;
}

/* Interpolate a per-fragment tangent frame from the three vertices of a
 * rasterized triangle. Perspective-correct weights must use the reciprocal
 * interpolated inverse depth already computed for depth/UV interpolation.
 * The tangent is re-orthogonalized against the interpolated normal so the
 * frame remains usable after interpolation. A triangle crossing a mirrored
 * tangent-handedness seam is rejected rather than inventing a zero bitangent. */
static inline bool xbox360_interpolate_normal_map_frame(
        const float normal_a[3], const float normal_b[3], const float normal_c[3],
        const float tangent_a[3], const float tangent_b[3], const float tangent_c[3],
        float handedness_a, float handedness_b, float handedness_c,
        float weight_a, float weight_b, float weight_c, bool perspective_correct,
        float inverse_depth_a, float inverse_depth_b, float inverse_depth_c,
        float reciprocal_interpolated_inverse_depth,
        float out_normal[3], float out_tangent[3], float *out_handedness) {
    if (!out_normal || !out_tangent || !out_handedness) return false;
    out_normal[0] = 0.0f; out_normal[1] = 0.0f; out_normal[2] = 1.0f;
    out_tangent[0] = 1.0f; out_tangent[1] = 0.0f; out_tangent[2] = 0.0f;
    *out_handedness = 1.0f;
    if (!normal_a || !normal_b || !normal_c || !tangent_a || !tangent_b || !tangent_c ||
            !(weight_a == weight_a) || !(weight_b == weight_b) || !(weight_c == weight_c) ||
            !(handedness_a == handedness_a) || !(handedness_b == handedness_b) ||
            !(handedness_c == handedness_c)) return false;
    if (weight_a > 3.402823466e+38F || weight_a < -3.402823466e+38F ||
            weight_b > 3.402823466e+38F || weight_b < -3.402823466e+38F ||
            weight_c > 3.402823466e+38F || weight_c < -3.402823466e+38F) return false;

    double wa = weight_a;
    double wb = weight_b;
    double wc = weight_c;
    if (perspective_correct) {
        if (!(inverse_depth_a > 0.0f) || !(inverse_depth_b > 0.0f) ||
                !(inverse_depth_c > 0.0f) || !(reciprocal_interpolated_inverse_depth > 0.0f) ||
                !(inverse_depth_a == inverse_depth_a) || !(inverse_depth_b == inverse_depth_b) ||
                !(inverse_depth_c == inverse_depth_c) ||
                !(reciprocal_interpolated_inverse_depth == reciprocal_interpolated_inverse_depth) ||
                inverse_depth_a > 3.402823466e+38F || inverse_depth_b > 3.402823466e+38F ||
                inverse_depth_c > 3.402823466e+38F ||
                reciprocal_interpolated_inverse_depth > 3.402823466e+38F) return false;
        wa *= (double)inverse_depth_a * reciprocal_interpolated_inverse_depth;
        wb *= (double)inverse_depth_b * reciprocal_interpolated_inverse_depth;
        wc *= (double)inverse_depth_c * reciprocal_interpolated_inverse_depth;
    }

    double normal[3];
    double tangent[3];
    for (int component = 0; component < 3; ++component) {
        const double na = normal_a[component];
        const double nb = normal_b[component];
        const double nc = normal_c[component];
        const double ta = tangent_a[component];
        const double tb = tangent_b[component];
        const double tc = tangent_c[component];
        if (!(na == na) || !(nb == nb) || !(nc == nc) ||
                !(ta == ta) || !(tb == tb) || !(tc == tc) ||
                na > 3.402823466e+38 || na < -3.402823466e+38 ||
                nb > 3.402823466e+38 || nb < -3.402823466e+38 ||
                nc > 3.402823466e+38 || nc < -3.402823466e+38 ||
                ta > 3.402823466e+38 || ta < -3.402823466e+38 ||
                tb > 3.402823466e+38 || tb < -3.402823466e+38 ||
                tc > 3.402823466e+38 || tc < -3.402823466e+38) return false;
        normal[component] = wa * na + wb * nb + wc * nc;
        tangent[component] = wa * ta + wb * tb + wc * tc;
    }

    const double normal_length_sq = normal[0] * normal[0] +
            normal[1] * normal[1] + normal[2] * normal[2];
    if (!(normal_length_sq > 1.0e-12) || normal_length_sq != normal_length_sq) return false;
    const double inverse_normal_length = 1.0 / sqrt(normal_length_sq);
    for (int component = 0; component < 3; ++component)
        normal[component] *= inverse_normal_length;

    const double projection = tangent[0] * normal[0] +
            tangent[1] * normal[1] + tangent[2] * normal[2];
    for (int component = 0; component < 3; ++component)
        tangent[component] -= normal[component] * projection;
    const double tangent_length_sq = tangent[0] * tangent[0] +
            tangent[1] * tangent[1] + tangent[2] * tangent[2];
    if (!(tangent_length_sq > 1.0e-12) || tangent_length_sq != tangent_length_sq) return false;
    const double inverse_tangent_length = 1.0 / sqrt(tangent_length_sq);
    for (int component = 0; component < 3; ++component) {
        tangent[component] *= inverse_tangent_length;
        if (!(normal[component] == normal[component]) ||
                !(tangent[component] == tangent[component]) ||
                normal[component] > 3.402823466e+38 || normal[component] < -3.402823466e+38 ||
                tangent[component] > 3.402823466e+38 || tangent[component] < -3.402823466e+38) return false;
        out_normal[component] = (float)normal[component];
        out_tangent[component] = (float)tangent[component];
    }

    const double handedness = wa * handedness_a + wb * handedness_b + wc * handedness_c;
    if (!(handedness == handedness) || handedness > 3.402823466e+38 ||
            handedness < -3.402823466e+38 || fabs(handedness) < 1.0e-6) {
        out_normal[0] = 0.0f; out_normal[1] = 0.0f; out_normal[2] = 1.0f;
        out_tangent[0] = 1.0f; out_tangent[1] = 0.0f; out_tangent[2] = 0.0f;
        return false;
    }
    *out_handedness = handedness < 0.0 ? -1.0f : 1.0f;
    return true;
}

/* Fog colour-ramp helpers. Godot 3.5 can tint fog with a gradient texture;
 * the port has no such texture path yet. This helper samples a four-stop
 * ramp so the math and clamping are ready and testable. */
static inline float xbox360_fog_ramp_sample(const float ramp[4], float t) {
    if (!ramp) return 0.0f;
    if (!(t == t)) t = 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    const float scaled = t * 3.0f;
    const int index = (int)floorf(scaled);
    const int next = index < 3 ? index + 1 : 3;
    const float fraction = scaled - (float)index;
    float a = ramp[index];
    float b = ramp[next];
    if (!(a == a)) a = 0.0f;
    if (!(b == b)) b = a;
    if (a < 0.0f) a = 0.0f;
    if (a > 1.0f) a = 1.0f;
    if (b < 0.0f) b = 0.0f;
    if (b > 1.0f) b = 1.0f;
    return a + (b - a) * fraction;
}

/* Sample a four-stop RGB fog colour ramp. Each stop holds three colour
 * channels; the math mirrors xbox360_fog_ramp_sample, so the ramp clamps,
 * interpolates and stays NaN-safe. The port has no gradient-texture path yet. */
static inline void xbox360_fog_color_ramp_sample(const float ramp[4][3], float t,
        float out[3]) {
    if (!out) return;
    if (!ramp) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
    if (!(t == t)) t = 0.0f;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    const float scaled = t * 3.0f;
    const int index = (int)floorf(scaled);
    const int next = index < 3 ? index + 1 : 3;
    const float fraction = scaled - (float)index;
    for (int channel = 0; channel < 3; ++channel) {
        float a = ramp[index][channel];
        float b = ramp[next][channel];
        if (!(a == a)) a = 0.0f;
        if (!(b == b)) b = a;
        if (a < 0.0f) a = 0.0f;
        if (a > 1.0f) a = 1.0f;
        if (b < 0.0f) b = 0.0f;
        if (b > 1.0f) b = 1.0f;
        out[channel] = a + (b - a) * fraction;
    }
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

/* Depth-aware weight for the CPU SSAO blur. sharpness is Godot's
 * Environment.ssao_bilateral_sharpness: a neighbour stops contributing when
 * its depth differs from the centre by 1/sharpness of the centre depth. */
static inline float xbox360_ssao_bilateral_weight(float center_depth,
        float sample_depth, float sharpness) {
    if (!(center_depth > 0.0f) || center_depth != center_depth) return 0.0f;
    if (!(sample_depth > 0.0f) || sample_depth != sample_depth) return 1.0f;
    if (!(sharpness > 0.0f)) sharpness = 1.0f;
    if (sharpness > 64.0f) sharpness = 64.0f;
    const float difference = fabsf(sample_depth - center_depth) / center_depth;
    return xbox360_clampf(1.0f - difference * sharpness, 0.0f, 1.0f);
}

/* Bilateral blur of one float SSAO channel. Neighbours are weighted by
 * xbox360_ssao_bilateral_weight, so an occlusion edge across a depth
 * discontinuity stays sharp. temp must not alias occlusion. Radius is clamped
 * to 4; radius 0 copies the channel unchanged. */
static inline void xbox360_ssao_blur_channel(float *occlusion, float *temp,
        const float *depths, int width, int height, int radius, float sharpness) {
    if (!occlusion || !temp || !depths || width <= 0 || height <= 0) return;
    if (radius > 4) radius = 4;
    if (radius <= 0) {
        const size_t count = (size_t)width * (size_t)height;
        for (size_t i = 0; i < count; ++i) temp[i] = occlusion[i];
        for (size_t i = 0; i < count; ++i) occlusion[i] = temp[i];
        return;
    }
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const size_t index = (size_t)y * (size_t)width + (size_t)x;
            const float center_depth = depths[index];
            if (!(center_depth > 0.0f) || center_depth != center_depth ||
                    center_depth >= 3.0e38f) {
                temp[index] = occlusion[index];
                continue;
            }
            float sum = 0.0f;
            float weight_sum = 0.0f;
            for (int dy = -radius; dy <= radius; ++dy) {
                const int sy = y + dy;
                if (sy < 0 || sy >= height) continue;
                for (int dx = -radius; dx <= radius; ++dx) {
                    const int sx = x + dx;
                    if (sx < 0 || sx >= width) continue;
                    const size_t sample_index = (size_t)sy * (size_t)width + (size_t)sx;
                    const float weight = xbox360_ssao_bilateral_weight(center_depth,
                            depths[sample_index], sharpness);
                    if (!(weight > 0.0f)) continue;
                    sum += occlusion[sample_index] * weight;
                    weight_sum += weight;
                }
            }
            temp[index] = weight_sum > 0.0f ? sum / weight_sum : occlusion[index];
        }
    }
    const size_t count = (size_t)width * (size_t)height;
    for (size_t i = 0; i < count; ++i) occlusion[i] = temp[i];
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
 * still contribute on the CPU byte framebuffer; strength scales extraction.
 * luminance_cap is Godot's Environment.glow_hdr_luminance_cap: luminance above
 * the cap is clamped before the threshold, so a low cap removes the brightest
 * glow. Invalid or non-positive caps use the Godot default of 12. */
static inline uint32_t xbox360_glow_extract(uint32_t color, float threshold,
        float strength, float luminance_cap = 12.0f) {
    if ((color >> 24) == 0u) return 0;
    if (threshold != threshold || threshold < 0.0f) threshold = 0.0f;
    if (threshold > 0.99f) threshold = 0.99f;
    if (strength != strength || strength <= 0.0f) return 0;
    if (!(luminance_cap > 0.0f) || luminance_cap != luminance_cap) luminance_cap = 12.0f;
    if (luminance_cap > 64.0f) luminance_cap = 64.0f;
    const float r = (float)((color >> 16) & 255u) / 255.0f;
    const float g = (float)((color >> 8) & 255u) / 255.0f;
    const float b = (float)(color & 255u) / 255.0f;
    float luminance = r * 0.2126f + g * 0.7152f + b * 0.0722f;
    if (luminance > luminance_cap) luminance = luminance_cap;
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

/* Pinned Godot 3.5.3 ParticlesMaterial emission shapes. The CPU spawn path has
 * one branch per shape here, including the POINTS and DIRECTED_POINTS
 * point-texture shapes, so unknown future shapes are the only rejected ones. */
enum Xbox360ParticleEmissionShape {
    XBOX360_PARTICLE_EMISSION_POINT = 0,
    XBOX360_PARTICLE_EMISSION_SPHERE = 1,
    XBOX360_PARTICLE_EMISSION_BOX = 2,
    XBOX360_PARTICLE_EMISSION_POINTS = 3,
    XBOX360_PARTICLE_EMISSION_DIRECTED_POINTS = 4,
    XBOX360_PARTICLE_EMISSION_RING = 5
};

/* Sample the sphere emission shell exactly like the pinned 3.5.3 particle
 * shader: two uniforms map to a point on the surface, not inside the volume. */
static inline void xbox360_particle_sphere_shell_position(float radius, float random_a,
        float random_b, float out[3]) {
    if (!out) return;
    if (!(radius > 0.0f) || radius != radius) radius = 0.0f;
    if (!(random_a >= 0.0f)) random_a = 0.0f;
    if (!(random_b >= 0.0f)) random_b = 0.0f;
    if (random_a > 1.0f) random_a = 1.0f;
    if (random_b > 1.0f) random_b = 1.0f;
    const float s = random_a * 2.0f - 1.0f;
    const float t = random_b * 6.28318530717958647692f;
    const float radial = radius * sqrtf(xbox360_clampf(1.0f - s * s, 0.0f, 1.0f));
    out[0] = radial * cosf(t);
    out[1] = radial * sinf(t);
    out[2] = radius * s;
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

/* Godot's ParticlesMaterial selects a row-major emission point using a
 * uniform [0, point_count) index. Keep the helper deterministic for fixtures. */
static inline int xbox360_particle_point_texture_index(float sample, int point_count) {
    if (point_count <= 0) return -1;
    if (!(sample >= 0.0f)) sample = 0.0f;
    if (sample >= 1.0f) sample = 0.99999994f;
    const int index = (int)(sample * (float)point_count);
    return index < point_count ? index : point_count - 1;
}

/* Match ParticlesMaterial's directed-point tangent frame:
 * tangent = cross(v0, normal), bitangent = cross(tangent, normal). */
static inline void xbox360_particle_orient_to_emission_normal(
        const float direction[3], const float normal[3], float result[3]) {
    if (!direction || !normal || !result) return;
    float n[3] = { normal[0], normal[1], normal[2] };
    const float normal_length = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (!(normal_length > 1.0e-6f)) {
        result[0] = direction[0];
        result[1] = direction[1];
        result[2] = direction[2];
        return;
    }
    /* The pinned ParticlesMaterial shader normalizes its tangent and
     * bitangent, but uses the sampled normal as-is for the third basis axis. */
    const float v0[3] = { 0.0f, fabsf(n[2]) < 0.999f ? 0.0f : 1.0f,
            fabsf(n[2]) < 0.999f ? 1.0f : 0.0f };
    float tangent[3] = {
        v0[1] * n[2] - v0[2] * n[1],
        v0[2] * n[0] - v0[0] * n[2],
        v0[0] * n[1] - v0[1] * n[0]
    };
    const float tangent_length = sqrtf(tangent[0] * tangent[0] +
            tangent[1] * tangent[1] + tangent[2] * tangent[2]);
    if (!(tangent_length > 1.0e-6f)) {
        result[0] = direction[0];
        result[1] = direction[1];
        result[2] = direction[2];
        return;
    }
    const float inverse_tangent = 1.0f / tangent_length;
    tangent[0] *= inverse_tangent; tangent[1] *= inverse_tangent; tangent[2] *= inverse_tangent;
    const float bitangent[3] = {
        tangent[1] * n[2] - tangent[2] * n[1],
        tangent[2] * n[0] - tangent[0] * n[2],
        tangent[0] * n[1] - tangent[1] * n[0]
    };
    result[0] = tangent[0] * direction[0] + bitangent[0] * direction[1] + n[0] * direction[2];
    result[1] = tangent[1] * direction[0] + bitangent[1] * direction[1] + n[1] * direction[2];
    result[2] = tangent[2] * direction[0] + bitangent[2] * direction[1] + n[2] * direction[2];
}

/* FLAG_DISABLE_Z uses the 2D normal texture's XY basis directly, matching
 * ParticlesMaterial's mat2(normal.xy, normal.yx * vec2(1, -1)) transform. */
static inline void xbox360_particle_orient_to_emission_normal_2d(
        const float direction[3], const float normal[3], float result[3]) {
    if (!direction || !normal || !result) return;
    result[0] = normal[0] * direction[0] + normal[1] * direction[1];
    result[1] = normal[1] * direction[0] - normal[0] * direction[1];
    result[2] = 0.0f;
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

/* Pinned Godot 3.5.3 VisualServer::ParticlesDrawOrder values. Draw order is a
 * painting order: later entries cover earlier entries. */
enum Xbox360ParticlesDrawOrder {
    XBOX360_PARTICLES_DRAW_INDEX = 0,
    XBOX360_PARTICLES_DRAW_LIFETIME = 1,
    XBOX360_PARTICLES_DRAW_VIEW_DEPTH = 2
};

static inline float xbox360_particle_order_key(const float *keys, int index) {
    const float value = keys[index];
    if (value != value) return 3.402823466e+38f;
    return value;
}

/* Stable draw-order permutation for CPU particles. output receives storage
 * indices in painting order:
 * - INDEX keeps storage order.
 * - LIFETIME paints the particle with the least remaining life first, so
 *   newer particles cover older ones.
 * - VIEW_DEPTH paints the farthest view-space Z first. View-space Z is
 *   negative in front of the camera, so the most negative value paints first.
 * Ties keep storage order and NaN keys paint last. A missing key array falls
 * back to INDEX order. Returns the number of written indices, or 0 for
 * invalid arguments. */
static inline int xbox360_particle_draw_order(int order, int count,
        const float *remaining_lifetimes, const float *view_depths, int *output) {
    if (!output || count <= 0) return 0;
    for (int i = 0; i < count; ++i) output[i] = i;
    const float *keys = NULL;
    if (order == XBOX360_PARTICLES_DRAW_LIFETIME) keys = remaining_lifetimes;
    else if (order == XBOX360_PARTICLES_DRAW_VIEW_DEPTH) keys = view_depths;
    if (!keys) return count;
    for (int i = 1; i < count; ++i) {
        const int item = output[i];
        const float key = xbox360_particle_order_key(keys, item);
        int j = i - 1;
        while (j >= 0 && xbox360_particle_order_key(keys, output[j]) > key) {
            output[j + 1] = output[j];
            --j;
        }
        output[j + 1] = item;
    }
    return count;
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
 * The scene renderer uses the accumulator helpers below for its lighting; this
 * single-channel form stays for small colour operations. */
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

/* Linear-light 3D vertex lighting. Ambient, light and specular-tint colours
 * arrive as sRGB floats (the authored value divided by 255). They are decoded
 * to linear, the diffuse and specular terms mix there, and the result is
 * encoded back to sRGB for the 8-bit scene buffer. The scene renderer keeps
 * the light geometry (direction, cone, attenuation) in rasterizer_xbox360.cpp
 * and passes the resulting intensity here. */
struct Xbox360LinearLightAccum {
    float illumination[3];
    float specular[3];
};

static inline void xbox360_linear_light_accumulator_clear(Xbox360LinearLightAccum &accum) {
    for (int i = 0; i < 3; ++i) {
        accum.illumination[i] = 0.0f;
        accum.specular[i] = 0.0f;
    }
}

static inline float xbox360_linear_light_clamp01(float value) {
    if (!(value >= 0.0f)) return 0.0f;
    return value > 1.0f ? 1.0f : value;
}

static inline void xbox360_linear_light_add_ambient(Xbox360LinearLightAccum &accum,
        const float ambient_srgb[3], float diffuse_scale) {
    if (!ambient_srgb || !(diffuse_scale >= 0.0f)) return;
    for (int i = 0; i < 3; ++i) {
        const float ambient = xbox360_srgb_to_linear_channel(
                xbox360_linear_light_clamp01(ambient_srgb[i]));
        accum.illumination[i] += ambient * diffuse_scale;
    }
}

/* Add ambient reflection in linear light. The ambient colour stands for a
 * constant environment of that radiance. `fresnel` must already be linear
 * reflectance at the view angle, so no sRGB decode runs on it. */
static inline void xbox360_linear_light_add_ambient_specular(
        Xbox360LinearLightAccum &accum, const float ambient_srgb[3],
        const float fresnel[3], float roughness) {
    if (!ambient_srgb || !fresnel) return;
    const float weight = xbox360_pbr_ambient_weight(roughness);
    if (weight <= 0.0f) return;
    for (int i = 0; i < 3; ++i) {
        const float ambient = xbox360_srgb_to_linear_channel(
                xbox360_linear_light_clamp01(ambient_srgb[i]));
        const float reflectance = fresnel[i] == fresnel[i] ?
                xbox360_linear_light_clamp01(fresnel[i]) : 0.0f;
        accum.specular[i] += ambient * reflectance * weight;
    }
}

static inline void xbox360_linear_light_add_diffuse(Xbox360LinearLightAccum &accum,
        const float light_srgb[3], float intensity, bool negative) {
    if (!light_srgb || !(intensity == intensity) || intensity < 0.0f) return;
    const float sign = negative ? -1.0f : 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float light = xbox360_srgb_to_linear_channel(
                xbox360_linear_light_clamp01(light_srgb[i]));
        accum.illumination[i] += sign * light * intensity;
    }
}

/* Add a specular term whose tint is already linear light. The sRGB decoder in
 * `xbox360_linear_light_add_diffuse` must not run on Fresnel reflectance
 * values, because they are physical linear weights, not authored sRGB colours.
 * Specular has its own accumulator call for that reason. */
static inline void xbox360_linear_light_add_specular_linear(
        Xbox360LinearLightAccum &accum, const float light_srgb[3],
        float intensity, const float linear_tint[3], bool negative) {
    if (!light_srgb || !linear_tint) return;
    if (!(intensity == intensity) || intensity <= 0.0f) return;
    const float sign = negative ? -1.0f : 1.0f;
    for (int i = 0; i < 3; ++i) {
        const float light = xbox360_srgb_to_linear_channel(
                xbox360_linear_light_clamp01(light_srgb[i]));
        accum.specular[i] += sign * light * intensity *
                xbox360_linear_light_clamp01(linear_tint[i]);
    }
}

static inline void xbox360_linear_light_resolve(const float albedo_srgb[3],
        const Xbox360LinearLightAccum &accum, float out_srgb[3]) {
    if (!albedo_srgb || !out_srgb) return;
    for (int i = 0; i < 3; ++i) {
        float illumination = accum.illumination[i];
        if (!(illumination == illumination)) illumination = 0.0f;
        if (illumination < 0.0f) illumination = 0.0f;
        if (illumination > 4.0f) illumination = 4.0f;
        float linear = xbox360_srgb_to_linear_channel(
                xbox360_linear_light_clamp01(albedo_srgb[i])) * illumination;
        const float specular = accum.specular[i];
        if (specular == specular) linear += specular;
        out_srgb[i] = xbox360_linear_to_srgb_channel(linear);
    }
}

/* Transparent-triangle sort key. The farthest vertex depth gives the first
 * order pass in xbox360_order_transparent_triangles(); the screen-space depth
 * planes then correct pairs that overlap. */
static inline float xbox360_transparent_triangle_depth_key(float d0, float d1, float d2) {
    float key = d0;
    if (d1 != d1 || d2 != d2 || d0 != d0) return 0.0f;
    if (d1 > key) key = d1;
    if (d2 > key) key = d2;
    if (key != key) return 0.0f;
    return key;
}


/* Deterministic 3D value-noise turbulence force for CPU particles. The force
 * is bounded by strength and is stable for identical position/time inputs.
 * This is a building block for the remaining particle turbulence feature;
 * ParticlesMaterial turbulence properties are not yet wired into the renderer. */
static inline float xbox360_particle_noise3(int ix, int iy, int iz, int seed) {
    /* Unsigned so the lattice products wrap instead of overflowing int. */
    unsigned int h = ((unsigned int)ix * 73856093u) ^ ((unsigned int)iy * 19349663u) ^
            ((unsigned int)iz * 83492791u) ^ ((unsigned int)seed * 2654435761u);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return (float)(h & 0x00FFFFFFu) / (float)0x01000000u;
}

static inline float xbox360_particle_value_noise(float x, float y, float z) {
    /* NaN or huge coordinates cannot convert to int. */
    if (!(fabsf(x) < 1.0e9f)) x = 0.0f;
    if (!(fabsf(y) < 1.0e9f)) y = 0.0f;
    if (!(fabsf(z) < 1.0e9f)) z = 0.0f;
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
    /* The renderer runs this at zero strength; skip 24 hashes per particle. */
    if (strength == 0.0f) {
        out[0] = out[1] = out[2] = 0.0f;
        return;
    }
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
 * render-target MSAA path (2x/4x); host-tested. */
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

/* Sample position inside one pixel for CPU multisampling. Count 2 uses two
 * diagonal samples; count 4 uses the rotated-grid layout; other counts fall
 * back to the pixel centre (single-sample behaviour). Offsets are relative to
 * the pixel's upper-left corner and stay inside [0, 1). */
static inline void xbox360_msaa_sample_offset(int sample, int count, float *out_x,
        float *out_y) {
    static const float sample_4x[4][2] = {
        { 0.375f, 0.125f },
        { 0.875f, 0.375f },
        { 0.125f, 0.625f },
        { 0.625f, 0.875f }
    };
    static const float sample_2x[2][2] = {
        { 0.25f, 0.25f },
        { 0.75f, 0.75f }
    };
    float x = 0.5f;
    float y = 0.5f;
    if (count == 4) {
        const int index = sample >= 0 && sample < 4 ? sample : 0;
        x = sample_4x[index][0];
        y = sample_4x[index][1];
    } else if (count == 2) {
        const int index = sample >= 0 && sample < 2 ? sample : 0;
        x = sample_2x[index][0];
        y = sample_2x[index][1];
    }
    if (out_x) *out_x = x;
    if (out_y) *out_y = y;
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

/* Screen-space triangle for transparent ordering. After the perspective
 * divide, depth is affine over the triangle in screen space, so each triangle
 * has a depth plane d = a*x + b*y + c. Ordering with these planes is more
 * exact than the farthest-vertex key: two triangles that share screen area are
 * compared where they overlap, not by their extreme depths. */
struct Xbox360TransparentOrderTriangle {
    float x[3];
    float y[3];
    float depth[3];
};

/* Solve the screen-space depth plane through the three vertices. Returns false
 * for a degenerate screen triangle, for example one collapsed to a line. */
static inline bool xbox360_transparent_depth_plane(
        const Xbox360TransparentOrderTriangle &triangle, float *a, float *b, float *c) {
    const double x0 = triangle.x[0], y0 = triangle.y[0];
    const double x1 = triangle.x[1], y1 = triangle.y[1];
    const double x2 = triangle.x[2], y2 = triangle.y[2];
    const double det = x0 * (y1 - y2) - y0 * (x1 - x2) + (x1 * y2 - x2 * y1);
    if (!(det > 1.0e-9 || det < -1.0e-9)) return false;
    const double d0 = triangle.depth[0], d1 = triangle.depth[1], d2 = triangle.depth[2];
    if (a) *a = (float)((d0 * (y1 - y2) - y0 * (d1 - d2) + (d1 * y2 - d2 * y1)) / det);
    if (b) *b = (float)((x0 * (d1 - d2) - d0 * (x1 - x2) + (x1 * d2 - x2 * d1)) / det);
    if (c) *c = (float)((x0 * (y1 * d2 - y2 * d1) - y0 * (x1 * d2 - x2 * d1) +
            d0 * (x1 * y2 - x2 * y1)) / det);
    return true;
}

static inline float xbox360_transparent_plane_depth(float a, float b, float c,
        float x, float y) {
    return a * x + b * y + c;
}

/* Compare two triangles where they share screen area. Returns 1 when the first
 * triangle is behind the second over the whole shared area, -1 when it is in
 * front, and 0 when the pair is ambiguous: the screen boxes miss each other or
 * the depth planes cross inside the shared box. */
static inline int xbox360_transparent_triangle_depth_relation(
        const Xbox360TransparentOrderTriangle &first,
        const Xbox360TransparentOrderTriangle &second) {
    float a0 = 0.0f, b0 = 0.0f, c0 = 0.0f;
    float a1 = 0.0f, b1 = 0.0f, c1 = 0.0f;
    if (!xbox360_transparent_depth_plane(first, &a0, &b0, &c0)) return 0;
    if (!xbox360_transparent_depth_plane(second, &a1, &b1, &c1)) return 0;
    float left = first.x[0], right = first.x[0];
    float top = first.y[0], bottom = first.y[0];
    for (int i = 1; i < 3; ++i) {
        if (first.x[i] < left) left = first.x[i];
        if (first.x[i] > right) right = first.x[i];
        if (first.y[i] < top) top = first.y[i];
        if (first.y[i] > bottom) bottom = first.y[i];
    }
    float second_left = second.x[0], second_right = second.x[0];
    float second_top = second.y[0], second_bottom = second.y[0];
    for (int i = 1; i < 3; ++i) {
        if (second.x[i] < second_left) second_left = second.x[i];
        if (second.x[i] > second_right) second_right = second.x[i];
        if (second.y[i] < second_top) second_top = second.y[i];
        if (second.y[i] > second_bottom) second_bottom = second.y[i];
    }
    if (second_left > left) left = second_left;
    if (second_right < right) right = second_right;
    if (second_top > top) top = second_top;
    if (second_bottom < bottom) bottom = second_bottom;
    if (!(right > left) || !(bottom > top)) return 0;
    float minimum = 0.0f;
    float maximum = 0.0f;
    for (int corner = 0; corner < 4; ++corner) {
        const float sx = (corner & 1) ? right : left;
        const float sy = (corner & 2) ? bottom : top;
        const float difference = xbox360_transparent_plane_depth(a0, b0, c0, sx, sy) -
                xbox360_transparent_plane_depth(a1, b1, c1, sx, sy);
        if (corner == 0) { minimum = difference; maximum = difference; }
        if (difference < minimum) minimum = difference;
        if (difference > maximum) maximum = difference;
    }
    /* Larger depth is farther from the camera. */
    if (minimum > 0.0f) return 1;
    if (maximum < 0.0f) return -1;
    return 0;
}

/* Back-to-front transparent ordering with a Newell-style pass. The order starts
 * from the farthest-vertex key, then adjacent pairs swap when their depth
 * planes prove that the later triangle is behind the earlier one over their
 * shared screen area. Returns true when no adjacent pair is provably wrong.
 * Returns false when the pairwise relations form a cycle; the order is then the
 * best available pass result, and the caller reports the conflict once. This
 * fixes ordering for triangles that overlap in depth but do not intersect. It
 * does not split geometry, so intersecting or cyclic triangles stay
 * approximate. */
static inline bool xbox360_order_transparent_triangles(
        const Xbox360TransparentOrderTriangle *triangles, int count, int *order) {
    if (!order) return false;
    if (count <= 0) return true;
    if (!triangles) return false;
    for (int i = 0; i < count; ++i) {
        const float key = xbox360_transparent_triangle_depth_key(
                triangles[i].depth[0], triangles[i].depth[1], triangles[i].depth[2]);
        int j = i - 1;
        while (j >= 0) {
            const int other = order[j];
            const float other_key = xbox360_transparent_triangle_depth_key(
                    triangles[other].depth[0], triangles[other].depth[1],
                    triangles[other].depth[2]);
            if (!(other_key < key)) break;
            order[j + 1] = other;
            --j;
        }
        order[j + 1] = i;
    }
    const int max_passes = count > 2 ? count : 2;
    for (int pass = 0; pass < max_passes; ++pass) {
        bool swapped = false;
        for (int i = 0; i + 1 < count; ++i) {
            const int near_index = order[i];
            const int far_index = order[i + 1];
            if (xbox360_transparent_triangle_depth_relation(
                    triangles[far_index], triangles[near_index]) == 1) {
                order[i] = far_index;
                order[i + 1] = near_index;
                swapped = true;
            }
        }
        if (!swapped) break;
    }
    for (int i = 0; i + 1 < count; ++i) {
        if (xbox360_transparent_triangle_depth_relation(
                triangles[order[i + 1]], triangles[order[i]]) == 1) return false;
    }
    return true;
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


/* Signed EAC R11 stores a signed 8-bit base codeword and expands to the
 * normalized [-1023, 1023] domain before mapping into the RGBA8 cache. */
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
    const int raw_base = (int)((bits >> 56) & 0xFF);
    int base = raw_base < 128 ? raw_base : raw_base - 256;
    if (base == -128) base = -127;
    const int multiplier = (int)((bits >> 52) & 0xF);
    const int table_index = (int)((bits >> 48) & 0xF);
    const int modifier_scale = multiplier ? multiplier * 8 : 1;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const int index = (int)((bits >> ((15 - (x * 4 + y)) * 3)) & 0x7);
            int value = base * 8 + modifier_table[table_index][index] * modifier_scale;
            if (value < -1023) value = -1023;
            if (value > 1023) value = 1023;
            const int biased = value + 1023;
            const uint8_t value8 = (uint8_t)((biased * 255 + 1023) / 2046);
            uint8_t *pixel = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
            pixel[0] = value8;
            pixel[1] = 0;
            pixel[2] = 0;
            pixel[3] = 255;
        }
    }
}

static inline void xbox360_decode_eac_rg11s_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    uint8_t red[4 * 4 * 4];
    uint8_t green[4 * 4 * 4];
    xbox360_decode_eac_r11s_block(block, red, 16);
    xbox360_decode_eac_r11s_block(block + 8, green, 16);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            uint8_t *pixel = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
            const size_t offset = ((size_t)y * 4 + (size_t)x) * 4;
            pixel[0] = red[offset];
            pixel[1] = green[offset];
            pixel[2] = 0;
            pixel[3] = 255;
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
            uint8_t pixels[4 * 4 * 4];
            xbox360_decode_eac_r11s_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 8,
                    pixels, 16);
            for (int y = 0; y < 4 && by * 4 + y < height; ++y) {
                for (int x = 0; x < 4 && bx * 4 + x < width; ++x) {
                    const size_t dst = ((size_t)(by * 4 + y) * (size_t)width + (size_t)(bx * 4 + x)) * 4;
                    const size_t src = ((size_t)y * 4 + (size_t)x) * 4;
                    for (int channel = 0; channel < 4; ++channel) destination[dst + channel] = pixels[src + channel];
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
            uint8_t pixels[4 * 4 * 4];
            xbox360_decode_eac_rg11s_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    pixels, 16);
            for (int y = 0; y < 4 && by * 4 + y < height; ++y) {
                for (int x = 0; x < 4 && bx * 4 + x < width; ++x) {
                    const size_t dst = ((size_t)(by * 4 + y) * (size_t)width + (size_t)(bx * 4 + x)) * 4;
                    const size_t src = ((size_t)y * 4 + (size_t)x) * 4;
                    for (int channel = 0; channel < 4; ++channel) destination[dst + channel] = pixels[src + channel];
                }
            }
        }
    }
    return true;
}


static const unsigned char xbox360_bc7_partition_bits[512] = {
    80, 80, 80, 80, 64, 64, 64, 64, 84, 84, 84, 84, 64, 80, 80, 84, 0, 64, 64, 80, 80, 84, 84, 85, 64, 80, 84, 85, 0, 64, 80, 84,
    0, 0, 64, 80, 80, 84, 85, 85, 0, 64, 84, 85, 0, 0, 64, 84, 64, 84, 85, 85, 0, 0, 85, 85, 0, 85, 85, 85, 0, 0, 0, 85,
    0, 1, 21, 85, 84, 64, 0, 0, 0, 0, 1, 21, 84, 80, 64, 0, 80, 64, 0, 0, 0, 1, 5, 21, 0, 0, 1, 5, 84, 80, 80, 64,
    80, 64, 64, 0, 0, 1, 1, 5, 20, 20, 20, 20, 80, 20, 20, 5, 64, 84, 21, 1, 0, 85, 85, 0, 84, 64, 1, 21, 80, 65, 65, 5,
    68, 68, 68, 68, 0, 85, 0, 85, 68, 17, 68, 17, 80, 80, 5, 5, 80, 5, 80, 5, 68, 68, 17, 17, 20, 65, 20, 65, 68, 17, 17, 68,
    84, 80, 5, 21, 64, 80, 5, 1, 80, 16, 4, 5, 80, 81, 69, 5, 20, 65, 65, 20, 80, 5, 5, 80, 20, 20, 65, 65, 0, 20, 20, 0,
    4, 21, 4, 0, 16, 84, 16, 0, 0, 16, 84, 16, 0, 4, 21, 4, 20, 5, 65, 80, 80, 20, 5, 65, 20, 80, 65, 5, 80, 65, 5, 20,
    20, 5, 5, 65, 20, 80, 80, 65, 84, 21, 1, 64, 64, 1, 21, 84, 0, 85, 80, 80, 80, 80, 85, 0, 16, 16, 21, 21, 4, 4, 84, 84,
    80, 80, 104, 170, 64, 80, 90, 106, 0, 66, 90, 90, 168, 160, 80, 84, 0, 0, 165, 165, 80, 80, 160, 160, 160, 160, 85, 85, 80, 80, 90, 90,
    0, 0, 85, 170, 0, 85, 85, 170, 0, 85, 170, 170, 144, 144, 144, 144, 148, 148, 148, 148, 164, 164, 164, 164, 80, 148, 165, 169, 80, 66, 10, 42,
    64, 80, 148, 165, 84, 80, 66, 10, 0, 165, 165, 165, 160, 160, 160, 85, 84, 84, 168, 168, 64, 64, 106, 106, 0, 80, 164, 164, 0, 5, 26, 26,
    164, 164, 80, 0, 144, 144, 165, 170, 20, 105, 105, 20, 0, 20, 105, 105, 160, 133, 133, 160, 20, 20, 130, 170, 80, 164, 164, 80, 0, 2, 90, 106,
    0, 128, 165, 169, 168, 160, 144, 80, 80, 144, 160, 168, 36, 36, 36, 36, 0, 85, 170, 0, 36, 73, 146, 36, 36, 146, 73, 36, 80, 10, 165, 80,
    80, 165, 10, 80, 68, 68, 170, 170, 0, 0, 102, 102, 160, 165, 160, 165, 160, 80, 160, 80, 40, 105, 40, 105, 68, 170, 170, 68, 0, 102, 102, 102,
    68, 68, 68, 170, 168, 84, 168, 84, 128, 149, 128, 149, 0, 150, 150, 150, 168, 84, 84, 168, 128, 149, 149, 128, 20, 20, 20, 170, 0, 0, 150, 150,
    20, 20, 170, 170, 160, 80, 80, 160, 160, 165, 165, 160, 0, 0, 0, 150, 128, 64, 128, 64, 168, 169, 168, 169, 68, 170, 170, 170, 84, 82, 74, 42,
};

/* First subset-1 anchor texel for each of the 64 two-subset partitions. */
static const unsigned char xbox360_bc7_anchor2[64] = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
    15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
    15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6,
    6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15,
};

/* Anchor texels for subsets 1 and 2 of each three-subset partition. */
static const unsigned char xbox360_bc7_anchor3[64] = {
    3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3,
    3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15,
    8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15,
    3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3,
};
static const unsigned char xbox360_bc7_anchor3b[64] = {
    15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8,
    15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8,
    15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8,
    15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8,
};

/* BC7 (BPTC RGBA) block decoding for the RGBA8 CPU texture cache.
 * The partition shapes, anchor texels and weight tables are the standard BPTC
 * tables; the bit unpacking follows the BPTC block layout (LLSB first). */
struct Xbox360Bc7Stream {
    uint64_t low;
    uint64_t high;
};

static inline int xbox360_bc7_read_bits(Xbox360Bc7Stream &stream, int count) {
    if (count <= 0) return 0;
    const uint64_t mask = (count >= 64) ? ~(uint64_t)0 : ((uint64_t)1 << count) - 1;
    const uint64_t bits = stream.low & mask;
    stream.low = (stream.low >> count) | ((stream.high & mask) << (64 - count));
    stream.high >>= count;
    return (int)bits;
}

static inline int xbox360_bc7_partition_texel(int subsets, int partition, int texel) {
    const int table = (subsets == 2) ? 0 : 1;
    const int index = (table * 64 + (partition & 63)) * 4 + (texel >> 2);
    return (xbox360_bc7_partition_bits[index] >> ((texel & 3) * 2)) & 3;
}

static inline int xbox360_bc7_anchor_texel(int subsets, int subset, int partition) {
    if (subset == 0) return 0;
    if (subsets == 2) return xbox360_bc7_anchor2[partition & 63];
    return (subset == 1) ? xbox360_bc7_anchor3[partition & 63] : xbox360_bc7_anchor3b[partition & 63];
}

static inline int xbox360_bc7_interpolate(int a, int b, const int *weights, int index) {
    return (a * (64 - weights[index]) + b * weights[index] + 32) >> 6;
}

static inline void xbox360_decode_bptc_bc7_block(const uint8_t *block, uint8_t *rgba,
        int stride_bytes) {
    if (!block || !rgba || stride_bytes < 16) return;
    static const int weight2[4] = { 0, 21, 43, 64 };
    static const int weight3[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
    static const int weight4[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };
    static const unsigned char mode_has_pbits = 0xCB; /* modes 0, 1, 3, 6 and 7 */
    static const unsigned char colour_bits[8] = { 4, 6, 5, 7, 5, 7, 7, 5 };
    static const unsigned char alpha_bits[8] = { 0, 0, 0, 0, 6, 8, 7, 5 };

    if (!block || !rgba) return;
    Xbox360Bc7Stream stream;
    stream.low = 0;
    stream.high = 0;
    for (int i = 7; i >= 0; --i) stream.low = (stream.low << 8) | block[i];
    for (int i = 15; i >= 8; --i) stream.high = (stream.high << 8) | block[i];

    int mode = 0;
    while (mode < 8 && xbox360_bc7_read_bits(stream, 1) == 0) ++mode;
    if (mode >= 8) {
        /* Reserved mode: write transparent black, as the hardware decoders do. */
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                uint8_t *pixel = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
                pixel[0] = pixel[1] = pixel[2] = pixel[3] = 0;
            }
        }
        return;
    }

    const int subsets = (mode == 0 || mode == 2) ? 3
            : ((mode == 1 || mode == 3 || mode == 7) ? 2 : 1);
    const int partition = (subsets > 1) ? xbox360_bc7_read_bits(stream, mode == 0 ? 4 : 6) : 0;
    const int endpoint_count = subsets * 2;
    int rotation = 0;
    int index_selection = 0;
    if (mode == 4 || mode == 5) {
        rotation = xbox360_bc7_read_bits(stream, 2);
        if (mode == 4) index_selection = xbox360_bc7_read_bits(stream, 1);
    }

    int endpoints[6][4];
    for (int channel = 0; channel < 3; ++channel)
        for (int e = 0; e < endpoint_count; ++e)
            endpoints[e][channel] = xbox360_bc7_read_bits(stream, colour_bits[mode]);
    if (alpha_bits[mode] > 0)
        for (int e = 0; e < endpoint_count; ++e)
            endpoints[e][3] = xbox360_bc7_read_bits(stream, alpha_bits[mode]);

    const int pbits = (mode_has_pbits >> mode) & 1;
    if (pbits) {
        for (int e = 0; e < endpoint_count; ++e)
            for (int channel = 0; channel < 4; ++channel) endpoints[e][channel] <<= 1;
        if (mode == 1) {
            const int shared0 = xbox360_bc7_read_bits(stream, 1);
            const int shared1 = xbox360_bc7_read_bits(stream, 1);
            for (int channel = 0; channel < 3; ++channel) {
                endpoints[0][channel] |= shared0;
                endpoints[1][channel] |= shared0;
                endpoints[2][channel] |= shared1;
                endpoints[3][channel] |= shared1;
            }
        } else {
            for (int e = 0; e < endpoint_count; ++e) {
                const int bit = xbox360_bc7_read_bits(stream, 1);
                for (int channel = 0; channel < 4; ++channel) endpoints[e][channel] |= bit;
            }
        }
    }

    for (int e = 0; e < endpoint_count; ++e) {
        const int colour_precision = colour_bits[mode] + pbits;
        for (int channel = 0; channel < 3; ++channel) {
            endpoints[e][channel] <<= (8 - colour_precision);
            endpoints[e][channel] |= endpoints[e][channel] >> colour_precision;
        }
        const int alpha_precision = alpha_bits[mode] + pbits;
        endpoints[e][3] <<= (8 - alpha_precision);
        endpoints[e][3] |= endpoints[e][3] >> alpha_precision;
    }
    if (alpha_bits[mode] == 0) {
        for (int e = 0; e < endpoint_count; ++e) endpoints[e][3] = 255;
    }

    const int index_bits = (mode == 0 || mode == 1) ? 3 : ((mode == 6) ? 4 : 2);
    const int index_bits2 = (mode == 4) ? 3 : ((mode == 5) ? 2 : 0);
    const int *weights = (index_bits == 2) ? weight2 : ((index_bits == 3) ? weight3 : weight4);
    const int *weights2 = (index_bits2 == 2) ? weight2 : weight3;

    int indices[16];
    for (int texel = 0; texel < 16; ++texel) {
        const int subset = (subsets == 1) ? 0
                : xbox360_bc7_partition_texel(subsets, partition, texel);
        int bits = index_bits;
        if (texel == xbox360_bc7_anchor_texel(subsets, subset, partition)) --bits;
        indices[texel] = xbox360_bc7_read_bits(stream, bits);
    }

    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            const int texel = y * 4 + x;
            const int subset = (subsets == 1) ? 0
                    : xbox360_bc7_partition_texel(subsets, partition, texel);
            const int index = indices[texel];
            int red, green, blue, alpha;
            if (index_bits2 == 0) {
                red = xbox360_bc7_interpolate(endpoints[subset * 2][0], endpoints[subset * 2 + 1][0], weights, index);
                green = xbox360_bc7_interpolate(endpoints[subset * 2][1], endpoints[subset * 2 + 1][1], weights, index);
                blue = xbox360_bc7_interpolate(endpoints[subset * 2][2], endpoints[subset * 2 + 1][2], weights, index);
                alpha = xbox360_bc7_interpolate(endpoints[subset * 2][3], endpoints[subset * 2 + 1][3], weights, index);
            } else {
                int bits2 = index_bits2;
                if (texel == xbox360_bc7_anchor_texel(subsets, subset, partition)) --bits2;
                const int index2 = xbox360_bc7_read_bits(stream, bits2);
                if (!index_selection) {
                    red = xbox360_bc7_interpolate(endpoints[subset * 2][0], endpoints[subset * 2 + 1][0], weights, index);
                    green = xbox360_bc7_interpolate(endpoints[subset * 2][1], endpoints[subset * 2 + 1][1], weights, index);
                    blue = xbox360_bc7_interpolate(endpoints[subset * 2][2], endpoints[subset * 2 + 1][2], weights, index);
                    alpha = xbox360_bc7_interpolate(endpoints[subset * 2][3], endpoints[subset * 2 + 1][3], weights2, index2);
                } else {
                    red = xbox360_bc7_interpolate(endpoints[subset * 2][0], endpoints[subset * 2 + 1][0], weights2, index2);
                    green = xbox360_bc7_interpolate(endpoints[subset * 2][1], endpoints[subset * 2 + 1][1], weights2, index2);
                    blue = xbox360_bc7_interpolate(endpoints[subset * 2][2], endpoints[subset * 2 + 1][2], weights2, index2);
                    alpha = xbox360_bc7_interpolate(endpoints[subset * 2][3], endpoints[subset * 2 + 1][3], weights, index);
                }
            }
            if (rotation == 1) {
                const int swap = alpha; alpha = red; red = swap;
            } else if (rotation == 2) {
                const int swap = alpha; alpha = green; green = swap;
            } else if (rotation == 3) {
                const int swap = alpha; alpha = blue; blue = swap;
            }
            uint8_t *pixel = rgba + (size_t)y * (size_t)stride_bytes + (size_t)x * 4;
            pixel[0] = (uint8_t)red;
            pixel[1] = (uint8_t)green;
            pixel[2] = (uint8_t)blue;
            pixel[3] = (uint8_t)alpha;
        }
    }
}

static inline bool xbox360_decode_bptc_bc7_image(const uint8_t *source, int width, int height,
        uint8_t *destination) {
    if (!source || !destination || width <= 0 || height <= 0) return false;
    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    for (int by = 0; by < blocks_y; ++by) {
        for (int bx = 0; bx < blocks_x; ++bx) {
            uint8_t pixels[4 * 4 * 4];
            xbox360_decode_bptc_bc7_block(source + ((size_t)by * (size_t)blocks_x + (size_t)bx) * 16,
                    pixels, 16);
            for (int y = 0; y < 4 && by * 4 + y < height; ++y) {
                for (int x = 0; x < 4 && bx * 4 + x < width; ++x) {
                    const size_t dst = ((size_t)(by * 4 + y) * (size_t)width + (size_t)(bx * 4 + x)) * 4;
                    const size_t src = ((size_t)y * 4 + (size_t)x) * 4;
                    for (int channel = 0; channel < 4; ++channel) destination[dst + channel] = pixels[src + channel];
                }
            }
        }
    }
    return true;
}

#endif
