#ifndef GODOT_XBOX360_SOFTWARE_3D_H
#define GODOT_XBOX360_SOFTWARE_3D_H

#include <math.h>
#include "texture_helpers.h"
#include "rendering_features.h"
#include <stddef.h>
#include <stdint.h>

/* Small host-testable triangle/depth rasterizer used by the Godot 3D scene
 * adapter. Coordinates are screen pixels with (0,0) at the upper-left;
 * depth is positive camera-space distance (smaller is nearer). */
enum Xbox360Software3DCullMode { XBOX360_SOFTWARE_3D_CULL_BACK=0, XBOX360_SOFTWARE_3D_CULL_FRONT=1, XBOX360_SOFTWARE_3D_CULL_DISABLED=2 };
/* Pinned GLES3 uses GL_CW; the CPU target has a top-left origin, so positive
 * signed screen-space area identifies a front-facing triangle. */
static inline bool xbox360_software_3d_should_cull(double area,int mode){if(area==0.0||mode==XBOX360_SOFTWARE_3D_CULL_DISABLED)return false;const bool front=area>0.0;if(mode==XBOX360_SOFTWARE_3D_CULL_FRONT)return front;return !front;}

struct Xbox360Software3DVertex {
    float x;
    float y;
    float depth;
    uint32_t color;
    float u;
    float v;

    Xbox360Software3DVertex() : x(0), y(0), depth(1), color(0xFFFFFFFFu), u(0), v(0) {}
    Xbox360Software3DVertex(float p_x, float p_y, float p_depth, uint32_t p_color,
            float p_u = 0.0f, float p_v = 0.0f) :
            x(p_x), y(p_y), depth(p_depth), color(p_color), u(p_u), v(p_v) {}
};

class Xbox360Software3D {
    uint32_t *pixels;
    float *depth_buffer;
    int width;
    int height;
    /* Optional multisample storage. When both planes and a count above one
     * are set, triangles rasterize into per-sample colour and depth planes
     * and resolve_samples() averages them back into the base surfaces. */
    uint32_t *sample_color;
    float *sample_depth;
    int sample_count;

    static bool finite(float value) {
        return value == value && value <= 3.402823466e+38F && value >= -3.402823466e+38F;
    }

    static double edge(const Xbox360Software3DVertex &a,
            const Xbox360Software3DVertex &b, double x, double y) {
        return ((double)b.x - a.x) * (y - a.y) - ((double)b.y - a.y) * (x - a.x);
    }

    static bool top_left(const Xbox360Software3DVertex &a, const Xbox360Software3DVertex &b) {
        const double dx = (double)b.x - a.x;
        const double dy = (double)b.y - a.y;
        return dy > 0.0 || (dy == 0.0 && dx < 0.0);
    }

    static uint32_t channel(uint32_t color, int shift) {
        return (color >> shift) & 255u;
    }

    /* Narrow [first, last] to the columns where value + step * column can be
     * non-negative. One column of slack: the edge test stays authoritative. */
    static void clip_span(double value, double step, int &first, int &last) {
        if (step == 0.0) {
            if (value < 0.0) last = first - 1;
            return;
        }
        const double crossing = -value / step;
        if (step > 0.0) {
            if (crossing - 1.0 > (double)first)
                first = crossing - 1.0 > (double)last ? last + 1 : (int)(crossing - 1.0);
        } else if (crossing + 1.0 < (double)last) {
            last = crossing + 1.0 < (double)first ? first - 1 : (int)(crossing + 1.0);
        }
    }

    static uint32_t interpolate_color(const Xbox360Software3DVertex &a,
            const Xbox360Software3DVertex &b, const Xbox360Software3DVertex &c,
            float wa, float wb, float wc, bool perspective,
            float inverse_depth_a, float inverse_depth_b, float inverse_depth_c,
            float reciprocal_interpolated_inverse_depth) {
        uint32_t result = 0;
        for (int shift = 0; shift <= 24; shift += 8) {
            float value;
            if (perspective) {
                /* Reuse the reciprocal already computed for depth and UVs.
                 * This avoids a separate perspective denominator division
                 * for every colour channel. */
                value = (wa * (float)channel(a.color, shift) * inverse_depth_a +
                        wb * (float)channel(b.color, shift) * inverse_depth_b +
                        wc * (float)channel(c.color, shift) * inverse_depth_c) *
                        reciprocal_interpolated_inverse_depth;
            } else {
                value = wa * (float)channel(a.color, shift) +
                        wb * (float)channel(b.color, shift) +
                        wc * (float)channel(c.color, shift);
            }
            if (!(value >= 0.0f)) value = 0.0f;
            if (value > 255.0f) value = 255.0f;
            result |= (uint32_t)(value + 0.5f) << shift;
        }
        return result;
    }

    static uint32_t modulate(uint32_t a, uint32_t b) {
        uint32_t result = 0;
        for (int shift = 0; shift <= 24; shift += 8) {
            const uint32_t av = channel(a, shift);
            const uint32_t bv = channel(b, shift);
            result |= ((av * bv + 127u) / 255u) << shift;
        }
        return result;
    }

    static uint32_t sample_rgba8(const uint8_t *texture, int width, int height,
            double u, double v, bool repeat, bool mirrored_repeat, bool filter) {
        if (!texture || width <= 0 || height <= 0 || u != u || v != v ||
                u > 1.7976931348623157e+308 || u < -1.7976931348623157e+308 ||
                v > 1.7976931348623157e+308 || v < -1.7976931348623157e+308) return 0xFFFFFFFFu;
        u = xbox360_texture_wrap_coordinate_double(u, repeat, mirrored_repeat);
        v = xbox360_texture_wrap_coordinate_double(v, repeat, mirrored_repeat);
        if (filter) {
            /* Normalized GPU linear sampling uses a half-texel offset. */
            const double tex_x = u * width - 0.5;
            const double tex_y = v * height - 0.5;
            const int rx0 = (int)floor(tex_x), ry0 = (int)floor(tex_y);
            const int rx1 = rx0 + 1, ry1 = ry0 + 1;
            const double fx = tex_x - rx0, fy = tex_y - ry0;
            int x0 = rx0, x1 = rx1, y0 = ry0, y1 = ry1;
            if (repeat && !mirrored_repeat) {
                if (x0 < 0) x0 += width;
                if (x1 >= width) x1 -= width;
                if (y0 < 0) y0 += height;
                if (y1 >= height) y1 -= height;
            } else {
                if (x0 < 0) x0 = 0; else if (x0 >= width) x0 = width - 1;
                if (x1 < 0) x1 = 0; else if (x1 >= width) x1 = width - 1;
                if (y0 < 0) y0 = 0; else if (y0 >= height) y0 = height - 1;
                if (y1 < 0) y1 = 0; else if (y1 >= height) y1 = height - 1;
            }
            const uint8_t *s00 = texture + ((size_t)y0 * width + x0) * 4;
            const uint8_t *s10 = texture + ((size_t)y0 * width + x1) * 4;
            const uint8_t *s01 = texture + ((size_t)y1 * width + x0) * 4;
            const uint8_t *s11 = texture + ((size_t)y1 * width + x1) * 4;
            uint8_t c[4];
            for (int k = 0; k < 4; ++k) {
                const double top = s00[k] * (1.0 - fx) + s10[k] * fx;
                const double bottom = s01[k] * (1.0 - fx) + s11[k] * fx;
                c[k] = (uint8_t)(top * (1.0 - fy) + bottom * fy + 0.5);
            }
            return ((uint32_t)c[3] << 24) | ((uint32_t)c[0] << 16) |
                    ((uint32_t)c[1] << 8) | c[2];
        }
        int x = (int)(u * width), y = (int)(v * height);
        if (x >= width) x = width - 1;
        if (y >= height) y = height - 1;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        const uint8_t *pixel = texture + ((size_t)y * width + x) * 4;
        return ((uint32_t)pixel[3] << 24) | ((uint32_t)pixel[0] << 16) |
                ((uint32_t)pixel[1] << 8) | pixel[2];
    }

    static uint32_t blend(uint32_t source, uint32_t destination) {
        const uint32_t alpha = source >> 24;
        if (alpha == 255u) return source;
        if (alpha == 0u) return destination;
        const uint32_t inverse = 255u - alpha;
        uint32_t result = 0;
        for (int shift = 0; shift <= 16; shift += 8) {
            const uint32_t s = channel(source, shift);
            const uint32_t d = channel(destination, shift);
            result |= ((s * alpha + d * inverse + 127u) / 255u) << shift;
        }
        const uint32_t da = destination >> 24;
        const uint32_t oa = alpha + (da * inverse + 127u) / 255u;
        return result | (oa << 24);
    }

public:
    Xbox360Software3D() : pixels(0), depth_buffer(0), width(0), height(0),
            sample_color(0), sample_depth(0), sample_count(1) {}

    void configure(uint32_t *p_pixels, float *p_depth, int p_width, int p_height) {
        pixels = p_pixels;
        depth_buffer = p_depth;
        width = p_width > 0 ? p_width : 0;
        height = p_height > 0 ? p_height : 0;
        sample_color = 0;
        sample_depth = 0;
        sample_count = 1;
        if (!pixels || !depth_buffer || width <= 0 || height <= 0 ||
                (size_t)width > (SIZE_MAX / sizeof(uint32_t)) / (size_t)height) {
            pixels = 0;
            depth_buffer = 0;
            width = 0;
            height = 0;
        }
    }

    int get_width() const { return width; }
    int get_height() const { return height; }

    /* Attach caller-owned sample planes. The planes must hold
     * width * height * p_samples entries. A count outside {2, 4} or a
     * missing plane disables multisampling. */
    void set_sample_buffers(uint32_t *p_color, float *p_depth, int p_samples) {
        if (!p_color || !p_depth || (p_samples != 2 && p_samples != 4) ||
                !pixels || !depth_buffer) {
            sample_color = 0;
            sample_depth = 0;
            sample_count = 1;
            return;
        }
        sample_color = p_color;
        sample_depth = p_depth;
        sample_count = p_samples;
    }

    bool multisampling() const { return sample_color && sample_depth && sample_count > 1; }

    int get_sample_count() const { return multisampling() ? sample_count : 1; }

    void clear_depth(float value = 3.402823466e+38F) {
        if (!depth_buffer || width <= 0 || height <= 0) return;
        const size_t count = (size_t)width * (size_t)height;
        for (size_t i = 0; i < count; ++i) depth_buffer[i] = value;
        if (multisampling()) {
            const size_t sample_total = count * (size_t)sample_count;
            for (size_t i = 0; i < sample_total; ++i) sample_depth[i] = value;
        }
    }

    /* Copy the base surfaces into every sample plane. The scene adapter calls
     * this at the start of a 3D pass so earlier clears and 2D pixels survive
     * and a resolve does not reuse stale samples. */
    void sync_samples() {
        if (!multisampling() || !pixels || !depth_buffer) return;
        const size_t count = (size_t)width * (size_t)height;
        for (size_t i = 0; i < count; ++i) {
            for (int sample = 0; sample < sample_count; ++sample) {
                const size_t index = i * (size_t)sample_count + (size_t)sample;
                sample_color[index] = pixels[i];
                sample_depth[index] = depth_buffer[i];
            }
        }
    }

    /* Fill both the base and sample surfaces, used by an explicit clear. */
    void clear_samples(uint32_t color) {
        if (!multisampling() || !pixels || !depth_buffer) return;
        const size_t count = (size_t)width * (size_t)height;
        const size_t sample_total = count * (size_t)sample_count;
        for (size_t i = 0; i < count; ++i) pixels[i] = color;
        for (size_t i = 0; i < sample_total; ++i) {
            sample_color[i] = color;
            sample_depth[i] = 3.402823466e+38F;
        }
    }

    /* Average the colour samples and keep the nearest sample depth. Resolving
     * twice without new draws gives the same result. */
    bool resolve_samples() {
        if (!multisampling() || !pixels || !depth_buffer) return false;
        const size_t count = (size_t)width * (size_t)height;
        for (size_t i = 0; i < count; ++i) {
            const size_t base = i * (size_t)sample_count;
            pixels[i] = xbox360_resolve_msaa_samples(sample_color + base, sample_count);
            float depth = sample_depth[base];
            for (int sample = 1; sample < sample_count; ++sample) {
                const float candidate = sample_depth[base + (size_t)sample];
                if (candidate < depth) depth = candidate;
            }
            depth_buffer[i] = depth;
        }
        return true;
    }

    bool draw_triangle(const Xbox360Software3DVertex &input_a,
            const Xbox360Software3DVertex &input_b,
            const Xbox360Software3DVertex &input_c, bool perspective_correct = true,
            const uint8_t *texture = 0, int texture_width = 0, int texture_height = 0,
            bool texture_repeat = true, bool texture_filter = false,
            bool texture_mirrored_repeat = false, float alpha_scissor = -1.0f,
            const Xbox360TextureSampling *sampling = 0) {
        if (!pixels || !depth_buffer || width <= 0 || height <= 0) return false;
        if (!finite(input_a.x) || !finite(input_a.y) || !finite(input_a.depth) ||
                !finite(input_b.x) || !finite(input_b.y) || !finite(input_b.depth) ||
                !finite(input_c.x) || !finite(input_c.y) || !finite(input_c.depth) ||
                input_a.depth <= 0.0f || input_b.depth <= 0.0f || input_c.depth <= 0.0f) return false;
        if (texture && (!finite(input_a.u) || !finite(input_a.v) || !finite(input_b.u) ||
                !finite(input_b.v) || !finite(input_c.u) || !finite(input_c.v))) return false;
        if (!texture || texture_width <= 0 || texture_height <= 0 ||
                (size_t)texture_width > SIZE_MAX / 4 / (size_t)texture_height) {
            texture = 0;
            texture_width = 0;
            texture_height = 0;
        }

        Xbox360Software3DVertex a = input_a;
        Xbox360Software3DVertex b = input_b;
        Xbox360Software3DVertex c = input_c;
        double area = edge(a, b, c.x, c.y);
        if (fabs(area) < 1.0e-12) return false;
        if (area < 0.0) {
            const Xbox360Software3DVertex temp = b;
            b = c;
            c = temp;
            area = -area;
        }

        const double raw_min_x = fmin(a.x, fmin(b.x, c.x));
        const double raw_min_y = fmin(a.y, fmin(b.y, c.y));
        const double raw_max_x = fmax(a.x, fmax(b.x, c.x));
        const double raw_max_y = fmax(a.y, fmax(b.y, c.y));
        if (raw_max_x < 0.0 || raw_max_y < 0.0 || raw_min_x >= width || raw_min_y >= height) return false;
        const double clamped_left = fmax(0.0, fmin((double)width - 1.0, floor(raw_min_x)));
        const double clamped_top = fmax(0.0, fmin((double)height - 1.0, floor(raw_min_y)));
        const double clamped_right = fmax(0.0, fmin((double)width - 1.0, ceil(raw_max_x) - 1.0));
        const double clamped_bottom = fmax(0.0, fmin((double)height - 1.0, ceil(raw_max_y) - 1.0));
        if (clamped_right < clamped_left || clamped_bottom < clamped_top) return false;
        const int left = (int)clamped_left;
        const int top = (int)clamped_top;
        const int right = (int)clamped_right;
        const int bottom = (int)clamped_bottom;
        const bool edge0_top_left = top_left(b, c);
        const bool edge1_top_left = top_left(c, a);
        const bool edge2_top_left = top_left(a, b);
        const double inverse_area = 1.0 / area;
        float triangle_lod = 0.0f;
        if (sampling && sampling->mipmaps && texture) {
            const float uv_corners[3][2] = {
                { a.u, a.v }, { b.u, b.v }, { c.u, c.v }
            };
            const float screen_corners[3][2] = {
                { a.x, a.y }, { b.x, b.y }, { c.x, c.y }
            };
            triangle_lod = xbox360_texture_triangle_lod(uv_corners, screen_corners,
                    texture_width, texture_height, sampling->anisotropy, sampling->lod_bias);
        }
        const double edge0_step_x = -((double)c.y - b.y);
        const double edge1_step_x = -((double)a.y - c.y);
        const double edge2_step_x = -((double)b.y - a.y);
        const double edge0_step_y = (double)c.x - b.x;
        const double edge1_step_y = (double)a.x - c.x;
        const double edge2_step_y = (double)b.x - a.x;
        const float inverse_depth_a = 1.0f / a.depth;
        const float inverse_depth_b = 1.0f / b.depth;
        const float inverse_depth_c = 1.0f / c.depth;
        const double weight_step_x_a = edge0_step_x * inverse_area;
        const double weight_step_x_b = edge1_step_x * inverse_area;
        const double weight_step_x_c = edge2_step_x * inverse_area;
        const double weight_step_y_a = edge0_step_y * inverse_area;
        const double weight_step_y_b = edge1_step_y * inverse_area;
        const double weight_step_y_c = edge2_step_y * inverse_area;
        const int sample_total = multisampling() ? sample_count : 1;
        const size_t sample_stride = (size_t)sample_total;
        bool wrote_pixel = false;
        /* Flat-lit faces need no per-pixel colour interpolation. */
        const bool flat_color = a.color == b.color && b.color == c.color;
        /* Opaque constant-colour triangles need no texture, interpolation or blend work. */
        const bool flat_opaque = flat_color && !texture && (a.color >> 24) == 255u && alpha_scissor < 0.0f;
        const bool constant_depth = a.depth == b.depth && b.depth == c.depth;
        const float fast_depth_a = perspective_correct ? inverse_depth_a : a.depth;
        const float fast_depth_b = perspective_correct ? inverse_depth_b : b.depth;
        const float fast_depth_c = perspective_correct ? inverse_depth_c : c.depth;
        const float fast_depth_step_x = (float)weight_step_x_a * fast_depth_a +
                (float)weight_step_x_b * fast_depth_b + (float)weight_step_x_c * fast_depth_c;
        const float fast_depth_step_y = (float)weight_step_y_a * fast_depth_a +
                (float)weight_step_y_b * fast_depth_b + (float)weight_step_y_c * fast_depth_c;

        /* Edge functions are evaluated once per row and then stepped by
         * addition for each pixel. The former path recomputed three full
         * edge equations and three divisions per covered sample. With
         * multisampling, each sample repeats the scanline at its own
         * sub-pixel position and writes its own colour and depth plane. */
        for (int sample = 0; sample < sample_total; ++sample) {
        float offset_x = 0.5f;
        float offset_y = 0.5f;
        if (sample_total > 1)
            xbox360_msaa_sample_offset(sample, sample_total, &offset_x, &offset_y);
        uint32_t *target_pixels = sample_total > 1 ? sample_color : pixels;
        float *target_depth = sample_total > 1 ? sample_depth : depth_buffer;
        const size_t sample_index = sample_total > 1 ? (size_t)sample : 0;
        double row_edge0 = edge(b, c, (double)left + (double)offset_x, (double)top + (double)offset_y);
        double row_edge1 = edge(c, a, (double)left + (double)offset_x, (double)top + (double)offset_y);
        double row_edge2 = edge(a, b, (double)left + (double)offset_x, (double)top + (double)offset_y);
        double row_weight_a = row_edge0 * inverse_area;
        double row_weight_b = row_edge1 * inverse_area;
        double row_weight_c = row_edge2 * inverse_area;
        float row_fast_depth = (float)row_weight_a * fast_depth_a +
                (float)row_weight_b * fast_depth_b + (float)row_weight_c * fast_depth_c;
        for (int y = top; y <= bottom; ++y) {
            /* Skip straight to the covered columns: half or more of a
             * triangle's bounding box is outside it. */
            int first = 0;
            int last = right - left;
            clip_span(row_edge0, edge0_step_x, first, last);
            clip_span(row_edge1, edge1_step_x, first, last);
            clip_span(row_edge2, edge2_step_x, first, last);
            double e0 = row_edge0 + edge0_step_x * first;
            double e1 = row_edge1 + edge1_step_x * first;
            double e2 = row_edge2 + edge2_step_x * first;
            double weight_a = row_weight_a + weight_step_x_a * first;
            double weight_b = row_weight_b + weight_step_x_b * first;
            double weight_c = row_weight_c + weight_step_x_c * first;
            float fast_depth = row_fast_depth + fast_depth_step_x * (float)first;
            for (int x = left + first; x <= left + last; ++x) {
                if (!((e0 < 0.0) || (e0 == 0.0 && !edge0_top_left) ||
                        (e1 < 0.0) || (e1 == 0.0 && !edge1_top_left) ||
                        (e2 < 0.0) || (e2 == 0.0 && !edge2_top_left))) {
                    float wa = 0.0f;
                    float wb = 0.0f;
                    float wc = 0.0f;
                    float depth;
                    float reciprocal_interpolated_inverse_depth = 0.0f;
                    if (flat_opaque) {
                        if (constant_depth) {
                            depth = a.depth;
                        } else if (perspective_correct) {
                            if (fast_depth > 0.0f && fast_depth == fast_depth) {
                                reciprocal_interpolated_inverse_depth = 1.0f / fast_depth;
                                depth = reciprocal_interpolated_inverse_depth;
                            } else {
                                depth = 0.0f;
                            }
                        } else {
                            depth = fast_depth;
                        }
                    } else {
                        wa = (float)weight_a;
                        wb = (float)weight_b;
                        wc = (float)weight_c;
                        if (perspective_correct) {
                            const float inverse_depth = wa * inverse_depth_a +
                                    wb * inverse_depth_b + wc * inverse_depth_c;
                            if (inverse_depth > 0.0f && inverse_depth == inverse_depth) {
                                reciprocal_interpolated_inverse_depth = 1.0f / inverse_depth;
                                depth = reciprocal_interpolated_inverse_depth;
                            } else {
                                depth = 0.0f;
                            }
                        } else {
                            depth = wa * a.depth + wb * b.depth + wc * c.depth;
                        }
                    }
                    if (depth > 0.0f && depth == depth) {
                        const size_t offset = ((size_t)y * (size_t)width + (size_t)x) *
                                sample_stride + sample_index;
                        if (depth < target_depth[offset]) {
                            if (flat_opaque) {
                                target_pixels[offset] = a.color;
                                target_depth[offset] = depth;
                                wrote_pixel = true;
                            } else {
                                uint32_t color = flat_color ? a.color : interpolate_color(a, b, c, wa, wb, wc,
                                        perspective_correct, inverse_depth_a, inverse_depth_b,
                                        inverse_depth_c, reciprocal_interpolated_inverse_depth);
                                if (texture) {
                                    double u;
                                    double v;
                                    if (perspective_correct) {
                                        u = (wa * a.u * inverse_depth_a + wb * b.u * inverse_depth_b +
                                                wc * c.u * inverse_depth_c) * reciprocal_interpolated_inverse_depth;
                                        v = (wa * a.v * inverse_depth_a + wb * b.v * inverse_depth_b +
                                                wc * c.v * inverse_depth_c) * reciprocal_interpolated_inverse_depth;
                                    } else {
                                        u = (double)wa * a.u + (double)wb * b.u + (double)wc * c.u;
                                        v = (double)wa * a.v + (double)wb * b.v + (double)wc * c.v;
                                    }
                                    const uint32_t sampled = sampling ?
                                            xbox360_sample_texture_rgba8(*sampling, u, v, triangle_lod) :
                                            sample_rgba8(texture, texture_width, texture_height,
                                                    u, v, texture_repeat, texture_mirrored_repeat, texture_filter);
                                    color = modulate(color, sampled);
                                }
                                const uint32_t alpha = color >> 24;
                                const bool scissor_active = alpha_scissor >= 0.0f &&
                                        alpha_scissor == alpha_scissor;
                                const bool scissor_rejected = scissor_active &&
                                        (float)alpha / 255.0f < alpha_scissor;
                                /* A rejected scissor fragment must fall through to the
                                 * incremental edge/weight steps at the end of the loop.
                                 * Skipping them with `continue` desynchronized the whole
                                 * row, so every later fragment used stale coverage. */
                                /* Alpha-scissor cutouts are opaque: write an opaque
                                 * colour and depth regardless of the passing alpha.
                                 * Other translucent fragments blend without writing
                                 * depth; the scene adapter sorts them back-to-front. */
                                if (!scissor_rejected) {
                                    if (scissor_active) {
                                        target_pixels[offset] = (color & 0x00FFFFFFu) | 0xFF000000u;
                                        target_depth[offset] = depth;
                                        wrote_pixel = true;
                                    } else if (alpha != 0u) {
                                        target_pixels[offset] = blend(color, target_pixels[offset]);
                                        if (alpha == 255u) target_depth[offset] = depth;
                                        wrote_pixel = true;
                                    }
                                }
                            }
                        }
                    }
                }
                e0 += edge0_step_x;
                e1 += edge1_step_x;
                e2 += edge2_step_x;
                if (flat_opaque) {
                    fast_depth += fast_depth_step_x;
                } else {
                    weight_a += weight_step_x_a;
                    weight_b += weight_step_x_b;
                    weight_c += weight_step_x_c;
                }
            }
            row_edge0 += edge0_step_y;
            row_edge1 += edge1_step_y;
            row_edge2 += edge2_step_y;
            if (flat_opaque) {
                row_fast_depth += fast_depth_step_y;
            } else {
                row_weight_a += weight_step_y_a;
                row_weight_b += weight_step_y_b;
                row_weight_c += weight_step_y_c;
            }
        }
        }

        return wrote_pixel;
    }
};

#endif
