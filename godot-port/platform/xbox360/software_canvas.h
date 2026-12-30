#ifndef GODOT_XBOX360_SOFTWARE_CANVAS_H
#define GODOT_XBOX360_SOFTWARE_CANVAS_H

#include <stdint.h>
#include <string.h>
#include <stddef.h>
#include <float.h>
#include <math.h>
#include "texture_helpers.h"
#include "material_helpers.h"
#include "rendering_features.h"

/* Small host-testable ARGB software drawing target used by the first Xbox 360
 * canvas renderer. Coordinates are screen pixels; all primitives are clipped.
 * Pixels use straight (not premultiplied) ARGB8888. */
static inline float xbox360_tiled_uv_extent(float destination_size, int texture_size) {
    if (texture_size <= 0 || !(destination_size == destination_size) ||
            destination_size > FLT_MAX || destination_size < -FLT_MAX) return 0.0f;
    return fabsf(destination_size) / (float)texture_size;
}
/* xsdk's Xenos front buffer stores ARGB pixels as little-endian words. The
 * PPC CPU is big-endian, so swap the word before uploading its bytes. */
static inline uint32_t xbox360_argb_to_frontbuffer_word(uint32_t argb) {
    return ((argb & 0x000000FFu) << 24) |
            ((argb & 0x0000FF00u) << 8) |
            ((argb & 0x00FF0000u) >> 8) |
            ((argb & 0xFF000000u) >> 24);
}

struct Xbox360Point {
    float x;
    float y;
    Xbox360Point() : x(0), y(0) {}
    Xbox360Point(float p_x, float p_y) : x(p_x), y(p_y) {}
};

/* Godot's CANVAS_RECT_CLIP_UV clamps the final UV to the source rectangle
 * bounds, including when a flip encodes a negative source extent. */
static inline float xbox360_clamp_uv_component(float value, float bound_a, float bound_b) {
    const float lower = bound_a < bound_b ? bound_a : bound_b;
    const float upper = bound_a > bound_b ? bound_a : bound_b;
    if (!(value == value)) return lower;
    if (value < lower) return lower;
    if (value > upper) return upper;
    return value;
}

static inline Xbox360Point xbox360_clamp_uv(const Xbox360Point &uv,
        float min_u, float max_u, float min_v, float max_v) {
    return Xbox360Point(
            xbox360_clamp_uv_component(uv.x, min_u, max_u),
            xbox360_clamp_uv_component(uv.y, min_v, max_v));
}

/* Godot 3.5's canvas_item_add_triangle_array stores unindexed triangles as
 * sequential groups of three vertices. Indexed commands use count as the
 * number of indices, not triangles. */
static inline bool xbox360_get_triangle_indices(const int *indices, int index_count,
        int draw_count, int vertex_count, int triangle_index,
        int &r_a, int &r_b, int &r_c) {
    if (triangle_index < 0 || draw_count <= 0 || vertex_count < 3) return false;
    const bool indexed = indices != 0 && index_count > 0;
    const int available = indexed ?
            (draw_count < index_count ? draw_count : index_count) :
            (draw_count < vertex_count ? draw_count : vertex_count);
    const int64_t base = (int64_t)triangle_index * 3;
    if (base + 2 >= available) return false;
    if (indexed) {
        r_a = indices[base];
        r_b = indices[base + 1];
        r_c = indices[base + 2];
    } else {
        r_a = (int)base;
        r_b = (int)base + 1;
        r_c = (int)base + 2;
    }
    return r_a >= 0 && r_b >= 0 && r_c >= 0 &&
            r_a < vertex_count && r_b < vertex_count && r_c < vertex_count;
}

/* Godot 3.5 PrimitiveType values for triangles, triangle strips and fans.
 * 2D CanvasItem Mesh commands currently support these filled topologies. */
enum {
    XBOX360_MESH_PRIMITIVE_TRIANGLES = 4,
    XBOX360_MESH_PRIMITIVE_TRIANGLE_STRIP = 5,
    XBOX360_MESH_PRIMITIVE_TRIANGLE_FAN = 6
};

static inline int xbox360_mesh_triangle_count(int primitive_type, int element_count) {
    if (element_count < 0) return 0;
    if (primitive_type == XBOX360_MESH_PRIMITIVE_TRIANGLES) return element_count / 3;
    if (primitive_type == XBOX360_MESH_PRIMITIVE_TRIANGLE_STRIP ||
            primitive_type == XBOX360_MESH_PRIMITIVE_TRIANGLE_FAN) {
        return element_count >= 3 ? element_count - 2 : 0;
    }
    return 0;
}

static inline bool xbox360_mesh_get_triangle_indices(int primitive_type,
        const int *indices, int index_count, int vertex_count, int triangle_index,
        int &r_a, int &r_b, int &r_c) {
    if (vertex_count < 3 || triangle_index < 0 || index_count < 0) return false;
    const bool indexed = indices != 0 && index_count > 0;
    const int element_count = indexed ? index_count : vertex_count;
    if (triangle_index >= xbox360_mesh_triangle_count(primitive_type, element_count)) return false;

    int element_a = 0;
    int element_b = 0;
    int element_c = 0;
    if (primitive_type == XBOX360_MESH_PRIMITIVE_TRIANGLES) {
        const int64_t base = (int64_t)triangle_index * 3;
        element_a = (int)base;
        element_b = (int)base + 1;
        element_c = (int)base + 2;
    } else if (primitive_type == XBOX360_MESH_PRIMITIVE_TRIANGLE_STRIP) {
        element_a = triangle_index;
        element_b = triangle_index + 1;
        element_c = triangle_index + 2;
        if ((triangle_index & 1) != 0) {
            const int temp = element_b;
            element_b = element_c;
            element_c = temp;
        }
    } else if (primitive_type == XBOX360_MESH_PRIMITIVE_TRIANGLE_FAN) {
        element_a = 0;
        element_b = triangle_index + 1;
        element_c = triangle_index + 2;
    } else {
        return false;
    }

    r_a = indexed ? indices[element_a] : element_a;
    r_b = indexed ? indices[element_b] : element_b;
    r_c = indexed ? indices[element_c] : element_c;
    return r_a >= 0 && r_b >= 0 && r_c >= 0 &&
            r_a < vertex_count && r_b < vertex_count && r_c < vertex_count;
}

class Xbox360SoftwareCanvas {
    uint32_t *pixels;
    Xbox360CanvasBlendMode blend_mode;
    bool transparent_target;
    const Xbox360CanvasLightContext *active_light;
    int width;
    int height;
    int clip_left;
    int clip_top;
    int clip_right;
    int clip_bottom;

    static int clamp_int(int value, int low, int high) {
        return value < low ? low : (value > high ? high : value);
    }

    static int64_t clamp_i64(int64_t value, int64_t low, int64_t high) {
        return value < low ? low : (value > high ? high : value);
    }

    /* Fill a contiguous ARGB span without routing every pixel through the
     * per-pixel blend dispatcher. Repeated-byte colours use libc's tuned fill. */
    static void fill_words(uint32_t *destination, size_t count, uint32_t color) {
        if (!destination || count == 0) return;
        const uint8_t byte = (uint8_t)color;
        if (((color >> 8) & 255u) == byte &&
                ((color >> 16) & 255u) == byte &&
                ((color >> 24) & 255u) == byte) {
            memset(destination, byte, count * sizeof(uint32_t));
            return;
        }
        for (size_t i = 0; i < count; ++i) destination[i] = color;
    }

    static bool finite_float(float value) {
        return value == value && value <= FLT_MAX && value >= -FLT_MAX;
    }

    /* Restrict a scanline to the interval where this edge can be non-negative.
     * Keep one column of slack so edge_accept remains the coverage authority. */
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

    static double edge(const Xbox360Point &a, const Xbox360Point &b, double x, double y) {
        return ((double)b.x - a.x) * (y - a.y) - ((double)b.y - a.y) * (x - a.x);
    }

    /* A consistent edge ownership rule prevents translucent quads from
     * blending their shared diagonal twice. Call only after winding is made
     * positive. */
    static bool is_top_left(const Xbox360Point &a, const Xbox360Point &b) {
        const float dx = b.x - a.x;
        const float dy = b.y - a.y;
        return dy < 0.0f || (dy == 0.0f && dx > 0.0f);
    }

    static uint32_t interpolate_line_argb(uint32_t color_a, uint32_t color_b, double t) {
        uint32_t result = 0;
        for (int shift = 0; shift <= 24; shift += 8) {
            const double a = (double)((color_a >> shift) & 255);
            const double b = (double)((color_b >> shift) & 255);
            double value = a + (b - a) * t;
            if (value < 0.0) value = 0.0;
            if (value > 255.0) value = 255.0;
            result |= (uint32_t)(value + 0.5) << shift;
        }
        return result;
    }

    bool valid_clip() const {
        return pixels && width > 0 && height > 0 &&
                clip_left < clip_right && clip_top < clip_bottom;
    }

    bool edge_accept(double value, const Xbox360Point &a, const Xbox360Point &b) const {
        return value > 0.0 || (value == 0.0 && is_top_left(a, b));
    }

    static bool clip_test(double p, double q, double &t0, double &t1) {
        if (p == 0.0) return q >= 0.0;
        const double ratio = q / p;
        if (p < 0.0) {
            if (ratio > t1) return false;
            if (ratio > t0) t0 = ratio;
        } else {
            if (ratio < t0) return false;
            if (ratio < t1) t1 = ratio;
        }
        return true;
    }

    static double line_distance_squared(double px, double py, double x0, double y0,
            double x1, double y1) {
        const double dx = x1 - x0;
        const double dy = y1 - y0;
        const double length_squared = dx * dx + dy * dy;
        double t = 0.0;
        if (length_squared > 1.0e-12) {
            t = ((px - x0) * dx + (py - y0) * dy) / length_squared;
            if (t < 0.0) t = 0.0;
            if (t > 1.0) t = 1.0;
        }
        const double cx = x0 + t * dx;
        const double cy = y0 + t * dy;
        return (px - cx) * (px - cx) + (py - cy) * (py - cy);
    }

    /* Draw one antialiased segment or a connected polyline. Each pixel is
     * owned by the nearest segment, so joins have a single union coverage
     * value and translucent polylines do not blend shared vertices twice. */
    void draw_antialiased_segment(const Xbox360Point *points, const uint32_t *colors,
            int count, int segment, float line_width, bool closed = false) {
        const Xbox360Point &p0 = points[segment];
        const Xbox360Point &p1 = points[segment + 1];
        if (!finite_float(p0.x) || !finite_float(p0.y) ||
                !finite_float(p1.x) || !finite_float(p1.y)) return;
        const double x0 = p0.x, y0 = p0.y, x1 = p1.x, y1 = p1.y;
        const double dx = x1 - x0;
        const double dy = y1 - y0;
        const double length_squared = dx * dx + dy * dy;
        const double extent = (double)line_width * 0.5 + 1.0;
        const int left_limit = clip_left;
        const int right_limit = clip_right - 1;
        const int top_limit = clip_top;
        const int bottom_limit = clip_bottom - 1;

        const auto visit = [&](int x, int y) {
            const double px = (double)x + 0.5;
            const double py = (double)y + 0.5;
            const float coverage = xbox360_line_coverage((float)px, (float)py,
                    p0.x, p0.y, p1.x, p1.y, line_width);
            if (!(coverage > 0.0f)) return;
            const double distance_squared = line_distance_squared(px, py, x0, y0, x1, y1);
            const int segment_count = count - 1;
            for (int offset = -1; offset <= 1; offset += 2) {
                int neighbor = segment + offset;
                if (closed) {
                    if (segment_count <= 1) continue;
                    if (neighbor < 0) neighbor = segment_count - 1;
                    if (neighbor >= segment_count) neighbor = 0;
                } else if (neighbor < 0 || neighbor >= segment_count) {
                    continue;
                }
                if (neighbor == segment) continue;
                const Xbox360Point &n0 = points[neighbor];
                const Xbox360Point &n1 = points[neighbor + 1];
                const double neighbor_distance_squared = line_distance_squared(
                        px, py, (double)n0.x, (double)n0.y, (double)n1.x, (double)n1.y);
                if (neighbor_distance_squared < distance_squared - 1.0e-9 ||
                        (fabs(neighbor_distance_squared - distance_squared) <= 1.0e-9 &&
                        neighbor < segment)) return;
            }
            double t = 0.0;
            if (length_squared > 1.0e-12) {
                t = ((px - x0) * dx + (py - y0) * dy) / length_squared;
                if (t < 0.0) t = 0.0;
                if (t > 1.0) t = 1.0;
            }
            const uint32_t color_a = colors[segment];
            const uint32_t color_b = colors[segment + 1];
            put_pixel_coverage(x, y, interpolate_line_argb(color_a, color_b, t), coverage);
        };

        if (fabs(dx) >= fabs(dy)) {
            const double slope = fabs(dx) > 1.0e-12 ? dy / dx : 0.0;
            const double vertical_extent = extent * sqrt(1.0 + slope * slope) + 1.0;
            const int left = (int)floor(fmax(fmin(x0, x1) - extent, (double)left_limit));
            const int right = (int)ceil(fmin(fmax(x0, x1) + extent, (double)right_limit));
            if (left > right) return;
            const double min_x = fmin(x0, x1);
            const double max_x = fmax(x0, x1);
            for (int x = left; x <= right; ++x) {
                const double px = (double)x + 0.5;
                const double clamped_x = px < min_x ? min_x : (px > max_x ? max_x : px);
                const double t = fabs(dx) > 1.0e-12 ? (clamped_x - x0) / dx : 0.0;
                const double center_y = y0 + t * dy;
                const int top = (int)floor(fmax(center_y - vertical_extent, (double)top_limit));
                const int bottom = (int)ceil(fmin(center_y + vertical_extent, (double)bottom_limit));
                for (int y = top; y <= bottom; ++y) visit(x, y);
            }
        } else {
            const double slope = fabs(dy) > 1.0e-12 ? dx / dy : 0.0;
            const double horizontal_extent = extent * sqrt(1.0 + slope * slope) + 1.0;
            const int top = (int)floor(fmax(fmin(y0, y1) - extent, (double)top_limit));
            const int bottom = (int)ceil(fmin(fmax(y0, y1) + extent, (double)bottom_limit));
            if (top > bottom) return;
            const double min_y = fmin(y0, y1);
            const double max_y = fmax(y0, y1);
            for (int y = top; y <= bottom; ++y) {
                const double py = (double)y + 0.5;
                const double clamped_y = py < min_y ? min_y : (py > max_y ? max_y : py);
                const double t = fabs(dy) > 1.0e-12 ? (clamped_y - y0) / dy : 0.0;
                const double center_x = x0 + t * dx;
                const int left = (int)floor(fmax(center_x - horizontal_extent, (double)left_limit));
                const int right = (int)ceil(fmin(center_x + horizontal_extent, (double)right_limit));
                for (int x = left; x <= right; ++x) visit(x, y);
            }
        }
    }

public:
    Xbox360SoftwareCanvas() : pixels(0), blend_mode(XBOX360_CANVAS_BLEND_MIX),
            transparent_target(false), active_light(0), width(0), height(0),
            clip_left(0), clip_top(0), clip_right(0), clip_bottom(0) {}

    void configure(uint32_t *p_pixels, int p_width, int p_height) {
        active_light = 0;
        pixels = p_pixels;
        width = p_width > 0 ? p_width : 0;
        height = p_height > 0 ? p_height : 0;
        if (width > 0 && height > 0 &&
                (size_t)width > (SIZE_MAX / sizeof(uint32_t)) / (size_t)height) {
            pixels = 0;
            width = 0;
            height = 0;
        }
        reset_clip();
    }

    void set_blend_mode(Xbox360CanvasBlendMode p_blend_mode) {
        if (p_blend_mode < XBOX360_CANVAS_BLEND_MIX || p_blend_mode > XBOX360_CANVAS_BLEND_DISABLED) {
            blend_mode = XBOX360_CANVAS_BLEND_MIX;
        } else {
            blend_mode = p_blend_mode;
        }
    }

    void set_transparent_target(bool p_transparent) { transparent_target = p_transparent; }

    /* Draw the current item again as one additive/subtractive/mix light pass.
     * put_pixel then ignores the item blend mode and applies GLES3 light-pass
     * equations, so callers must end the pass before normal drawing. */
    void begin_light_pass(const Xbox360CanvasLightContext *p_light) { active_light = p_light; }
    void end_light_pass() { active_light = 0; }

    void reset_clip() {
        clip_left = 0;
        clip_top = 0;
        clip_right = width;
        clip_bottom = height;
    }

    void set_clip(int left, int top, int right, int bottom) {
        clip_left = clamp_int(left, 0, width);
        clip_top = clamp_int(top, 0, height);
        clip_right = clamp_int(right, clip_left, width);
        clip_bottom = clamp_int(bottom, clip_top, height);
    }

    void clear(uint32_t argb) {
        if (!pixels || width <= 0 || height <= 0) return;
        const size_t count = (size_t)width * (size_t)height;
        fill_words(pixels, count, argb);
    }

    void put_pixel(int x, int y, uint32_t source) {
        if (!valid_clip() || x < clip_left || y < clip_top || x >= clip_right || y >= clip_bottom) return;
        uint32_t &dest = pixels[(size_t)y * (size_t)width + (size_t)x];
        if (active_light) {
            const Xbox360CanvasLightContext &light = *active_light;
            if (!light.rgba || light.width <= 0 || light.height <= 0) return;
            const double px = (double)x + 0.5;
            const double py = (double)y + 0.5;
            const double u = (double)light.ux * px + (double)light.uy * py + (double)light.u0;
            const double v = (double)light.vx * px + (double)light.vy * py + (double)light.v0;
            /* GLES3 treats pixels outside the light rectangle as unlit
             * (light_outside_alpha is 0), regardless of texture repeat. */
            if (!(u >= 0.0 && u < 1.0 && v >= 0.0 && v < 1.0)) return;
            Xbox360TextureMipLevel level(light.rgba, light.width, light.height);
            Xbox360TextureSampling sampling;
            sampling.mips = &level;
            sampling.mip_count = 1;
            sampling.filter = light.filter;
            const uint32_t light_argb = xbox360_sample_texture_rgba8(sampling, u, v, 0.0f);
            dest = xbox360_canvas_light_blend(dest, source, light_argb, light.color,
                    light.mode, transparent_target);
            return;
        }
        const uint32_t source_alpha = source >> 24;
        const uint32_t destination_alpha = dest >> 24;
        const uint32_t inverse = 255 - source_alpha;
        Xbox360CanvasBlendMode active_blend = blend_mode;

        /* Godot forces BLEND_MODE_DISABLED to MIX on opaque targets. */
        if (active_blend == XBOX360_CANVAS_BLEND_DISABLED && !transparent_target) {
            active_blend = XBOX360_CANVAS_BLEND_MIX;
        }
        if (active_blend == XBOX360_CANVAS_BLEND_DISABLED) {
            dest = source;
            return;
        }
        if (active_blend == XBOX360_CANVAS_BLEND_MIX && source_alpha == 0) {
            /* Preserve a non-transparent destination, but canonicalize the
             * fully transparent result to transparent black like source-over. */
            if (destination_alpha == 0) dest = 0;
            return;
        }
        if ((active_blend == XBOX360_CANVAS_BLEND_ADD ||
                active_blend == XBOX360_CANVAS_BLEND_SUB ||
                active_blend == XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA) && source_alpha == 0) return;

        const uint32_t source_r = (source >> 16) & 255;
        const uint32_t source_g = (source >> 8) & 255;
        const uint32_t source_b = source & 255;
        const uint32_t dest_r = (dest >> 16) & 255;
        const uint32_t dest_g = (dest >> 8) & 255;
        const uint32_t dest_b = dest & 255;
        if (active_blend == XBOX360_CANVAS_BLEND_MIX) {
            /* The common opaque-texture case is an exact replacement. On an
             * opaque target, source-over reduces to three 8-bit multiplies
             * and one divide by 255 instead of three 24-bit divisions. */
            if (source_alpha == 255u) {
                dest = source;
                return;
            }
            if (destination_alpha == 255u) {
                const uint32_t r = (source_r * source_alpha +
                        dest_r * inverse + 127u) / 255u;
                const uint32_t g = (source_g * source_alpha +
                        dest_g * inverse + 127u) / 255u;
                const uint32_t b = (source_b * source_alpha +
                        dest_b * inverse + 127u) / 255u;
                dest = 0xFF000000u | (r << 16) | (g << 8) | b;
                return;
            }
        }
        uint32_t r = dest_r, g = dest_g, b = dest_b, out_alpha = destination_alpha;

        switch (active_blend) {
            case XBOX360_CANVAS_BLEND_MIX: {
                out_alpha = source_alpha + (destination_alpha * inverse + 127) / 255;
                if (out_alpha == 0) { dest = 0; return; }
                const uint32_t denominator = out_alpha * 255;
                r = (source_r * source_alpha * 255 + dest_r * destination_alpha * inverse + denominator / 2) / denominator;
                g = (source_g * source_alpha * 255 + dest_g * destination_alpha * inverse + denominator / 2) / denominator;
                b = (source_b * source_alpha * 255 + dest_b * destination_alpha * inverse + denominator / 2) / denominator;
            } break;
            case XBOX360_CANVAS_BLEND_ADD: {
                r = dest_r + (source_r * source_alpha + 127) / 255;
                g = dest_g + (source_g * source_alpha + 127) / 255;
                b = dest_b + (source_b * source_alpha + 127) / 255;
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                if (transparent_target) {
                    out_alpha = destination_alpha + (source_alpha * source_alpha + 127) / 255;
                    if (out_alpha > 255) out_alpha = 255;
                }
            } break;
            case XBOX360_CANVAS_BLEND_SUB: {
                const uint32_t sr = (source_r * source_alpha + 127) / 255;
                const uint32_t sg = (source_g * source_alpha + 127) / 255;
                const uint32_t sb = (source_b * source_alpha + 127) / 255;
                r = dest_r > sr ? dest_r - sr : 0;
                g = dest_g > sg ? dest_g - sg : 0;
                b = dest_b > sb ? dest_b - sb : 0;
                if (transparent_target) {
                    const uint32_t sa = (source_alpha * source_alpha + 127) / 255;
                    out_alpha = destination_alpha > sa ? destination_alpha - sa : 0;
                }
            } break;
            case XBOX360_CANVAS_BLEND_MUL: {
                r = (source_r * dest_r + 127) / 255;
                g = (source_g * dest_g + 127) / 255;
                b = (source_b * dest_b + 127) / 255;
                if (transparent_target) out_alpha = (source_alpha * destination_alpha + 127) / 255;
            } break;
            case XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA: {
                r = (source_r * source_alpha + dest_r * inverse + 127) / 255;
                g = (source_g * source_alpha + dest_g * inverse + 127) / 255;
                b = (source_b * source_alpha + dest_b * inverse + 127) / 255;
                if (transparent_target) {
                    out_alpha = source_alpha + (destination_alpha * inverse + 127) / 255;
                    if (out_alpha > 255) out_alpha = 255;
                }
            } break;
            case XBOX360_CANVAS_BLEND_DISABLED:
            default: break;
        }
        dest = (out_alpha << 24) | (r << 16) | (g << 8) | b;
    }

    /* Coverage-aware pixel write for antialiased primitives. Partial coverage
     * scales source alpha for mix/add/sub/premultiplied/light passes, blends
     * multiply over the destination, and thresholds disabled blending. */
    void put_pixel_coverage(int x, int y, uint32_t source, float coverage) {
        if (!(coverage > 0.0f) || coverage != coverage) return;
        if (coverage >= 1.0f) {
            put_pixel(x, y, source);
            return;
        }
        if (!valid_clip() || x < clip_left || y < clip_top ||
                x >= clip_right || y >= clip_bottom) return;
        if (active_light) {
            const uint32_t alpha = (uint32_t)((float)(source >> 24) * coverage + 0.5f);
            put_pixel(x, y, (source & 0x00FFFFFFu) | (alpha << 24));
            return;
        }
        Xbox360CanvasBlendMode active_blend = blend_mode;
        if (active_blend == XBOX360_CANVAS_BLEND_DISABLED && !transparent_target) {
            active_blend = XBOX360_CANVAS_BLEND_MIX;
        }
        if (active_blend == XBOX360_CANVAS_BLEND_DISABLED) {
            if (coverage >= 0.5f) put_pixel(x, y, source);
            return;
        }
        if (active_blend == XBOX360_CANVAS_BLEND_MUL) {
            const uint32_t &destination = pixels[(size_t)y * (size_t)width + (size_t)x];
            const uint32_t dest_a = destination >> 24;
            const uint32_t source_a = source >> 24;
            const uint32_t out_a = transparent_target ?
                    (source_a * dest_a + 127u) / 255u : dest_a;
            uint32_t full = out_a << 24;
            for (int shift = 0; shift <= 16; shift += 8) {
                const uint32_t sr = (source >> shift) & 255u;
                const uint32_t dr = (destination >> shift) & 255u;
                full |= ((sr * dr + 127u) / 255u) << shift;
            }
            pixels[(size_t)y * (size_t)width + (size_t)x] =
                    xbox360_lerp_argb(destination, full, coverage);
            return;
        }
        const uint32_t alpha = (uint32_t)((float)(source >> 24) * coverage + 0.5f);
        put_pixel(x, y, (source & 0x00FFFFFFu) | (alpha << 24));
    }

    void fill_rect(int x, int y, int w, int h, uint32_t color) {
        if (!valid_clip() || w == 0 || h == 0) return;
        int64_t left = x;
        int64_t top = y;
        int64_t right = (int64_t)x + (int64_t)w;
        int64_t bottom = (int64_t)y + (int64_t)h;
        if (right < left) { const int64_t temp = left; left = right; right = temp; }
        if (bottom < top) { const int64_t temp = top; top = bottom; bottom = temp; }
        left = clamp_i64(left, clip_left, clip_right);
        top = clamp_i64(top, clip_top, clip_bottom);
        right = clamp_i64(right, clip_left, clip_right);
        bottom = clamp_i64(bottom, clip_top, clip_bottom);
        if (left >= right || top >= bottom) return;
        const uint32_t alpha = color >> 24;
        const bool replace_blend = blend_mode == XBOX360_CANVAS_BLEND_DISABLED &&
                (transparent_target || alpha == 255u);
        const bool opaque_mix = blend_mode == XBOX360_CANVAS_BLEND_MIX && alpha == 255u;
        if (!active_light && (replace_blend || opaque_mix)) {
            const size_t span = (size_t)(right - left);
            for (int64_t py = top; py < bottom; ++py) {
                uint32_t *row = pixels + (size_t)py * (size_t)width + (size_t)left;
                fill_words(row, span, color);
            }
            return;
        }
        for (int64_t py = top; py < bottom; ++py) {
            for (int64_t px = left; px < right; ++px) put_pixel((int)px, (int)py, color);
        }
    }

    void draw_line(float x0, float y0, float x1, float y1, float line_width, uint32_t color) {
        draw_gradient_line(x0, y0, x1, y1, line_width, color, color);
    }

    void draw_gradient_line(float x0, float y0, float x1, float y1, float line_width,
            uint32_t color_start, uint32_t color_end, bool include_last = true) {
        if (!valid_clip() || !finite_float(x0) || !finite_float(y0) ||
                !finite_float(x1) || !finite_float(y1) || !finite_float(line_width)) return;

        int brush = 1;
        if (line_width > 1.0f) {
            const float max_brush = (float)(width > height ? width : height);
            brush = (int)ceilf(line_width > max_brush ? max_brush : line_width);
        }
        const int brush_start = -(brush / 2);
        const int brush_end = brush_start + brush - 1;
        const double pad = (double)brush / 2.0;
        const double dx = (double)x1 - x0;
        const double dy = (double)y1 - y0;
        double t0 = 0.0;
        double t1 = 1.0;
        if (!clip_test(-dx, (double)x0 - ((double)clip_left - pad), t0, t1) ||
                !clip_test(dx, ((double)clip_right - 1.0 + pad) - x0, t0, t1) ||
                !clip_test(-dy, (double)y0 - ((double)clip_top - pad), t0, t1) ||
                !clip_test(dy, ((double)clip_bottom - 1.0 + pad) - y0, t0, t1)) return;

        const double clipped_x0 = (double)x0 + t0 * dx;
        const double clipped_y0 = (double)y0 + t0 * dy;
        const double clipped_x1 = (double)x0 + t1 * dx;
        const double clipped_y1 = (double)y0 + t1 * dy;
        const double clipped_dx = clipped_x1 - clipped_x0;
        const double clipped_dy = clipped_y1 - clipped_y0;
        const int64_t steps = (int64_t)ceil(fmax(fabs(clipped_dx), fabs(clipped_dy)));
        const bool clipped_at_end = t1 < 1.0 - 1.0e-12;
        const int64_t last_step = include_last || clipped_at_end || steps == 0 ? steps : steps - 1;
        for (int64_t i = 0; i <= last_step; ++i) {
            const double segment_t = steps > 0 ? (double)i / (double)steps : 0.0;
            const double color_t = t0 + (t1 - t0) * segment_t;
            const uint32_t color = interpolate_line_argb(color_start, color_end, color_t);
            const int64_t cx = (int64_t)floor(clipped_x0 + clipped_dx * segment_t + 0.5);
            const int64_t cy = (int64_t)floor(clipped_y0 + clipped_dy * segment_t + 0.5);
            const int y_begin = (int)clamp_i64(cy + brush_start, clip_top, clip_bottom - 1);
            const int y_end = (int)clamp_i64(cy + brush_end, clip_top, clip_bottom - 1);
            const int x_begin = (int)clamp_i64(cx + brush_start, clip_left, clip_right - 1);
            const int x_end = (int)clamp_i64(cx + brush_end, clip_left, clip_right - 1);
            for (int yy = y_begin; yy <= y_end; ++yy)
                for (int xx = x_begin; xx <= x_end; ++xx) put_pixel(xx, yy, color);
        }
    }

    void draw_antialiased_gradient_line(float x0, float y0, float x1, float y1,
            float line_width, uint32_t color_start, uint32_t color_end) {
        if (!valid_clip() || !finite_float(line_width) || !(line_width > 0.0f)) return;
        Xbox360Point points[2] = { Xbox360Point(x0, y0), Xbox360Point(x1, y1) };
        const uint32_t colors[2] = { color_start, color_end };
        draw_antialiased_segment(points, colors, 2, 0, line_width);
    }

    void draw_antialiased_gradient_polyline(const Xbox360Point *points,
            const uint32_t *colors, int count, float line_width, bool closed = false) {
        if (!points || !colors || count < 2 || !valid_clip() ||
                !finite_float(line_width) || !(line_width > 0.0f)) return;
        for (int segment = 0; segment + 1 < count; ++segment) {
            draw_antialiased_segment(points, colors, count, segment, line_width, closed);
        }
    }

    void draw_antialiased_line(float x0, float y0, float x1, float y1,
            float line_width, uint32_t color) {
        draw_antialiased_gradient_line(x0, y0, x1, y1, line_width, color, color);
    }

    void fill_circle(float center_x, float center_y, float radius, uint32_t color) {
        if (!valid_clip() || !finite_float(center_x) || !finite_float(center_y) ||
                !finite_float(radius) || radius <= 0.0f) return;
        const double r = radius;
        const double left_f = (double)center_x - r;
        const double right_f = (double)center_x + r;
        const double top_f = (double)center_y - r;
        const double bottom_f = (double)center_y + r;
        if (right_f < clip_left || left_f >= clip_right || bottom_f < clip_top || top_f >= clip_bottom) return;
        const int left = (int)ceil(left_f < clip_left ? clip_left : left_f);
        const int right = (int)floor(right_f >= clip_right ? clip_right - 1 : right_f);
        const int top = (int)ceil(top_f < clip_top ? clip_top : top_f);
        const int bottom = (int)floor(bottom_f >= clip_bottom ? clip_bottom - 1 : bottom_f);
        const double radius_squared = r * r;
        const uint32_t alpha = color >> 24;
        const bool replace_blend = blend_mode == XBOX360_CANVAS_BLEND_DISABLED &&
                (transparent_target || alpha == 255u);
        const bool opaque_mix = blend_mode == XBOX360_CANVAS_BLEND_MIX && alpha == 255u;
        const bool can_fill_row = !active_light && (replace_blend || opaque_mix);
        for (int y = top; y <= bottom; ++y) {
            const double dy = (double)y - (double)center_y;
            const double remaining = radius_squared - dy * dy;
            if (!(remaining >= 0.0)) continue;
            const double extent = sqrt(remaining);
            /* Expand by one pixel, then test only the two boundary pixels
             * with the original squared-distance equation. This keeps exact
             * edge inclusion while doing one sqrt per scanline, not a pair
             * of multiplies and a comparison for every pixel. */
            const double raw_left = floor((double)center_x - extent) - 1.0;
            const double raw_right = ceil((double)center_x + extent) + 1.0;
            const double clipped_left = raw_left < (double)left ? (double)left :
                    (raw_left > (double)right ? (double)right : raw_left);
            const double clipped_right = raw_right < (double)left ? (double)left :
                    (raw_right > (double)right ? (double)right : raw_right);
            const int row_left = (int)clipped_left;
            const int row_right = (int)clipped_right;
            int span_left = row_left;
            int span_right = row_right;
            while (span_left <= span_right) {
                const double dx = (double)span_left - (double)center_x;
                if (dx * dx + dy * dy <= radius_squared) break;
                ++span_left;
            }
            while (span_right >= span_left) {
                const double dx = (double)span_right - (double)center_x;
                if (dx * dx + dy * dy <= radius_squared) break;
                --span_right;
            }
            if (span_left > span_right) continue;
            if (can_fill_row) {
                uint32_t *row = pixels + (size_t)y * (size_t)width + (size_t)span_left;
                fill_words(row, (size_t)(span_right - span_left + 1), color);
            } else {
                for (int x = span_left; x <= span_right; ++x) put_pixel(x, y, color);
            }
        }
    }

    static uint32_t interpolate_argb(uint32_t color_a, uint32_t color_b, uint32_t color_c,
            float weight_a, float weight_b, float weight_c) {
        uint32_t result = 0;
        for (int shift = 0; shift <= 24; shift += 8) {
            const float a = (float)((color_a >> shift) & 255);
            const float b = (float)((color_b >> shift) & 255);
            const float c = (float)((color_c >> shift) & 255);
            float value = a * weight_a + b * weight_b + c * weight_c;
            if (value < 0.0f) value = 0.0f;
            if (value > 255.0f) value = 255.0f;
            const uint32_t channel = (uint32_t)(value + 0.5f);
            result |= channel << shift;
        }
        return result;
    }

    void fill_triangle(const Xbox360Point &a, const Xbox360Point &b,
            const Xbox360Point &c, uint32_t color) {
        fill_colored_triangle(a, b, c, color, color, color);
    }

    void fill_colored_triangle(const Xbox360Point &input_a, const Xbox360Point &input_b,
            const Xbox360Point &input_c, uint32_t color_a, uint32_t color_b, uint32_t color_c) {
        if (!valid_clip() || !finite_float(input_a.x) || !finite_float(input_a.y) ||
                !finite_float(input_b.x) || !finite_float(input_b.y) ||
                !finite_float(input_c.x) || !finite_float(input_c.y)) return;
        Xbox360Point a = input_a;
        Xbox360Point b = input_b;
        Xbox360Point c = input_c;
        if (edge(a, b, c.x, c.y) < 0.0) {
            const Xbox360Point point_temp = b; b = c; c = point_temp;
            const uint32_t color_temp = color_b; color_b = color_c; color_c = color_temp;
        }
        const double area = edge(a, b, c.x, c.y);
        if (fabs(area) < 0.0001) return;

        const float min_x_f = fminf(a.x, fminf(b.x, c.x));
        const float max_x_f = fmaxf(a.x, fmaxf(b.x, c.x));
        const float min_y_f = fminf(a.y, fminf(b.y, c.y));
        const float max_y_f = fmaxf(a.y, fmaxf(b.y, c.y));
        if (max_x_f < clip_left || min_x_f >= clip_right || max_y_f < clip_top || min_y_f >= clip_bottom) return;
        const int min_x = (int)floorf(min_x_f < clip_left ? (float)clip_left : min_x_f);
        const int max_x = (int)ceilf(max_x_f >= clip_right ? (float)(clip_right - 1) : max_x_f);
        const int min_y = (int)floorf(min_y_f < clip_top ? (float)clip_top : min_y_f);
        const int max_y = (int)ceilf(max_y_f >= clip_bottom ? (float)(clip_bottom - 1) : max_y_f);

        const double inverse_area = 1.0 / area;
        const bool flat_color = color_a == color_b && color_b == color_c;
        const double edge0_x_step = -((double)b.y - a.y);
        const double edge1_x_step = -((double)c.y - b.y);
        const double edge2_x_step = -((double)a.y - c.y);
        const double edge0_y_step = (double)b.x - a.x;
        const double edge1_y_step = (double)c.x - b.x;
        const double edge2_y_step = (double)a.x - c.x;
        double row_e0 = edge(a, b, (double)min_x + 0.5, (double)min_y + 0.5);
        double row_e1 = edge(b, c, (double)min_x + 0.5, (double)min_y + 0.5);
        double row_e2 = edge(c, a, (double)min_x + 0.5, (double)min_y + 0.5);
        for (int y = min_y; y <= max_y; ++y) {
            int first = 0;
            int last = max_x - min_x;
            clip_span(row_e0, edge0_x_step, first, last);
            clip_span(row_e1, edge1_x_step, first, last);
            clip_span(row_e2, edge2_x_step, first, last);
            double e0 = row_e0 + edge0_x_step * first;
            double e1 = row_e1 + edge1_x_step * first;
            double e2 = row_e2 + edge2_x_step * first;
            for (int x = min_x + first; x <= min_x + last; ++x,
                    e0 += edge0_x_step, e1 += edge1_x_step, e2 += edge2_x_step) {
                if (!edge_accept(e0, a, b) || !edge_accept(e1, b, c) || !edge_accept(e2, c, a)) continue;
                if (flat_color) {
                    put_pixel(x, y, color_a);
                } else {
                    const float weight_a = (float)(e1 * inverse_area);
                    const float weight_b = (float)(e2 * inverse_area);
                    const float weight_c = (float)(e0 * inverse_area);
                    put_pixel(x, y, interpolate_argb(color_a, color_b, color_c,
                            weight_a, weight_b, weight_c));
                }
            }
            row_e0 += edge0_y_step;
            row_e1 += edge1_y_step;
            row_e2 += edge2_y_step;
        }
    }

    void fill_textured_triangle(const Xbox360Point &a, const Xbox360Point &b,
            const Xbox360Point &c, const Xbox360Point &uv_a, const Xbox360Point &uv_b,
            const Xbox360Point &uv_c, const uint8_t *rgba, int texture_width,
            int texture_height, uint32_t modulate, bool repeat_uv = false, bool filter = false,
            bool mirrored_repeat = false, bool clip_uv = false, float clip_min_u = 0.0f, float clip_max_u = 1.0f,
            float clip_min_v = 0.0f, float clip_max_v = 1.0f,
            const Xbox360TextureSampling *sampling = 0) {
        fill_textured_triangle(a, b, c, uv_a, uv_b, uv_c, rgba, texture_width,
                texture_height, modulate, modulate, modulate, repeat_uv, filter, mirrored_repeat,
                clip_uv, clip_min_u, clip_max_u, clip_min_v, clip_max_v, sampling);
    }

    void fill_textured_triangle(const Xbox360Point &input_a, const Xbox360Point &input_b,
            const Xbox360Point &input_c, const Xbox360Point &input_uv_a,
            const Xbox360Point &input_uv_b, const Xbox360Point &input_uv_c,
            const uint8_t *rgba, int texture_width, int texture_height,
            uint32_t modulate_a, uint32_t modulate_b, uint32_t modulate_c,
            bool repeat_uv = false, bool filter = false, bool mirrored_repeat = false, bool clip_uv = false,
            float clip_min_u = 0.0f, float clip_max_u = 1.0f,
            float clip_min_v = 0.0f, float clip_max_v = 1.0f,
            const Xbox360TextureSampling *sampling = 0) {
        if (!valid_clip() || !rgba || texture_width <= 0 || texture_height <= 0 ||
                !finite_float(input_a.x) || !finite_float(input_a.y) ||
                !finite_float(input_b.x) || !finite_float(input_b.y) ||
                !finite_float(input_c.x) || !finite_float(input_c.y) ||
                !finite_float(input_uv_a.x) || !finite_float(input_uv_a.y) ||
                !finite_float(input_uv_b.x) || !finite_float(input_uv_b.y) ||
                !finite_float(input_uv_c.x) || !finite_float(input_uv_c.y)) return;
        if ((size_t)texture_width > SIZE_MAX / (size_t)texture_height / 4) return;

        Xbox360Point a = input_a, b = input_b, c = input_c;
        Xbox360Point uv_a = input_uv_a, uv_b = input_uv_b, uv_c = input_uv_c;
        if (edge(a, b, c.x, c.y) < 0.0) {
            const Xbox360Point point_temp = b; b = c; c = point_temp;
            const Xbox360Point uv_temp = uv_b; uv_b = uv_c; uv_c = uv_temp;
            const uint32_t color_temp = modulate_b; modulate_b = modulate_c; modulate_c = color_temp;
        }
        const double area = edge(a, b, c.x, c.y);
        if (fabs(area) < 0.0001) return;
        float triangle_lod = 0.0f;
        if (sampling && sampling->mipmaps) {
            const float uv_corners[3][2] = {
                { uv_a.x, uv_a.y }, { uv_b.x, uv_b.y }, { uv_c.x, uv_c.y }
            };
            const float screen_corners[3][2] = {
                { a.x, a.y }, { b.x, b.y }, { c.x, c.y }
            };
            triangle_lod = xbox360_texture_triangle_lod(uv_corners, screen_corners,
                    texture_width, texture_height, sampling->anisotropy, sampling->lod_bias);
        }

        const float min_x_f = fminf(a.x, fminf(b.x, c.x));
        const float max_x_f = fmaxf(a.x, fmaxf(b.x, c.x));
        const float min_y_f = fminf(a.y, fminf(b.y, c.y));
        const float max_y_f = fmaxf(a.y, fmaxf(b.y, c.y));
        if (max_x_f < clip_left || min_x_f >= clip_right || max_y_f < clip_top || min_y_f >= clip_bottom) return;
        const int min_x = (int)floorf(min_x_f < clip_left ? (float)clip_left : min_x_f);
        const int max_x = (int)ceilf(max_x_f >= clip_right ? (float)(clip_right - 1) : max_x_f);
        const int min_y = (int)floorf(min_y_f < clip_top ? (float)clip_top : min_y_f);
        const int max_y = (int)ceilf(max_y_f >= clip_bottom ? (float)(clip_bottom - 1) : max_y_f);

        const size_t row_bytes = (size_t)texture_width * 4;
        const double inverse_area = 1.0 / area;
        const double edge0_x_step = -((double)b.y - a.y);
        const double edge1_x_step = -((double)c.y - b.y);
        const double edge2_x_step = -((double)a.y - c.y);
        const double edge0_y_step = (double)b.x - a.x;
        const double edge1_y_step = (double)c.x - b.x;
        const double edge2_y_step = (double)a.x - c.x;
        double row_e0 = edge(a, b, (double)min_x + 0.5, (double)min_y + 0.5);
        double row_e1 = edge(b, c, (double)min_x + 0.5, (double)min_y + 0.5);
        double row_e2 = edge(c, a, (double)min_x + 0.5, (double)min_y + 0.5);
        const bool flat_modulate = modulate_a == modulate_b && modulate_b == modulate_c;
        const bool white_modulate = flat_modulate && modulate_a == 0xFFFFFFFFu;
        for (int y = min_y; y <= max_y; ++y) {
            int first = 0;
            int last = max_x - min_x;
            clip_span(row_e0, edge0_x_step, first, last);
            clip_span(row_e1, edge1_x_step, first, last);
            clip_span(row_e2, edge2_x_step, first, last);
            double e0 = row_e0 + edge0_x_step * first;
            double e1 = row_e1 + edge1_x_step * first;
            double e2 = row_e2 + edge2_x_step * first;
            for (int x = min_x + first; x <= min_x + last; ++x,
                    e0 += edge0_x_step, e1 += edge1_x_step, e2 += edge2_x_step) {
                if (!edge_accept(e0, a, b) || !edge_accept(e1, b, c) || !edge_accept(e2, c, a)) continue;
                const float weight_a = (float)(e1 * inverse_area);
                const float weight_b = (float)(e2 * inverse_area);
                const float weight_c = (float)(e0 * inverse_area);
                float u = weight_a * uv_a.x + weight_b * uv_b.x + weight_c * uv_c.x;
                float v = weight_a * uv_a.y + weight_b * uv_b.y + weight_c * uv_c.y;
                if (!finite_float(u) || !finite_float(v)) continue;
                /* GLES3 applies CANVAS_RECT_CLIP_UV after interpolation in the
                 * fragment shader. Clamp each sample, not the triangle corners. */
                if (clip_uv) {
                    u = xbox360_clamp_uv_component(u, clip_min_u, clip_max_u);
                    v = xbox360_clamp_uv_component(v, clip_min_v, clip_max_v);
                }
                uint8_t sampled[4];
                if (sampling) {
                    const uint32_t argb = xbox360_sample_texture_rgba8(*sampling,
                            u, v, triangle_lod);
                    sampled[0] = (uint8_t)((argb >> 16) & 255u);
                    sampled[1] = (uint8_t)((argb >> 8) & 255u);
                    sampled[2] = (uint8_t)(argb & 255u);
                    sampled[3] = (uint8_t)(argb >> 24);
                } else {
                    u = xbox360_texture_wrap_coordinate(u, repeat_uv, mirrored_repeat);
                    v = xbox360_texture_wrap_coordinate(v, repeat_uv, mirrored_repeat);
                    if (!filter) {
                        int tx = (int)(u * texture_width);
                        int ty = (int)(v * texture_height);
                        if (tx >= texture_width) tx = texture_width - 1;
                        if (ty >= texture_height) ty = texture_height - 1;
                        const uint8_t *sample = rgba + (size_t)ty * row_bytes + (size_t)tx * 4;
                        memcpy(sampled, sample, sizeof(sampled));
                    } else {
                        /* Godot's TEXTURE_FLAG_FILTER uses linear sampling. The
                         * half-texel offset matches normalized GPU texture coords. */
                        const float tex_x = u * texture_width - 0.5f;
                        const float tex_y = v * texture_height - 0.5f;
                        const int raw_x0 = (int)floorf(tex_x);
                        const int raw_y0 = (int)floorf(tex_y);
                        const int raw_x1 = raw_x0 + 1;
                        const int raw_y1 = raw_y0 + 1;
                        const float fx = tex_x - (float)raw_x0;
                        const float fy = tex_y - (float)raw_y0;
                        int x0 = raw_x0, x1 = raw_x1, y0 = raw_y0, y1 = raw_y1;
                        if (repeat_uv && !mirrored_repeat) {
                            if (x0 < 0) x0 += texture_width;
                            if (x1 >= texture_width) x1 -= texture_width;
                            if (y0 < 0) y0 += texture_height;
                            if (y1 >= texture_height) y1 -= texture_height;
                        } else {
                            if (x0 < 0) x0 = 0; else if (x0 >= texture_width) x0 = texture_width - 1;
                            if (x1 < 0) x1 = 0; else if (x1 >= texture_width) x1 = texture_width - 1;
                            if (y0 < 0) y0 = 0; else if (y0 >= texture_height) y0 = texture_height - 1;
                            if (y1 < 0) y1 = 0; else if (y1 >= texture_height) y1 = texture_height - 1;
                        }
                        const uint8_t *s00 = rgba + (size_t)y0 * row_bytes + (size_t)x0 * 4;
                        const uint8_t *s10 = rgba + (size_t)y0 * row_bytes + (size_t)x1 * 4;
                        const uint8_t *s01 = rgba + (size_t)y1 * row_bytes + (size_t)x0 * 4;
                        const uint8_t *s11 = rgba + (size_t)y1 * row_bytes + (size_t)x1 * 4;
                        for (int channel = 0; channel < 4; ++channel) {
                            const float top = s00[channel] * (1.0f - fx) + s10[channel] * fx;
                            const float bottom = s01[channel] * (1.0f - fx) + s11[channel] * fx;
                            const float value = top * (1.0f - fy) + bottom * fy;
                            sampled[channel] = (uint8_t)(value + 0.5f);
                        }
                    }
                }
                if (white_modulate) {
                    const uint32_t argb = ((uint32_t)sampled[3] << 24) |
                            ((uint32_t)sampled[0] << 16) |
                            ((uint32_t)sampled[1] << 8) | sampled[2];
                    put_pixel(x, y, argb);
                } else {
                    const uint32_t modulate = flat_modulate ? modulate_a :
                            interpolate_argb(modulate_a, modulate_b, modulate_c,
                                    weight_a, weight_b, weight_c);
                    const uint32_t ma = (modulate >> 24) & 255u;
                    const uint32_t mr = (modulate >> 16) & 255u;
                    const uint32_t mg = (modulate >> 8) & 255u;
                    const uint32_t mb = modulate & 255u;
                    const uint32_t r = ((uint32_t)sampled[0] * mr + 127u) / 255u;
                    const uint32_t g = ((uint32_t)sampled[1] * mg + 127u) / 255u;
                    const uint32_t bl = ((uint32_t)sampled[2] * mb + 127u) / 255u;
                    const uint32_t al = ((uint32_t)sampled[3] * ma + 127u) / 255u;
                    put_pixel(x, y, (al << 24) | (r << 16) | (g << 8) | bl);
                }
            }
            row_e0 += edge0_y_step;
            row_e1 += edge1_y_step;
            row_e2 += edge2_y_step;
        }
    }

    int get_width() const { return width; }
    int get_height() const { return height; }
};

#endif
