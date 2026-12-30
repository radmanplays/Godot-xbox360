/**************************************************************************/
/*  rasterizer_xbox360.cpp                                                */
/**************************************************************************/
/* Restricted Godot 3.5 renderer for xsdk/Xbox 360.                     */
/* CPU CanvasItem and CPU-prepared 3D geometry, with an experimental       */
/* Xenos opaque-triangle raster path and software fallback.                */
/**************************************************************************/

#include "rasterizer_xbox360.h"
#include "scene/resources/texture.h"
#include "nine_patch_helpers.h"
#include "multimesh_helpers.h"
#include "viewport_helpers.h"
#include "material_helpers.h"
#include "rendering_features.h"
#include "texture_format_helpers.h"

#include "core/image.h"
#include "core/print_string.h"
#include "core/project_settings.h"
#include "core/os/mutex.h"
#include "xsdk/display.h"
#include "xsdk/gpu.h"
#include "xsdk/log.h"
#include "xsdk/present.h"

#include <limits.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

namespace {
static const uint32_t SCREEN_WIDTH = 1280;
static const uint32_t SCREEN_HEIGHT = 720;
static const uint32_t PRESENT_TIMEOUT_MS = 1000;
static Mutex global_gpu_ready_mutex;
static bool global_gpu_ready = false;

static void log_canvas_unsupported_once(bool &p_logged, const char *p_feature) {
    if (p_logged) return;
    p_logged = true;
    xsdk_log_write("godot canvas: unsupported feature: %s", p_feature);
}

static bool get_global_gpu_ready() {
    global_gpu_ready_mutex.lock();
    const bool ready = global_gpu_ready;
    global_gpu_ready_mutex.unlock();
    return ready;
}

static void set_global_gpu_ready(bool ready) {
    global_gpu_ready_mutex.lock();
    global_gpu_ready = ready;
    global_gpu_ready_mutex.unlock();
}

/* The pinned xsdk CLOCK_MONOTONIC uses the PowerPC time base (about 49.875
 * MHz); unlike CLOCK_REALTIME it does not step in 1 ms increments. */
static double xbox360_monotonic_ms() {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return 0.0;
    return (double)now.tv_sec * 1000.0 + (double)now.tv_nsec * 0.000001;
}

/* Once per second, report the presenter-side cost separately from Godot's
 * whole-frame delta. xsdk's missed/late counters identify vblank starvation;
 * they are cumulative, so log per-window deltas as well as the wait high-water. */
static void xbox360_log_present_sample(double call_ms, double begin_wait_ms,
        double convert_ms, double upload_ms, bool gpu_presented) {
    static uint32_t frames = 0;
    static uint32_t gpu_frames = 0;
    static uint32_t cpu_frames = 0;
    static double total_call_ms = 0.0;
    static double worst_call_ms = 0.0;
    static double total_wait_ms = 0.0;
    static double total_convert_ms = 0.0;
    static double total_upload_ms = 0.0;
    static double window_start_ms = 0.0;
    static XsdkPresentStats previous_stats = {};
    const double now_ms = xbox360_monotonic_ms();
    if (window_start_ms == 0.0) window_start_ms = now_ms;
    ++frames;
    if (gpu_presented) ++gpu_frames;
    else ++cpu_frames;
    total_call_ms += call_ms;
    if (call_ms > worst_call_ms) worst_call_ms = call_ms;
    total_wait_ms += begin_wait_ms;
    total_convert_ms += convert_ms;
    total_upload_ms += upload_ms;
    /* Use elapsed time rather than frame count so a severely slow title still
     * emits diagnostics every second instead of every thirty seconds. */
    if (now_ms - window_start_ms < 1000.0) return;

    XsdkPresentStats stats = {};
    xsdk_present_stats(&stats);
    const uint32_t missed_delta = stats.missed >= previous_stats.missed ?
            stats.missed - previous_stats.missed : stats.missed;
    const uint32_t late_delta = stats.late >= previous_stats.late ?
            stats.late - previous_stats.late : stats.late;
    const uint32_t flip_delta = stats.flips >= previous_stats.flips ?
            stats.flips - previous_stats.flips : stats.flips;
    const uint32_t system_delta = stats.system_frames >= previous_stats.system_frames ?
            stats.system_frames - previous_stats.system_frames : stats.system_frames;
    xsdk_log_write("XBOX360 PRESENT: gpu=%u cpu=%u avg_call_ms=%.2f worst_call_ms=%.2f "
            "avg_begin_wait_ms=%.2f avg_convert_ms=%.2f avg_upload_ms=%.2f "
            "missed=%u late=%u flips=%u system_frames=%u longest_wait_us=%u",
            (unsigned)gpu_frames, (unsigned)cpu_frames,
            total_call_ms / (double)frames, worst_call_ms,
            total_wait_ms / (double)frames,
            total_convert_ms / (double)frames, total_upload_ms / (double)frames,
            (unsigned)missed_delta, (unsigned)late_delta, (unsigned)flip_delta,
            (unsigned)system_delta, (unsigned)stats.longest_wait_us);
    previous_stats = stats;
    window_start_ms = now_ms;
    frames = gpu_frames = cpu_frames = 0;
    total_call_ms = worst_call_ms = total_wait_ms = 0.0;
    total_convert_ms = total_upload_ms = 0.0;
}

/* Render-scene stages are logged separately from presenter timing so a
 * console capture can distinguish scene traversal/vertex prep from raster,
 * post-processing and vblank/present-queue stalls. */
static void xbox360_log_scene_sample(double total_ms, double geometry_ms,
        double transparent_ms, double resolve_ms, double post_ms,
        uint32_t cull_instances, uint32_t transparent_triangles, bool gpu_presented) {
    static uint32_t calls = 0;
    static uint32_t gpu_calls = 0;
    static uint32_t cpu_calls = 0;
    static uint64_t total_instances = 0;
    static uint64_t total_transparent = 0;
    static double window_start_ms = 0.0;
    static double total_scene_ms = 0.0;
    static double worst_scene_ms = 0.0;
    static double total_geometry_ms = 0.0;
    static double worst_geometry_ms = 0.0;
    static double total_transparent_ms = 0.0;
    static double total_resolve_ms = 0.0;
    static double total_post_ms = 0.0;
    static double total_prep_ms = 0.0;
    const double now_ms = xbox360_monotonic_ms();
    if (window_start_ms == 0.0) window_start_ms = now_ms;
    ++calls;
    if (gpu_presented) ++gpu_calls;
    else ++cpu_calls;
    total_instances += cull_instances;
    total_transparent += transparent_triangles;
    total_scene_ms += total_ms;
    if (total_ms > worst_scene_ms) worst_scene_ms = total_ms;
    total_geometry_ms += geometry_ms;
    if (geometry_ms > worst_geometry_ms) worst_geometry_ms = geometry_ms;
    total_transparent_ms += transparent_ms;
    total_resolve_ms += resolve_ms;
    total_post_ms += post_ms;
    const double prep_ms = total_ms - geometry_ms - transparent_ms - resolve_ms - post_ms;
    total_prep_ms += prep_ms > 0.0 ? prep_ms : 0.0;
    if (now_ms - window_start_ms < 1000.0) return;
    const double inverse_calls = calls > 0 ? 1.0 / (double)calls : 0.0;
    xsdk_log_write("XBOX360 SCENE: gpu=%u cpu=%u avg_total_ms=%.2f worst_total_ms=%.2f "
            "avg_prep_ms=%.2f avg_geometry_ms=%.2f worst_geometry_ms=%.2f "
            "avg_transparent_ms=%.2f avg_resolve_ms=%.2f avg_post_ms=%.2f "
            "avg_cull_instances=%.1f avg_transparent_tris=%.1f",
            (unsigned)gpu_calls, (unsigned)cpu_calls,
            total_scene_ms * inverse_calls, worst_scene_ms,
            total_prep_ms * inverse_calls, total_geometry_ms * inverse_calls, worst_geometry_ms,
            total_transparent_ms * inverse_calls, total_resolve_ms * inverse_calls,
            total_post_ms * inverse_calls,
            (double)total_instances * inverse_calls, (double)total_transparent * inverse_calls);
    calls = gpu_calls = cpu_calls = 0;
    total_instances = total_transparent = 0;
    window_start_ms = now_ms;
    total_scene_ms = worst_scene_ms = 0.0;
    total_geometry_ms = worst_geometry_ms = 0.0;
    total_transparent_ms = total_resolve_ms = total_post_ms = total_prep_ms = 0.0;
}

static bool read_global_gpu_clock(uint64_t &r_ticks) {
    /* Keep the readiness lock held while querying xsdk. finalize() takes the
     * same lock to make the device unavailable before closing it, so an OS
     * timing call cannot race into xsdk_gpu_clock() during teardown. */
    global_gpu_ready_mutex.lock();
    const bool ready = global_gpu_ready;
    if (ready) r_ticks = xsdk_gpu_clock();
    global_gpu_ready_mutex.unlock();
    return ready;
}

static bool get_framebuffer_pixel_count(uint32_t width, uint32_t height, size_t &r_count) {
    if (width == 0 || height == 0) return false;
    if ((size_t)width > SIZE_MAX / sizeof(uint32_t) / (size_t)height) return false;
    r_count = (size_t)width * (size_t)height;
    return true;
}

static uint8_t to_u8(float value) {
    if (!(value == value)) return 0;
    if (value <= 0.0f) return 0;
    if (value >= 1.0f) return 255;
    return (uint8_t)(value * 255.0f + 0.5f);
}

static uint32_t color_to_argb(const Color &color) {
    return ((uint32_t)to_u8(color.a) << 24) |
            ((uint32_t)to_u8(color.r) << 16) |
            ((uint32_t)to_u8(color.g) << 8) |
            (uint32_t)to_u8(color.b);
}

static const int XBOX360_MAX_MIP_LEVELS = 16;

static bool build_rgba8_mip_chain(const PoolVector<uint8_t> &p_base,
        int p_width, int p_height, bool p_build_mips, bool p_srgb,
        PoolVector<uint8_t> &r_storage, Vector<int> &r_offsets,
        Vector<int> &r_widths, Vector<int> &r_heights, uint64_t &r_byte_size) {
    r_offsets.clear();
    r_widths.clear();
    r_heights.clear();
    r_byte_size = 0;
    if (p_width <= 0 || p_height <= 0 ||
            (size_t)p_width > SIZE_MAX / 4 / (size_t)p_height ||
            (size_t)p_base.size() < (size_t)p_width * (size_t)p_height * 4) return false;
    int level_widths[XBOX360_MAX_MIP_LEVELS];
    int level_heights[XBOX360_MAX_MIP_LEVELS];
    int level_count = 1;
    level_widths[0] = p_width;
    level_heights[0] = p_height;
    int next_width = p_width;
    int next_height = p_height;
    while (p_build_mips && level_count < XBOX360_MAX_MIP_LEVELS &&
            (next_width > 1 || next_height > 1)) {
        next_width = next_width > 1 ? next_width / 2 : 1;
        next_height = next_height > 1 ? next_height / 2 : 1;
        level_widths[level_count] = next_width;
        level_heights[level_count] = next_height;
        ++level_count;
    }
    uint64_t total_bytes = 0;
    for (int level = 0; level < level_count; ++level) {
        const uint64_t level_bytes = (uint64_t)level_widths[level] *
                (uint64_t)level_heights[level] * 4u;
        if (total_bytes > (uint64_t)INT_MAX - level_bytes) return false;
        r_offsets.push_back((int)total_bytes);
        r_widths.push_back(level_widths[level]);
        r_heights.push_back(level_heights[level]);
        total_bytes += level_bytes;
    }
    r_storage.resize((int)total_bytes);
    if ((uint64_t)r_storage.size() < total_bytes) return false;
    PoolVector<uint8_t>::Write write = r_storage.write();
    PoolVector<uint8_t>::Read base_read = p_base.read();
    const size_t base_bytes = (size_t)p_width * (size_t)p_height * 4;
    memcpy(write.ptr(), base_read.ptr(), base_bytes);
    for (int level = 1; level < level_count; ++level) {
        xbox360_downsample_mip_rgba8(write.ptr() + r_offsets[level - 1],
                r_widths[level - 1], r_heights[level - 1],
                write.ptr() + r_offsets[level], r_widths[level], r_heights[level], p_srgb);
    }
    r_byte_size = total_bytes;
    return true;
}

template <typename CacheEntry>
struct Xbox360TextureSamplingView {
    PoolVector<uint8_t>::Read read;
    Xbox360TextureMipLevel levels[XBOX360_MAX_MIP_LEVELS];
    Xbox360TextureSampling sampling;

    Xbox360TextureSamplingView() : read() {}
    explicit Xbox360TextureSamplingView(const CacheEntry &p_entry) : read() {
        reset(p_entry);
    }
    void reset(const CacheEntry &p_entry) {
        read = p_entry.rgba.read();
        int count = MIN(p_entry.mip_offsets.size(), XBOX360_MAX_MIP_LEVELS);
        if (count <= 0) {
            levels[0] = Xbox360TextureMipLevel(read.ptr(), p_entry.width, p_entry.height);
            count = 1;
        } else {
            for (int i = 0; i < count; ++i) {
                levels[i] = Xbox360TextureMipLevel(read.ptr() + p_entry.mip_offsets[i],
                        p_entry.mip_widths[i], p_entry.mip_heights[i]);
            }
        }
        sampling.mips = levels;
        sampling.mip_count = count;
        sampling.repeat = p_entry.repeat;
        sampling.mirrored_repeat = p_entry.mirrored_repeat;
        sampling.filter = p_entry.filter;
        sampling.mipmaps = p_entry.mipmaps && count > 1;
        sampling.trilinear = p_entry.filter && p_entry.mipmaps;
        sampling.srgb_to_linear = p_entry.srgb;
        sampling.anisotropy = p_entry.anisotropic ? 4 : 1;
        sampling.lod_bias = 0.0f;
    }
};

static Xbox360Point transform_point(const Transform2D &transform, const Point2 &point) {
    const Point2 result = transform.xform(point);
    return Xbox360Point(result.x, result.y);
}

static int clip_floor(float value, int limit) {
    if (!(value == value) || value <= 0.0f) return 0;
    if (value >= (float)limit) return limit;
    return (int)floorf(value);
}

static int clip_ceil(float value, int limit) {
    if (!(value == value) || value <= 0.0f) return 0;
    if (value >= (float)limit) return limit;
    return (int)ceilf(value);
}

static void set_clip_rect(Xbox360SoftwareCanvas &canvas, const Rect2 &rect) {
    /* Godot 3.5 computes final_clip_rect in render-target coordinates before
     * dispatching CanvasItems. Do not apply p_base_transform a second time. */
    canvas.set_clip(clip_floor(rect.position.x, canvas.get_width()),
            clip_floor(rect.position.y, canvas.get_height()),
            clip_ceil(rect.position.x + rect.size.x, canvas.get_width()),
            clip_ceil(rect.position.y + rect.size.y, canvas.get_height()));
}

static void draw_quad(Xbox360SoftwareCanvas &canvas, const Transform2D &transform,
        const Rect2 &rect, uint32_t color) {
    const Point2 p0 = rect.position;
    const Point2 p1(rect.position.x + rect.size.x, rect.position.y);
    const Point2 p2(rect.position.x + rect.size.x, rect.position.y + rect.size.y);
    const Point2 p3(rect.position.x, rect.position.y + rect.size.y);
    const Xbox360Point a = transform_point(transform, p0);
    const Xbox360Point b = transform_point(transform, p1);
    const Xbox360Point c = transform_point(transform, p2);
    const Xbox360Point d = transform_point(transform, p3);
    canvas.fill_triangle(a, b, c, color);
    canvas.fill_triangle(a, c, d, color);
}

static void draw_transformed_circle(Xbox360SoftwareCanvas &canvas, const Transform2D &transform,
        const Point2 &center, float radius, uint32_t color) {
    if (!(radius > 0.0f) || !(radius <= FLT_MAX)) return;
    const int segments = 32;
    const Xbox360Point transformed_center = transform_point(transform, center);
    Xbox360Point previous = transform_point(transform,
            center + Point2(radius, 0.0f));
    for (int i = 1; i <= segments; ++i) {
        const float angle = (float)i * 6.28318530717958647692f / (float)segments;
        const Point2 local_point(center.x + cosf(angle) * radius,
                center.y + sinf(angle) * radius);
        const Xbox360Point current = transform_point(transform, local_point);
        canvas.fill_triangle(transformed_center, previous, current, color);
        previous = current;
    }
}

static Color vertex_color(const Vector<Color> &colors, int index) {
    if (colors.size() == 0) return Color(1, 1, 1, 1);
    if (colors.size() == 1 || index < 0 || index >= colors.size()) return colors[0];
    return colors[index];
}

static float transformed_line_width(const Transform2D &transform,
        const Point2 &from, const Point2 &to, float width) {
    const Vector2 direction = to - from;
    const float length = direction.length();
    if (length <= 0.0001f) {
        return MAX(1.0f, width * (transform.elements[0].length() + transform.elements[1].length()) * 0.5f);
    }
    const Vector2 normal(-direction.y / length, direction.x / length);
    const Vector2 transformed_normal = transform.elements[0] * normal.x + transform.elements[1] * normal.y;
    return MAX(1.0f, width * transformed_normal.length());
}

static void draw_textured_quad(Xbox360SoftwareCanvas &canvas, const Transform2D &transform,
        const Rect2 &rect, const Rect2 &source, uint8_t flags, const Color &modulate,
        const uint8_t *rgba, int image_width, int image_height, bool filter = false,
        bool texture_repeat = false, bool mirrored_repeat = false,
        const Xbox360TextureSampling *sampling = 0) {
    if (!rgba || image_width <= 0 || image_height <= 0) return;

    const bool region = (flags & RasterizerCanvas::CANVAS_RECT_REGION) != 0;
    const bool tile = (flags & RasterizerCanvas::CANVAS_RECT_TILE) != 0;
    const bool flip_h = (flags & RasterizerCanvas::CANVAS_RECT_FLIP_H) != 0;
    const bool flip_v = (flags & RasterizerCanvas::CANVAS_RECT_FLIP_V) != 0;
    const bool transpose = (flags & RasterizerCanvas::CANVAS_RECT_TRANSPOSE) != 0;
    float u0 = region ? source.position.x / (float)image_width : 0.0f;
    float v0 = region ? source.position.y / (float)image_height : 0.0f;
    float u1 = region ? (source.position.x + source.size.x) / (float)image_width : 1.0f;
    float v1 = region ? (source.position.y + source.size.y) / (float)image_height : 1.0f;
    if (tile) {
        /* VisualServerCanvas stores the pre-transpose source extent for tiled
         * rects. Use it rather than the possibly transposed destination size. */
        const float tile_source_width = region ? fabsf(source.size.x) : fabsf(rect.size.x);
        const float tile_source_height = region ? fabsf(source.size.y) : fabsf(rect.size.y);
        u1 = u0 + xbox360_tiled_uv_extent(tile_source_width, image_width);
        v1 = v0 + xbox360_tiled_uv_extent(tile_source_height, image_height);
    }
    const bool repeat_uv = tile || texture_repeat;
    const bool use_mirrored_repeat = mirrored_repeat && !tile;
    if (flip_h) { const float temp = u0; u0 = u1; u1 = temp; }
    if (flip_v) { const float temp = v0; v0 = v1; v1 = temp; }

    Xbox360Point uv0(u0, v0), uv1(u1, v0), uv2(u1, v1), uv3(u0, v1);
    if (transpose) {
        Xbox360Point temp = uv1;
        uv1 = uv3;
        uv3 = temp;
    }
    const bool clip_uv = (flags & RasterizerCanvas::CANVAS_RECT_CLIP_UV) != 0;
    /* These bounds are passed through to the pixel sampler so clipping happens
     * after barycentric UV interpolation, matching the GLES3 fragment shader. */
    const float clip_min_u = region ? source.position.x / (float)image_width : 0.0f;
    const float clip_min_v = region ? source.position.y / (float)image_height : 0.0f;
    const float clip_max_u = region ?
            (source.position.x + fabsf(source.size.x)) / (float)image_width : 1.0f;
    const float clip_max_v = region ?
            (source.position.y + fabsf(source.size.y)) / (float)image_height : 1.0f;
    Point2 points[4] = {
        rect.position,
        rect.position + Point2(rect.size.x, 0.0f),
        rect.position + rect.size,
        rect.position + Point2(0.0f, rect.size.y),
    };
    /* Godot normalizes negative destination sizes while keeping the source
     * UV orientation unchanged. Reorder geometry corners, not UV corners. */
    if (rect.size.x < 0.0f) {
        Point2 temp = points[0]; points[0] = points[1]; points[1] = temp;
        temp = points[2]; points[2] = points[3]; points[3] = temp;
    }
    if (rect.size.y < 0.0f) {
        Point2 temp = points[0]; points[0] = points[3]; points[3] = temp;
        temp = points[1]; points[1] = points[2]; points[2] = temp;
    }
    const Xbox360Point a = transform_point(transform, points[0]);
    const Xbox360Point b = transform_point(transform, points[1]);
    const Xbox360Point c = transform_point(transform, points[2]);
    const Xbox360Point d = transform_point(transform, points[3]);
    const uint32_t packed_modulate = color_to_argb(modulate);
    canvas.fill_textured_triangle(a, b, c, uv0, uv1, uv2, rgba, image_width, image_height,
            packed_modulate, repeat_uv, filter, use_mirrored_repeat, clip_uv, clip_min_u, clip_max_u, clip_min_v, clip_max_v, sampling);
    canvas.fill_textured_triangle(a, c, d, uv0, uv2, uv3, rgba, image_width, image_height,
            packed_modulate, repeat_uv, filter, use_mirrored_repeat, clip_uv, clip_min_u, clip_max_u, clip_min_v, clip_max_v, sampling);
}

static void draw_nine_patch(Xbox360SoftwareCanvas &canvas, const Transform2D &transform,
        const Rect2 &rect, const Rect2 &requested_source, const float margins[4],
        int axis_x, int axis_y, bool draw_center, const Color &modulate,
        const uint8_t *rgba, int image_width, int image_height, bool filter,
        bool texture_repeat, bool mirrored_repeat,
        const Xbox360TextureSampling *sampling = 0) {
    if (!rgba || image_width <= 0 || image_height <= 0 ||
            !(rect.size.x > 0.0f) || !(rect.size.y > 0.0f)) return;

    Rect2 source = requested_source;
    if (source.size.x == 0.0f && source.size.y == 0.0f) {
        source = Rect2(0, 0, (float)image_width, (float)image_height);
    }
    if (!(source.size.x > 0.0f) || !(source.size.y > 0.0f)) return;

    /* A 4096-pixel render target cannot need more than this many one-pixel
     * center tiles on either axis. Reject pathological sub-pixel source spans
     * instead of allowing an unbounded allocation or draw loop. */
    const int max_segments = 4098;
    Xbox360NinePatchAxisSegment *x_segments =
            memnew_arr(Xbox360NinePatchAxisSegment, max_segments);
    Xbox360NinePatchAxisSegment *y_segments =
            memnew_arr(Xbox360NinePatchAxisSegment, max_segments);
    if (!x_segments || !y_segments) {
        if (x_segments) memdelete_arr(x_segments);
        if (y_segments) memdelete_arr(y_segments);
        return;
    }

    /* Godot 3.5 defaults rendering/2d/options/ninepatch_mode to 1
     * (scaling). Mode 0 preserves fixed source-pixel border widths. */
    int ninepatch_mode = 1;
    if (ProjectSettings::get_singleton()) {
        ninepatch_mode = (int)ProjectSettings::get_singleton()->get("rendering/2d/options/ninepatch_mode");
    }
    const float scale_ratio = ninepatch_mode == 1 ?
            xbox360_nine_patch_scale_ratio(source.size.x, source.size.y,
                    rect.size.x, rect.size.y) : 1.0f;
    /* Clamp borders to the source extent so the center and border source
     * rectangles stay inside the texture region. */
    float patch_margins[4];
    xbox360_nine_patch_clamp_margins(margins, source.size.x, source.size.y, patch_margins);
    const int x_count = xbox360_nine_patch_build_axis(rect.size.x, source.size.x,
            patch_margins[0], patch_margins[2], axis_x, x_segments, max_segments, scale_ratio);
    const int y_count = xbox360_nine_patch_build_axis(rect.size.y, source.size.y,
            patch_margins[1], patch_margins[3], axis_y, y_segments, max_segments, scale_ratio);
    if (x_count <= 0 || y_count <= 0) {
        memdelete_arr(x_segments);
        memdelete_arr(y_segments);
        return;
    }

    for (int y = 0; y < y_count; ++y) {
        for (int x = 0; x < x_count; ++x) {
            if (!draw_center &&
                    x_segments[x].band == XBOX360_NINE_PATCH_CENTER &&
                    y_segments[y].band == XBOX360_NINE_PATCH_CENTER) {
                continue;
            }

            const float destination_width = x_segments[x].destination_end -
                    x_segments[x].destination_begin;
            const float destination_height = y_segments[y].destination_end -
                    y_segments[y].destination_begin;
            const float source_width = x_segments[x].source_end -
                    x_segments[x].source_begin;
            const float source_height = y_segments[y].source_end -
                    y_segments[y].source_begin;
            if (!(destination_width > 0.0f) || !(destination_height > 0.0f) ||
                    !(source_width > 0.0f) || !(source_height > 0.0f)) continue;

            const Rect2 destination(
                    rect.position.x + x_segments[x].destination_begin,
                    rect.position.y + y_segments[y].destination_begin,
                    destination_width, destination_height);
            const Rect2 source_patch(
                    source.position.x + x_segments[x].source_begin,
                    source.position.y + y_segments[y].source_begin,
                    source_width, source_height);
            draw_textured_quad(canvas, transform, destination, source_patch,
                    RasterizerCanvas::CANVAS_RECT_REGION, modulate,
                    rgba, image_width, image_height, filter, texture_repeat, mirrored_repeat, sampling);
        }
    }

    memdelete_arr(x_segments);
    memdelete_arr(y_segments);
}
}

static void log_compressed_texture_failure(const char *p_cache, int p_format) {
    if (xbox360_texture_format_support(p_format) == XBOX360_TEXTURE_FORMAT_UNSUPPORTED) {
        xsdk_log_write("godot %s texture cache: unsupported compressed image format %d (%s); texture skipped",
                p_cache, p_format, xbox360_texture_format_name(p_format));
        return;
    }
    xsdk_log_write("godot %s texture cache: compressed image decompression failed (format %d)",
            p_cache, p_format);
}

static bool xbox360_decode_compressed_image_to_rgba8(Image *image) {
    if (!image || !image->is_compressed()) return false;
    const int width = image->get_width();
    const int height = image->get_height();
    if (width <= 0 || height <= 0) return false;
    PoolVector<uint8_t> source = image->get_data();
    const Image::Format format = image->get_format();
    int block_bytes = 0;
    if (format == Image::FORMAT_DXT1) block_bytes = 8;
    else if (format == Image::FORMAT_DXT3) block_bytes = 16;
    else if (format == Image::FORMAT_DXT5) block_bytes = 16;
    else if (format == Image::FORMAT_RGTC_R) block_bytes = 8;
    else if (format == Image::FORMAT_RGTC_RG) block_bytes = 16;
    else if (format == Image::FORMAT_BPTC_RGBA) block_bytes = 16;
    else if (format == Image::FORMAT_ETC) block_bytes = 8;
    else if (format == Image::FORMAT_ETC2_RGB8) block_bytes = 8;
    else if (format == Image::FORMAT_ETC2_RGB8A1) block_bytes = 8;
    else if (format == Image::FORMAT_ETC2_RGBA8) block_bytes = 16;
    else if (format == Image::FORMAT_ETC2_R11 || format == Image::FORMAT_ETC2_R11S) block_bytes = 8;
    else if (format == Image::FORMAT_ETC2_RG11 || format == Image::FORMAT_ETC2_RG11S) block_bytes = 16;
    else return false;

    const int blocks_x = (width + 3) / 4;
    const int blocks_y = (height + 3) / 4;
    if (blocks_x <= 0 || blocks_y <= 0) return false;
    if ((size_t)source.size() < (size_t)blocks_x * (size_t)blocks_y * (size_t)block_bytes) return false;

    /* PoolVector::resize takes an int; reject overflow before computing the
     * decoded RGBA allocation size. */
    if ((size_t)width > (size_t)INT_MAX / 4u / (size_t)height) return false;

    PoolVector<uint8_t> decoded;
    decoded.resize(width * height * 4);
    {
        PoolVector<uint8_t>::Read source_read = source.read();
        PoolVector<uint8_t>::Write writer = decoded.write();
        bool ok = false;
        if (format == Image::FORMAT_DXT1)
            ok = xbox360_decode_bc1_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_DXT3)
            ok = xbox360_decode_bc2_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_DXT5)
            ok = xbox360_decode_bc3_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_RGTC_R)
            ok = xbox360_decode_bc4_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_RGTC_RG)
            ok = xbox360_decode_bc5_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_BPTC_RGBA)
            ok = xbox360_decode_bptc_bc7_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC)
            ok = xbox360_decode_etc1_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC2_RGB8)
            ok = xbox360_decode_etc2_rgb8_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC2_RGB8A1)
            ok = xbox360_decode_etc2_rgb8a1_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC2_RGBA8)
            ok = xbox360_decode_etc2_rgba8_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC2_R11)
            ok = xbox360_decode_eac_r11_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC2_R11S)
            ok = xbox360_decode_eac_r11s_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC2_RG11)
            ok = xbox360_decode_eac_rg11_image(source_read.ptr(), width, height, writer.ptr());
        else if (format == Image::FORMAT_ETC2_RG11S)
            ok = xbox360_decode_eac_rg11s_image(source_read.ptr(), width, height, writer.ptr());
        writer.release();
        if (!ok) return false;
    }
    image->create(width, height, false, Image::FORMAT_RGBA8, decoded);
    return true;
}

RasterizerCanvasXbox360::TextureCacheEntry *RasterizerCanvasXbox360::get_texture_cache(RID texture) {
    if (!RasterizerStorage::base_singleton || !texture.is_valid()) return NULL;
    RasterizerStorageXbox360 *platform_storage =
            static_cast<RasterizerStorageXbox360 *>(RasterizerStorage::base_singleton);
    const uint32_t revision = platform_storage->texture_get_revision(texture);
    for (int i = 0; i < texture_cache.size(); ++i) {
        if (texture_cache[i].rid != texture) continue;
        if (texture_cache[i].revision == revision) {
            texture_cache.write[i].last_used_frame = cache_frame;
            return &texture_cache.write[i];
        }
        texture_cache.remove(i);
        break;
    }

    Ref<Image> source_image = platform_storage->texture_get_data(texture, 0);
    if (source_image.is_null() || source_image->empty()) return NULL;
    /* texture_get_data returns the storage image itself in RasterizerStorageDummy.
     * Convert a copy: decompressing or converting the returned Ref in-place
     * would silently mutate the resource and change what later API reads see. */
    Ref<Image> image = Ref<Image>(memnew(Image));
    if (image.is_null()) return NULL;
    image->copy_internals_from(source_image);
    if (image->is_compressed()) {
        if (!xbox360_decode_compressed_image_to_rgba8(image.ptr()) &&
                image->decompress() != OK) {
            log_compressed_texture_failure("canvas", (int)image->get_format());
            return NULL;
        }
    }
    if (image->get_format() != Image::FORMAT_RGBA8) image->convert(Image::FORMAT_RGBA8);

    TextureCacheEntry entry;
    entry.rid = texture;
    entry.revision = revision;
    entry.last_used_frame = cache_frame;
    entry.width = image->get_width();
    entry.height = image->get_height();
    if (entry.width <= 0 || entry.height <= 0) return NULL;
    if ((size_t)entry.width > SIZE_MAX / (size_t)entry.height / 4) return NULL;
    const uint32_t texture_flags = platform_storage->texture_get_flags(texture);
    entry.repeat = (texture_flags & (VS::TEXTURE_FLAG_REPEAT | VS::TEXTURE_FLAG_MIRRORED_REPEAT)) != 0;
    entry.mirrored_repeat = (texture_flags & VS::TEXTURE_FLAG_MIRRORED_REPEAT) != 0;
    entry.filter = (texture_flags & VS::TEXTURE_FLAG_FILTER) != 0;
    entry.mipmaps = (texture_flags & (VS::TEXTURE_FLAG_MIPMAPS | VS::TEXTURE_FLAG_ANISOTROPIC_FILTER)) != 0;
    entry.anisotropic = (texture_flags & VS::TEXTURE_FLAG_ANISOTROPIC_FILTER) != 0;
    entry.srgb = (texture_flags & VS::TEXTURE_FLAG_CONVERT_TO_LINEAR) != 0;
    PoolVector<uint8_t> base_rgba = image->get_data();
    if (!build_rgba8_mip_chain(base_rgba, entry.width, entry.height, entry.mipmaps,
            entry.srgb, entry.rgba, entry.mip_offsets, entry.mip_widths,
            entry.mip_heights, entry.byte_size)) return NULL;
    texture_cache.push_back(entry);
    return &texture_cache.write[texture_cache.size() - 1];
}

void RasterizerCanvasXbox360::prune_texture_cache() {
    /* Keep recently used textures resident across frames, while bounding the
     * extra CPU-side copy. A single oversized active texture is retained. */
    const uint64_t cache_budget = 16u * 1024u * 1024u;
    for (int i = texture_cache.size() - 1; i >= 0; --i) {
        if (cache_frame > texture_cache[i].last_used_frame &&
                cache_frame - texture_cache[i].last_used_frame > 120) texture_cache.remove(i);
    }
    uint64_t cached_bytes = 0;
    for (int i = 0; i < texture_cache.size(); ++i) cached_bytes += texture_cache[i].byte_size;
    while (cached_bytes > cache_budget && texture_cache.size() > 1) {
        int oldest = 0;
        for (int i = 1; i < texture_cache.size(); ++i) {
            if (texture_cache[i].last_used_frame < texture_cache[oldest].last_used_frame) oldest = i;
        }
        cached_bytes -= texture_cache[oldest].byte_size;
        texture_cache.remove(oldest);
    }
}

void RasterizerCanvasXbox360::configure(uint32_t *pixels, int width, int height) {
    canvas.configure(pixels, width, height);
}

void RasterizerCanvasXbox360::begin_frame() {
    ++cache_frame;
    prune_texture_cache();
    canvas.reset_clip();
}

void RasterizerCanvasXbox360::draw_mesh(RID p_mesh, const Transform2D &p_transform,
        const Color &p_modulate, RID p_texture) {
    VisualServer *visual_server = VisualServer::get_singleton();
    RasterizerStorage *storage = RasterizerStorage::base_singleton;
    if (!visual_server || !storage || !p_mesh.is_valid()) return;

    const int surface_count = visual_server->mesh_get_surface_count(p_mesh);
    if (surface_count <= 0) return;

    TextureCacheEntry *texture = p_texture.is_valid() ? get_texture_cache(p_texture) : NULL;
    Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling;
    if (texture) texture_sampling.reset(*texture);
    const uint8_t *texture_pixels = texture ? texture_sampling.read.ptr() : NULL;

    const Color white(1.0f, 1.0f, 1.0f, 1.0f);
    for (int surface = 0; surface < surface_count; ++surface) {
        const uint32_t format = visual_server->mesh_surface_get_format(p_mesh, surface);
        /* CanvasItem Mesh is the 2D ArrayMesh path. Do not reinterpret a
         * 3D Vector3 vertex stream as a 2D Vector2 array. */
        if ((format & VS::ARRAY_FLAG_USE_2D_VERTICES) == 0) continue;

        const VS::PrimitiveType primitive = visual_server->mesh_surface_get_primitive_type(p_mesh, surface);
        if (primitive != VS::PRIMITIVE_TRIANGLES &&
                primitive != VS::PRIMITIVE_TRIANGLE_STRIP &&
                primitive != VS::PRIMITIVE_TRIANGLE_FAN) continue;

        const Array arrays = visual_server->mesh_surface_get_arrays(p_mesh, surface);
        if (arrays.size() < VS::ARRAY_MAX) continue;
        PoolVector<Vector2> vertices = arrays[VS::ARRAY_VERTEX];
        PoolVector<Color> colors = arrays[VS::ARRAY_COLOR];
        PoolVector<Vector2> uvs = arrays[VS::ARRAY_TEX_UV];
        PoolVector<int> indices = arrays[VS::ARRAY_INDEX];
        const int vertex_count = vertices.size();
        if (vertex_count < 3) continue;

        const bool has_colors = colors.size() == vertex_count;
        const bool has_uvs = uvs.size() == vertex_count;
        PoolVector<Vector2>::Read vertex_read = vertices.read();
        PoolVector<Color>::Read color_read = colors.read();
        PoolVector<Vector2>::Read uv_read = uvs.read();
        PoolVector<int>::Read index_read = indices.read();
        const int *index_data = indices.size() > 0 ? index_read.ptr() : NULL;
        const int element_count = indices.size() > 0 ? indices.size() : vertex_count;
        const int triangle_count = xbox360_mesh_triangle_count((int)primitive, element_count);
        const bool use_texture = texture && has_uvs;
        for (int triangle = 0; triangle < triangle_count; ++triangle) {
            int ia = 0;
            int ib = 0;
            int ic = 0;
            if (!xbox360_mesh_get_triangle_indices((int)primitive, index_data,
                        indices.size(), vertex_count, triangle, ia, ib, ic)) continue;

            const Xbox360Point a = transform_point(p_transform, vertex_read[ia]);
            const Xbox360Point b = transform_point(p_transform, vertex_read[ib]);
            const Xbox360Point c = transform_point(p_transform, vertex_read[ic]);
            const uint32_t color_a = color_to_argb(p_modulate * (has_colors ? color_read[ia] : white));
            const uint32_t color_b = color_to_argb(p_modulate * (has_colors ? color_read[ib] : white));
            const uint32_t color_c = color_to_argb(p_modulate * (has_colors ? color_read[ic] : white));

            if (use_texture) {
                canvas.fill_textured_triangle(a, b, c,
                        Xbox360Point(uv_read[ia].x, uv_read[ia].y),
                        Xbox360Point(uv_read[ib].x, uv_read[ib].y),
                        Xbox360Point(uv_read[ic].x, uv_read[ic].y),
                        texture_pixels, texture->width, texture->height,
                        color_a, color_b, color_c, texture->repeat, texture->filter, texture->mirrored_repeat,
                        false, 0.0f, 1.0f, 0.0f, 1.0f, &texture_sampling.sampling);
            } else {
                canvas.fill_colored_triangle(a, b, c, color_a, color_b, color_c);
            }
        }
    }
}

void RasterizerCanvasXbox360::draw_multimesh(RID rid, const Transform2D &transform,
        const Color &modulate, RID texture) {
    RasterizerStorageXbox360 *storage =
            static_cast<RasterizerStorageXbox360 *>(RasterizerStorage::base_singleton);
    if (!storage || !storage->multimesh_uses_2d_transform(rid)) return;
    const int count = xbox360_multimesh_visible_count(
            storage->multimesh_get_instance_count(rid),
            storage->multimesh_get_visible_instances(rid));
    const RID mesh = storage->multimesh_get_mesh(rid);
    if (!mesh.is_valid() || count <= 0) return;
    for (int i = 0; i < count; ++i) {
        const Transform2D instance_transform = storage->multimesh_instance_get_transform_2d(rid, i);
        const Color instance_color = storage->multimesh_instance_get_color(rid, i);
        draw_mesh(mesh, transform * instance_transform, modulate * instance_color, texture);
    }
}

void RasterizerCanvasXbox360::canvas_render_items(Item *item, int p_z, const Color &p_modulate,
        Light *p_light, const Transform2D &p_transform) {
    typedef Item::Command Command;
    (void)p_transform;
    /* GLES3 draws a canvas item once normally, then redraws it once per
     * intersecting light with the light-pass blend equations. The base pass
     * includes canvas modulate; light passes use Item::final_modulate only.
     * Light2D MASK is not exposed by the 3.5 resource and follows the GLES3
     * MIX blend path like the pinned engine. */
    for (Item *ci = item; ci; ci = ci->next) {
        if (!ci->visible) continue;
        if (gpu_backend) gpu_backend->reject_canvas_item();
        Item *material_owner = ci->material_owner ? ci->material_owner : ci;
        const RID item_material = material_owner->material;
        const int item_blend_mode = storage && item_material.is_valid() ?
                storage->material_get_canvas_blend_mode(item_material) :
                (int)XBOX360_CANVAS_BLEND_MIX;
        const int item_light_mode = storage && item_material.is_valid() ?
                storage->material_get_canvas_light_mode(item_material) :
                (int)XBOX360_CANVAS_LIGHT_MODE_SHADED;
        /* Header-only materials contribute blend/light render modes, which this
         * path implements. A shader whose fragment body is a single constant
         * tint statement also runs: the item colour is multiplied by that
         * tint, which is what the statement does in Godot's fragment stage.
         * Every other body keeps the unsupported diagnostic. */
        Color canvas_shader_tint(1.0f, 1.0f, 1.0f, 1.0f);
        bool canvas_shader_tint_applies = false;
        if (ci->material.is_valid() || ci->material_owner) {
            bool custom_shader_code = false;
            if (storage && item_material.is_valid()) {
                const RID item_shader = storage->material_get_shader(item_material);
                if (item_shader.is_valid()) {
                    const CharString shader_utf8 = storage->shader_get_code(item_shader).utf8();
                    float shader_tint[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
                    if (xbox360_canvas_shader_constant_tint(shader_utf8.get_data(), shader_tint)) {
                        canvas_shader_tint = Color(shader_tint[0], shader_tint[1],
                                shader_tint[2], shader_tint[3]);
                        canvas_shader_tint_applies = true;
                    } else {
                        custom_shader_code = xbox360_shader_has_custom_code(shader_utf8.get_data());
                    }
                }
            }
            if (custom_shader_code) {
                log_canvas_unsupported_once(unsupported_canvas_material_logged,
                        "CanvasItem shader pixel execution and custom parameters");
            }
        }
        Vector<float> canvas_skeleton_matrices;
        float canvas_skeleton_base[6] = { 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
        bool canvas_skeleton_ready = false;
        if (storage && ci->skeleton.is_valid() && storage->skeleton_is_2d(ci->skeleton)) {
            const int bone_count = storage->skeleton_get_bone_count(ci->skeleton);
            if (bone_count > 0) {
                canvas_skeleton_matrices.resize(bone_count * 6);
                float *matrices = canvas_skeleton_matrices.ptrw();
                for (int bone = 0; bone < bone_count; ++bone) {
                    const Transform2D transform = storage->skeleton_bone_get_transform_2d(
                            ci->skeleton, bone);
                    matrices[bone * 6 + 0] = transform.elements[0][0];
                    matrices[bone * 6 + 1] = transform.elements[0][1];
                    matrices[bone * 6 + 2] = transform.elements[1][0];
                    matrices[bone * 6 + 3] = transform.elements[1][1];
                    matrices[bone * 6 + 4] = transform.elements[2][0];
                    matrices[bone * 6 + 5] = transform.elements[2][1];
                }
                const Transform2D base = storage->skeleton_get_base_transform_2d(ci->skeleton);
                canvas_skeleton_base[0] = base.elements[0][0];
                canvas_skeleton_base[1] = base.elements[0][1];
                canvas_skeleton_base[2] = base.elements[1][0];
                canvas_skeleton_base[3] = base.elements[1][1];
                canvas_skeleton_base[4] = base.elements[2][0];
                canvas_skeleton_base[5] = base.elements[2][1];
                canvas_skeleton_ready = true;
            }
        }
        const Color base_item_modulate = ci->final_modulate * p_modulate;
        const bool base_alpha_ok = !(base_item_modulate.a <= 0.001f &&
                item_blend_mode != XBOX360_CANVAS_BLEND_MUL &&
                item_blend_mode != XBOX360_CANVAS_BLEND_DISABLED);
        /* Godot marks items intersecting a CanvasLightMode::MASK light as
         * light_masked before this callback. GLES3 suppresses only the base
         * pass for those items; any ordinary light passes remain independent. */
        const bool draw_base = base_alpha_ok && !ci->light_masked &&
                item_light_mode != XBOX360_CANVAS_LIGHT_MODE_LIGHT_ONLY;
        const bool can_receive_lights = item_light_mode != XBOX360_CANVAS_LIGHT_MODE_UNSHADED &&
                (item_blend_mode == XBOX360_CANVAS_BLEND_MIX ||
                item_blend_mode == XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA);

        /* Count eligible lights first so per-item context and pinned texture
         * views can be sized once. Do not silently drop valid lights above a
         * fixed per-item limit. */
        static const uint8_t white_light_pixel[4] = { 255, 255, 255, 255 };
        int candidate_light_count = 0;
        if (can_receive_lights) {
            for (Light *light = p_light; light; light = light->next_ptr) {
                if (light->enabled &&
                        (ci->light_mask & light->item_mask) != 0 &&
                        p_z >= light->z_min && p_z <= light->z_max &&
                        ci->global_rect_cache.intersects_transformed(light->xform_cache, light->rect_cache) &&
                        candidate_light_count < INT_MAX) {
                    ++candidate_light_count;
                }
            }
        }
        Vector<Xbox360TextureSamplingView<TextureCacheEntry> > light_views;
        Vector<Xbox360CanvasLightContext> light_contexts;
        light_views.resize(candidate_light_count);
        light_contexts.resize(candidate_light_count);
        int light_count = 0;
        if (candidate_light_count > 0) {
            for (Light *light = p_light; light; light = light->next_ptr) {
                if (!light->enabled ||
                        (ci->light_mask & light->item_mask) == 0 ||
                        p_z < light->z_min || p_z > light->z_max ||
                        !ci->global_rect_cache.intersects_transformed(light->xform_cache, light->rect_cache)) {
                    continue;
                }
                const uint8_t *light_rgba = white_light_pixel;
                int light_width = 1;
                int light_height = 1;
                bool light_filter = false;
                if (light->texture.is_valid()) {
                    TextureCacheEntry *light_texture = get_texture_cache(light->texture);
                    if (light_texture) {
                        light_views.write[light_count].reset(*light_texture);
                        light_rgba = light_views[light_count].read.ptr();
                        light_width = light_texture->width;
                        light_height = light_texture->height;
                        light_filter = light_texture->filter;
                    }
                }
                Xbox360CanvasLightContext &context = light_contexts.write[light_count];
                context.rgba = light_rgba;
                context.width = light_width;
                context.height = light_height;
                context.filter = light_filter;
                context.ux = light->light_shader_xform.elements[0].x;
                context.uy = light->light_shader_xform.elements[1].x;
                context.u0 = light->light_shader_xform.elements[2].x;
                context.vx = light->light_shader_xform.elements[0].y;
                context.vy = light->light_shader_xform.elements[1].y;
                context.v0 = light->light_shader_xform.elements[2].y;
                context.color[0] = light->color.r;
                context.color[1] = light->color.g;
                context.color[2] = light->color.b;
                context.color[3] = light->color.a * light->energy;
                context.mode = (int)light->mode;
                ++light_count;
            }
        }
        const int pass_count = light_count + (draw_base ? 1 : 0);
        if (pass_count == 0) continue;

        for (int render_pass = 0; render_pass < pass_count; ++render_pass) {
            const bool base_pass = draw_base && render_pass == 0;
            const int light_index = draw_base ? render_pass - 1 : render_pass;
            Color item_modulate = base_pass ? base_item_modulate : ci->final_modulate;
            if (canvas_shader_tint_applies) {
                item_modulate *= canvas_shader_tint;
            }
            canvas.reset_clip();
            if (ci->final_clip_owner) {
                set_clip_rect(canvas, ci->final_clip_rect);
            }
            if (base_pass) {
                canvas.end_light_pass();
                canvas.set_blend_mode((Xbox360CanvasBlendMode)item_blend_mode);
            } else {
                canvas.begin_light_pass(&light_contexts[light_index]);
            }

            /* Godot 3.5 has already folded the canvas transform into
             * Item::final_transform and final_clip_rect before this callback. */
            Transform2D item_transform = ci->final_transform;
            for (int command_index = 0; command_index < ci->commands.size(); ++command_index) {
            Command *base = ci->commands[command_index];
            if (!base) continue;

            switch (base->type) {
                case Command::TYPE_LINE: {
                    Item::CommandLine *line = static_cast<Item::CommandLine *>(base);
                    const Xbox360Point from = transform_point(item_transform, line->from);
                    const Xbox360Point to = transform_point(item_transform, line->to);
                    const Color color = item_modulate * line->color;
                    const float width = transformed_line_width(item_transform, line->from, line->to, line->width);
                    if (line->antialiased) {
                        canvas.draw_antialiased_line(from.x, from.y, to.x, to.y, width,
                                color_to_argb(color));
                    } else {
                        canvas.draw_line(from.x, from.y, to.x, to.y, width, color_to_argb(color));
                    }
                } break;

                case Command::TYPE_RECT: {
                    Item::CommandRect *rect = static_cast<Item::CommandRect *>(base);
                    if (rect->normal_map.is_valid()) log_canvas_unsupported_once(unsupported_canvas_normal_map_logged, "2D canvas normal maps");
                    const Color modulate = item_modulate * rect->modulate;
                    if (rect->texture.is_valid()) {
                        TextureCacheEntry *texture = get_texture_cache(rect->texture);
                        if (texture) {
                            Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling(*texture);
                            draw_textured_quad(canvas, item_transform, rect->rect, rect->source, rect->flags,
                                    modulate, texture_sampling.read.ptr(), texture->width, texture->height,
                                    texture->filter, texture->repeat, texture->mirrored_repeat, &texture_sampling.sampling);
                        }
                    } else {
                        draw_quad(canvas, item_transform, rect->rect, color_to_argb(modulate));
                    }
                } break;

                case Command::TYPE_NINEPATCH: {
                    Item::CommandNinePatch *patch = static_cast<Item::CommandNinePatch *>(base);
                    if (patch->normal_map.is_valid()) log_canvas_unsupported_once(unsupported_canvas_normal_map_logged, "2D canvas normal maps");
                    TextureCacheEntry *texture = patch->texture.is_valid() ?
                            get_texture_cache(patch->texture) : NULL;
                    if (texture) {
                        Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling(*texture);
                        const Color modulate = item_modulate * patch->color;
                        draw_nine_patch(canvas, item_transform, patch->rect, patch->source,
                                patch->margin, (int)patch->axis_x, (int)patch->axis_y,
                                patch->draw_center, modulate, texture_sampling.read.ptr(),
                                texture->width, texture->height, texture->filter, texture->repeat,
                                texture->mirrored_repeat, &texture_sampling.sampling);
                    }
                } break;

                case Command::TYPE_MESH: {
                    Item::CommandMesh *mesh = static_cast<Item::CommandMesh *>(base);
                    if (mesh->normal_map.is_valid()) log_canvas_unsupported_once(unsupported_canvas_normal_map_logged, "2D canvas normal maps");
                    draw_mesh(mesh->mesh, item_transform * mesh->transform,
                            item_modulate * mesh->modulate, mesh->texture);
                } break;

                case Command::TYPE_MULTIMESH: {
                    Item::CommandMultiMesh *multimesh = static_cast<Item::CommandMultiMesh *>(base);
                    if (multimesh->normal_map.is_valid()) log_canvas_unsupported_once(unsupported_canvas_normal_map_logged, "2D canvas normal maps");
                    draw_multimesh(multimesh->multimesh, item_transform, item_modulate, multimesh->texture);
                } break;

                case Command::TYPE_CIRCLE: {
                    Item::CommandCircle *circle = static_cast<Item::CommandCircle *>(base);
                    draw_transformed_circle(canvas, item_transform, circle->pos, circle->radius,
                            color_to_argb(item_modulate * circle->color));
                } break;

                case Command::TYPE_POLYLINE: {
                    Item::CommandPolyLine *polyline = static_cast<Item::CommandPolyLine *>(base);
                    if (polyline->triangles.size() >= 3) {
                        /* CommandPolyLine::triangles is a triangle strip, not
                         * a triangle list. fill_triangle normalizes winding.
                         * Pinned GLES3 also submits this strip as-is; extra
                         * line smoothing is GLES-over-GL only. */
                        for (int i = 0; i + 2 < polyline->triangles.size(); ++i) {
                            const Xbox360Point a = transform_point(item_transform, polyline->triangles[i]);
                            const Xbox360Point b = transform_point(item_transform, polyline->triangles[i + 1]);
                            const Xbox360Point c = transform_point(item_transform, polyline->triangles[i + 2]);
                            canvas.fill_colored_triangle(a, b, c,
                                    color_to_argb(item_modulate * vertex_color(polyline->triangle_colors, i)),
                                    color_to_argb(item_modulate * vertex_color(polyline->triangle_colors, i + 1)),
                                    color_to_argb(item_modulate * vertex_color(polyline->triangle_colors, i + 2)));
                        }
                    } else if (polyline->multiline) {
                        for (int i = 0; i + 1 < polyline->lines.size(); i += 2) {
                            const Xbox360Point from = transform_point(item_transform, polyline->lines[i]);
                            const Xbox360Point to = transform_point(item_transform, polyline->lines[i + 1]);
                            const uint32_t color_from = color_to_argb(item_modulate * vertex_color(polyline->line_colors, i));
                            const uint32_t color_to = color_to_argb(item_modulate * vertex_color(polyline->line_colors, i + 1));
                            if (polyline->antialiased) {
                                canvas.draw_antialiased_gradient_line(from.x, from.y, to.x, to.y,
                                        1.0f, color_from, color_to);
                            } else {
                                canvas.draw_gradient_line(from.x, from.y, to.x, to.y, 1.0f, color_from, color_to);
                            }
                        }
                    } else if (polyline->antialiased && polyline->lines.size() >= 2) {
                        Vector<Xbox360Point> points;
                        Vector<uint32_t> colors;
                        points.resize(polyline->lines.size());
                        colors.resize(polyline->lines.size());
                        for (int i = 0; i < polyline->lines.size(); ++i) {
                            points.write[i] = transform_point(item_transform, polyline->lines[i]);
                            colors.write[i] = color_to_argb(item_modulate *
                                    vertex_color(polyline->line_colors, i));
                        }
                        canvas.draw_antialiased_gradient_polyline(points.ptr(), colors.ptr(),
                                points.size(), 1.0f);
                    } else {
                        for (int i = 0; i + 1 < polyline->lines.size(); ++i) {
                            const Xbox360Point from = transform_point(item_transform, polyline->lines[i]);
                            const Xbox360Point to = transform_point(item_transform, polyline->lines[i + 1]);
                            const uint32_t color_from = color_to_argb(item_modulate * vertex_color(polyline->line_colors, i));
                            const uint32_t color_to = color_to_argb(item_modulate * vertex_color(polyline->line_colors, i + 1));
                            canvas.draw_gradient_line(from.x, from.y, to.x, to.y, 1.0f,
                                    color_from, color_to, i + 2 == polyline->lines.size());
                        }
                    }
                } break;

                case Command::TYPE_PRIMITIVE: {
                    Item::CommandPrimitive *primitive = static_cast<Item::CommandPrimitive *>(base);
                    if (primitive->normal_map.is_valid()) log_canvas_unsupported_once(unsupported_canvas_normal_map_logged, "2D canvas normal maps");
                    const int point_count = primitive->points.size();
                    if (point_count == 1) {
                        const Xbox360Point point = transform_point(item_transform, primitive->points[0]);
                        if (point.x >= 0.0f && point.y >= 0.0f &&
                                point.x < (float)canvas.get_width() && point.y < (float)canvas.get_height()) {
                            const Color color = item_modulate * (primitive->colors.size() > 0 ?
                                    primitive->colors[0] : Color(1, 1, 1, 1));
                            canvas.put_pixel((int)floorf(point.x),
                                    (int)floorf(point.y), color_to_argb(color));
                        }
                        break;
                    }
                    if (point_count == 2) {
                        const Xbox360Point from = transform_point(item_transform, primitive->points[0]);
                        const Xbox360Point to = transform_point(item_transform, primitive->points[1]);
                        const uint32_t color_from = color_to_argb(item_modulate * vertex_color(primitive->colors, 0));
                        const uint32_t color_to = color_to_argb(item_modulate * vertex_color(primitive->colors, 1));
                        canvas.draw_gradient_line(from.x, from.y, to.x, to.y, 1.0f, color_from, color_to);
                        break;
                    }
                    if (point_count < 3) break;

                    TextureCacheEntry *texture = primitive->texture.is_valid() ? get_texture_cache(primitive->texture) : NULL;
                    Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling;
                    const bool textured = texture && primitive->uvs.size() >= point_count;
                    if (textured) texture_sampling.reset(*texture);
                    const Xbox360Point first = transform_point(item_transform, primitive->points[0]);
                    for (int i = 1; i + 1 < point_count; ++i) {
                        const Xbox360Point b = transform_point(item_transform, primitive->points[i]);
                        const Xbox360Point c = transform_point(item_transform, primitive->points[i + 1]);
                        const uint32_t color_a = color_to_argb(item_modulate * vertex_color(primitive->colors, 0));
                        const uint32_t color_b = color_to_argb(item_modulate * vertex_color(primitive->colors, i));
                        const uint32_t color_c = color_to_argb(item_modulate * vertex_color(primitive->colors, i + 1));
                        if (textured) {
                            canvas.fill_textured_triangle(first, b, c,
                                    Xbox360Point(primitive->uvs[0].x, primitive->uvs[0].y),
                                    Xbox360Point(primitive->uvs[i].x, primitive->uvs[i].y),
                                    Xbox360Point(primitive->uvs[i + 1].x, primitive->uvs[i + 1].y),
                                    texture_sampling.read.ptr(), texture->width, texture->height,
                                    color_a, color_b, color_c, texture->repeat, texture->filter, texture->mirrored_repeat,
                                    false, 0.0f, 1.0f, 0.0f, 1.0f, &texture_sampling.sampling);
                        } else {
                            canvas.fill_colored_triangle(first, b, c, color_a, color_b, color_c);
                        }
                    }
                } break;

                case Command::TYPE_POLYGON: {
                    Item::CommandPolygon *polygon = static_cast<Item::CommandPolygon *>(base);
                    if (polygon->normal_map.is_valid()) log_canvas_unsupported_once(unsupported_canvas_normal_map_logged, "2D canvas normal maps");
                    if (polygon->points.size() < 3) break;
                    TextureCacheEntry *texture = polygon->texture.is_valid() ? get_texture_cache(polygon->texture) : NULL;
                    Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling;
                    const bool textured = texture && polygon->uvs.size() >= polygon->points.size();
                    if (textured) texture_sampling.reset(*texture);

                    const bool skinning_requested = polygon->bones.size() > 0 ||
                            polygon->weights.size() > 0;
                    const bool skinning_arrays_valid = polygon->bones.size() == polygon->points.size() * 4 &&
                            polygon->weights.size() == polygon->bones.size();
                    const bool use_canvas_skinning = skinning_requested && skinning_arrays_valid &&
                            canvas_skeleton_ready && !canvas_skeleton_matrices.empty();
                    if (skinning_requested && !use_canvas_skinning) {
                        log_canvas_unsupported_once(unsupported_canvas_skinning_logged,
                                "2D canvas polygon skinning skipped because the attached 2D skeleton or bone/weight arrays are incomplete");
                    }
                    Vector<Vector2> skinned_points;
                    if (use_canvas_skinning) {
                        skinned_points.resize(polygon->points.size());
                        const int bone_count = canvas_skeleton_matrices.size() / 6;
                        const float (*bone_matrices)[6] =
                                reinterpret_cast<const float (*)[6]>(canvas_skeleton_matrices.ptr());
                        for (int i = 0; i < polygon->points.size(); ++i) {
                            int bone_indices[4];
                            float bone_weights[4];
                            for (int k = 0; k < 4; ++k) {
                                bone_indices[k] = polygon->bones[i * 4 + k];
                                bone_weights[k] = polygon->weights[i * 4 + k];
                            }
                            const float point[2] = { polygon->points[i].x, polygon->points[i].y };
                            float skinned[2];
                            xbox360_skin_canvas_point(point, bone_indices, bone_weights,
                                    bone_count, bone_matrices, canvas_skeleton_base, skinned);
                            skinned_points.write[i] = Vector2(skinned[0], skinned[1]);
                        }
                    }
                    const Vector2 *draw_points = skinned_points.size() == polygon->points.size() ?
                            skinned_points.ptr() : polygon->points.ptr();

                    /* CommandPolygon is also used for triangle arrays. If its
                     * index vector is empty, vertices are sequential triples;
                     * they are not a triangle fan. The count field is the
                     * number of indices/vertices to draw. */
                    const int available = polygon->indices.size() > 0 ?
                            MIN(MAX(polygon->count, 0), polygon->indices.size()) :
                            MIN(MAX(polygon->count, 0), polygon->points.size());
                    const int triangle_count = available / 3;
                    const int *indices = polygon->indices.size() > 0 ? polygon->indices.ptr() : NULL;
                    for (int triangle = 0; triangle < triangle_count; ++triangle) {
                        int a = 0, b = 0, c = 0;
                        if (!xbox360_get_triangle_indices(indices, polygon->indices.size(),
                                    polygon->count, polygon->points.size(), triangle, a, b, c)) continue;
                        const uint32_t color_a = color_to_argb(item_modulate * vertex_color(polygon->colors, a));
                        const uint32_t color_b = color_to_argb(item_modulate * vertex_color(polygon->colors, b));
                        const uint32_t color_c = color_to_argb(item_modulate * vertex_color(polygon->colors, c));
                        const Xbox360Point pa = transform_point(item_transform, draw_points[a]);
                        const Xbox360Point pb = transform_point(item_transform, draw_points[b]);
                        const Xbox360Point pc = transform_point(item_transform, draw_points[c]);
                        if (textured) {
                            canvas.fill_textured_triangle(pa, pb, pc,
                                    Xbox360Point(polygon->uvs[a].x, polygon->uvs[a].y),
                                    Xbox360Point(polygon->uvs[b].x, polygon->uvs[b].y),
                                    Xbox360Point(polygon->uvs[c].x, polygon->uvs[c].y),
                                    texture_sampling.read.ptr(), texture->width, texture->height,
                                    color_a, color_b, color_c, texture->repeat, texture->filter, texture->mirrored_repeat,
                                    false, 0.0f, 1.0f, 0.0f, 1.0f, &texture_sampling.sampling);
                        } else {
                            canvas.fill_colored_triangle(pa, pb, pc, color_a, color_b, color_c);
                        }
                    }
                    /* Godot's desktop polygon antialiasing draws a smoothed
                     * outline after the fill. Draw the same coverage outline for
                     * textured and skinned polygons using the final points. */
                    if (polygon->antialiased) {
                        Vector<Xbox360Point> outline_points;
                        Vector<uint32_t> outline_colors;
                        if (polygon->antialiasing_use_indices) {
                            const int outline_count = polygon->indices.size() > 0 ?
                                    MIN(MAX(polygon->count, 0), polygon->indices.size()) : 0;
                            for (int i = 0; i < outline_count; ++i) {
                                const int index = polygon->indices[i];
                                if (index < 0 || index >= polygon->points.size()) continue;
                                outline_points.push_back(transform_point(item_transform,
                                        draw_points[index]));
                                outline_colors.push_back(color_to_argb(item_modulate *
                                        vertex_color(polygon->colors, index)));
                            }
                        } else {
                            for (int i = 0; i < polygon->points.size(); ++i) {
                                outline_points.push_back(transform_point(item_transform,
                                        draw_points[i]));
                                outline_colors.push_back(color_to_argb(item_modulate *
                                        vertex_color(polygon->colors, i)));
                            }
                            if (outline_points.size() >= 2) {
                                outline_points.push_back(outline_points[0]);
                                outline_colors.push_back(outline_colors[0]);
                            }
                        }
                        if (outline_points.size() >= 2) {
                            canvas.draw_antialiased_gradient_polyline(outline_points.ptr(),
                                    outline_colors.ptr(), outline_points.size(), 1.0f,
                                    !polygon->antialiasing_use_indices);
                        }
                    }
                } break;

                case Command::TYPE_TRANSFORM: {
                    Item::CommandTransform *transform = static_cast<Item::CommandTransform *>(base);
                    item_transform = item_transform * transform->xform;
                } break;

                case Command::TYPE_CLIP_IGNORE: {
                    Item::CommandClipIgnore *clip = static_cast<Item::CommandClipIgnore *>(base);
                    if (clip->ignore) canvas.reset_clip();
                    else if (ci->final_clip_owner) {
                        set_clip_rect(canvas, ci->final_clip_rect);
                    }
                } break;

                case Command::TYPE_PARTICLES: {
                    Item::CommandParticles *particles_cmd =
                            static_cast<Item::CommandParticles *>(base);
                    if (particles_cmd->normal_map.is_valid())
                        log_canvas_unsupported_once(unsupported_canvas_normal_map_logged,
                                "2D canvas normal maps");
                    if (storage && storage->owns_particles(particles_cmd->particles)) {
                        storage->particles_update(particles_cmd->particles, frame_delta);
                        const int active_count =
                                storage->particles_get_active_count(particles_cmd->particles);
                        if (active_count > 0) {
                            TextureCacheEntry *texture = particles_cmd->texture.is_valid() ?
                                    get_texture_cache(particles_cmd->texture) : NULL;
                            Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling;
                            if (texture) texture_sampling.reset(*texture);
                            static const uint8_t white_pixel[4] = { 255, 255, 255, 255 };
                            const uint8_t *texture_pixels = texture ?
                                    texture_sampling.read.ptr() : white_pixel;
                            const int texture_width = texture ? texture->width : 1;
                            const int texture_height = texture ? texture->height : 1;
                            const float base_width = texture ? (float)texture->width : 8.0f;
                            const float base_height = texture ? (float)texture->height : 8.0f;
                            const bool repeat = texture ? texture->repeat : false;
                            const bool filter = texture ? texture->filter : false;
                            const bool mirrored_repeat = texture ? texture->mirrored_repeat : false;
                            const Xbox360TextureSampling *sampling = texture ?
                                    &texture_sampling.sampling : NULL;
                            const Xbox360Point uv0(0.0f, 0.0f);
                            const Xbox360Point uv1(1.0f, 0.0f);
                            const Xbox360Point uv2(1.0f, 1.0f);
                            const Xbox360Point uv3(0.0f, 1.0f);
                            int draw_order = (int)storage->particles_get_draw_order(
                                    particles_cmd->particles);
                            if (draw_order == XBOX360_PARTICLES_DRAW_VIEW_DEPTH) {
                                /* 2D CanvasItem particles have no view-space
                                 * depth; keep painter order and report once. */
                                if (!unsupported_canvas_particle_draw_order_logged) {
                                    unsupported_canvas_particle_draw_order_logged = true;
                                    xsdk_log_write("godot canvas: 2D particle view-depth draw order is unsupported; using index order");
                                }
                                draw_order = XBOX360_PARTICLES_DRAW_INDEX;
                            }
                            Vector<int> particle_order;
                            particle_order.resize(active_count);
                            Vector<float> particle_lifetimes;
                            const float *lifetime_keys = NULL;
                            if (draw_order == XBOX360_PARTICLES_DRAW_LIFETIME) {
                                particle_lifetimes.resize(active_count);
                                for (int i = 0; i < active_count; ++i) {
                                    particle_lifetimes.write[i] =
                                            storage->particles_get_active_remaining_lifetime(
                                                    particles_cmd->particles, i);
                                }
                                lifetime_keys = particle_lifetimes.ptr();
                            }
                            xbox360_particle_draw_order(draw_order, active_count,
                                    lifetime_keys, NULL, particle_order.ptrw());
                            for (int slot = 0; slot < active_count; ++slot) {
                                const int particle_index = particle_order[slot];
                                const Transform particle_transform =
                                        storage->particles_get_active_transform(
                                                particles_cmd->particles, particle_index);
                                const Color particle_color = storage->particles_get_active_color(
                                        particles_cmd->particles, particle_index);
                                const Vector3 particle_x = particle_transform.basis.get_axis(0);
                                const Vector3 particle_y = particle_transform.basis.get_axis(1);
                                if (!(particle_x.length_squared() > 0.0f) ||
                                        !(particle_y.length_squared() > 0.0f)) continue;
                                const float half_width = base_width * 0.5f;
                                const float half_height = base_height * 0.5f;
                                const float cx = particle_transform.origin.x;
                                const float cy = particle_transform.origin.y;
                                const Xbox360Point a = transform_point(item_transform,
                                        Point2(cx - particle_x.x * half_width - particle_y.x * half_height,
                                                cy - particle_x.y * half_width - particle_y.y * half_height));
                                const Xbox360Point b = transform_point(item_transform,
                                        Point2(cx + particle_x.x * half_width - particle_y.x * half_height,
                                                cy + particle_x.y * half_width - particle_y.y * half_height));
                                const Xbox360Point c = transform_point(item_transform,
                                        Point2(cx + particle_x.x * half_width + particle_y.x * half_height,
                                                cy + particle_x.y * half_width + particle_y.y * half_height));
                                const Xbox360Point d = transform_point(item_transform,
                                        Point2(cx - particle_x.x * half_width + particle_y.x * half_height,
                                                cy - particle_x.y * half_width + particle_y.y * half_height));
                                const uint32_t modulate = color_to_argb(item_modulate * particle_color);
                                canvas.fill_textured_triangle(a, b, c, uv0, uv1, uv2,
                                        texture_pixels, texture_width, texture_height, modulate,
                                        repeat, filter, mirrored_repeat, false, 0.0f, 1.0f,
                                        0.0f, 1.0f, sampling);
                                canvas.fill_textured_triangle(a, c, d, uv0, uv2, uv3,
                                        texture_pixels, texture_width, texture_height, modulate,
                                        repeat, filter, mirrored_repeat, false, 0.0f, 1.0f,
                                        0.0f, 1.0f, sampling);
                            }
                        }
                    }
                } break;

                default: {
                    const int command_type = (int)base->type;
                    if (command_type >= 0 && command_type < 32) {
                        const uint32_t bit = 1u << command_type;
                        if (!(unsupported_command_mask & bit)) {
                            unsupported_command_mask |= bit;
                            xsdk_log_write("godot canvas: unsupported CanvasItem command type %d", command_type);
                        }
                    } else if (!unsupported_unknown_logged) {
                        unsupported_unknown_logged = true;
                        xsdk_log_write("godot canvas: unsupported CanvasItem command type outside known enum (%d)",
                                command_type);
                    }
                } break;
            }
        }
        }
        canvas.end_light_pass();
    }
    canvas.end_light_pass();
    canvas.reset_clip();
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
}

namespace {
struct Xbox360ClipVertex {
    Vector3 view_position;
    Color color;
    Vector2 uv;
    int source_vertex;
};

static Color xbox360_lerp_color(const Color &a, const Color &b, float t) {
    return Color(a.r + (b.r - a.r) * t,
            a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t,
            a.a + (b.a - a.a) * t);
}

static int xbox360_clip_depth_plane(const Xbox360ClipVertex *input, int input_count,
        Xbox360ClipVertex *output, float plane_depth, bool keep_greater) {
    if (!input || !output || input_count <= 0) return 0;
    int output_count = 0;
    for (int i = 0; i < input_count; ++i) {
        const Xbox360ClipVertex &a = input[i];
        const Xbox360ClipVertex &b = input[(i + 1) % input_count];
        const float depth_a = -a.view_position.z;
        const float depth_b = -b.view_position.z;
        const bool inside_a = keep_greater ? depth_a >= plane_depth : depth_a <= plane_depth;
        const bool inside_b = keep_greater ? depth_b >= plane_depth : depth_b <= plane_depth;
        if (inside_a && inside_b) {
            if (output_count < 8) output[output_count++] = b;
        } else if (inside_a && !inside_b) {
            const float denominator = depth_b - depth_a;
            if (fabsf(denominator) > 1.0e-8f && output_count < 8) {
                const float t = CLAMP((plane_depth - depth_a) / denominator, 0.0f, 1.0f);
                output[output_count].view_position = a.view_position + (b.view_position - a.view_position) * t;
                output[output_count].color = xbox360_lerp_color(a.color, b.color, t);
                output[output_count].uv = a.uv + (b.uv - a.uv) * t;
                output[output_count].source_vertex = -1;
                ++output_count;
            }
        } else if (!inside_a && inside_b) {
            const float denominator = depth_b - depth_a;
            if (fabsf(denominator) > 1.0e-8f && output_count < 8) {
                const float t = CLAMP((plane_depth - depth_a) / denominator, 0.0f, 1.0f);
                output[output_count].view_position = a.view_position + (b.view_position - a.view_position) * t;
                output[output_count].color = xbox360_lerp_color(a.color, b.color, t);
                output[output_count].uv = a.uv + (b.uv - a.uv) * t;
                output[output_count].source_vertex = -1;
                ++output_count;
            }
            if (output_count < 8) output[output_count++] = b;
        }
    }
    return output_count;
}

static Color xbox360_shade_vertex(const Color &base, const Vector3 &normal,
        const Vector3 &view_position, const Color &ambient,
        const Vector<RasterizerSceneXbox360::RenderLight> &lights, uint32_t layer_mask,
        bool emission_enabled, const Color &emission, float emission_energy,
        int emission_operator, float material_specular, float material_roughness,
        float material_metallic, bool material_unshaded = false) {
    if (material_unshaded) {
        if (!emission_enabled) return base;
        const uint32_t emitted = xbox360_apply_emission(color_to_argb(base),
                color_to_argb(emission), emission_energy, emission_operator, true);
        return Color(((emitted >> 16) & 255u) / 255.0f,
                ((emitted >> 8) & 255u) / 255.0f,
                (emitted & 255u) / 255.0f,
                (emitted >> 24) / 255.0f);
    }
    const float diffuse_scale = xbox360_metallic_diffuse_scale(material_metallic);
    /* f0 is the linear normal-incidence reflectance: linear albedo for a
     * metal, the scalar specular value for a dielectric. */
    const float albedo_linear[3] = {
        xbox360_srgb_to_linear_channel(xbox360_linear_light_clamp01(base.r)),
        xbox360_srgb_to_linear_channel(xbox360_linear_light_clamp01(base.g)),
        xbox360_srgb_to_linear_channel(xbox360_linear_light_clamp01(base.b))
    };
    const float specular_f0[3] = {
        xbox360_metallic_specular_tint(albedo_linear[0], material_metallic, material_specular),
        xbox360_metallic_specular_tint(albedo_linear[1], material_metallic, material_specular),
        xbox360_metallic_specular_tint(albedo_linear[2], material_metallic, material_specular)
    };
    /* Lighting mixes in linear light: decode the sRGB ambient, light and tint
     * colours, accumulate diffuse and specular there, then encode back to
     * sRGB for the 8-bit scene buffer. */
    const float ambient_srgb[3] = { ambient.r, ambient.g, ambient.b };
    Xbox360LinearLightAccum linear_light;
    xbox360_linear_light_accumulator_clear(linear_light);
    Vector3 to_view = -view_position;
    if (to_view.length_squared() > 1.0e-8f) to_view.normalize();
    /* Ambient reflection uses the reflectance at the view angle against a
     * constant environment colour. Roughness fades it out. */
    float ambient_fresnel[3] = { specular_f0[0], specular_f0[1], specular_f0[2] };
    xbox360_pbr_fresnel(MAX(0.0f, normal.dot(to_view)), specular_f0, ambient_fresnel);
    xbox360_linear_light_add_ambient(linear_light, ambient_srgb, diffuse_scale);
    xbox360_linear_light_add_ambient_specular(linear_light, ambient_srgb,
            ambient_fresnel, material_roughness);

    for (int i = 0; i < lights.size(); ++i) {
        const RasterizerSceneXbox360::RenderLight &light = lights[i];
        if ((light.cull_mask & layer_mask) == 0) continue;

        Vector3 to_light;
        float attenuation = 1.0f;
        if (light.type == VS::LIGHT_DIRECTIONAL) {
            /* Godot's light transform -Z is the direction light rays travel.
             * Diffuse shading needs the vector from the surface back to the
             * light source, so it is the opposite direction. Spot-cone tests
             * below deliberately use the ray direction instead. */
            to_light = -light.direction;
        } else {
            const Vector3 offset = light.position - view_position;
            const float distance_squared = offset.length_squared();
            if (!(distance_squared > 1.0e-8f) || distance_squared >= light.range * light.range) continue;
            const float distance = sqrtf(distance_squared);
            to_light = offset / distance;
            const float range_fade = CLAMP(1.0f - distance / light.range, 0.0f, 1.0f);
            attenuation = powf(range_fade, MAX(0.01f, light.attenuation));

            if (light.type == VS::LIGHT_SPOT) {
                const Vector3 from_light = -to_light;
                const float cone = CLAMP(light.direction.dot(from_light), -1.0f, 1.0f);
                const float angle_degrees = acosf(cone) * 57.29577951308232f;
                if (light.spot_angle_degrees <= 0.0f || angle_degrees >= light.spot_angle_degrees) continue;
                const float angle_fraction = CLAMP(angle_degrees / light.spot_angle_degrees, 0.0f, 1.0f);
                attenuation *= powf(1.0f - angle_fraction, MAX(0.01f, light.spot_attenuation));
            }
        }

        float fresnel[3] = { specular_f0[0], specular_f0[1], specular_f0[2] };
        float specular = 0.0f;
        if (material_specular > 0.0f || material_metallic > 0.0f) {
            Vector3 halfway = to_light + to_view;
            if (halfway.length_squared() > 1.0e-8f) halfway.normalize();
            xbox360_pbr_fresnel(normal.dot(halfway), specular_f0, fresnel);
            specular = xbox360_specular_factor(normal.dot(halfway),
                    normal.dot(to_light), normal.dot(to_view), material_roughness, 1.0f) *
                    light.energy * attenuation;
        }
        const float diffuse_weight = xbox360_pbr_diffuse_weight(material_metallic, fresnel);
        const float diffuse = MAX(0.0f, normal.dot(to_light)) * light.energy *
                attenuation * diffuse_weight;
        const float light_srgb[3] = { light.color.r, light.color.g, light.color.b };
        xbox360_linear_light_add_diffuse(linear_light, light_srgb, diffuse,
                light.negative);
        xbox360_linear_light_add_specular_linear(linear_light, light_srgb, specular,
                fresnel, light.negative);
    }

    const float albedo_srgb[3] = { base.r, base.g, base.b };
    float shaded_srgb[3];
    xbox360_linear_light_resolve(albedo_srgb, linear_light, shaded_srgb);
    Color shaded(shaded_srgb[0], shaded_srgb[1], shaded_srgb[2], base.a);
    if (emission_enabled) {
        const uint32_t emitted = xbox360_apply_emission(color_to_argb(shaded),
                color_to_argb(emission), emission_energy, emission_operator, true);
        shaded = Color(((emitted >> 16) & 255u) / 255.0f,
                ((emitted >> 8) & 255u) / 255.0f,
                (emitted & 255u) / 255.0f,
                (emitted >> 24) / 255.0f);
    }
    return shaded;
}
}

RasterizerStorageXbox360::RenderTargetData *RasterizerStorageXbox360::render_target_get_data(RID p_render_target) {
    return render_target_owner.getornull(p_render_target);
}

const RasterizerStorageXbox360::RenderTargetData *RasterizerStorageXbox360::render_target_get_data(RID p_render_target) const {
    return render_target_owner.getornull(p_render_target);
}

RID RasterizerStorageXbox360::render_target_create() {
    RenderTargetData *target = memnew(RenderTargetData);
    ERR_FAIL_COND_V(!target, RID());
    target->texture = texture_create();
    target->depth_texture = texture_create();
    if (!target->texture.is_valid() || !target->depth_texture.is_valid()) {
        memdelete(target);
        return RID();
    }
    texture_allocate(target->texture, 1, 1, 1, Image::FORMAT_RGBA8);
    texture_allocate(target->depth_texture, 1, 1, 1, Image::FORMAT_RGBA8);
    const RID render_target = render_target_owner.make_rid(target);
    for (int i = 0; i < texture_revisions.size(); ++i) {
        if (texture_revisions[i].texture == target->texture) {
            texture_revisions.write[i].render_target = render_target;
            break;
        }
    }
    return render_target;
}

void RasterizerStorageXbox360::render_target_set_position(RID p_render_target, int p_x, int p_y) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    ERR_FAIL_NULL(target);
    target->position_x = p_x;
    target->position_y = p_y;
}

/* Allocate or release the CPU sample planes for the target's current size and
 * requested MSAA mode. A failed or oversized allocation falls back to a
 * single sample with one diagnostic instead of leaving partial storage. */
void RasterizerStorageXbox360::render_target_configure_msaa(RenderTargetData *p_target) {
    if (!p_target) return;
    if (p_target->msaa_color) memdelete_arr(p_target->msaa_color);
    if (p_target->msaa_depth) memdelete_arr(p_target->msaa_depth);
    p_target->msaa_color = NULL;
    p_target->msaa_depth = NULL;
    const int samples = p_target->msaa_samples;
    if (samples <= 1 || p_target->width <= 0 || p_target->height <= 0) return;
    const uint64_t pixel_count = (uint64_t)p_target->width * (uint64_t)p_target->height;
    const uint64_t sample_count = pixel_count * (uint64_t)samples;
    /* Eight bytes per sample (32-bit colour plus float depth); keep the extra
     * surfaces inside a 32 MiB budget. */
    if (sample_count > (4u * 1024u * 1024u) ||
            sample_count > (uint64_t)SIZE_MAX / sizeof(uint32_t) ||
            sample_count > (uint64_t)SIZE_MAX / sizeof(float)) {
        p_target->msaa_samples = 1;
        report_unsupported_render_target_effect(UNSUPPORTED_RT_MEMORY_LIMIT,
                "render-target multisample allocation above the 32 MiB budget");
        return;
    }
    uint32_t *new_color = memnew_arr(uint32_t, (size_t)sample_count);
    float *new_depth = memnew_arr(float, (size_t)sample_count);
    if (!new_color || !new_depth) {
        if (new_color) memdelete_arr(new_color);
        if (new_depth) memdelete_arr(new_depth);
        p_target->msaa_samples = 1;
        report_unsupported_render_target_effect(UNSUPPORTED_RT_ALLOCATION,
                "render-target multisample allocation failure");
        return;
    }
    for (uint64_t i = 0; i < sample_count; ++i) {
        new_color[i] = 0x00000000u;
        new_depth[i] = FLT_MAX;
    }
    p_target->msaa_color = new_color;
    p_target->msaa_depth = new_depth;
}

void RasterizerStorageXbox360::render_target_set_size(RID p_render_target, int p_width, int p_height) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    ERR_FAIL_NULL(target);
    if (p_width < 0 || p_height < 0 || p_width > 4096 || p_height > 4096) {
        report_unsupported_render_target_effect(UNSUPPORTED_RT_DIMENSIONS,
                "render-target dimensions outside the supported 0..4096 range");
        return;
    }
    if (p_width == 0 || p_height == 0) {
        if (target->pixels) memdelete_arr(target->pixels);
        if (target->depth) memdelete_arr(target->depth);
        if (target->msaa_color) memdelete_arr(target->msaa_color);
        if (target->msaa_depth) memdelete_arr(target->msaa_depth);
        target->pixels = NULL;
        target->depth = NULL;
        target->msaa_color = NULL;
        target->msaa_depth = NULL;
        target->width = 0;
        target->height = 0;
        target->used = false;
        texture_allocate(target->texture, 1, 1, 1, Image::FORMAT_RGBA8);
        if (target->depth_texture.is_valid())
            texture_allocate(target->depth_texture, 1, 1, 1, Image::FORMAT_RGBA8);
        return;
    }

    if (p_width == target->width && p_height == target->height && target->pixels && target->depth) return;
    const uint64_t pixel_count_64 = (uint64_t)p_width * (uint64_t)p_height;
    /* Color and depth surfaces are both 32-bit. Keep an individual software
     * target at or below 16 MiB before the sampled texture copy is accounted. */
    if (pixel_count_64 > (16u * 1024u * 1024u) / 8u ||
            pixel_count_64 > (uint64_t)SIZE_MAX / sizeof(uint32_t) ||
            pixel_count_64 > (uint64_t)SIZE_MAX / sizeof(float)) {
        report_unsupported_render_target_effect(UNSUPPORTED_RT_MEMORY_LIMIT,
                "render-target allocation above the 16 MiB color/depth budget");
        return;
    }
    const size_t pixel_count = (size_t)pixel_count_64;

    uint32_t *new_pixels = memnew_arr(uint32_t, pixel_count);
    float *new_depth = memnew_arr(float, pixel_count);
    if (!new_pixels || !new_depth) {
        if (new_pixels) memdelete_arr(new_pixels);
        if (new_depth) memdelete_arr(new_depth);
        report_unsupported_render_target_effect(UNSUPPORTED_RT_ALLOCATION, "render-target allocation failure");
        return;
    }
    for (size_t i = 0; i < pixel_count; ++i) {
        new_pixels[i] = 0x00000000u;
        new_depth[i] = FLT_MAX;
    }

    if (target->pixels) memdelete_arr(target->pixels);
    if (target->depth) memdelete_arr(target->depth);
    target->pixels = new_pixels;
    target->depth = new_depth;
    target->width = p_width;
    target->height = p_height;
    target->used = false;
    render_target_configure_msaa(target);
    texture_allocate(target->texture, p_width, p_height, 1, Image::FORMAT_RGBA8);
    if (target->depth_texture.is_valid())
        texture_allocate(target->depth_texture, p_width, p_height, 1, Image::FORMAT_RGBA8);
    /* Publish the freshly zeroed CPU surface immediately. A newly allocated
     * ViewportTexture can be sampled before its first draw/update pass. */
    render_target_update_texture(p_render_target);
}

RID RasterizerStorageXbox360::render_target_get_texture(RID p_render_target) const {
    /* Requesting the ViewportTexture RID is resource lookup, not proof that a
     * visible draw sampled it. texture_get_revision() marks the target when a
     * CanvasItem or 3D texture cache actually consumes the backing texture. */
    const RenderTargetData *target = render_target_get_data(p_render_target);
    if (!target || !xbox360_viewport_target_sampleable(
            (target->flags & (1u << RENDER_TARGET_NO_SAMPLING)) != 0,
            target->width, target->height)) return RID();
    return target->texture;
}

uint32_t RasterizerStorageXbox360::render_target_get_depth_texture_id(RID p_render_target) const {
    const RenderTargetData *target = render_target_get_data(p_render_target);
    if (!target || !target->depth_texture.is_valid()) return 0;
    return target->depth_texture.get_id();
}

void RasterizerStorageXbox360::render_target_set_external_texture(RID p_render_target,
        unsigned int p_texture_id, unsigned int p_depth_id) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    ERR_FAIL_NULL(target);
    target->external_texture = p_texture_id;
    target->external_depth = p_depth_id;
    if (p_texture_id || p_depth_id)
        report_unsupported_render_target_effect(UNSUPPORTED_RT_EXTERNAL_TEXTURE, "external render-target textures");
}

void RasterizerStorageXbox360::render_target_set_flag(RID p_render_target,
        RenderTargetFlags p_flag, bool p_value) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    ERR_FAIL_NULL(target);
    if ((unsigned int)p_flag >= (unsigned int)RENDER_TARGET_FLAG_MAX) return;
    const uint32_t mask = 1u << (unsigned int)p_flag;
    const bool was_enabled = (target->flags & mask) != 0;
    if (p_value) target->flags |= mask;
    else target->flags &= ~mask;
    if (p_flag == RENDER_TARGET_NO_SAMPLING && was_enabled != p_value) {
        target->used = false;
        if (p_value) {
            /* Blank the old backing RID too: an already-cached handle must not
             * retain the last visible frame after NO_SAMPLING is enabled. */
            texture_allocate(target->texture, 1, 1, 1, Image::FORMAT_RGBA8);
        } else if (target->width > 0 && target->height > 0) {
            texture_allocate(target->texture, target->width, target->height, 1, Image::FORMAT_RGBA8);
            render_target_update_texture(p_render_target);
        }
    }
}

bool RasterizerStorageXbox360::render_target_was_used(RID p_render_target) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    return target && target->used;
}

void RasterizerStorageXbox360::render_target_clear_used(RID p_render_target) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    if (target) target->used = false;
}

void RasterizerStorageXbox360::render_target_set_msaa(RID p_render_target, VS::ViewportMSAA p_msaa) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    ERR_FAIL_NULL(target);
    int samples = 1;
    if (p_msaa == VS::VIEWPORT_MSAA_2X) samples = 2;
    else if (p_msaa == VS::VIEWPORT_MSAA_4X) samples = 4;
    else if (p_msaa != VS::VIEWPORT_MSAA_DISABLED) {
        /* 8x, 16x and external multisampling need storage this CPU path does
         * not allocate. Keep 1x and report the request once. */
        report_unsupported_render_target_effect(UNSUPPORTED_RT_MSAA,
                "multisample antialiasing above 4x");
        return;
    }
    if (target->msaa_samples == samples &&
            (samples == 1 || target->msaa_color)) return;
    target->msaa_samples = samples;
    render_target_configure_msaa(target);
}

void RasterizerStorageXbox360::render_target_set_use_fxaa(RID p_render_target, bool p_fxaa) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    if (target) target->use_fxaa = p_fxaa;
}

void RasterizerStorageXbox360::render_target_set_use_debanding(RID p_render_target, bool p_debanding) {
    (void)p_render_target;
    if (p_debanding) report_unsupported_render_target_effect(UNSUPPORTED_RT_DEBANDING, "debanding");
}

void RasterizerStorageXbox360::render_target_set_sharpen_intensity(RID p_render_target, float p_intensity) {
    (void)p_render_target;
    if (p_intensity != 0.0f)
        report_unsupported_render_target_effect(UNSUPPORTED_RT_SHARPEN, "render-target sharpening");
}

void RasterizerStorageXbox360::render_target_update_texture(RID p_render_target) {
    RenderTargetData *target = render_target_get_data(p_render_target);
    if (!target || !target->texture.is_valid() || !target->pixels ||
            target->width <= 0 || target->height <= 0 ||
            (target->flags & (1u << RENDER_TARGET_NO_SAMPLING))) return;
    const uint64_t byte_count_64 = (uint64_t)target->width * (uint64_t)target->height * 4u;
    if (byte_count_64 > (uint64_t)INT_MAX) return;
    PoolVector<uint8_t> bytes;
    bytes.resize((int)byte_count_64);
    PoolVector<uint8_t>::Write write = bytes.write();
    const size_t pixel_count = (size_t)target->width * (size_t)target->height;
    const uint32_t *published_pixels = target->pixels;
    Vector<uint32_t> filtered_pixels;
    if (target->use_fxaa) {
        filtered_pixels.resize((int)pixel_count);
        if ((size_t)filtered_pixels.size() == pixel_count) {
            xbox360_apply_fxaa_argb(target->pixels, filtered_pixels.ptrw(),
                    target->width, target->height);
            published_pixels = filtered_pixels.ptr();
        }
    }
    const bool flip = (target->flags & (1u << RENDER_TARGET_VFLIP)) != 0;
    for (int y = 0; y < target->height; ++y) {
        const int source_y = flip ? (target->height - 1 - y) : y;
        for (int x = 0; x < target->width; ++x) {
            const uint32_t pixel = published_pixels[(size_t)source_y * (size_t)target->width + (size_t)x];
            const size_t offset = ((size_t)y * (size_t)target->width + (size_t)x) * 4u;
            write[offset + 0] = (uint8_t)((pixel >> 16) & 255u);
            write[offset + 1] = (uint8_t)((pixel >> 8) & 255u);
            write[offset + 2] = (uint8_t)(pixel & 255u);
            write[offset + 3] = (uint8_t)(pixel >> 24);
        }
    }
    write.release();

    Ref<Image> image = Ref<Image>(memnew(Image));
    if (image.is_null()) return;
    image->create(target->width, target->height, false, Image::FORMAT_RGBA8, bytes);
    texture_set_data(target->texture, image, 0);

    if (target->depth_texture.is_valid() && target->depth &&
            target->width > 0 && target->height > 0) {
        PoolVector<uint8_t> depth_bytes;
        const uint64_t depth_byte_count = (uint64_t)target->width * (uint64_t)target->height * 4u;
        if (depth_byte_count <= (uint64_t)INT_MAX) {
            depth_bytes.resize((int)depth_byte_count);
            PoolVector<uint8_t>::Write depth_write = depth_bytes.write();
            for (int y = 0; y < target->height; ++y) {
                for (int x = 0; x < target->width; ++x) {
                    const float depth_value = target->depth[(size_t)y * (size_t)target->width + (size_t)x];
                    uint8_t encoded = 255u;
                    if (depth_value < 3.402823466e+38F) {
                        const float normalized = CLAMP(depth_value, 0.0f, 1.0f);
                        encoded = (uint8_t)(normalized * 255.0f);
                    }
                    const size_t offset = ((size_t)y * (size_t)target->width + (size_t)x) * 4u;
                    depth_write[offset + 0] = encoded;
                    depth_write[offset + 1] = encoded;
                    depth_write[offset + 2] = encoded;
                    depth_write[offset + 3] = 255u;
                }
            }
            depth_write.release();
            Ref<Image> depth_image = Ref<Image>(memnew(Image));
            if (!depth_image.is_null()) {
                depth_image->create(target->width, target->height, false, Image::FORMAT_RGBA8, depth_bytes);
                texture_set_data(target->depth_texture, depth_image, 0);
            }
        }
    }
}

void RasterizerStorageXbox360::bump_texture_revision(RID p_texture) {
    if (!p_texture.is_valid()) return;
    for (int i = 0; i < texture_revisions.size(); ++i) {
        if (texture_revisions[i].texture == p_texture) {
            ++texture_revisions.write[i].revision;
            if (texture_revisions[i].revision == 0) texture_revisions.write[i].revision = 1;
            return;
        }
    }
    TextureRevision revision;
    revision.texture = p_texture;
    texture_revisions.push_back(revision);
}

uint32_t RasterizerStorageXbox360::texture_get_revision(RID p_texture) const {
    for (int i = 0; i < texture_revisions.size(); ++i) {
        if (texture_revisions[i].texture != p_texture) continue;
        /* VisualServerViewport uses this flag to decide whether an on-demand
         * ViewportTexture needs a new frame. Mark the owning target whenever
         * its backing texture is sampled by the canvas or scene cache. */
        const RID render_target = texture_revisions[i].render_target;
        if (render_target.is_valid()) {
            RenderTargetData *target = render_target_owner.getornull(render_target);
            if (!target || !xbox360_viewport_target_sampleable(
                    (target->flags & (1u << RENDER_TARGET_NO_SAMPLING)) != 0,
                    target->width, target->height)) return 0;
            target->used = true;
        }
        return texture_revisions[i].revision;
    }
    return 0;
}

void RasterizerStorageXbox360::texture_allocate(RID p_texture, int p_width, int p_height,
        int p_depth_3d, Image::Format p_format, VisualServer::TextureType p_type, uint32_t p_flags) {
    RasterizerStorageDummy::texture_allocate(p_texture, p_width, p_height,
            p_depth_3d, p_format, p_type, p_flags);
    bump_texture_revision(p_texture);
}

void RasterizerStorageXbox360::texture_set_data(RID p_texture, const Ref<Image> &p_image, int p_layer) {
    RasterizerStorageDummy::texture_set_data(p_texture, p_image, p_layer);
    bump_texture_revision(p_texture);
}

void RasterizerStorageXbox360::texture_set_data_partial(RID p_texture, const Ref<Image> &p_image,
        int p_src_x, int p_src_y, int p_src_w, int p_src_h,
        int p_dst_x, int p_dst_y, int p_dst_mip, int p_layer) {
    RasterizerStorageDummy::texture_set_data_partial(p_texture, p_image,
            p_src_x, p_src_y, p_src_w, p_src_h, p_dst_x, p_dst_y, p_dst_mip, p_layer);
    bump_texture_revision(p_texture);
}

void RasterizerStorageXbox360::texture_set_flags(RID p_texture, uint32_t p_flags) {
    RasterizerStorageDummy::texture_set_flags(p_texture, p_flags);
    bump_texture_revision(p_texture);
}

void RasterizerStorageXbox360::texture_set_proxy(RID p_proxy, RID p_base) {
    RasterizerStorageDummy::texture_set_proxy(p_proxy, p_base);
    bump_texture_revision(p_proxy);
}

RID RasterizerStorageXbox360::canvas_light_shadow_buffer_create(int p_width) {
    (void)p_width;
    /* The dummy storage drops the request, so this is the only place to report it. */
    if (!unsupported_canvas_light_shadows_logged) {
        unsupported_canvas_light_shadows_logged = true;
        xsdk_log_write("godot canvas: unsupported feature: 2D light shadows");
    }
    return RID();
}

RID RasterizerStorageXbox360::sky_create() {
    SkyData *sky = memnew(SkyData);
    ERR_FAIL_COND_V(!sky, RID());
    return sky_owner.make_rid(sky);
}

void RasterizerStorageXbox360::sky_set_texture(RID p_sky, RID p_panorama, int p_radiance_size) {
    SkyData *sky = sky_owner.getornull(p_sky);
    ERR_FAIL_NULL(sky);
    sky->radiance_size = p_radiance_size > 0 ? p_radiance_size : 0;
    if (!p_panorama.is_valid()) {
        sky->panorama = RID();
        return;
    }
    Ref<Image> image = texture_get_data(p_panorama, 0);
    if (image.is_null() || image->empty()) {
        sky->panorama = RID();
        ERR_PRINT("Xbox 360 sky panorama texture has no CPU image data.");
        return;
    }
    sky->panorama = p_panorama;
    if (!unsupported_sky_reflections_logged) {
        unsupported_sky_reflections_logged = true;
        xsdk_log_write("godot 3D: sky radiance and reflection maps are unsupported; the panorama only draws the background and averages into ambient light");
    }
}

RID RasterizerStorageXbox360::sky_get_panorama(RID p_sky) const {
    const SkyData *sky = sky_owner.getornull(p_sky);
    return sky ? sky->panorama : RID();
}

int RasterizerStorageXbox360::sky_get_radiance_size(RID p_sky) const {
    const SkyData *sky = sky_owner.getornull(p_sky);
    return sky ? sky->radiance_size : 0;
}

RID RasterizerStorageXbox360::immediate_create() {
    ImmediateData *immediate = memnew(ImmediateData);
    ERR_FAIL_COND_V(!immediate, RID());
    return immediate_owner.make_rid(immediate);
}

void RasterizerStorageXbox360::immediate_begin(RID p_immediate, VS::PrimitiveType p_primitive,
        RID p_texture) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(immediate->building);
    ERR_FAIL_INDEX((int)p_primitive, (int)VS::PRIMITIVE_MAX);
    ImmediateChunk chunk;
    chunk.primitive = p_primitive;
    chunk.texture = p_texture;
    immediate->chunks.push_back(chunk);
    immediate->mask = 0;
    immediate->current_normal = Vector3();
    immediate->current_tangent = Plane(Vector3(1, 0, 0), 1.0f);
    immediate->current_color = Color(1, 1, 1, 1);
    immediate->current_uv = Vector2();
    immediate->current_uv2 = Vector2();
    immediate->building = true;
}

void RasterizerStorageXbox360::immediate_vertex(RID p_immediate, const Vector3 &p_vertex) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(!immediate->building || immediate->chunks.empty());
    ImmediateChunk &chunk = immediate->chunks.write[immediate->chunks.size() - 1];
    if (immediate->mask & VS::ARRAY_FORMAT_NORMAL) {
        chunk.normals.push_back(immediate->current_normal);
        chunk.has_normals = true;
    }
    if (immediate->mask & VS::ARRAY_FORMAT_TANGENT) {
        chunk.tangents.push_back(immediate->current_tangent);
        chunk.has_tangents = true;
    }
    if (immediate->mask & VS::ARRAY_FORMAT_COLOR) {
        chunk.colors.push_back(immediate->current_color);
        chunk.has_colors = true;
    }
    if (immediate->mask & VS::ARRAY_FORMAT_TEX_UV) {
        chunk.uvs.push_back(immediate->current_uv);
        chunk.has_uvs = true;
    }
    if (immediate->mask & VS::ARRAY_FORMAT_TEX_UV2) {
        chunk.uvs2.push_back(immediate->current_uv2);
        chunk.has_uvs2 = true;
    }
    immediate->mask |= VS::ARRAY_FORMAT_VERTEX;
    if (chunk.vertices.empty() && immediate->chunks.size() == 1) {
        immediate->aabb = AABB(p_vertex, Vector3());
    } else {
        immediate->aabb.expand_to(p_vertex);
    }
    chunk.vertices.push_back(p_vertex);
}

void RasterizerStorageXbox360::immediate_normal(RID p_immediate, const Vector3 &p_normal) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(!immediate->building);
    immediate->mask |= VS::ARRAY_FORMAT_NORMAL;
    immediate->current_normal = p_normal;
}

void RasterizerStorageXbox360::immediate_tangent(RID p_immediate, const Plane &p_tangent) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(!immediate->building);
    immediate->mask |= VS::ARRAY_FORMAT_TANGENT;
    immediate->current_tangent = p_tangent;
}

void RasterizerStorageXbox360::immediate_color(RID p_immediate, const Color &p_color) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(!immediate->building);
    immediate->mask |= VS::ARRAY_FORMAT_COLOR;
    immediate->current_color = p_color;
}

void RasterizerStorageXbox360::immediate_uv(RID p_immediate, const Vector2 &p_tex_uv) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(!immediate->building);
    immediate->mask |= VS::ARRAY_FORMAT_TEX_UV;
    immediate->current_uv = p_tex_uv;
}

void RasterizerStorageXbox360::immediate_uv2(RID p_immediate, const Vector2 &p_tex_uv) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(!immediate->building);
    immediate->mask |= VS::ARRAY_FORMAT_TEX_UV2;
    immediate->current_uv2 = p_tex_uv;
}

void RasterizerStorageXbox360::immediate_end(RID p_immediate) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(!immediate->building);
    immediate->building = false;
    if (!immediate->mesh.is_valid()) immediate->mesh = mesh_create();
    if (!immediate->mesh.is_valid()) return;
    mesh_clear(immediate->mesh);
    const bool use_implicit_material = !immediate->material.is_valid();
    for (int chunk_index = 0; chunk_index < immediate->chunks.size(); ++chunk_index) {
        ImmediateChunk &chunk = immediate->chunks.write[chunk_index];
        const int vertex_count = chunk.vertices.size();
        if (vertex_count <= 0) continue;
        const bool has_normals = chunk.normals.size() == vertex_count;
        const bool has_tangents = chunk.tangents.size() == vertex_count;
        const bool has_colors = chunk.colors.size() == vertex_count;
        const bool has_uvs = chunk.uvs.size() == vertex_count;
        const bool has_uvs2 = chunk.uvs2.size() == vertex_count;
        uint32_t format = VS::ARRAY_FORMAT_VERTEX;
        int stride = 12;
        int normal_offset = 0, tangent_offset = 0, color_offset = 0;
        int uv_offset = 0, uv2_offset = 0;
        if (has_normals) {
            format |= VS::ARRAY_FORMAT_NORMAL;
            normal_offset = stride;
            stride += 12;
        }
        if (has_tangents) {
            format |= VS::ARRAY_FORMAT_TANGENT;
            tangent_offset = stride;
            stride += 16;
        }
        if (has_colors) {
            format |= VS::ARRAY_FORMAT_COLOR;
            color_offset = stride;
            stride += 16;
        }
        if (has_uvs) {
            format |= VS::ARRAY_FORMAT_TEX_UV;
            uv_offset = stride;
            stride += 8;
        }
        if (has_uvs2) {
            format |= VS::ARRAY_FORMAT_TEX_UV2;
            uv2_offset = stride;
            stride += 8;
        }
        if ((size_t)vertex_count > (size_t)INT_MAX / (size_t)stride) continue;
        PoolVector<uint8_t> packed;
        packed.resize(vertex_count * stride);
        PoolVector<uint8_t>::Write write = packed.write();
        uint8_t *base = write.ptr();
        AABB chunk_aabb;
        for (int vertex = 0; vertex < vertex_count; ++vertex) {
            uint8_t *target = base + (size_t)vertex * (size_t)stride;
            const Vector3 position = chunk.vertices[vertex];
            const float position_values[3] = { position.x, position.y, position.z };
            memcpy(target, position_values, sizeof(position_values));
            if (vertex == 0) chunk_aabb = AABB(position, Vector3());
            else chunk_aabb.expand_to(position);
            if (has_normals) {
                const Vector3 normal = chunk.normals[vertex];
                const float normal_values[3] = { normal.x, normal.y, normal.z };
                memcpy(target + normal_offset, normal_values, sizeof(normal_values));
            }
            if (has_tangents) {
                const Plane tangent = chunk.tangents[vertex];
                const float tangent_values[4] = {
                    tangent.normal.x, tangent.normal.y, tangent.normal.z, tangent.d
                };
                memcpy(target + tangent_offset, tangent_values, sizeof(tangent_values));
            }
            if (has_colors) {
                const Color color = chunk.colors[vertex];
                const float color_values[4] = { color.r, color.g, color.b, color.a };
                memcpy(target + color_offset, color_values, sizeof(color_values));
            }
            if (has_uvs) {
                const Vector2 uv = chunk.uvs[vertex];
                const float uv_values[2] = { uv.x, uv.y };
                memcpy(target + uv_offset, uv_values, sizeof(uv_values));
            }
            if (has_uvs2) {
                const Vector2 uv2 = chunk.uvs2[vertex];
                const float uv2_values[2] = { uv2.x, uv2.y };
                memcpy(target + uv2_offset, uv2_values, sizeof(uv2_values));
            }
        }
        write.release();
        mesh_add_surface(immediate->mesh, format, chunk.primitive, packed, vertex_count,
                PoolVector<uint8_t>(), 0, chunk_aabb, Vector<PoolVector<uint8_t>>(), Vector<AABB>());
        const int surface = mesh_get_surface_count(immediate->mesh) - 1;
        if (surface < 0) continue;
        RID effective_material = immediate->material;
        if (!effective_material.is_valid() && use_implicit_material && chunk.texture.is_valid()) {
            if (!immediate->implicit_material.is_valid()) {
                immediate->implicit_material = material_create();
                if (immediate->implicit_material.is_valid())
                    material_set_param(immediate->implicit_material,
                            StringName("texture_albedo"), chunk.texture);
            }
            effective_material = immediate->implicit_material;
        }
        if (effective_material.is_valid())
            mesh_surface_set_material(immediate->mesh, surface, effective_material);
    }
}

void RasterizerStorageXbox360::immediate_clear(RID p_immediate) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    ERR_FAIL_COND(immediate->building);
    immediate->chunks.clear();
    immediate->aabb = AABB();
    if (immediate->mesh.is_valid()) mesh_clear(immediate->mesh);
}

void RasterizerStorageXbox360::immediate_set_material(RID p_immediate, RID p_material) {
    ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    ERR_FAIL_NULL(immediate);
    immediate->material = p_material;
    if (immediate->mesh.is_valid()) {
        const int surface_count = mesh_get_surface_count(immediate->mesh);
        for (int surface = 0; surface < surface_count; ++surface)
            mesh_surface_set_material(immediate->mesh, surface, p_material);
    }
}

RID RasterizerStorageXbox360::immediate_get_material(RID p_immediate) const {
    const ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    return immediate ? immediate->material : RID();
}

AABB RasterizerStorageXbox360::immediate_get_aabb(RID p_immediate) const {
    const ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    return immediate ? immediate->aabb : AABB();
}

RID RasterizerStorageXbox360::immediate_get_mesh(RID p_immediate) const {
    const ImmediateData *immediate = immediate_owner.getornull(p_immediate);
    return immediate ? immediate->mesh : RID();
}

RID RasterizerStorageXbox360::particles_create() {
    ParticlesData *particles = memnew(ParticlesData);
    ERR_FAIL_COND_V(!particles, RID());
    return particles_owner.make_rid(particles);
}

void RasterizerStorageXbox360::particles_set_emitting(RID p_particles, bool p_emitting) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return;
    particles->emitting = p_emitting;
    if (p_emitting) particles->inactive = false;
}

void RasterizerStorageXbox360::particles_set_amount(RID p_particles, int p_amount) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return;
    particles->amount = p_amount < 0 ? 0 : (p_amount > 4096 ? 4096 : p_amount);
    particles->particles.resize(particles->amount);
    particles->initialized = false;
    particles->inactive = true;
}

void RasterizerStorageXbox360::particles_set_lifetime(RID p_particles, float p_lifetime) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->lifetime = p_lifetime > 0.01f ? p_lifetime : 0.01f;
}

void RasterizerStorageXbox360::particles_set_one_shot(RID p_particles, bool p_one_shot) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->one_shot = p_one_shot;
}

void RasterizerStorageXbox360::particles_set_pre_process_time(RID p_particles, float p_time) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->pre_process_time = p_time > 0.0f ? p_time : 0.0f;
}

void RasterizerStorageXbox360::particles_set_explosiveness_ratio(RID p_particles, float p_ratio) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->explosiveness = CLAMP(p_ratio, 0.0f, 1.0f);
}

void RasterizerStorageXbox360::particles_set_randomness_ratio(RID p_particles, float p_ratio) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->randomness = CLAMP(p_ratio, 0.0f, 1.0f);
}

void RasterizerStorageXbox360::particles_set_custom_aabb(RID p_particles, const AABB &p_aabb) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return;
    particles->custom_aabb = p_aabb;
    particles->custom_aabb_set = true;
}

void RasterizerStorageXbox360::particles_set_speed_scale(RID p_particles, float p_scale) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->speed_scale = p_scale >= 0.0f ? p_scale : 0.0f;
}

void RasterizerStorageXbox360::particles_set_use_local_coordinates(RID p_particles, bool p_enable) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->use_local_coords = p_enable;
}

void RasterizerStorageXbox360::particles_set_process_material(RID p_particles, RID p_material) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->process_material = p_material;
}

void RasterizerStorageXbox360::particles_set_fixed_fps(RID p_particles, int p_fps) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->fixed_fps = p_fps > 0 ? MIN(p_fps, 1000) : 0;
}

void RasterizerStorageXbox360::particles_set_fractional_delta(RID p_particles, bool p_enable) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->fractional_delta = p_enable;
}

void RasterizerStorageXbox360::particles_restart(RID p_particles) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return;
    particles->restart_request = true;
    particles->initialized = false;
    particles->time = 0.0f;
    particles->frame_remainder = 0.0f;
}

void RasterizerStorageXbox360::particles_set_draw_order(RID p_particles, VS::ParticlesDrawOrder p_order) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->draw_order = p_order;
}

void RasterizerStorageXbox360::particles_set_draw_passes(RID p_particles, int p_count) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return;
    particles->draw_passes.resize(p_count > 0 ? p_count : 0);
}

void RasterizerStorageXbox360::particles_set_draw_pass_mesh(RID p_particles, int p_pass, RID p_mesh) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles || p_pass < 0 || p_pass >= particles->draw_passes.size()) return;
    particles->draw_passes.write[p_pass] = p_mesh;
}

void RasterizerStorageXbox360::particles_request_process(RID p_particles) {
    (void)p_particles;
}

AABB RasterizerStorageXbox360::particles_get_current_aabb(RID p_particles) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return AABB();
    if (particles->custom_aabb_set) return particles->custom_aabb;
    AABB result;
    bool first = true;
    for (int i = 0; i < particles->particles.size(); ++i) {
        const ParticlesData::Particle &p = particles->particles[i];
        if (!p.alive) continue;
        const float radius = MAX(0.01f, p.scale);
        const AABB bounds(p.position - Vector3(radius, radius, radius),
                Vector3(radius * 2.0f, radius * 2.0f, radius * 2.0f));
        if (first) { result = bounds; first = false; }
        else result.merge_with(bounds);
    }
    return first ? AABB() : result;
}

AABB RasterizerStorageXbox360::particles_get_aabb(RID p_particles) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return AABB();
    if (particles->custom_aabb_set) return particles->custom_aabb;
    AABB result;
    bool first = true;
    for (int i = 0; i < particles->particles.size(); ++i) {
        const ParticlesData::Particle &p = particles->particles[i];
        if (!p.alive) continue;
        const float radius = MAX(0.01f, p.scale);
        const AABB bounds(p.position - Vector3(radius, radius, radius),
                Vector3(radius * 2.0f, radius * 2.0f, radius * 2.0f));
        if (first) { result = bounds; first = false; }
        else result.merge_with(bounds);
    }
    return first ? AABB() : result;
}

void RasterizerStorageXbox360::particles_set_emission_transform(RID p_particles, const Transform &p_transform) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (particles) particles->emission_transform = p_transform;
}

bool RasterizerStorageXbox360::particles_get_emitting(RID p_particles) {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    return particles && particles->emitting;
}

int RasterizerStorageXbox360::particles_get_draw_passes(RID p_particles) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    return particles ? particles->draw_passes.size() : 0;
}

RID RasterizerStorageXbox360::particles_get_draw_pass_mesh(RID p_particles, int p_pass) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles || p_pass < 0 || p_pass >= particles->draw_passes.size()) return RID();
    return particles->draw_passes[p_pass];
}

bool RasterizerStorageXbox360::particles_is_inactive(RID p_particles) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return true;
    return particles->inactive && !particles->emitting;
}

void RasterizerStorageXbox360::particles_simulate(ParticlesData *particles, float p_delta) {
    if (!particles) return;
    const float lifetime = particles->lifetime > 0.01f ? particles->lifetime : 0.01f;
    const MaterialData *process = material_owner.getornull(particles->process_material);
    const ShaderData *process_shader = process ? shader_owner.getornull(process->shader) : NULL;
    if (process_shader && process_shader->code.find("'s ParticlesMaterial.") < 0) {
        if (!particles->unsupported_process_shader_logged) {
            xsdk_log_write("godot particles: custom ShaderMaterial process shaders are unsupported by the CPU simulator");
            particles->unsupported_process_shader_logged = true;
        }
        for (int i = 0; i < particles->particles.size(); ++i)
            particles->particles.write[i].alive = false;
        particles->inactive = true;
        particles->initialized = false;
        return;
    }
    const bool process_disable_z = process_shader &&
            process_shader->code.find("VELOCITY.z = 0.0;") >= 0;
    const auto get_real = [&](const char *name, float fallback) -> float {
        if (!process) return fallback;
        const Variant value = material_get_param(particles->process_material, StringName(name));
        return value.get_type() == Variant::REAL ? (float)value : fallback;
    };
    const auto get_vector3 = [&](const char *name, const Vector3 &fallback) -> Vector3 {
        if (!process) return fallback;
        const Variant value = material_get_param(particles->process_material, StringName(name));
        return value.get_type() == Variant::VECTOR3 ? (Vector3)value : fallback;
    };
    const auto get_color = [&](const char *name, const Color &fallback) -> Color {
        if (!process) return fallback;
        const Variant value = material_get_param(particles->process_material, StringName(name));
        return value.get_type() == Variant::COLOR ? (Color)value : fallback;
    };
    const auto get_int = [&](const char *name, int fallback) -> int {
        if (!process) return fallback;
        const Variant value = material_get_param(particles->process_material, StringName(name));
        return value.get_type() == Variant::INT ? (int)value : fallback;
    };
    const Vector3 gravity = get_vector3("gravity", Vector3(0, -9.8f, 0));
    const Vector3 base_direction = get_vector3("direction", Vector3(1, 0, 0));
    const float spread = CLAMP(get_real("spread", 45.0f), 0.0f, 180.0f);
    const float initial_velocity = get_real("initial_velocity", 0.0f);
    const float initial_velocity_random = CLAMP(get_real("initial_velocity_random", 0.0f), 0.0f, 1.0f);
    const float damping = CLAMP(get_real("damping", 0.0f), 0.0f, 1.0f);
    const float damping_random = CLAMP(get_real("damping_random", 0.0f), 0.0f, 1.0f);
    const float linear_accel = get_real("linear_accel", 0.0f);
    const float linear_accel_random = CLAMP(get_real("linear_accel_random", 0.0f), 0.0f, 1.0f);
    const float radial_accel = get_real("radial_accel", 0.0f);
    const float radial_accel_random = CLAMP(get_real("radial_accel_random", 0.0f), 0.0f, 1.0f);
    const float tangential_accel = get_real("tangential_accel", 0.0f);
    const float tangential_accel_random = CLAMP(get_real("tangential_accel_random", 0.0f), 0.0f, 1.0f);
    const float angle = get_real("angle", 0.0f);
    const float angle_random = CLAMP(get_real("angle_random", 0.0f), 0.0f, 1.0f);
    const float angular_velocity = get_real("angular_velocity", 0.0f);
    const float angular_velocity_random = CLAMP(get_real("angular_velocity_random", 0.0f), 0.0f, 1.0f);
    const float base_scale = get_real("scale", 1.0f);
    const float scale_random = CLAMP(get_real("scale_random", 0.0f), 0.0f, 1.0f);
    const float lifetime_randomness = CLAMP(get_real("lifetime_randomness", 0.0f), 0.0f, 1.0f);
    const Color base_color = get_color("color", Color(1, 1, 1, 1));
    const int emission_shape = get_int("emission_shape", 0);
    const float sphere_radius = MAX(0.0f, get_real("emission_sphere_radius", 1.0f));
    const Vector3 box_extents = get_vector3("emission_box_extents", Vector3(1, 1, 1));
    const float ring_inner_radius = MAX(0.0f, get_real("emission_ring_inner_radius", 0.0f));
    const float ring_radius = MAX(0.0f, get_real("emission_ring_radius", 1.0f));
    const float ring_height = MAX(0.0f, get_real("emission_ring_height", 1.0f));
    const Vector3 ring_axis = get_vector3("emission_ring_axis", Vector3(0, 1, 0));
    const int emission_point_count = MAX(0, get_int("emission_texture_point_count", 0));
    const int trail_divisor = MAX(1, get_int("trail_divisor", 1));
    if (trail_divisor > 1 && !particles->unsupported_trails_logged) {
        xsdk_log_write("godot particles: trail_divisor %d requested; particle trail history is not implemented",
                trail_divisor);
        particles->unsupported_trails_logged = true;
    }
    const auto get_rid = [&](const char *name) -> RID {
        if (!process) return RID();
        const Variant value = material_get_param(particles->process_material, StringName(name));
        if (value.get_type() == Variant::_RID) return (RID)value;
        /* ParticlesMaterial passes Ref<Texture> values through the VisualServer
         * parameter API; preserve those RIDs instead of silently dropping them. */
        if (value.get_type() == Variant::OBJECT) {
            Object *object = value;
            Texture *texture = Object::cast_to<Texture>(object);
            if (texture) return texture->get_rid();
        }
        return RID();
    };
    const RID color_initial_ramp_rid = get_rid("color_initial_ramp");
    const RID color_ramp_rid = get_rid("color_ramp");
    const RID scale_curve_rid = get_rid("scale_curve");
    const RID angle_curve_rid = get_rid("angle_curve");
    const RID angular_velocity_curve_rid = get_rid("angular_velocity_curve");
    const RID linear_accel_curve_rid = get_rid("linear_accel_curve");
    const RID radial_accel_curve_rid = get_rid("radial_accel_curve");
    const RID tangential_accel_curve_rid = get_rid("tangential_accel_curve");
    const RID damping_curve_rid = get_rid("damping_curve");
    const RID emission_points_rid = get_rid("emission_texture_points");
    const RID emission_normals_rid = get_rid("emission_texture_normal");
    const RID emission_colors_rid = get_rid("emission_texture_color");

    const auto update_ramp_cache = [&](ParticlesData::ParticleTextureCache &cache,
            RID texture) -> bool {
        if (!texture.is_valid()) {
            cache = ParticlesData::ParticleTextureCache();
            return false;
        }
        const uint32_t revision = texture_get_revision(texture);
        if (cache.valid && cache.texture == texture && cache.revision == revision)
            return true;
        cache = ParticlesData::ParticleTextureCache();
        Ref<Image> source_image = texture_get_data(texture, 0);
        if (source_image.is_null() || source_image->empty()) return false;
        Ref<Image> image = Ref<Image>(memnew(Image));
        if (image.is_null()) return false;
        image->copy_internals_from(source_image);
        if (image->is_compressed()) {
            if (!xbox360_decode_compressed_image_to_rgba8(image.ptr()) &&
                    image->decompress() != OK) {
                log_compressed_texture_failure("particle", (int)image->get_format());
                return false;
            }
        }
        if (image->get_format() != Image::FORMAT_RGBA8) image->convert(Image::FORMAT_RGBA8);
        cache.width = image->get_width();
        cache.height = image->get_height();
        if (cache.width <= 0 || cache.height <= 0 ||
                (size_t)cache.width > SIZE_MAX / 4u / (size_t)cache.height) {
            cache = ParticlesData::ParticleTextureCache();
            return false;
        }
        cache.rgba = image->get_data();
        const size_t expected_bytes = (size_t)cache.width * (size_t)cache.height * 4u;
        if ((size_t)cache.rgba.size() != expected_bytes) {
            cache = ParticlesData::ParticleTextureCache();
            return false;
        }
        cache.texture = texture;
        cache.revision = revision;
        cache.valid = true;
        return true;
    };
    const auto update_point_cache = [&](ParticlesData::ParticlePointTextureCache &cache,
            RID texture) -> bool {
        if (!texture.is_valid()) {
            cache = ParticlesData::ParticlePointTextureCache();
            return false;
        }
        const uint32_t revision = texture_get_revision(texture);
        if (cache.valid && cache.texture == texture && cache.revision == revision)
            return true;
        cache = ParticlesData::ParticlePointTextureCache();
        Ref<Image> source_image = texture_get_data(texture, 0);
        if (source_image.is_null() || source_image->empty()) return false;
        Ref<Image> image = Ref<Image>(memnew(Image));
        if (image.is_null()) return false;
        image->copy_internals_from(source_image);
        if (image->is_compressed()) {
            if (!xbox360_decode_compressed_image_to_rgba8(image.ptr()) &&
                    image->decompress() != OK) {
                xsdk_log_write("godot particle emission texture: decompression failed (format %d)",
                        (int)image->get_format());
                return false;
            }
        }
        const int width = image->get_width();
        const int height = image->get_height();
        if (width <= 0 || height <= 0 ||
                (size_t)width > SIZE_MAX / (size_t)height) return false;
        const size_t pixel_count = (size_t)width * (size_t)height;
        /* Bound the CPU-side point/normal/color cache to 16 MiB per texture. */
        if (pixel_count > 1048576u) {
            xsdk_log_write("godot particle emission texture: refusing oversized %dx%d cache",
                    width, height);
            return false;
        }
        cache.pixels.resize((int)pixel_count);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                cache.pixels.write[y * width + x] = image->get_pixel(x, y);
            }
        }
        cache.width = width;
        cache.height = height;
        cache.texture = texture;
        cache.revision = revision;
        cache.valid = true;
        return true;
    };
    const bool has_emission_points = update_point_cache(particles->emission_points_cache,
            emission_points_rid);
    const bool has_emission_normals = update_point_cache(particles->emission_normals_cache,
            emission_normals_rid);
    const bool has_emission_colors = update_point_cache(particles->emission_colors_cache,
            emission_colors_rid);
    const bool has_initial_ramp = update_ramp_cache(particles->color_initial_ramp_cache,
            color_initial_ramp_rid);
    const bool has_color_ramp = update_ramp_cache(particles->color_ramp_cache,
            color_ramp_rid);
    const bool has_scale_curve = update_ramp_cache(particles->scale_curve_cache,
            scale_curve_rid);
    const bool has_angle_curve = update_ramp_cache(particles->angle_curve_cache,
            angle_curve_rid);
    const bool has_angular_velocity_curve = update_ramp_cache(
            particles->angular_velocity_curve_cache, angular_velocity_curve_rid);
    const bool has_linear_accel_curve = update_ramp_cache(
            particles->linear_accel_curve_cache, linear_accel_curve_rid);
    const bool has_radial_accel_curve = update_ramp_cache(
            particles->radial_accel_curve_cache, radial_accel_curve_rid);
    const bool has_tangential_accel_curve = update_ramp_cache(
            particles->tangential_accel_curve_cache, tangential_accel_curve_rid);
    const bool has_damping_curve = update_ramp_cache(
            particles->damping_curve_cache, damping_curve_rid);
    const auto sample_ramp = [&](const ParticlesData::ParticleTextureCache &cache,
            float position) -> Color {
        if (!cache.valid) return Color(1, 1, 1, 1);
        PoolVector<uint8_t>::Read read = cache.rgba.read();
        uint8_t sample[4] = { 255u, 255u, 255u, 255u };
        xbox360_particle_sample_ramp_rgba8(read.ptr(), cache.width, cache.height,
                position, sample);
        return Color((float)sample[0] / 255.0f, (float)sample[1] / 255.0f,
                (float)sample[2] / 255.0f, (float)sample[3] / 255.0f);
    };
    const auto sample_curve = [&](const ParticlesData::ParticleTextureCache &cache,
            float position) -> float {
        if (!cache.valid) return 1.0f;
        PoolVector<uint8_t>::Read read = cache.rgba.read();
        return xbox360_particle_sample_curve_rgba8(read.ptr(), cache.width,
                cache.height, position);
    };
    const auto update_particle_appearance = [&](ParticlesData::Particle &particle) {
        const float phase = CLAMP(particle.age / MAX(0.01f, particle.lifetime), 0.0f, 1.0f);
        const Color ramp = has_color_ramp ?
                sample_ramp(particles->color_ramp_cache, phase) : Color(1, 1, 1, 1);
        particle.color = Color(particle.initial_color.r * ramp.r,
                particle.initial_color.g * ramp.g, particle.initial_color.b * ramp.b,
                particle.initial_color.a * ramp.a);
        particle.scale = particle.base_scale *
                (has_scale_curve ? sample_curve(particles->scale_curve_cache, phase) : 1.0f);
        const float angle_curve = has_angle_curve ?
                sample_curve(particles->angle_curve_cache, phase) : 0.0f;
        const float angular_velocity_curve = has_angular_velocity_curve ?
                sample_curve(particles->angular_velocity_curve_cache, phase) : 0.0f;
        particle.angle = xbox360_particle_degrees_to_radians(
                (particle.base_angle + angle_curve) * particle.angle_random_factor +
                phase * particle.lifetime *
                (particle.angular_velocity + angular_velocity_curve) *
                particle.angular_velocity_random_factor);
        if (particle.angle > 6.28318530717958647692f ||
                particle.angle < -6.28318530717958647692f)
            particle.angle = fmodf(particle.angle, 6.28318530717958647692f);
    };

    const auto spawn_particle = [&](ParticlesData::Particle &p) {
        p.age = 0.0f;
        p.lifetime = lifetime * (1.0f - lifetime_randomness *
                xbox360_particles_random01(particles->random_state));
        if (p.lifetime < 0.01f) p.lifetime = 0.01f;
        Vector3 emission_position;
        Vector3 emission_direction = base_direction;
        Color emission_color(1, 1, 1, 1);
        if (emission_shape == XBOX360_PARTICLE_EMISSION_POINTS ||
                emission_shape == XBOX360_PARTICLE_EMISSION_DIRECTED_POINTS) {
            const int available_points = has_emission_points ?
                    MIN(emission_point_count, particles->emission_points_cache.pixels.size()) : 0;
            const int point_index = xbox360_particle_point_texture_index(
                    xbox360_particles_random01(particles->random_state), available_points);
            if (point_index >= 0) {
                const Color point = particles->emission_points_cache.pixels[point_index];
                emission_position = Vector3(point.r, point.g, point.b);
                if (emission_shape == XBOX360_PARTICLE_EMISSION_DIRECTED_POINTS) {
                    if (has_emission_normals &&
                            point_index < particles->emission_normals_cache.pixels.size()) {
                        const Color normal = particles->emission_normals_cache.pixels[point_index];
                        const float direction_values[3] = {
                            base_direction.x, base_direction.y, base_direction.z
                        };
                        const float normal_values[3] = { normal.r, normal.g, normal.b };
                        float oriented_direction[3] = { 0.0f, 0.0f, 0.0f };
                        if (process_disable_z) {
                            xbox360_particle_orient_to_emission_normal_2d(direction_values,
                                    normal_values, oriented_direction);
                        } else {
                            xbox360_particle_orient_to_emission_normal(direction_values,
                                    normal_values, oriented_direction);
                        }
                        emission_direction = Vector3(oriented_direction[0],
                                oriented_direction[1], oriented_direction[2]);
                    } else if (!particles->missing_emission_normals_logged) {
                        xsdk_log_write("godot particles: directed-point emission requires a valid emission normal texture; using base direction");
                        particles->missing_emission_normals_logged = true;
                    }
                }
                if (has_emission_colors &&
                        point_index < particles->emission_colors_cache.pixels.size()) {
                    emission_color = particles->emission_colors_cache.pixels[point_index];
                }
            } else if (!particles->missing_emission_points_logged) {
                xsdk_log_write("godot particles: point emission requires a valid point texture and positive point count; using the origin");
                particles->missing_emission_points_logged = true;
            }
        } else if (emission_shape == XBOX360_PARTICLE_EMISSION_SPHERE) {
            /* The pinned 3.5.3 shader spawns on the sphere surface, not in the
             * volume, so the same two uniforms are mapped to the shell. */
            float sphere_position[3];
            xbox360_particle_sphere_shell_position(sphere_radius,
                    xbox360_particles_random01(particles->random_state),
                    xbox360_particles_random01(particles->random_state), sphere_position);
            emission_position = Vector3(sphere_position[0], sphere_position[1], sphere_position[2]);
        } else if (emission_shape == XBOX360_PARTICLE_EMISSION_BOX) {
            emission_position = Vector3(
                    (xbox360_particles_random01(particles->random_state) * 2.0f - 1.0f) * box_extents.x,
                    (xbox360_particles_random01(particles->random_state) * 2.0f - 1.0f) * box_extents.y,
                    (xbox360_particles_random01(particles->random_state) * 2.0f - 1.0f) * box_extents.z);
        } else if (emission_shape == XBOX360_PARTICLE_EMISSION_RING) {
            const float axis[3] = { ring_axis.x, ring_axis.y, ring_axis.z };
            float ring_position[3] = { 0.0f, 0.0f, 0.0f };
            xbox360_particle_ring_position(axis, ring_inner_radius, ring_radius, ring_height,
                    xbox360_particles_random01(particles->random_state),
                    xbox360_particles_random01(particles->random_state),
                    xbox360_particles_random01(particles->random_state), ring_position);
            emission_position = Vector3(ring_position[0], ring_position[1], ring_position[2]);
        } else if (emission_shape == XBOX360_PARTICLE_EMISSION_POINT) {
            /* POINT emission has no offset: every particle starts at the
             * emitter origin, which is the default emission_position. */
        } else {
            /* Unknown future shapes have no CPU spawn rule. Report each shape
             * once instead of silently spawning every particle at the emitter
             * origin. */
            const uint32_t shape_bit = (emission_shape >= 0 && emission_shape < 32) ?
                    (1u << emission_shape) : 0x80000000u;
            if ((unsupported_particle_emission_shapes_logged & shape_bit) == 0) {
                unsupported_particle_emission_shapes_logged |= shape_bit;
                xsdk_log_write("godot particles: emission shape %d is unsupported; particles spawn at the emitter origin",
                        emission_shape);
            }
        }
        p.position = emission_position;
        Vector3 direction = emission_direction.length_squared() > 1.0e-8f ?
                emission_direction.normalized() : Vector3(1, 0, 0);
        if (spread > 0.0f) {
            Vector3 axis_a = fabsf(direction.y) < 0.99f ? Vector3(0, 1, 0) : Vector3(1, 0, 0);
            const Vector3 tangent = direction.cross(axis_a).normalized();
            const Vector3 bitangent = direction.cross(tangent).normalized();
            const float angle = xbox360_particles_random01(particles->random_state) *
                    6.28318530717958647692f;
            const float cone_radius = tanf(CLAMP(spread, 0.0f, 89.0f) *
                    0.017453292519943295f) * sqrtf(xbox360_particles_random01(
                    particles->random_state));
            direction = (direction + tangent * (cosf(angle) * cone_radius) +
                    bitangent * (sinf(angle) * cone_radius)).normalized();
        }
        const float speed = xbox360_particle_randomized_parameter(initial_velocity,
                initial_velocity_random, xbox360_particles_random01(particles->random_state));
        p.velocity = direction * speed;
        p.linear_accel = linear_accel;
        p.linear_accel_random_factor = xbox360_particle_randomized_parameter(1.0f,
                linear_accel_random, xbox360_particles_random01(particles->random_state));
        p.radial_accel = radial_accel;
        p.radial_accel_random_factor = xbox360_particle_randomized_parameter(1.0f,
                radial_accel_random, xbox360_particles_random01(particles->random_state));
        p.tangential_accel = tangential_accel;
        p.tangential_accel_random_factor = xbox360_particle_randomized_parameter(1.0f,
                tangential_accel_random, xbox360_particles_random01(particles->random_state));
        p.angle_random_factor = xbox360_particle_randomized_parameter(1.0f,
                angle_random, xbox360_particles_random01(particles->random_state));
        p.base_angle = angle;
        p.angular_rotation = 0.0f;
        p.angle = xbox360_particle_degrees_to_radians(p.base_angle * p.angle_random_factor);
        p.angular_velocity = angular_velocity;
        p.angular_velocity_random_factor = xbox360_particle_randomized_signed_parameter(1.0f,
                angular_velocity_random, xbox360_particles_random01(particles->random_state) * 2.0f - 1.0f);
        p.damping = damping;
        p.damping_random_factor = xbox360_particle_randomized_parameter(1.0f,
                damping_random, xbox360_particles_random01(particles->random_state));
        const float scale_random_sample = xbox360_particles_random01(particles->random_state);
        p.base_scale = base_scale + (1.0f - base_scale) * scale_random * scale_random_sample;
        p.scale = p.base_scale;
        p.initial_color = Color(base_color.r * emission_color.r,
                base_color.g * emission_color.g, base_color.b * emission_color.b,
                base_color.a * emission_color.a);
        if (has_initial_ramp) {
            const Color initial_ramp = sample_ramp(particles->color_initial_ramp_cache,
                    xbox360_particles_random01(particles->random_state));
            p.initial_color = Color(base_color.r * initial_ramp.r,
                    base_color.g * initial_ramp.g, base_color.b * initial_ramp.b,
                    base_color.a * initial_ramp.a);
        }
        p.color = p.initial_color;
        p.alive = true;
        update_particle_appearance(p);
    };

    const Vector3 particle_direction = base_direction.length_squared() > 1.0e-8f ?
            base_direction.normalized() : Vector3(1, 0, 0);
    const auto integrate_particle = [&](ParticlesData::Particle &p, float step) {
        const float phase = CLAMP(p.age / MAX(0.01f, p.lifetime), 0.0f, 1.0f);
        const float linear_curve = has_linear_accel_curve ?
                sample_curve(particles->linear_accel_curve_cache, phase) : 0.0f;
        const float radial_curve = has_radial_accel_curve ?
                sample_curve(particles->radial_accel_curve_cache, phase) : 0.0f;
        const float tangential_curve = has_tangential_accel_curve ?
                sample_curve(particles->tangential_accel_curve_cache, phase) : 0.0f;
        const float position_values[3] = { p.position.x, p.position.y, p.position.z };
        const float velocity_values[3] = { p.velocity.x, p.velocity.y, p.velocity.z };
        const float direction_values[3] = {
            particle_direction.x, particle_direction.y, particle_direction.z
        };
        const float gravity_values[3] = { gravity.x, gravity.y, gravity.z };
        float acceleration_values[3] = { 0.0f, 0.0f, 0.0f };
        xbox360_particle_acceleration(position_values, velocity_values, direction_values,
                gravity_values, (p.linear_accel + linear_curve) * p.linear_accel_random_factor,
                (p.radial_accel + radial_curve) * p.radial_accel_random_factor,
                (p.tangential_accel + tangential_curve) * p.tangential_accel_random_factor,
                acceleration_values);
        /* Turbulence is a building block only: ParticlesMaterial turbulence
         * properties are not yet wired, so the strength stays at zero. */
        float turbulence_values[3] = { 0.0f, 0.0f, 0.0f };
        xbox360_particle_turbulence_force(position_values, p.age, 1.0f, 0.0f,
                turbulence_values);
        acceleration_values[0] += turbulence_values[0];
        acceleration_values[1] += turbulence_values[1];
        acceleration_values[2] += turbulence_values[2];
        p.velocity += Vector3(acceleration_values[0], acceleration_values[1],
                acceleration_values[2]) * step;
        const float damping_curve = has_damping_curve ?
                sample_curve(particles->damping_curve_cache, phase) : 0.0f;
        const float damping_amount = (p.damping + damping_curve) * p.damping_random_factor;
        if (damping_amount > 0.0f) {
            const float speed = p.velocity.length();
            const float damped_speed = speed - damping_amount * step;
            if (damped_speed <= 0.0f) p.velocity = Vector3();
            else if (speed > 1.0e-8f) p.velocity *= damped_speed / speed;
        }
        p.position += p.velocity * step;
    };

    if (particles->restart_request || !particles->initialized) {
        particles->restart_request = false;
        particles->initialized = true;
        particles->particles.resize(particles->amount);
        for (int i = 0; i < particles->particles.size(); ++i) {
            ParticlesData::Particle &p = particles->particles.write[i];
            p.alive = false;
            p.age = 0.0f;
        }
        if (particles->emitting) {
            for (int i = 0; i < particles->particles.size(); ++i) {
                ParticlesData::Particle &p = particles->particles.write[i];
                spawn_particle(p);
                p.age = xbox360_particle_initial_phase(i, particles->particles.size(),
                        p.lifetime * (1.0f - particles->explosiveness), particles->randomness,
                        xbox360_particles_random01(particles->random_state));
                update_particle_appearance(p);
            }
            if (particles->pre_process_time > 0.0f) {
                float remaining = particles->pre_process_time;
                while (remaining > 0.0f) {
                    const float step = MIN(remaining, 0.05f);
                    remaining -= step;
                    for (int i = 0; i < particles->particles.size(); ++i) {
                        ParticlesData::Particle &p = particles->particles.write[i];
                        if (!p.alive) continue;
                        p.age += step;
                        if (p.age >= p.lifetime) { p.alive = false; continue; }
                        integrate_particle(p, step);
                        update_particle_appearance(p);
                    }
                }
            }
        }
    }

    float delta = p_delta;
    if (!(delta > 0.0f) || delta != delta) delta = 0.0f;
    if (delta > 0.1f) delta = 0.1f;
    delta *= particles->speed_scale;
    if (particles->fixed_fps > 0) {
        particles->frame_remainder += delta * (float)particles->fixed_fps;
        const int steps = (int)floorf(particles->frame_remainder);
        particles->frame_remainder -= (float)steps;
        delta = (float)steps / (float)particles->fixed_fps;
        if (delta > 0.1f) delta = 0.1f;
    }
    if (delta <= 0.0f) return;
    particles->time += delta;
    for (int i = 0; i < particles->particles.size(); ++i) {
        ParticlesData::Particle &p = particles->particles.write[i];
        if (!p.alive) {
            if (particles->emitting && !particles->one_shot &&
                    particles->time > particles->lifetime) spawn_particle(p);
            continue;
        }
        p.age += delta;
        if (p.age >= p.lifetime) {
            if (particles->emitting && !particles->one_shot) spawn_particle(p);
            else { p.alive = false; continue; }
        }
        integrate_particle(p, delta);
        update_particle_appearance(p);
    }
    int alive_count = 0;
    for (int i = 0; i < particles->particles.size(); ++i)
        if (particles->particles[i].alive) ++alive_count;
    if (particles->one_shot && particles->emitting && alive_count == 0)
        particles->emitting = false;
    particles->inactive = !particles->emitting && alive_count == 0;
}

uint32_t RasterizerStorageXbox360::particles_active_count(RID p_particles) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return 0;
    uint32_t count = 0;
    for (int i = 0; i < particles->particles.size(); ++i)
        if (particles->particles[i].alive) ++count;
    return count;
}

void RasterizerStorageXbox360::particles_update(RID p_particles, float delta) {
    ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles) return;
    if (particles->last_update_frame == particles_frame) return;
    particles->last_update_frame = particles_frame;
    particles_simulate(particles, delta);
}

int RasterizerStorageXbox360::particles_get_active_count(RID p_particles) const {
    return (int)particles_active_count(p_particles);
}

bool RasterizerStorageXbox360::particles_uses_local_coordinates(RID p_particles) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    return particles ? particles->use_local_coords : true;
}

Transform RasterizerStorageXbox360::particles_get_emission_transform(RID p_particles) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    return particles ? particles->emission_transform : Transform();
}

Transform RasterizerStorageXbox360::particles_get_active_transform(RID p_particles,
        int p_index) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles || p_index < 0) return Transform();
    int active = 0;
    for (int i = 0; i < particles->particles.size(); ++i) {
        const ParticlesData::Particle &p = particles->particles[i];
        if (!p.alive) continue;
        if (active == p_index) {
            const float scale = p.scale;
            const float cosine = cosf(p.angle);
            const float sine = sinf(p.angle);
            Basis basis(Vector3(scale * cosine, scale * sine, 0),
                    Vector3(-scale * sine, scale * cosine, 0),
                    Vector3(0, 0, scale));
            return Transform(basis, p.position);
        }
        ++active;
    }
    return Transform();
}

Color RasterizerStorageXbox360::particles_get_active_color(RID p_particles, int p_index) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles || p_index < 0) return Color(1, 1, 1, 1);
    int active = 0;
    for (int i = 0; i < particles->particles.size(); ++i) {
        const ParticlesData::Particle &p = particles->particles[i];
        if (!p.alive) continue;
        if (active == p_index) return p.color;
        ++active;
    }
    return Color(1, 1, 1, 1);
}

VS::ParticlesDrawOrder RasterizerStorageXbox360::particles_get_draw_order(RID p_particles) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    return particles ? particles->draw_order : VS::PARTICLES_DRAW_ORDER_INDEX;
}

float RasterizerStorageXbox360::particles_get_active_remaining_lifetime(RID p_particles,
        int p_index) const {
    const ParticlesData *particles = particles_owner.getornull(p_particles);
    if (!particles || p_index < 0) return 0.0f;
    int active = 0;
    for (int i = 0; i < particles->particles.size(); ++i) {
        const ParticlesData::Particle &p = particles->particles[i];
        if (!p.alive) continue;
        if (active == p_index) {
            const float remaining = p.lifetime - p.age;
            return remaining > 0.0f ? remaining : 0.0f;
        }
        ++active;
    }
    return 0.0f;
}

RID RasterizerStorageXbox360::skeleton_create() {
    SkeletonData *skeleton = memnew(SkeletonData);
    ERR_FAIL_COND_V(!skeleton, RID());
    return skeleton_owner.make_rid(skeleton);
}

void RasterizerStorageXbox360::skeleton_allocate(RID p_skeleton, int p_bones, bool p_2d_skeleton) {
    SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    ERR_FAIL_NULL(skeleton);
    const int bone_count = MAX(p_bones, 0);
    skeleton->use_2d = p_2d_skeleton;
    skeleton->bones.resize(bone_count);
    skeleton->bones_2d.resize(bone_count);
    for (int i = 0; i < bone_count; ++i) {
        skeleton->bones.write[i] = Transform();
        skeleton->bones_2d.write[i] = Transform2D();
    }
    skeleton->revision++;
}

void RasterizerStorageXbox360::skeleton_set_base_transform_2d(RID p_skeleton,
        const Transform2D &p_base_transform) {
    SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    if (!skeleton) return;
    skeleton->base_transform_2d = p_base_transform;
    skeleton->revision++;
}

void RasterizerStorageXbox360::skeleton_set_world_transform(RID p_skeleton, bool p_enable,
        const Transform &p_world_transform) {
    (void)p_skeleton; (void)p_enable; (void)p_world_transform;
}

int RasterizerStorageXbox360::skeleton_get_bone_count(RID p_skeleton) const {
    const SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    return skeleton ? skeleton->bones.size() : 0;
}

void RasterizerStorageXbox360::skeleton_bone_set_transform(RID p_skeleton, int p_bone,
        const Transform &p_transform) {
    SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    if (!skeleton || skeleton->use_2d || p_bone < 0 || p_bone >= skeleton->bones.size()) return;
    skeleton->bones.write[p_bone] = p_transform;
    skeleton->revision++;
}

Transform RasterizerStorageXbox360::skeleton_bone_get_transform(RID p_skeleton, int p_bone) const {
    const SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    if (!skeleton || skeleton->use_2d || p_bone < 0 || p_bone >= skeleton->bones.size())
        return Transform();
    return skeleton->bones[p_bone];
}

void RasterizerStorageXbox360::skeleton_bone_set_transform_2d(RID p_skeleton, int p_bone,
        const Transform2D &p_transform) {
    SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    if (!skeleton || !skeleton->use_2d || p_bone < 0 || p_bone >= skeleton->bones_2d.size()) return;
    skeleton->bones_2d.write[p_bone] = p_transform;
    skeleton->revision++;
}

Transform2D RasterizerStorageXbox360::skeleton_bone_get_transform_2d(RID p_skeleton,
        int p_bone) const {
    const SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    if (!skeleton || !skeleton->use_2d || p_bone < 0 || p_bone >= skeleton->bones_2d.size())
        return Transform2D();
    return skeleton->bones_2d[p_bone];
}

uint32_t RasterizerStorageXbox360::skeleton_get_revision(RID p_skeleton) const {
    const SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    return skeleton ? skeleton->revision : 0;
}

bool RasterizerStorageXbox360::skeleton_is_2d(RID p_skeleton) const {
    const SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    return skeleton && skeleton->use_2d;
}

Transform2D RasterizerStorageXbox360::skeleton_get_base_transform_2d(RID p_skeleton) const {
    const SkeletonData *skeleton = skeleton_owner.getornull(p_skeleton);
    return skeleton ? skeleton->base_transform_2d : Transform2D();
}

RID RasterizerStorageXbox360::shader_create() {
    ShaderData *shader = memnew(ShaderData);
    ERR_FAIL_COND_V(!shader, RID());
    return shader_owner.make_rid(shader);
}

void RasterizerStorageXbox360::shader_set_code(RID p_shader, const String &p_code) {
    ShaderData *shader = shader_owner.getornull(p_shader);
    ERR_FAIL_NULL(shader);
    shader->code = p_code;
}

String RasterizerStorageXbox360::shader_get_code(RID p_shader) const {
    const ShaderData *shader = shader_owner.getornull(p_shader);
    return shader ? shader->code : String();
}

void RasterizerStorageXbox360::report_unsupported_render_target_effect(uint32_t p_flag, const char *p_name) const {
    if (unsupported_render_target_effects_logged & p_flag) return;
    unsupported_render_target_effects_logged |= p_flag;
    xsdk_log_write("godot viewport: %s is unsupported by the CPU render-target path", p_name);
}

RID RasterizerStorageXbox360::material_create() {
    MaterialData *material = memnew(MaterialData);
    ERR_FAIL_COND_V(!material, RID());
    return material_owner.make_rid(material);
}

void RasterizerStorageXbox360::material_set_shader(RID p_material, RID p_shader) {
    MaterialData *material = material_owner.getornull(p_material);
    ERR_FAIL_NULL(material);
    material->shader = p_shader;
}

RID RasterizerStorageXbox360::material_get_shader(RID p_material) const {
    MaterialData *material = material_owner.getornull(p_material);
    return material ? material->shader : RID();
}

RID RasterizerStorageXbox360::material_get_next_pass(RID p_material) const {
    const MaterialData *material = material_owner.getornull(p_material);
    return material ? material->next_pass : RID();
}

int RasterizerStorageXbox360::material_get_cull_mode(RID p_material) const {
    const RID shader = material_get_shader(p_material);
    if (!shader.is_valid()) return XBOX360_MATERIAL_CULL_BACK;
    const String source = shader_get_code(shader);
    const CharString source_utf8 = source.utf8();
    return xbox360_material_cull_mode_from_shader_source(source_utf8.get_data());
}

int RasterizerStorageXbox360::material_get_canvas_blend_mode(RID p_material) const {
    const RID shader = material_get_shader(p_material);
    if (!shader.is_valid()) return XBOX360_CANVAS_BLEND_MIX;
    const String source = shader_get_code(shader);
    const CharString source_utf8 = source.utf8();
    return (int)xbox360_canvas_blend_mode_from_shader_source(source_utf8.get_data());
}

int RasterizerStorageXbox360::material_get_canvas_light_mode(RID p_material) const {
    const RID shader = material_get_shader(p_material);
    if (!shader.is_valid()) return XBOX360_CANVAS_LIGHT_MODE_SHADED;
    const String source = shader_get_code(shader);
    const CharString source_utf8 = source.utf8();
    return xbox360_canvas_light_mode_from_shader_source(source_utf8.get_data());
}

void RasterizerStorageXbox360::material_set_param(RID p_material,
        const StringName &p_param, const Variant &p_value) {
    MaterialData *material = material_owner.getornull(p_material);
    ERR_FAIL_NULL(material);
    for (int i = 0; i < material->params.size(); ++i) {
        if (material->params[i].name == p_param) {
            material->params.write[i].value = p_value;
            return;
        }
    }
    MaterialParam entry;
    entry.name = p_param;
    entry.value = p_value;
    material->params.push_back(entry);
}

Variant RasterizerStorageXbox360::material_get_param(RID p_material, const StringName &p_param) const {
    MaterialData *material = material_owner.getornull(p_material);
    if (!material) return Variant();
    for (int i = 0; i < material->params.size(); ++i) {
        if (material->params[i].name == p_param) return material->params[i].value;
    }
    return Variant();
}

Variant RasterizerStorageXbox360::material_get_param_default(RID p_material, const StringName &p_param) const {
    return material_get_param(p_material, p_param);
}

void RasterizerStorageXbox360::material_set_render_priority(RID p_material, int p_priority) {
    MaterialData *material = material_owner.getornull(p_material);
    ERR_FAIL_NULL(material);
    material->render_priority = p_priority;
}

void RasterizerStorageXbox360::material_set_line_width(RID p_material, float p_width) {
    MaterialData *material = material_owner.getornull(p_material);
    ERR_FAIL_NULL(material);
    material->line_width = MAX(0.1f, p_width);
}

void RasterizerStorageXbox360::material_set_next_pass(RID p_material, RID p_next_pass) {
    MaterialData *material = material_owner.getornull(p_material);
    ERR_FAIL_NULL(material);
    material->next_pass = p_next_pass;
}

bool RasterizerStorageXbox360::material_is_animated(RID p_material) {
    (void)p_material;
    return false;
}

bool RasterizerStorageXbox360::material_casts_shadows(RID p_material) {
    (void)p_material;
    return false;
}

void RasterizerStorageXbox360::mesh_surface_set_material(RID p_mesh, int p_surface, RID p_material) {
    if (!mesh_owner.owns(p_mesh) || p_surface < 0 || p_surface >= RasterizerStorageDummy::mesh_get_surface_count(p_mesh)) return;
    for (int i = 0; i < surface_materials.size(); ++i) {
        if (surface_materials[i].mesh == p_mesh && surface_materials[i].surface == p_surface) {
            surface_materials.write[i].material = p_material;
            return;
        }
    }
    SurfaceMaterialLink link;
    link.mesh = p_mesh;
    link.surface = p_surface;
    link.material = p_material;
    surface_materials.push_back(link);
}

RID RasterizerStorageXbox360::mesh_surface_get_material(RID p_mesh, int p_surface) const {
    for (int i = 0; i < surface_materials.size(); ++i) {
        if (surface_materials[i].mesh == p_mesh && surface_materials[i].surface == p_surface) {
            return surface_materials[i].material;
        }
    }
    return RID();
}

void RasterizerStorageXbox360::mesh_remove_surface(RID p_mesh, int p_surface) {
    if (!mesh_owner.owns(p_mesh) || p_surface < 0 || p_surface >= RasterizerStorageDummy::mesh_get_surface_count(p_mesh)) return;
    for (int i = surface_materials.size() - 1; i >= 0; --i) {
        if (surface_materials[i].mesh != p_mesh) continue;
        if (surface_materials[i].surface == p_surface) surface_materials.remove(i);
        else if (surface_materials[i].surface > p_surface) --surface_materials.write[i].surface;
    }
    RasterizerStorageDummy::mesh_remove_surface(p_mesh, p_surface);
}

void RasterizerStorageXbox360::mesh_clear(RID p_mesh) {
    DummyMesh *mesh = mesh_owner.getornull(p_mesh);
    ERR_FAIL_NULL(mesh);
    mesh->surfaces.clear();
    mesh->blend_shape_count = 0;
    mesh->blend_shape_values.resize(0);
    for (int i = surface_materials.size() - 1; i >= 0; --i) {
        if (surface_materials[i].mesh == p_mesh) surface_materials.remove(i);
    }
}

void RasterizerStorageXbox360::mesh_set_custom_aabb(RID p_mesh, const AABB &p_aabb) {
    if (!mesh_owner.owns(p_mesh)) return;
    for (int i = 0; i < custom_aabbs.size(); ++i) {
        if (custom_aabbs[i].mesh == p_mesh) {
            custom_aabbs.write[i].aabb = p_aabb;
            custom_aabbs.write[i].set = true;
            return;
        }
    }
    MeshCustomAabb entry;
    entry.mesh = p_mesh;
    entry.aabb = p_aabb;
    entry.set = true;
    custom_aabbs.push_back(entry);
}

AABB RasterizerStorageXbox360::mesh_get_custom_aabb(RID p_mesh) const {
    for (int i = 0; i < custom_aabbs.size(); ++i) {
        if (custom_aabbs[i].mesh == p_mesh && custom_aabbs[i].set) return custom_aabbs[i].aabb;
    }
    return AABB();
}

AABB RasterizerStorageXbox360::mesh_get_aabb(RID p_mesh, RID p_skeleton) const {
    (void)p_skeleton; // Skeleton deformation is not supported by this software renderer.
    if (!mesh_owner.owns(p_mesh)) return AABB();
    for (int i = 0; i < custom_aabbs.size(); ++i) {
        if (custom_aabbs[i].mesh == p_mesh && custom_aabbs[i].set) return custom_aabbs[i].aabb;
    }

    DummyMesh *mesh = mesh_owner.getornull(p_mesh);
    if (!mesh || mesh->surfaces.size() == 0) return AABB();
    bool first = true;
    Vector3 minimum;
    Vector3 maximum;
    for (int i = 0; i < mesh->surfaces.size(); ++i) {
        const AABB bounds = mesh->surfaces[i].aabb;
        const Vector3 end = bounds.position + bounds.size;
        if (first) {
            minimum = bounds.position;
            maximum = end;
            first = false;
        } else {
            minimum.x = MIN(minimum.x, bounds.position.x);
            minimum.y = MIN(minimum.y, bounds.position.y);
            minimum.z = MIN(minimum.z, bounds.position.z);
            maximum.x = MAX(maximum.x, end.x);
            maximum.y = MAX(maximum.y, end.y);
            maximum.z = MAX(maximum.z, end.z);
        }
    }
    return first ? AABB() : AABB(minimum, maximum - minimum);
}

VS::InstanceType RasterizerStorageXbox360::get_base_type(RID p_rid) const {
    if (light_owner.owns(p_rid)) return VS::INSTANCE_LIGHT;
    if (multimesh_owner.owns(p_rid)) return VS::INSTANCE_MULTIMESH;
    if (immediate_owner.owns(p_rid)) return VS::INSTANCE_IMMEDIATE;
    if (particles_owner.owns(p_rid)) return VS::INSTANCE_PARTICLES;
    return RasterizerStorageDummy::get_base_type(p_rid);
}

RID RasterizerStorageXbox360::light_create(VS::LightType p_type) {
    if (p_type < VS::LIGHT_DIRECTIONAL || p_type > VS::LIGHT_SPOT) return RID();
    LightData *light = memnew(LightData);
    ERR_FAIL_COND_V(!light, RID());
    light->type = p_type;
    return light_owner.make_rid(light);
}

void RasterizerStorageXbox360::light_set_color(RID p_light, const Color &p_color) {
    LightData *light = light_owner.getornull(p_light);
    ERR_FAIL_NULL(light);
    light->color = p_color;
    ++light->version;
}

void RasterizerStorageXbox360::light_set_param(RID p_light, VS::LightParam p_param, float p_value) {
    LightData *light = light_owner.getornull(p_light);
    ERR_FAIL_NULL(light);
    ERR_FAIL_INDEX((int)p_param, VS::LIGHT_PARAM_MAX);
    if (!(p_value == p_value) || p_value > 1.0e6f || p_value < -1.0e6f) return;
    light->params[p_param] = p_value;
    ++light->version;
}

void RasterizerStorageXbox360::light_set_shadow(RID p_light, bool p_enabled) {
    LightData *light = light_owner.getornull(p_light);
    ERR_FAIL_NULL(light);
    light->casts_shadows = p_enabled;
    ++light->version;
}

void RasterizerStorageXbox360::light_set_negative(RID p_light, bool p_enable) {
    LightData *light = light_owner.getornull(p_light);
    ERR_FAIL_NULL(light);
    light->negative = p_enable;
    ++light->version;
}

void RasterizerStorageXbox360::light_set_cull_mask(RID p_light, uint32_t p_mask) {
    LightData *light = light_owner.getornull(p_light);
    ERR_FAIL_NULL(light);
    light->cull_mask = p_mask;
    ++light->version;
}

void RasterizerStorageXbox360::light_set_use_gi(RID p_light, bool p_enable) {
    LightData *light = light_owner.getornull(p_light);
    ERR_FAIL_NULL(light);
    light->use_gi = p_enable;
    ++light->version;
}

void RasterizerStorageXbox360::light_set_bake_mode(RID p_light, VS::LightBakeMode p_bake_mode) {
    LightData *light = light_owner.getornull(p_light);
    ERR_FAIL_NULL(light);
    light->bake_mode = p_bake_mode;
    ++light->version;
}

bool RasterizerStorageXbox360::light_has_shadow(RID p_light) const {
    (void)p_light;
    return false;
}

VS::LightType RasterizerStorageXbox360::light_get_type(RID p_light) const {
    LightData *light = light_owner.getornull(p_light);
    return light ? light->type : VS::LIGHT_OMNI;
}

AABB RasterizerStorageXbox360::light_get_aabb(RID p_light) const {
    LightData *light = light_owner.getornull(p_light);
    if (!light || light->type == VS::LIGHT_DIRECTIONAL) return AABB();
    const float range = MAX(0.001f, light->params[VS::LIGHT_PARAM_RANGE]);
    return AABB(Vector3(-range, -range, -range), Vector3(range * 2.0f, range * 2.0f, range * 2.0f));
}

float RasterizerStorageXbox360::light_get_param(RID p_light, VS::LightParam p_param) {
    LightData *light = light_owner.getornull(p_light);
    const int parameter_index = (int)p_param;
    if (!light || parameter_index < 0 || parameter_index >= VS::LIGHT_PARAM_MAX) return 0.0f;
    return light->params[parameter_index];
}

Color RasterizerStorageXbox360::light_get_color(RID p_light) {
    LightData *light = light_owner.getornull(p_light);
    return light ? light->color : Color(1, 1, 1, 1);
}

bool RasterizerStorageXbox360::light_get_use_gi(RID p_light) {
    LightData *light = light_owner.getornull(p_light);
    return light && light->use_gi;
}

VS::LightBakeMode RasterizerStorageXbox360::light_get_bake_mode(RID p_light) {
    LightData *light = light_owner.getornull(p_light);
    return light ? light->bake_mode : VS::LIGHT_BAKE_DISABLED;
}

uint64_t RasterizerStorageXbox360::light_get_version(RID p_light) const {
    LightData *light = light_owner.getornull(p_light);
    return light ? light->version : 0;
}

uint32_t RasterizerStorageXbox360::light_get_cull_mask(RID p_light) const {
    LightData *light = light_owner.getornull(p_light);
    return light ? light->cull_mask : 0;
}

bool RasterizerStorageXbox360::light_is_negative(RID p_light) const {
    LightData *light = light_owner.getornull(p_light);
    return light && light->negative;
}

bool RasterizerStorageXbox360::free(RID p_rid) {
    if (multimesh_owner.owns(p_rid)) {
        _interpolation_data.notify_free_multimesh(p_rid);
        MultiMeshData *multimesh = multimesh_owner.get(p_rid);
        multimesh_owner.free(p_rid);
        memdelete(multimesh);
        return true;
    }
    if (render_target_owner.owns(p_rid)) {
        RenderTargetData *target = render_target_owner.get(p_rid);
        render_target_owner.free(p_rid);
        if (target->texture.is_valid()) {
            for (int i = texture_revisions.size() - 1; i >= 0; --i) {
                if (texture_revisions[i].texture == target->texture) texture_revisions.remove(i);
            }
            RasterizerStorageDummy::free(target->texture);
        }
        if (target->depth_texture.is_valid())
            RasterizerStorageDummy::free(target->depth_texture);
        if (target->pixels) memdelete_arr(target->pixels);
        if (target->depth) memdelete_arr(target->depth);
        if (target->msaa_color) memdelete_arr(target->msaa_color);
        if (target->msaa_depth) memdelete_arr(target->msaa_depth);
        memdelete(target);
        return true;
    }
    for (int i = texture_revisions.size() - 1; i >= 0; --i) {
        if (texture_revisions[i].texture == p_rid) texture_revisions.remove(i);
    }
    if (shader_owner.owns(p_rid)) {
        ShaderData *shader = shader_owner.get(p_rid);
        shader_owner.free(p_rid);
        memdelete(shader);
        return true;
    }
    if (material_owner.owns(p_rid)) {
        MaterialData *material = material_owner.get(p_rid);
        material_owner.free(p_rid);
        memdelete(material);
        for (int i = surface_materials.size() - 1; i >= 0; --i) {
            if (surface_materials[i].material == p_rid) surface_materials.write[i].material = RID();
        }
        return true;
    }
    if (mesh_owner.owns(p_rid)) {
        for (int i = surface_materials.size() - 1; i >= 0; --i) {
            if (surface_materials[i].mesh == p_rid) surface_materials.remove(i);
        }
        for (int i = custom_aabbs.size() - 1; i >= 0; --i) {
            if (custom_aabbs[i].mesh == p_rid) custom_aabbs.remove(i);
        }
    }
    if (light_owner.owns(p_rid)) {
        LightData *light = light_owner.get(p_rid);
        light_owner.free(p_rid);
        memdelete(light);
        return true;
    }
    if (sky_owner.owns(p_rid)) {
        SkyData *sky = sky_owner.get(p_rid);
        sky_owner.free(p_rid);
        memdelete(sky);
        return true;
    }
    if (particles_owner.owns(p_rid)) {
        ParticlesData *particles = particles_owner.get(p_rid);
        particles_owner.free(p_rid);
        memdelete(particles);
        return true;
    }
    if (immediate_owner.owns(p_rid)) {
        ImmediateData *immediate = immediate_owner.get(p_rid);
        const RID immediate_mesh = immediate->mesh;
        const RID implicit_material = immediate->implicit_material;
        immediate_owner.free(p_rid);
        memdelete(immediate);
        if (immediate_mesh.is_valid()) free(immediate_mesh);
        if (implicit_material.is_valid()) free(implicit_material);
        return true;
    }
    if (skeleton_owner.owns(p_rid)) {
        SkeletonData *skeleton = skeleton_owner.get(p_rid);
        skeleton_owner.free(p_rid);
        memdelete(skeleton);
        return true;
    }
    for (int i = texture_revisions.size() - 1; i >= 0; --i) {
        if (texture_revisions[i].texture == p_rid) texture_revisions.remove(i);
    }
    return RasterizerStorageDummy::free(p_rid);
}


void RasterizerStorageXbox360::sync_multimesh_interpolation_data(MultiMeshData *multimesh) {
    if (!multimesh) return;
    /* Keep interpolation history valid even when data is changed before
     * physics interpolation is enabled for this MultiMesh. PoolVector uses
     * copy-on-write, so these assignments share storage until a write occurs. */
    multimesh->interpolator._data_prev = multimesh->data;
    multimesh->interpolator._data_curr = multimesh->data;
    multimesh->interpolator._data_interpolated = multimesh->data;
}

void RasterizerStorageXbox360::multimesh_set_physics_interpolated(RID p_multimesh, bool p_interpolated) {
    MultiMeshData *multimesh = multimesh_owner.getornull(p_multimesh);
    if (multimesh) {
        if (p_interpolated && !multimesh->interpolator.interpolated) {
            /* Seed both physics snapshots from the latest visible state. */
            sync_multimesh_interpolation_data(multimesh);
        } else if (!p_interpolated && multimesh->interpolator.interpolated) {
            /* Disabling interpolation must not leave the last fractional frame
             * visible; commit the latest physics state first. */
            _multimesh_set_as_bulk_array(p_multimesh, multimesh->interpolator._data_curr);
        }
    }
    RasterizerStorage::multimesh_set_physics_interpolated(p_multimesh, p_interpolated);
    if (multimesh && !p_interpolated) {
        sync_multimesh_interpolation_data(multimesh);
    }
}

void RasterizerStorageXbox360::multimesh_set_physics_interpolation_quality(RID p_multimesh, int p_quality) {
    MultiMeshData *multimesh = multimesh_owner.getornull(p_multimesh);
    /* Godot's quality-1 interpolation path reads a 3D Transform (12 floats).
     * A 2D MultiMesh stores 8 transform floats, so use the safe linear path. */
    if (multimesh && multimesh->transform_format == VS::MULTIMESH_TRANSFORM_2D) {
        p_quality = 0;
    }
    RasterizerStorage::multimesh_set_physics_interpolation_quality(p_multimesh, p_quality);
}

RID RasterizerStorageXbox360::_multimesh_create() {
    MultiMeshData *m = memnew(MultiMeshData);
    ERR_FAIL_COND_V(!m, RID());
    return multimesh_owner.make_rid(m);
}

void RasterizerStorageXbox360::_multimesh_allocate(RID rid, int count,
        VS::MultimeshTransformFormat tf, VS::MultimeshColorFormat cf,
        VS::MultimeshCustomDataFormat df) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m);
    ERR_FAIL_COND(count < 0);
    Xbox360MultiMeshLayout layout;
    ERR_FAIL_COND(!xbox360_multimesh_compute_layout((int)tf, (int)cf, (int)df, layout));
    ERR_FAIL_COND(count > 0 && layout.stride_floats > INT_MAX / count);
    if (m->instance_count == count && m->transform_format == tf &&
            m->color_format == cf && m->custom_data_format == df) return;
    m->instance_count = count;
    m->visible_instances = -1;
    m->transform_format = tf;
    if (tf == VS::MULTIMESH_TRANSFORM_2D) m->interpolator.quality = 0;
    m->color_format = cf;
    m->custom_data_format = df;
    m->transform_floats = layout.transform_floats;
    m->color_floats = layout.color_floats;
    m->custom_floats = layout.custom_floats;
    m->stride_floats = layout.stride_floats;
    m->data.resize(count * layout.stride_floats);
    if (count == 0) {
        sync_multimesh_interpolation_data(m);
        return;
    }
    PoolVector<float>::Write w = m->data.write();
    for (int n = 0; n < count; ++n) {
        float *p = w.ptr() + n * layout.stride_floats;
        for (int i = 0; i < layout.transform_floats; ++i) p[i] = 0.0f;
        p[0] = 1.0f;
        if (tf == VS::MULTIMESH_TRANSFORM_2D) p[5] = 1.0f;
        else { p[5] = 1.0f; p[10] = 1.0f; }
        const int c = layout.transform_floats;
        if (cf == VS::MULTIMESH_COLOR_8BIT) {
            uint8_t *b = (uint8_t *)(p + c);
            b[0] = b[1] = b[2] = b[3] = 255;
        } else if (cf == VS::MULTIMESH_COLOR_FLOAT) {
            p[c] = p[c + 1] = p[c + 2] = p[c + 3] = 1.0f;
        }
        const int custom_offset = c + layout.color_floats;
        if (df == VS::MULTIMESH_CUSTOM_DATA_8BIT) {
            uint8_t *b = (uint8_t *)(p + custom_offset);
            b[0] = b[1] = b[2] = b[3] = 0;
        } else if (df == VS::MULTIMESH_CUSTOM_DATA_FLOAT) {
            p[custom_offset] = p[custom_offset + 1] =
                    p[custom_offset + 2] = p[custom_offset + 3] = 0.0f;
        }
    }
    sync_multimesh_interpolation_data(m);
}

int RasterizerStorageXbox360::_multimesh_get_instance_count(RID rid) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, 0);
    return m->instance_count;
}
void RasterizerStorageXbox360::_multimesh_set_mesh(RID rid, RID mesh) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m);
    if (mesh.is_valid() && !mesh_owner.owns(mesh)) {
        ERR_PRINT("Xbox 360 MultiMesh references an unknown mesh RID.");
        return;
    }
    m->mesh = mesh;
}
void RasterizerStorageXbox360::_multimesh_instance_set_transform(RID rid, int index, const Transform &t) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m);
    ERR_FAIL_COND(m->transform_format != VS::MULTIMESH_TRANSFORM_3D);
    ERR_FAIL_INDEX(index, m->instance_count);
    {
        PoolVector<float>::Write w = (m->interpolator.interpolated ?
                m->interpolator._data_curr : m->data).write();
        float *p = w.ptr() + index * m->stride_floats;
        p[0]=t.basis.elements[0][0]; p[1]=t.basis.elements[0][1]; p[2]=t.basis.elements[0][2]; p[3]=t.origin.x;
        p[4]=t.basis.elements[1][0]; p[5]=t.basis.elements[1][1]; p[6]=t.basis.elements[1][2]; p[7]=t.origin.y;
        p[8]=t.basis.elements[2][0]; p[9]=t.basis.elements[2][1]; p[10]=t.basis.elements[2][2]; p[11]=t.origin.z;
    }
    if (m->interpolator.interpolated) {
        multimesh_set_as_bulk_array_interpolated(rid,
                m->interpolator._data_curr, m->interpolator._data_prev);
    }
}
void RasterizerStorageXbox360::_multimesh_instance_set_transform_2d(RID rid, int index, const Transform2D &t) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m);
    ERR_FAIL_COND(m->transform_format != VS::MULTIMESH_TRANSFORM_2D);
    ERR_FAIL_INDEX(index, m->instance_count);
    if (m->interpolator.interpolated) {
        {
            PoolVector<float>::Write w = m->interpolator._data_curr.write();
            float *p = w.ptr() + index * m->interpolator._stride;
            p[0]=t.elements[0][0]; p[1]=t.elements[1][0]; p[2]=0.0f; p[3]=t.elements[2][0];
            p[4]=t.elements[0][1]; p[5]=t.elements[1][1]; p[6]=0.0f; p[7]=t.elements[2][1];
        }
        multimesh_set_as_bulk_array_interpolated(rid,
                m->interpolator._data_curr, m->interpolator._data_prev);
        return;
    }
    {
        PoolVector<float>::Write w = m->data.write();
        float *p = w.ptr() + index * m->stride_floats;
        p[0]=t.elements[0][0]; p[1]=t.elements[1][0]; p[2]=0.0f; p[3]=t.elements[2][0];
        p[4]=t.elements[0][1]; p[5]=t.elements[1][1]; p[6]=0.0f; p[7]=t.elements[2][1];
    }
    /* Physics buffers are seeded when interpolation is enabled, not on every
     * ordinary 2D instance update. */
}
void RasterizerStorageXbox360::_multimesh_instance_set_color(RID rid, int index, const Color &c) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m); ERR_FAIL_INDEX(index, m->instance_count);
    ERR_FAIL_COND(m->color_format == VS::MULTIMESH_COLOR_NONE);
    {
        PoolVector<float>::Write w = (m->interpolator.interpolated ?
                m->interpolator._data_curr : m->data).write();
        float *p = w.ptr() + index * m->stride_floats + m->transform_floats;
        if (m->color_format == VS::MULTIMESH_COLOR_8BIT) {
            uint8_t *b = (uint8_t *)p;
            b[0]=xbox360_multimesh_component_to_u8(c.r); b[1]=xbox360_multimesh_component_to_u8(c.g);
            b[2]=xbox360_multimesh_component_to_u8(c.b); b[3]=xbox360_multimesh_component_to_u8(c.a);
        } else { p[0]=c.r; p[1]=c.g; p[2]=c.b; p[3]=c.a; }
    }
    if (m->interpolator.interpolated) {
        multimesh_set_as_bulk_array_interpolated(rid,
                m->interpolator._data_curr, m->interpolator._data_prev);
    }
}
void RasterizerStorageXbox360::_multimesh_instance_set_custom_data(RID rid, int index, const Color &c) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m); ERR_FAIL_INDEX(index, m->instance_count);
    ERR_FAIL_COND(m->custom_data_format == VS::MULTIMESH_CUSTOM_DATA_NONE);
    {
        PoolVector<float>::Write w = (m->interpolator.interpolated ?
                m->interpolator._data_curr : m->data).write();
        float *p = w.ptr() + index * m->stride_floats + m->transform_floats + m->color_floats;
        if (m->custom_data_format == VS::MULTIMESH_CUSTOM_DATA_8BIT) {
            uint8_t *b = (uint8_t *)p;
            b[0]=xbox360_multimesh_component_to_u8(c.r); b[1]=xbox360_multimesh_component_to_u8(c.g);
            b[2]=xbox360_multimesh_component_to_u8(c.b); b[3]=xbox360_multimesh_component_to_u8(c.a);
        } else { p[0]=c.r; p[1]=c.g; p[2]=c.b; p[3]=c.a; }
    }
    if (m->interpolator.interpolated) {
        multimesh_set_as_bulk_array_interpolated(rid,
                m->interpolator._data_curr, m->interpolator._data_prev);
    }
}
RID RasterizerStorageXbox360::_multimesh_get_mesh(RID rid) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, RID());
    return m->mesh;
}
Transform RasterizerStorageXbox360::_multimesh_instance_get_transform(RID rid, int index) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, Transform()); ERR_FAIL_INDEX_V(index, m->instance_count, Transform());
    ERR_FAIL_COND_V(m->transform_format != VS::MULTIMESH_TRANSFORM_3D, Transform());
    PoolVector<float>::Read read = m->data.read();
    const float *p = read.ptr() + index * m->stride_floats;
    Transform t;
    t.basis.elements[0][0]=p[0]; t.basis.elements[0][1]=p[1]; t.basis.elements[0][2]=p[2]; t.origin.x=p[3];
    t.basis.elements[1][0]=p[4]; t.basis.elements[1][1]=p[5]; t.basis.elements[1][2]=p[6]; t.origin.y=p[7];
    t.basis.elements[2][0]=p[8]; t.basis.elements[2][1]=p[9]; t.basis.elements[2][2]=p[10]; t.origin.z=p[11];
    return t;
}
Transform2D RasterizerStorageXbox360::_multimesh_instance_get_transform_2d(RID rid, int index) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, Transform2D()); ERR_FAIL_INDEX_V(index, m->instance_count, Transform2D());
    ERR_FAIL_COND_V(m->transform_format != VS::MULTIMESH_TRANSFORM_2D, Transform2D());
    PoolVector<float>::Read read = m->data.read();
    const float *p = read.ptr() + index * m->stride_floats;
    return Transform2D(p[0], p[4], p[1], p[5], p[3], p[7]);
}
Color RasterizerStorageXbox360::_multimesh_instance_get_color(RID rid, int index) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, Color(1,1,1,1)); ERR_FAIL_INDEX_V(index, m->instance_count, Color(1,1,1,1));
    if (m->color_format == VS::MULTIMESH_COLOR_NONE) return Color(1,1,1,1);
    PoolVector<float>::Read read = m->data.read();
    const float *p = read.ptr() + index * m->stride_floats + m->transform_floats;
    if (m->color_format == VS::MULTIMESH_COLOR_8BIT) {
        const uint8_t *b=(const uint8_t *)p;
        return Color(b[0]/255.0f,b[1]/255.0f,b[2]/255.0f,b[3]/255.0f);
    }
    return Color(p[0],p[1],p[2],p[3]);
}
Color RasterizerStorageXbox360::_multimesh_instance_get_custom_data(RID rid, int index) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, Color()); ERR_FAIL_INDEX_V(index, m->instance_count, Color());
    if (m->custom_data_format == VS::MULTIMESH_CUSTOM_DATA_NONE) return Color();
    PoolVector<float>::Read read = m->data.read();
    const float *p = read.ptr() + index * m->stride_floats + m->transform_floats + m->color_floats;
    if (m->custom_data_format == VS::MULTIMESH_CUSTOM_DATA_8BIT) {
        const uint8_t *b=(const uint8_t *)p;
        return Color(b[0]/255.0f,b[1]/255.0f,b[2]/255.0f,b[3]/255.0f);
    }
    return Color(p[0],p[1],p[2],p[3]);
}
void RasterizerStorageXbox360::_multimesh_set_as_bulk_array(RID rid, const PoolVector<float> &array) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m); ERR_FAIL_COND(array.size() != m->data.size());
    m->data = array;
    if (!m->interpolator.interpolated) sync_multimesh_interpolation_data(m);
}
void RasterizerStorageXbox360::_multimesh_set_visible_instances(RID rid, int visible) {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND(!m); ERR_FAIL_COND(visible < -1 || visible > m->instance_count);
    m->visible_instances = visible;
}
int RasterizerStorageXbox360::_multimesh_get_visible_instances(RID rid) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, -1);
    return m->visible_instances;
}
AABB RasterizerStorageXbox360::_multimesh_get_aabb(RID rid) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, AABB());
    if (!m->mesh.is_valid() || m->instance_count == 0) return AABB();
    const AABB local_aabb = mesh_get_aabb(m->mesh, RID());
    PoolVector<float>::Read read = m->data.read();
    AABB result; bool first = true;
    for (int i = 0; i < m->instance_count; ++i) {
        const float *p = read.ptr() + i * m->stride_floats;
        Transform t;
        if (m->transform_format == VS::MULTIMESH_TRANSFORM_2D) {
            float rows[12];
            xbox360_multimesh_2d_to_3d_rows(p, rows);
            t.basis.elements[0][0] = rows[0];
            t.basis.elements[0][1] = rows[1];
            t.basis.elements[0][2] = rows[2];
            t.basis.elements[1][0] = rows[4];
            t.basis.elements[1][1] = rows[5];
            t.basis.elements[1][2] = rows[6];
            t.basis.elements[2][0] = rows[8];
            t.basis.elements[2][1] = rows[9];
            t.basis.elements[2][2] = rows[10];
            t.origin = Vector3(rows[3], rows[7], rows[11]);
        } else {
            t.basis.elements[0][0]=p[0]; t.basis.elements[0][1]=p[1]; t.basis.elements[0][2]=p[2]; t.origin.x=p[3];
            t.basis.elements[1][0]=p[4]; t.basis.elements[1][1]=p[5]; t.basis.elements[1][2]=p[6]; t.origin.y=p[7];
            t.basis.elements[2][0]=p[8]; t.basis.elements[2][1]=p[9]; t.basis.elements[2][2]=p[10]; t.origin.z=p[11];
        }
        const AABB world_aabb = t.xform(local_aabb);
        if (first) { result = world_aabb; first = false; }
        else result.merge_with(world_aabb);
    }
    return first ? AABB() : result;
}
RasterizerStorage::MMInterpolator *RasterizerStorageXbox360::_multimesh_get_interpolator(RID rid) const {
    MultiMeshData *m = multimesh_owner.getornull(rid);
    ERR_FAIL_COND_V(!m, NULL);
    return &m->interpolator;
}
bool RasterizerStorageXbox360::multimesh_uses_2d_transform(RID rid) const {
    const MultiMeshData *m = multimesh_owner.getornull(rid);
    return m && m->transform_format == VS::MULTIMESH_TRANSFORM_2D;
}

RasterizerSceneXbox360::RasterizerSceneXbox360(RasterizerStorageXbox360 *p_storage) {
    storage = p_storage;
    gpu_backend = NULL;
    pixels = 0;
    depth_buffer = 0;
    width = 0;
    height = 0;
    cache_frame = 0;
    depth_clear_provided = false;
    unsupported_material_shader_logged = false;
    unsupported_material_chain_logged = false;
    unsupported_shadows_logged = false;
    unsupported_reflections_logged = false;
    unsupported_sky_logged = false;
    unsupported_environment_effects_logged = 0;
    unsupported_mesh_topology_logged = false;
    unsupported_tangent_logged = false;
    unsupported_skinning_logged = false;
    unsupported_scene_instances_logged = 0;
    transparent_order_conflict_logged = false;
    transparent_target = false;
    sky_ambient_cache_valid = false;
    sky_ambient_cache_revision = 0;
    sky_ambient_cache_linear[0] = sky_ambient_cache_linear[1] = sky_ambient_cache_linear[2] = 0.0f;
    unsupported_sky_ambient_logged = false;
    frame_delta = 0.0f;
}

RID RasterizerSceneXbox360::light_instance_create(RID p_light) {
    if (!storage || !storage->owns_light(p_light)) return RID();
    LightInstanceData *instance = memnew(LightInstanceData);
    ERR_FAIL_COND_V(!instance, RID());
    instance->light = p_light;
    return light_instance_owner.make_rid(instance);
}

void RasterizerSceneXbox360::light_instance_set_transform(RID p_light_instance, const Transform &p_transform) {
    LightInstanceData *instance = light_instance_owner.getornull(p_light_instance);
    ERR_FAIL_NULL(instance);
    instance->transform = p_transform;
}

void RasterizerSceneXbox360::light_instance_set_shadow_transform(RID p_light_instance,
        const CameraMatrix &p_projection, const Transform &p_transform, float p_far,
        float p_split, int p_pass, float p_bias_scale) {
    (void)p_light_instance;
    (void)p_projection;
    (void)p_transform;
    (void)p_far;
    (void)p_split;
    (void)p_pass;
    (void)p_bias_scale;
}

void RasterizerSceneXbox360::light_instance_mark_visible(RID p_light_instance) {
    LightInstanceData *instance = light_instance_owner.getornull(p_light_instance);
    if (instance) instance->visible = true;
}

void RasterizerSceneXbox360::configure(uint32_t *p_pixels, float *p_depth, int p_width, int p_height) {
    pixels = p_pixels;
    depth_buffer = p_depth;
    width = p_width > 0 ? p_width : 0;
    height = p_height > 0 ? p_height : 0;
    renderer.configure(pixels, depth_buffer, width, height);
}

void RasterizerSceneXbox360::clear_depth() {
    renderer.clear_depth();
}

uint32_t RasterizerSceneXbox360::pack_color(const Color &color) {
    return color_to_argb(color);
}

RasterizerSceneXbox360::TextureCacheEntry *RasterizerSceneXbox360::get_texture_cache(RID p_texture) {
    if (!storage || !p_texture.is_valid()) return NULL;
    const uint32_t revision = storage->texture_get_revision(p_texture);
    for (int i = 0; i < texture_cache.size(); ++i) {
        if (texture_cache[i].rid != p_texture) continue;
        if (texture_cache[i].revision == revision) {
            texture_cache.write[i].last_used_frame = cache_frame;
            return &texture_cache.write[i];
        }
        texture_cache.remove(i);
        break;
    }

    Ref<Image> source_image = storage->texture_get_data(p_texture, 0);
    if (source_image.is_null() || source_image->empty()) return NULL;

    Ref<Image> image = Ref<Image>(memnew(Image));
    if (image.is_null()) return NULL;
    const bool source_is_linear_rgbe =
            source_image->get_format() == Image::FORMAT_RGBE9995;
    if (source_is_linear_rgbe) {
        /* ProceduralSky produces linear RGBE9995 HDR pixels. Encode them to
         * sRGB bytes instead of letting Image::convert clamp linear values
         * straight into byte channels, which makes the default sky too dark. */
        const int source_width = source_image->get_width();
        const int source_height = source_image->get_height();
        if (source_width <= 0 || source_height <= 0 ||
                (size_t)source_width > SIZE_MAX / 4 / (size_t)source_height ||
                (size_t)source_width * (size_t)source_height > (size_t)INT_MAX / 4) return NULL;
        const size_t source_pixels = (size_t)source_width * (size_t)source_height;
        PoolVector<uint8_t> source_data = source_image->get_data();
        if ((size_t)source_data.size() < source_pixels * 4u) return NULL;
        PoolVector<uint8_t> converted;
        converted.resize((int)(source_pixels * 4u));
        PoolVector<uint8_t>::Read source_read = source_data.read();
        PoolVector<uint8_t>::Write converted_write = converted.write();
        const uint8_t *source_bytes = source_read.ptr();
        uint8_t *converted_bytes = converted_write.ptr();
        for (size_t i = 0; i < source_pixels; ++i) {
            uint32_t rgbe = 0;
            memcpy(&rgbe, source_bytes + i * 4u, sizeof(rgbe));
            const uint32_t argb = xbox360_sky_rgbe9995_to_argb(rgbe);
            converted_bytes[i * 4u + 0] = (uint8_t)((argb >> 16) & 255u);
            converted_bytes[i * 4u + 1] = (uint8_t)((argb >> 8) & 255u);
            converted_bytes[i * 4u + 2] = (uint8_t)(argb & 255u);
            converted_bytes[i * 4u + 3] = 255u;
        }
        image->create(source_width, source_height, false, Image::FORMAT_RGBA8, converted);
    } else {
        image->copy_internals_from(source_image);
        if (image->is_compressed()) {
            if (!xbox360_decode_compressed_image_to_rgba8(image.ptr()) &&
                    image->decompress() != OK) {
                log_compressed_texture_failure("scene", (int)image->get_format());
                return NULL;
            }
        }
        image->convert(Image::FORMAT_RGBA8);
    }

    TextureCacheEntry entry;
    entry.rid = p_texture;
    entry.revision = revision;
    entry.last_used_frame = cache_frame;
    entry.width = image->get_width();
    entry.height = image->get_height();
    if (entry.width <= 0 || entry.height <= 0 ||
            (size_t)entry.width > SIZE_MAX / 4 / (size_t)entry.height) return NULL;
    const size_t required_bytes = (size_t)entry.width * (size_t)entry.height * 4;
    const uint32_t texture_flags = storage->texture_get_flags(p_texture);
    entry.repeat = (texture_flags & (VS::TEXTURE_FLAG_REPEAT | VS::TEXTURE_FLAG_MIRRORED_REPEAT)) != 0;
    entry.mirrored_repeat = (texture_flags & VS::TEXTURE_FLAG_MIRRORED_REPEAT) != 0;
    entry.filter = (texture_flags & VS::TEXTURE_FLAG_FILTER) != 0;
    entry.mipmaps = (texture_flags & (VS::TEXTURE_FLAG_MIPMAPS | VS::TEXTURE_FLAG_ANISOTROPIC_FILTER)) != 0;
    entry.anisotropic = (texture_flags & VS::TEXTURE_FLAG_ANISOTROPIC_FILTER) != 0;
    entry.srgb = source_is_linear_rgbe ||
            (texture_flags & VS::TEXTURE_FLAG_CONVERT_TO_LINEAR) != 0;
    PoolVector<uint8_t> base_rgba = image->get_data();
    if (!build_rgba8_mip_chain(base_rgba, entry.width, entry.height, entry.mipmaps,
            entry.srgb, entry.rgba, entry.mip_offsets, entry.mip_widths,
            entry.mip_heights, entry.byte_size)) return NULL;
    PoolVector<uint8_t>::Read alpha_read = entry.rgba.read();
    for (size_t i = 3; i < required_bytes; i += 4) {
        if (alpha_read[i] != 255u) {
            entry.has_alpha = true;
            break;
        }
    }
    texture_cache.push_back(entry);
    return &texture_cache.write[texture_cache.size() - 1];
}

bool RasterizerSceneXbox360::get_sky_ambient_linear(RID p_sky, float out_linear[3]) {
    if (!storage || !out_linear) return false;
    const RID panorama = storage->sky_get_panorama(p_sky);
    if (!panorama.is_valid()) {
        sky_ambient_cache_valid = false;
        return false;
    }
    const uint32_t revision = storage->texture_get_revision(panorama);
    if (sky_ambient_cache_valid && sky_ambient_cache_panorama == panorama &&
            sky_ambient_cache_revision == revision) {
        out_linear[0] = sky_ambient_cache_linear[0];
        out_linear[1] = sky_ambient_cache_linear[1];
        out_linear[2] = sky_ambient_cache_linear[2];
        return true;
    }
    sky_ambient_cache_valid = false;
    TextureCacheEntry *entry = get_texture_cache(panorama);
    if (!entry || entry->width <= 0 || entry->height <= 0) return false;
    PoolVector<uint8_t>::Read read = entry->rgba.read();
    const uint8_t *base = read.ptr();
    if (entry->mip_offsets.size() > 0) base += entry->mip_offsets[0];
    float average[3];
    if (!xbox360_sky_average_rgba8(base, entry->width, entry->height, average)) return false;
    sky_ambient_cache_panorama = panorama;
    sky_ambient_cache_revision = revision;
    sky_ambient_cache_linear[0] = average[0];
    sky_ambient_cache_linear[1] = average[1];
    sky_ambient_cache_linear[2] = average[2];
    sky_ambient_cache_valid = true;
    out_linear[0] = average[0];
    out_linear[1] = average[1];
    out_linear[2] = average[2];
    return true;
}

bool RasterizerSceneXbox360::render_sky_background(const EnvironmentData *environment, RID p_sky,
        const Transform &p_cam_transform, const CameraMatrix &p_cam_projection) {
    if (!environment || !storage || !pixels || width <= 0 || height <= 0) return false;
    const RID panorama = storage->sky_get_panorama(p_sky);
    if (!panorama.is_valid()) return false;
    TextureCacheEntry *entry = get_texture_cache(panorama);
    if (!entry) return false;

    Xbox360TextureSamplingView<TextureCacheEntry> view(*entry);
    /* sky_set_texture forces linear, repeat and LOD 0 sampling in GLES3. */
    view.sampling.repeat = true;
    view.sampling.mirrored_repeat = false;
    view.sampling.filter = true;
    view.sampling.mipmaps = false;
    view.sampling.trilinear = false;
    view.sampling.srgb_to_linear = true;
    view.sampling.anisotropy = 1;
    view.sampling.lod_bias = 0.0f;

    CameraMatrix sky_projection = p_cam_projection;
    if (environment->sky_custom_fov != 0.0f) {
        sky_projection.set_perspective(environment->sky_custom_fov, p_cam_projection.get_aspect(),
                p_cam_projection.get_z_near(), p_cam_projection.get_z_far());
    }
    const CameraMatrix inverse_projection = sky_projection.inverse();
    float inverse_matrix[4][4];
    for (int row = 0; row < 4; ++row)
        for (int column = 0; column < 4; ++column)
            inverse_matrix[row][column] = (float)inverse_projection.matrix[row][column];
    const Basis orientation_inverse = environment->sky_orientation.inverse();
    float orientation_matrix[3][3];
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
            orientation_matrix[row][column] = orientation_inverse.elements[row][column];

    const float energy = MAX(0.0f, environment->background_energy);
    for (int y = 0; y < height; ++y) {
        const float ndc_y = 1.0f - ((float)y + 0.5f) / (float)height * 2.0f;
        for (int x = 0; x < width; ++x) {
            const float ndc_x = ((float)x + 0.5f) / (float)width * 2.0f - 1.0f;
            float camera_dir[3];
            xbox360_sky_ray_from_inverse_projection(inverse_matrix, ndc_x, ndc_y, camera_dir);
            Vector3 world_dir = p_cam_transform.basis.xform(
                    Vector3(camera_dir[0], camera_dir[1], camera_dir[2]));
            if (world_dir.length_squared() > 1.0e-12f) world_dir.normalize();
            const float world_dir_values[3] = { world_dir.x, world_dir.y, world_dir.z };
            float u = 0.0f, v = 0.5f;
            xbox360_sky_panorama_uv(world_dir_values, orientation_matrix, u, v);
            const uint32_t sampled = xbox360_sample_texture_rgba8(view.sampling, u, v, 0.0f);
            pixels[(size_t)y * (size_t)width + (size_t)x] =
                    xbox360_sky_apply_energy(sampled, energy);
        }
    }
    return true;
}

void RasterizerSceneXbox360::prune_texture_cache() {
    const uint64_t cache_budget = 16u * 1024u * 1024u;
    for (int i = texture_cache.size() - 1; i >= 0; --i) {
        if (cache_frame > texture_cache[i].last_used_frame &&
                cache_frame - texture_cache[i].last_used_frame > 120) texture_cache.remove(i);
    }
    uint64_t cached_bytes = 0;
    for (int i = 0; i < texture_cache.size(); ++i) cached_bytes += texture_cache[i].byte_size;
    while (cached_bytes > cache_budget && texture_cache.size() > 1) {
        int oldest = 0;
        for (int i = 1; i < texture_cache.size(); ++i) {
            if (texture_cache[i].last_used_frame < texture_cache[oldest].last_used_frame) oldest = i;
        }
        cached_bytes -= texture_cache[oldest].byte_size;
        texture_cache.remove(oldest);
    }
}

RID RasterizerSceneXbox360::environment_create() {
    EnvironmentData *environment = memnew(EnvironmentData);
    ERR_FAIL_COND_V(!environment, RID());
    return environment_owner.make_rid(environment);
}

void RasterizerSceneXbox360::report_unsupported_environment_effect(uint32_t p_flag, const char *p_name) {
    if (unsupported_environment_effects_logged & p_flag) return;
    unsupported_environment_effects_logged |= p_flag;
    xsdk_log_write("godot 3D: environment %s is unsupported; ambient and background rendering remain active", p_name);
}

void RasterizerSceneXbox360::report_unsupported_scene_instance(uint32_t p_flag, const char *p_name) {
    if (unsupported_scene_instances_logged & p_flag) return;
    unsupported_scene_instances_logged |= p_flag;
    xsdk_log_write("godot 3D: %s instances are unsupported by the CPU scene renderer", p_name);
}

void RasterizerSceneXbox360::environment_set_sky(RID p_env, RID p_sky) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) environment->sky = p_sky;
}

void RasterizerSceneXbox360::environment_set_sky_custom_fov(RID p_env, float p_scale) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) environment->sky_custom_fov = p_scale;
}

void RasterizerSceneXbox360::environment_set_sky_orientation(RID p_env, const Basis &p_orientation) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) environment->sky_orientation = p_orientation;
}

void RasterizerSceneXbox360::environment_set_canvas_max_layer(RID p_env, int p_max_layer) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    ERR_FAIL_NULL(environment);
    environment->canvas_max_layer = p_max_layer;
}

int RasterizerSceneXbox360::environment_get_canvas_max_layer(RID p_env) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    return environment ? environment->canvas_max_layer : 0;
}

void RasterizerSceneXbox360::environment_set_dof_blur_near(RID p_env, bool p_enable, float p_distance,
        float p_transition, float p_far_amount, VS::EnvironmentDOFBlurQuality p_quality) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->dof_near_enabled = p_enable;
        environment->dof_near_distance = p_distance;
        environment->dof_near_transition = p_transition;
        environment->dof_near_amount = p_far_amount;
        environment->dof_near_quality = (int)p_quality;
    }
}

void RasterizerSceneXbox360::environment_set_dof_blur_far(RID p_env, bool p_enable, float p_distance,
        float p_transition, float p_far_amount, VS::EnvironmentDOFBlurQuality p_quality) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->dof_far_enabled = p_enable;
        environment->dof_far_distance = p_distance;
        environment->dof_far_transition = p_transition;
        environment->dof_far_amount = p_far_amount;
        environment->dof_far_quality = (int)p_quality;
    }
}

void RasterizerSceneXbox360::environment_set_glow(RID p_env, bool p_enable, int p_level_flags,
        float p_intensity, float p_strength, float p_bloom_threshold, VS::EnvironmentGlowBlendMode p_blend_mode,
        float p_hdr_bleed_threshold, float p_hdr_bleed_scale, float p_hdr_luminance_cap,
        bool p_bicubic_upscale, bool p_high_quality) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->glow_enabled = p_enable;
        environment->glow_level_flags = p_level_flags;
        environment->glow_intensity = p_intensity;
        environment->glow_strength = p_strength;
        environment->glow_bloom_threshold = p_bloom_threshold;
        environment->glow_blend_mode = (int)p_blend_mode;
        environment->glow_hdr_bleed_threshold = p_hdr_bleed_threshold;
        environment->glow_hdr_bleed_scale = p_hdr_bleed_scale;
        environment->glow_hdr_luminance_cap = p_hdr_luminance_cap;
        environment->glow_bicubic_upscale = p_bicubic_upscale;
        environment->glow_high_quality = p_high_quality;
    }
}

void RasterizerSceneXbox360::environment_set_fog(RID p_env, bool p_enable, float p_begin,
        float p_end, RID p_gradient_texture) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->fog_enabled = p_enable;
        environment->fog_depth_enabled = p_enable;
        environment->fog_depth_begin = p_begin;
        environment->fog_depth_end = p_end;
    }
    /* Godot 3.5.3 GLES3 treats this legacy gradient overload as a no-op. */
    (void)p_gradient_texture;
}

void RasterizerSceneXbox360::environment_set_ssr(RID p_env, bool p_enable, int p_max_steps,
        float p_fade_int, float p_fade_out, float p_depth_tolerance, bool p_roughness) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (!environment) return;
    environment->ssr_enabled = p_enable;
    environment->ssr_max_steps = p_max_steps;
    environment->ssr_fade_in = p_fade_int;
    environment->ssr_fade_out = p_fade_out;
    environment->ssr_depth_tolerance = p_depth_tolerance;
    environment->ssr_roughness = p_roughness;
}

void RasterizerSceneXbox360::environment_set_ssao(RID p_env, bool p_enable, float p_radius,
        float p_intensity, float p_radius2, float p_intensity2, float p_bias, float p_light_affect,
        float p_ao_channel_affect, const Color &p_color, VS::EnvironmentSSAOQuality p_quality,
        VS::EnvironmentSSAOBlur p_blur, float p_bilateral_sharpness) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->ssao_enabled = p_enable;
        environment->ssao_radius = p_radius;
        environment->ssao_intensity = p_intensity;
        environment->ssao_radius2 = p_radius2;
        environment->ssao_intensity2 = p_intensity2;
        environment->ssao_bias = p_bias;
        environment->ssao_light_affect = p_light_affect;
        environment->ssao_ao_channel_affect = p_ao_channel_affect;
        environment->ssao_color = p_color;
        environment->ssao_quality = (int)p_quality;
        environment->ssao_blur = (int)p_blur;
        environment->ssao_bilateral_sharpness = p_bilateral_sharpness;
    }
}

void RasterizerSceneXbox360::environment_set_tonemap(RID p_env, VS::EnvironmentToneMapper p_tone_mapper,
        float p_exposure, float p_white, bool p_auto_exposure, float p_min_luminance,
        float p_max_luminance, float p_auto_exp_speed, float p_auto_exp_scale) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->tonemap_mode = (int)p_tone_mapper;
        environment->tonemap_exposure = p_exposure > 0.0f ? p_exposure : 1.0f;
        environment->tonemap_white = p_white > 0.0f ? p_white : 1.0f;
    }
    if (environment) {
        environment->tonemap_auto_exposure = p_auto_exposure;
        environment->tonemap_auto_exposure_min = p_min_luminance;
        environment->tonemap_auto_exposure_max = p_max_luminance;
        environment->tonemap_auto_exposure_speed = p_auto_exp_speed;
        environment->tonemap_auto_exposure_grey = p_auto_exp_scale;
        if (!p_auto_exposure) environment->tonemap_auto_exposure_initialized = false;
    }
}

void RasterizerSceneXbox360::environment_set_adjustment(RID p_env, bool p_enable, float p_brightness,
        float p_contrast, float p_saturation, RID p_ramp) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->adjustment_enabled = p_enable;
        environment->adjustment_brightness = p_brightness;
        environment->adjustment_contrast = p_contrast;
        environment->adjustment_saturation = p_saturation;
    }
    if (p_ramp.is_valid())
        report_unsupported_environment_effect(UNSUPPORTED_ENV_ADJUSTMENT, "color-adjustment gradient ramps");
}

void RasterizerSceneXbox360::environment_set_fog(RID p_env, bool p_enable, const Color &p_color,
        const Color &p_sun_color, float p_sun_amount) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->fog_enabled = p_enable;
        environment->fog_color = p_color;
        environment->fog_sun_color = p_sun_color;
        environment->fog_sun_amount = CLAMP(p_sun_amount, 0.0f, 1.0f);
        if (p_enable && !environment->fog_depth_enabled)
            report_unsupported_environment_effect(UNSUPPORTED_ENV_FOG, "fog without depth fog");
    }
}

void RasterizerSceneXbox360::environment_set_fog_depth(RID p_env, bool p_enable, float p_depth_begin,
        float p_depth_end, float p_depth_curve, bool p_transmit, float p_transmit_curve) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->fog_depth_enabled = p_enable;
        environment->fog_depth_begin = p_depth_begin;
        environment->fog_depth_end = p_depth_end;
        environment->fog_depth_curve = p_depth_curve;
        environment->fog_transmit_enabled = p_transmit;
        environment->fog_transmit_curve = p_transmit_curve;
    }
}

void RasterizerSceneXbox360::environment_set_fog_height(RID p_env, bool p_enable, float p_min_height,
        float p_max_height, float p_height_curve) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    if (environment) {
        environment->fog_height_enabled = p_enable;
        environment->fog_height_min = p_min_height;
        environment->fog_height_max = p_max_height;
        environment->fog_height_curve = p_height_curve;
    }
}

void RasterizerSceneXbox360::environment_set_background(RID p_env, VS::EnvironmentBG p_bg) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    ERR_FAIL_NULL(environment);
    environment->background = p_bg;
}

void RasterizerSceneXbox360::environment_set_bg_color(RID p_env, const Color &p_color) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    ERR_FAIL_NULL(environment);
    environment->background_color = p_color;
}

void RasterizerSceneXbox360::environment_set_bg_energy(RID p_env, float p_energy) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    ERR_FAIL_NULL(environment);
    environment->background_energy = MAX(0.0f, p_energy);
}

void RasterizerSceneXbox360::environment_set_ambient_light(RID p_env, const Color &p_color,
        float p_energy, float p_sky_contribution) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    ERR_FAIL_NULL(environment);
    environment->ambient_color = p_color;
    environment->ambient_energy = MAX(0.0f, p_energy);
    environment->ambient_sky_contribution = p_sky_contribution;
}

void RasterizerSceneXbox360::set_debug_draw_mode(VS::ViewportDebugDraw p_debug_draw) {
    if (p_debug_draw != VS::VIEWPORT_DEBUG_DRAW_DISABLED) {
        if (gpu_backend) gpu_backend->mark_unsupported();
        report_unsupported_environment_effect(UNSUPPORTED_ENV_DEBUG_DRAW, "viewport debug draw modes");
    }
}

bool RasterizerSceneXbox360::is_environment(RID p_env) {
    return environment_owner.owns(p_env);
}

VS::EnvironmentBG RasterizerSceneXbox360::environment_get_background(RID p_env) {
    EnvironmentData *environment = environment_owner.getornull(p_env);
    return environment ? environment->background : VS::ENV_BG_CLEAR_COLOR;
}

void RasterizerSceneXbox360::render_mesh_instance(InstanceBase *instance, RID mesh,
        const Transform &object_transform, const Color &instance_color,
        const Transform &view_transform, const CameraMatrix &projection,
        bool perspective_correct, const Color &ambient, const Vector<RenderLight> &lights,
        RID forced_material, int forced_surface, int material_pass,
        bool material_overlay_pass, const RID *material_history) {
    if (!instance || !instance->visible || !mesh.is_valid() ||
            !VisualServer::get_singleton()) return;
    if (gpu_backend && (material_pass > 0 || material_overlay_pass)) {
        gpu_backend->mark_unsupported();
    }
    VisualServer *visual_server = VisualServer::get_singleton();
    const int surface_count = visual_server->mesh_get_surface_count(mesh);
    if (surface_count <= 0) return;

    const Transform model_view = view_transform * object_transform;
    /* Normals transform by the inverse transpose of the complete model-view
     * basis. Applying the camera basis directly is incorrect under rotated or
     * non-uniformly scaled meshes. */
    Basis normal_basis;
    bool normal_basis_ready = false;
    const float near_distance = MAX(0.001f, (float)projection.get_z_near());
    const float far_distance = MAX(near_distance + 0.001f, (float)projection.get_z_far());
    const Color default_color(1.0f, 1.0f, 1.0f, 1.0f);
    RID pass_history[XBOX360_MAX_MATERIAL_PASSES];
    int pass_history_count = 0;
    if (material_history && material_pass > 0) {
        pass_history_count = MIN(material_pass, XBOX360_MAX_MATERIAL_PASSES);
        for (int i = 0; i < pass_history_count; ++i) pass_history[i] = material_history[i];
    }

    for (int surface = 0; surface < surface_count; ++surface) {
        if (forced_surface >= 0 && surface != forced_surface) continue;
        const VS::PrimitiveType primitive = visual_server->mesh_surface_get_primitive_type(mesh, surface);
        if (primitive != VS::PRIMITIVE_TRIANGLES && primitive != VS::PRIMITIVE_TRIANGLE_STRIP &&
                primitive != VS::PRIMITIVE_TRIANGLE_FAN) {
            if (!unsupported_mesh_topology_logged) {
                unsupported_mesh_topology_logged = true;
                xsdk_log_write("godot 3D: point and line mesh primitive topologies are unsupported");
            }
            continue;
        }

        Array arrays = visual_server->mesh_surface_get_arrays(mesh, surface);
        if (arrays.size() < VS::ARRAY_MAX) continue;
        PoolVector<Vector3> vertices = arrays[VS::ARRAY_VERTEX];
        if (vertices.size() < 3) continue;
        PoolVector<Vector3> normals = arrays[VS::ARRAY_NORMAL];
        PoolRealArray tangent_values = arrays[VS::ARRAY_TANGENT];
        PoolVector<int> bone_indices = arrays[VS::ARRAY_BONES];
        PoolRealArray bone_weights = arrays[VS::ARRAY_WEIGHTS];
        PoolVector<Color> colors = arrays[VS::ARRAY_COLOR];
        PoolVector<Vector2> uvs = arrays[VS::ARRAY_TEX_UV];
        PoolVector<int> indices = arrays[VS::ARRAY_INDEX];
        const int vertex_count = vertices.size();
        const bool has_normals = normals.size() == vertex_count;
        const bool has_tangents = vertex_count > 0 && tangent_values.size() == vertex_count * 4;
        const bool skinning_requested = bone_indices.size() > 0 || bone_weights.size() > 0;
        const bool skinning_arrays_valid = bone_indices.size() == vertex_count * 4 &&
                bone_weights.size() == vertex_count * 4;
        const int skeleton_bone_count = storage && instance->skeleton.is_valid() ?
                storage->skeleton_get_bone_count(instance->skeleton) : 0;
        const bool use_skinning = skinning_requested && skinning_arrays_valid && skeleton_bone_count > 0;
        if (skinning_requested && !use_skinning && !unsupported_skinning_logged) {
            unsupported_skinning_logged = true;
            xsdk_log_write("godot 3D: skeletal skinning skipped because the mesh bone/weight arrays or attached skeleton are incomplete");
        }
        const bool has_colors = colors.size() == vertex_count;
        const bool has_uvs = uvs.size() == vertex_count;
        Color surface_albedo(1.0f, 1.0f, 1.0f, 1.0f);
        /* VisualServerScene stores MeshInstance surface overrides on the
         * InstanceBase, not on the mesh resource. Resolve the same precedence
         * as Godot: instance-wide override, per-instance surface material,
         * then a material attached directly to the mesh surface. */
        RID surface_material = instance->material_override;
        if (!surface_material.is_valid() && surface < instance->materials.size()) {
            surface_material = instance->materials[surface];
        }
        if (!surface_material.is_valid() && storage) {
            surface_material = storage->mesh_surface_get_material(mesh, surface);
        }
        /* Material overlays and next passes re-enter with an explicit material
         * for one surface; the regular runtime resolution above is unchanged. */
        if (forced_material.is_valid()) surface_material = forced_material;
        if (surface_material.is_valid()) {
            bool is_cycle = false;
            for (int history = 0; history < pass_history_count; ++history) {
                if (pass_history[history] == surface_material) is_cycle = true;
            }
            if (is_cycle) {
                if (!unsupported_material_chain_logged) {
                    unsupported_material_chain_logged = true;
                    xsdk_log_write("godot 3D: cyclic material next_pass reference skipped");
                }
                continue;
            }
        }
        const int material_cull_mode = storage ?
                storage->material_get_cull_mode(surface_material) : XBOX360_MATERIAL_CULL_BACK;
        RID albedo_texture;
        RID normal_texture;
        float normal_scale = 1.0f;
        bool surface_transparent = false;
        bool use_alpha_scissor = false;
        float alpha_scissor_threshold = 0.5f;
        bool emission_enabled = false;
        Color emission(0.0f, 0.0f, 0.0f, 1.0f);
        float emission_energy = 1.0f;
        int emission_operator = XBOX360_EMISSION_ADD;
        float material_specular = 0.5f;
        float material_roughness = 1.0f;
        float material_metallic = 0.0f;
        bool material_unshaded = false;
        if (surface_material.is_valid() && storage) {
            const RID shader = storage->material_get_shader(surface_material);
            if (shader.is_valid() && !storage->shader_get_code(shader).empty()) {
                if (gpu_backend) gpu_backend->mark_unsupported();
                if (!unsupported_material_shader_logged) {
                    unsupported_material_shader_logged = true;
                    xsdk_log_write("godot 3D: spatial shader source is retained for cull metadata, but shader compilation/execution is unsupported");
                }
            }
            const Variant albedo = storage->material_get_param(surface_material, StringName("albedo"));
            if (albedo.get_type() == Variant::COLOR) surface_albedo = albedo;
            const Variant texture = storage->material_get_param(surface_material, StringName("texture_albedo"));
            if (texture.get_type() == Variant::_RID) albedo_texture = texture;
            const Variant normal_map = storage->material_get_param(surface_material, StringName("texture_normal"));
            if (normal_map.get_type() == Variant::_RID) normal_texture = normal_map;
            const Variant normal_scale_value = storage->material_get_param(surface_material, StringName("normal_scale"));
            if (normal_scale_value.get_type() == Variant::REAL) normal_scale = (float)normal_scale_value;
            const Variant transparent = storage->material_get_param(surface_material, StringName("flags_transparent"));
            if (transparent.get_type() == Variant::BOOL) surface_transparent = (bool)transparent;
            const Variant scissor = storage->material_get_param(surface_material, StringName("params_use_alpha_scissor"));
            if (scissor.get_type() == Variant::BOOL) use_alpha_scissor = (bool)scissor;
            const Variant threshold = storage->material_get_param(surface_material, StringName("params_alpha_scissor_threshold"));
            if (threshold.get_type() == Variant::REAL) alpha_scissor_threshold = (float)threshold;
            const Variant emission_flag = storage->material_get_param(surface_material, StringName("emission_enabled"));
            if (emission_flag.get_type() == Variant::BOOL) emission_enabled = (bool)emission_flag;
            const Variant emission_color = storage->material_get_param(surface_material, StringName("emission"));
            if (emission_color.get_type() == Variant::COLOR) emission = (Color)emission_color;
            const Variant emission_energy_value = storage->material_get_param(surface_material, StringName("emission_energy"));
            if (emission_energy_value.get_type() == Variant::REAL) emission_energy = (float)emission_energy_value;
            const Variant emission_operator_value = storage->material_get_param(surface_material, StringName("emission_operator"));
            if (emission_operator_value.get_type() == Variant::INT) emission_operator = (int)emission_operator_value;
            const Variant specular_value = storage->material_get_param(surface_material, StringName("params_specular"));
            if (specular_value.get_type() == Variant::REAL) material_specular = (float)specular_value;
            const Variant roughness_value = storage->material_get_param(surface_material, StringName("roughness"));
            if (roughness_value.get_type() == Variant::REAL) material_roughness = (float)roughness_value;
            const Variant metallic_value = storage->material_get_param(surface_material, StringName("metallic"));
            if (metallic_value.get_type() == Variant::REAL) material_metallic = (float)metallic_value;
            const Variant unshaded_value = storage->material_get_param(surface_material, StringName("flags_unshaded"));
            if (unshaded_value.get_type() == Variant::BOOL) material_unshaded = (bool)unshaded_value;
        }
        surface_albedo *= instance_color;
        if (has_normals && !material_unshaded && !normal_basis_ready) {
            normal_basis = model_view.basis.inverse().transposed();
            normal_basis_ready = true;
        }
        if (alpha_scissor_threshold < 0.0f) alpha_scissor_threshold = 0.0f;
        if (alpha_scissor_threshold > 1.0f) alpha_scissor_threshold = 1.0f;
        material_specular = CLAMP(material_specular, 0.0f, 1.0f);
        material_roughness = CLAMP(material_roughness, 0.0f, 1.0f);
        material_metallic = CLAMP(material_metallic, 0.0f, 1.0f);
        emission_energy = MAX(0.0f, emission_energy);
        normal_scale = CLAMP(normal_scale, 0.0f, 1.0f);
        const bool normal_map_requested = normal_texture.is_valid();
        /* Godot's unshaded SpatialMaterial ignores normal maps. Do not let an
         * inactive normal texture force the otherwise supported Xenos frame
         * onto the CPU fallback. */
        const bool normal_map_active = normal_map_requested && !material_unshaded;
        const bool normal_map_attributes_valid = has_normals && has_tangents && has_uvs;
        const bool need_normal_attributes = has_normals && !material_unshaded;
        const bool need_tangent_attributes = normal_map_active && normal_map_attributes_valid;
        if (gpu_backend && (normal_map_active || use_alpha_scissor || surface_transparent)) {
            gpu_backend->mark_unsupported();
        }
        if (normal_map_active && !normal_map_attributes_valid && !unsupported_tangent_logged) {
            unsupported_tangent_logged = true;
            xsdk_log_write("godot 3D: normal map skipped because the surface has no complete normal, tangent and UV vertex data");
        }
        PoolRealArray::Read tangent_read = tangent_values.read();
        TextureCacheEntry *normal_texture_entry = normal_map_active && normal_map_attributes_valid ?
                get_texture_cache(normal_texture) : NULL;
        Xbox360TextureSamplingView<TextureCacheEntry> normal_texture_sampling;
        if (normal_texture_entry) {
            normal_texture_sampling.reset(*normal_texture_entry);
            normal_texture_sampling.sampling.srgb_to_linear = false;
        }

        TextureCacheEntry *texture_entry = has_uvs ? get_texture_cache(albedo_texture) : NULL;
        Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling;
        const bool use_texture = texture_entry != NULL;
        if (use_texture) texture_sampling.reset(*texture_entry);
        const uint8_t *texture_pixels = use_texture ? texture_sampling.read.ptr() : NULL;
        const int texture_width = use_texture ? texture_entry->width : 0;
        const int texture_height = use_texture ? texture_entry->height : 0;
        const bool texture_repeat = use_texture ? texture_entry->repeat : true;
        const bool texture_filter = use_texture && texture_entry->filter;
        const bool texture_mirrored_repeat = use_texture && texture_entry->mirrored_repeat;
        const bool texture_has_alpha = use_texture && texture_entry->has_alpha;
        if (gpu_backend && use_texture) gpu_backend->mark_unsupported();

        const int element_count = indices.size() > 0 ? indices.size() : vertex_count;
        PoolVector<Vector3>::Read vertex_read = vertices.read();
        PoolVector<Vector3>::Read normal_read = normals.read();
        PoolVector<int>::Read bone_index_read = bone_indices.read();
        PoolRealArray::Read bone_weight_read = bone_weights.read();
        Vector<Transform> skeleton_bone_transforms;
        if (use_skinning) {
            skeleton_bone_transforms.resize(skeleton_bone_count);
            for (int bone = 0; bone < skeleton_bone_count; ++bone) {
                skeleton_bone_transforms.write[bone] =
                        storage->skeleton_bone_get_transform(instance->skeleton, bone);
            }
        }
        PoolVector<Color>::Read color_read = colors.read();
        PoolVector<Vector2>::Read uv_read = uvs.read();
        PoolVector<int>::Read index_read = indices.read();

        /* Blend shapes use Godot's signed additive vertex path: the base mesh
         * gets the normalized/relative base weight, then each active shape is
         * added with its weight. Shape arrays hold absolute attribute values,
         * like the pinned GLES3 transform-feedback blend-shader path. */
        struct Xbox360BlendShapeReads {
            int shape_index;
            PoolVector<Vector3>::Read vertices;
            PoolVector<Vector3>::Read normals;
            PoolRealArray::Read tangents;
            PoolVector<Color>::Read colors;
            PoolVector<Vector2>::Read uvs;
            bool has_normals;
            bool has_tangents;
            bool has_colors;
            bool has_uvs;
            Xbox360BlendShapeReads() : shape_index(0), has_normals(false),
                    has_tangents(false), has_colors(false), has_uvs(false) {}
        };
        Vector<Xbox360BlendShapeReads> blend_shapes;
        const int requested_blend_shape_count = storage ?
                MIN(instance->blend_values.size(), storage->mesh_get_blend_shape_count(mesh)) : 0;
        const bool blend_shape_normalized = !storage ||
                storage->mesh_get_blend_shape_mode(mesh) == VS::BLEND_SHAPE_MODE_NORMALIZED;
        PoolRealArray::Read blend_weight_read = instance->blend_values.read();
        if (requested_blend_shape_count > 0 && instance->blend_values.size() > 0) {
            const Array blend_shape_arrays =
                    visual_server->mesh_surface_get_blend_shape_arrays(mesh, surface);
            const int available_shapes = MIN(requested_blend_shape_count,
                    blend_shape_arrays.size());
            for (int shape_index = 0; shape_index < available_shapes; ++shape_index) {
                const Array shape_arrays = blend_shape_arrays[shape_index];
                if (shape_arrays.size() < VS::ARRAY_MAX) continue;
                PoolVector<Vector3> shape_vertices = shape_arrays[VS::ARRAY_VERTEX];
                if (shape_vertices.size() != vertex_count) continue;
                Xbox360BlendShapeReads shape_data;
                shape_data.shape_index = shape_index;
                shape_data.vertices = shape_vertices.read();
                PoolVector<Vector3> shape_normals = shape_arrays[VS::ARRAY_NORMAL];
                if (shape_normals.size() == vertex_count) {
                    shape_data.normals = shape_normals.read();
                    shape_data.has_normals = true;
                }
                PoolRealArray shape_tangents = shape_arrays[VS::ARRAY_TANGENT];
                if (shape_tangents.size() == vertex_count * 4) {
                    shape_data.tangents = shape_tangents.read();
                    shape_data.has_tangents = true;
                }
                PoolVector<Color> shape_colors = shape_arrays[VS::ARRAY_COLOR];
                if (shape_colors.size() == vertex_count) {
                    shape_data.colors = shape_colors.read();
                    shape_data.has_colors = true;
                }
                PoolVector<Vector2> shape_uvs = shape_arrays[VS::ARRAY_TEX_UV];
                if (shape_uvs.size() == vertex_count) {
                    shape_data.uvs = shape_uvs.read();
                    shape_data.has_uvs = true;
                }
                blend_shapes.push_back(shape_data);
            }
        }
        const int used_blend_weight_count = instance->blend_values.size() > 0 ?
                MIN(requested_blend_shape_count, instance->blend_values.size()) : 0;
        const float blend_shape_base_weight = blend_shapes.size() > 0 ?
                xbox360_blend_shape_base_weight(blend_weight_read.ptr(), used_blend_weight_count,
                        blend_shape_normalized ? XBOX360_BLEND_SHAPE_NORMALIZED :
                        XBOX360_BLEND_SHAPE_RELATIVE) : 1.0f;

        /* Indexed meshes commonly reuse each vertex across several triangles.
         * Transforming and lighting those vertices in the inner triangle loop
         * repeated matrix multiplies and every light evaluation per index.
         * Cache the results lazily once per used vertex for this surface. */
        Vector<Vector3> cached_view_positions;
        Vector<Vector3> cached_projected_positions;
        Vector<Color> cached_lit_colors;
        Vector<Color> cached_local_colors;
        Vector<Vector2> cached_local_uvs;
        Vector<uint8_t> vertex_ready;
        cached_view_positions.resize(vertex_count);
        const bool cache_projected_vertices = indices.size() > 0 ||
                primitive == VS::PRIMITIVE_TRIANGLE_STRIP ||
                primitive == VS::PRIMITIVE_TRIANGLE_FAN;
        /* Static indexed meshes can be culled before their vertex lighting.
         * Skinning and blend-shape paths keep the established ordering. */
        const bool pre_cull_static_vertices = cache_projected_vertices &&
                !use_skinning && blend_shapes.size() == 0;
        if (cache_projected_vertices) cached_projected_positions.resize(vertex_count);
        Vector<uint8_t> position_ready;
        if (pre_cull_static_vertices) {
            position_ready.resize(vertex_count);
            for (int vertex = 0; vertex < vertex_count; ++vertex)
                position_ready.write[vertex] = 0;
        }
        cached_local_colors.resize(vertex_count);
        cached_local_uvs.resize(vertex_count);
        vertex_ready.resize(vertex_count);
        for (int vertex = 0; vertex < vertex_count; ++vertex) vertex_ready.write[vertex] = 0;
        if (has_normals && !material_unshaded) cached_lit_colors.resize(vertex_count);
        const float model_view_handedness = need_tangent_attributes ?
                (model_view.basis.determinant() < 0.0f ? -1.0f : 1.0f) : 1.0f;
        const auto prepare_vertex = [&](int vertex) {
            if (vertex_ready[vertex] & 1u) return;
            Vector3 local_position = vertex_read[vertex];
            /* Unshaded surfaces never consume normals or tangents. Do not
             * read/copy those arrays for flat materials; lit and normal-mapped
             * materials keep their original attribute path. */
            Vector3 local_normal = need_normal_attributes ? normal_read[vertex] : Vector3();
            Vector3 local_tangent = need_tangent_attributes ?
                    Vector3(tangent_read[vertex * 4], tangent_read[vertex * 4 + 1],
                            tangent_read[vertex * 4 + 2]) : Vector3();
            float tangent_handedness = need_tangent_attributes ?
                    (float)tangent_read[vertex * 4 + 3] : 1.0f;
            Color local_color = has_colors ? color_read[vertex] : default_color;
            Vector2 local_uv = has_uvs ? uv_read[vertex] : Vector2();
            if (blend_shapes.size() > 0) {
                const Color base_color = has_colors ? color_read[vertex] : default_color;
                local_position = vertex_read[vertex] * blend_shape_base_weight;
                if (need_normal_attributes)
                    local_normal = normal_read[vertex] * blend_shape_base_weight;
                if (need_tangent_attributes) {
                    local_tangent = Vector3(tangent_read[vertex * 4],
                            tangent_read[vertex * 4 + 1], tangent_read[vertex * 4 + 2]) *
                            blend_shape_base_weight;
                }
                local_color = Color(base_color.r * blend_shape_base_weight,
                        base_color.g * blend_shape_base_weight,
                        base_color.b * blend_shape_base_weight,
                        base_color.a * blend_shape_base_weight);
                local_uv = local_uv * blend_shape_base_weight;
                for (int shape_index = 0; shape_index < blend_shapes.size(); ++shape_index) {
                    const Xbox360BlendShapeReads &shape = blend_shapes[shape_index];
                    const float weight = blend_weight_read[shape.shape_index];
                    if (!(weight != 0.0f) || weight != weight) continue;
                    local_position += shape.vertices[vertex] * weight;
                    if (need_normal_attributes) {
                        local_normal += (shape.has_normals ? shape.normals[vertex] :
                                normal_read[vertex]) * weight;
                    }
                    if (need_tangent_attributes) {
                        if (shape.has_tangents) {
                            local_tangent += Vector3(shape.tangents[vertex * 4],
                                    shape.tangents[vertex * 4 + 1],
                                    shape.tangents[vertex * 4 + 2]) * weight;
                            tangent_handedness = shape.tangents[vertex * 4 + 3];
                        } else {
                            local_tangent += Vector3(tangent_read[vertex * 4],
                                    tangent_read[vertex * 4 + 1],
                                    tangent_read[vertex * 4 + 2]) * weight;
                        }
                    }
                    if (has_colors) {
                        const Color shape_color = shape.has_colors ? shape.colors[vertex] :
                                color_read[vertex];
                        local_color = Color(local_color.r + shape_color.r * weight,
                                local_color.g + shape_color.g * weight,
                                local_color.b + shape_color.b * weight,
                                local_color.a + shape_color.a * weight);
                    }
                    if (has_uvs) {
                        local_uv += (shape.has_uvs ? shape.uvs[vertex] : uv_read[vertex]) * weight;
                    }
                }
            }
            cached_local_colors.write[vertex] = local_color;
            cached_local_uvs.write[vertex] = local_uv;
            if (use_skinning) {
                Basis skin_basis{Vector3(), Vector3(), Vector3()};
                Vector3 skin_origin;
                float used_weight = 0.0f;
                for (int influence = 0; influence < 4; ++influence) {
                    const int index = bone_index_read[vertex * 4 + influence];
                    const float weight = (float)bone_weight_read[vertex * 4 + influence];
                    if (!(weight > 0.0f) || weight != weight ||
                            index < 0 || index >= skeleton_bone_count) {
                        continue;
                    }
                    const Transform &bone = skeleton_bone_transforms[index];
                    skin_basis += bone.basis * weight;
                    skin_origin += bone.origin * weight;
                    used_weight += weight;
                }
                if (used_weight > 1.0e-6f) {
                    local_position = skin_basis.xform(local_position) + skin_origin;
                    if (need_normal_attributes || need_tangent_attributes) {
                        const float determinant = skin_basis.determinant();
                        if (need_normal_attributes) {
                            const Basis skin_normal_basis = fabsf(determinant) > 1.0e-8f ?
                                    skin_basis.inverse().transposed() : skin_basis;
                            local_normal = skin_normal_basis.xform(local_normal).normalized();
                        }
                        if (need_tangent_attributes) {
                            local_tangent = skin_basis.xform(local_tangent);
                            if (determinant < 0.0f) tangent_handedness = -tangent_handedness;
                        }
                    }
                }
            }
            const Vector3 view_position = pre_cull_static_vertices && position_ready[vertex] ?
                    cached_view_positions[vertex] : model_view.xform(local_position);
            cached_view_positions.write[vertex] = view_position;
            if (pre_cull_static_vertices) position_ready.write[vertex] = 1u;
            if (has_normals && !material_unshaded) {
                const Color base_color = surface_albedo * local_color;
                Vector3 transformed_normal = normal_basis.xform(local_normal).normalized();
                if (normal_texture_entry) {
                    const Vector2 uv = local_uv;
                    const uint32_t packed_sample = xbox360_sample_texture_rgba8(
                            normal_texture_sampling.sampling, uv.x, uv.y, 0.0f);
                    const float normal_sample[3] = {
                        (float)((packed_sample >> 16) & 255u) / 255.0f,
                        (float)((packed_sample >> 8) & 255u) / 255.0f,
                        (float)(packed_sample & 255u) / 255.0f
                    };
                    const float normal_vector[3] = {
                        transformed_normal.x, transformed_normal.y, transformed_normal.z
                    };
                    const Vector3 tangent_view = model_view.basis.xform(local_tangent);
                    const float tangent_vector[3] = {
                        tangent_view.x, tangent_view.y, tangent_view.z
                    };
                    float mapped_normal[3];
                    xbox360_apply_tangent_space_normal_map(normal_vector, tangent_vector,
                            tangent_handedness * model_view_handedness,
                            normal_sample, normal_scale, mapped_normal);
                    transformed_normal = Vector3(mapped_normal[0], mapped_normal[1], mapped_normal[2]);
                }
                cached_lit_colors.write[vertex] = xbox360_shade_vertex(base_color,
                        transformed_normal, view_position, ambient, lights, instance->layer_mask,
                        emission_enabled, emission, emission_energy, emission_operator,
                        material_specular, material_roughness, material_metallic, false);
            }
            vertex_ready.write[vertex] |= 1u;
        };

        const int first_triangle = primitive == VS::PRIMITIVE_TRIANGLES ? 0 : 2;
        for (int element = first_triangle; element < element_count; ++element) {
            int ia = 0;
            int ib = 0;
            int ic = 0;
            if (primitive == VS::PRIMITIVE_TRIANGLES) {
                if (element % 3 != 0 || element + 2 >= element_count) continue;
                const int base = element;
                const int i0 = indices.size() > 0 ? index_read[base] : base;
                const int i1 = indices.size() > 0 ? index_read[base + 1] : base + 1;
                const int i2 = indices.size() > 0 ? index_read[base + 2] : base + 2;
                ia = i0; ib = i1; ic = i2;
                element += 2;
            } else if (primitive == VS::PRIMITIVE_TRIANGLE_STRIP) {
                const int i0 = indices.size() > 0 ? index_read[element - 2] : element - 2;
                const int i1 = indices.size() > 0 ? index_read[element - 1] : element - 1;
                const int i2 = indices.size() > 0 ? index_read[element] : element;
                if ((element & 1) == 0) { ia = i0; ib = i1; ic = i2; }
                else { ia = i0; ib = i2; ic = i1; }
            } else {
                const int i0 = indices.size() > 0 ? index_read[0] : 0;
                const int i1 = indices.size() > 0 ? index_read[element - 1] : element - 1;
                const int i2 = indices.size() > 0 ? index_read[element] : element;
                ia = i0; ib = i1; ic = i2;
            }
            if (ia < 0 || ib < 0 || ic < 0 || ia >= vertex_count || ib >= vertex_count || ic >= vertex_count) continue;

            if (pre_cull_static_vertices) {
                const auto get_static_view_position = [&](int vertex) -> Vector3 {
                    if (!position_ready[vertex]) {
                        cached_view_positions.write[vertex] =
                                model_view.xform(vertex_read[vertex]);
                        position_ready.write[vertex] = 1u;
                    }
                    return cached_view_positions[vertex];
                };
                const Vector3 pre_a = get_static_view_position(ia);
                const Vector3 pre_b = get_static_view_position(ib);
                const Vector3 pre_c = get_static_view_position(ic);
                const float pre_depth_a = -pre_a.z;
                const float pre_depth_b = -pre_b.z;
                const float pre_depth_c = -pre_c.z;
                const bool pre_depths_finite = pre_depth_a == pre_depth_a &&
                        pre_depth_b == pre_depth_b && pre_depth_c == pre_depth_c &&
                        fabsf(pre_depth_a) <= FLT_MAX && fabsf(pre_depth_b) <= FLT_MAX &&
                        fabsf(pre_depth_c) <= FLT_MAX;
                if (pre_depths_finite &&
                        ((pre_depth_a < near_distance && pre_depth_b < near_distance &&
                          pre_depth_c < near_distance) ||
                         (pre_depth_a > far_distance && pre_depth_b > far_distance &&
                          pre_depth_c > far_distance))) {
                    continue;
                }
                /* Only cull before lighting if this triangle does not cross a
                 * clip plane. Otherwise clipping may change the polygon fan and
                 * the original screen-space cull remains authoritative. */
                const bool pre_depths_inside = pre_depths_finite &&
                        pre_depth_a >= near_distance && pre_depth_a <= far_distance &&
                        pre_depth_b >= near_distance && pre_depth_b <= far_distance &&
                        pre_depth_c >= near_distance && pre_depth_c <= far_distance;
                if (pre_depths_inside) {
                    const int source_vertices[3] = { ia, ib, ic };
                    Vector3 projected[3];
                    bool projection_valid = true;
                    for (int vertex = 0; vertex < 3; ++vertex) {
                        const int source_vertex = source_vertices[vertex];
                        if ((vertex_ready[source_vertex] & 2u) == 0u) {
                            cached_projected_positions.write[source_vertex] =
                                    projection.xform(cached_view_positions[source_vertex]);
                            /* The later clipped-triangle projection path uses
                             * the same cache/flag. Mark it here so every
                             * surviving indexed vertex is projected once, not
                             * once for pre-cull and again for rasterization. */
                            vertex_ready.write[source_vertex] |= 2u;
                        }
                        projected[vertex] = cached_projected_positions[source_vertex];
                        if (!(projected[vertex].x == projected[vertex].x) ||
                                !(projected[vertex].y == projected[vertex].y) ||
                                !(projected[vertex].z == projected[vertex].z)) {
                            projection_valid = false;
                            break;
                        }
                    }
                    if (projection_valid) {
                        const double x0 = (projected[0].x * 0.5 + 0.5) * (double)width;
                        const double y0 = (0.5 - projected[0].y * 0.5) * (double)height;
                        const double x1 = (projected[1].x * 0.5 + 0.5) * (double)width;
                        const double y1 = (0.5 - projected[1].y * 0.5) * (double)height;
                        const double x2 = (projected[2].x * 0.5 + 0.5) * (double)width;
                        const double y2 = (0.5 - projected[2].y * 0.5) * (double)height;
                        const double pre_screen_area = (x1 - x0) * (y2 - y0) -
                                (y1 - y0) * (x2 - x0);
                        if (xbox360_software_3d_should_cull(pre_screen_area, material_cull_mode))
                            continue;
                    }
                }
            }

            prepare_vertex(ia);
            prepare_vertex(ib);
            prepare_vertex(ic);
            const Vector3 view_a = cached_view_positions[ia];
            const Vector3 view_b = cached_view_positions[ib];
            const Vector3 view_c = cached_view_positions[ic];
            Vector3 face_normal(0.0f, 0.0f, 0.0f);
            if (!has_normals && !material_unshaded) {
                face_normal = (view_b - view_a).cross(view_c - view_a);
                if (face_normal.length_squared() < 1.0e-12f) continue;
                face_normal.normalize();
            }

            const auto shade_triangle_vertex = [&](int vertex, const Vector3 &position) -> Color {
                const Color base_color = surface_albedo * cached_local_colors[vertex];
                if (material_unshaded && !emission_enabled) return base_color;
                if (has_normals && !material_unshaded) return cached_lit_colors[vertex];
                return xbox360_shade_vertex(base_color, face_normal, position, ambient, lights,
                        instance->layer_mask, emission_enabled, emission, emission_energy,
                        emission_operator, material_specular, material_roughness,
                        material_metallic, material_unshaded);
            };
            const Color c0 = shade_triangle_vertex(ia, view_a);
            const Color c1 = shade_triangle_vertex(ib, view_b);
            const Color c2 = shade_triangle_vertex(ic, view_c);

            Xbox360ClipVertex clip_a[8];
            Xbox360ClipVertex clip_b[8];
            clip_a[0].view_position = view_a; clip_a[0].color = c0; clip_a[0].source_vertex = ia;
            clip_a[1].view_position = view_b; clip_a[1].color = c1; clip_a[1].source_vertex = ib;
            clip_a[2].view_position = view_c; clip_a[2].color = c2; clip_a[2].source_vertex = ic;
            clip_a[0].uv = has_uvs ? cached_local_uvs[ia] : Vector2();
            clip_a[1].uv = has_uvs ? cached_local_uvs[ib] : Vector2();
            clip_a[2].uv = has_uvs ? cached_local_uvs[ic] : Vector2();
            const float depth0 = -view_a.z;
            const float depth1 = -view_b.z;
            const float depth2 = -view_c.z;
            const bool finite_depths = depth0 == depth0 && depth1 == depth1 && depth2 == depth2 &&
                    fabsf(depth0) <= FLT_MAX && fabsf(depth1) <= FLT_MAX &&
                    fabsf(depth2) <= FLT_MAX;
            bool need_near_clip = true;
            bool need_far_clip = true;
            if (finite_depths) {
                if ((depth0 < near_distance && depth1 < near_distance && depth2 < near_distance) ||
                        (depth0 > far_distance && depth1 > far_distance && depth2 > far_distance)) {
                    continue;
                }
                need_near_clip = depth0 < near_distance || depth1 < near_distance || depth2 < near_distance;
                need_far_clip = depth0 > far_distance || depth1 > far_distance || depth2 > far_distance;
            }

            Xbox360ClipVertex *clipped_vertices = clip_a;
            int clipped_count = 3;
            if (need_near_clip) {
                clipped_count = xbox360_clip_depth_plane(clip_a, 3, clip_b, near_distance, true);
                clipped_vertices = clip_b;
                if (clipped_count < 3) continue;
            }
            if (need_far_clip) {
                Xbox360ClipVertex *output_vertices = clipped_vertices == clip_a ? clip_b : clip_a;
                clipped_count = xbox360_clip_depth_plane(clipped_vertices, clipped_count,
                        output_vertices, far_distance, false);
                clipped_vertices = output_vertices;
                if (clipped_count < 3) continue;
            }

            for (int fan = 1; fan + 1 < clipped_count; ++fan) {
                const Xbox360ClipVertex *cv[3] = {
                    &clipped_vertices[0], &clipped_vertices[fan], &clipped_vertices[fan + 1]
                };
                Xbox360Software3DVertex screen[3];
                bool valid = true;
                for (int v = 0; v < 3; ++v) {
                    const int source_vertex = cv[v]->source_vertex;
                    Vector3 ndc;
                    if (cache_projected_vertices && source_vertex >= 0 &&
                            source_vertex < vertex_count) {
                        /* vertex_ready uses 1 for prepared and 2 for both
                         * prepared and projected; this avoids a second cache
                         * bitmap and keeps projection lazy until the triangle
                         * survives near/far clipping. */
                        if ((vertex_ready[source_vertex] & 2u) == 0u) {
                            cached_projected_positions.write[source_vertex] =
                                    projection.xform(cv[v]->view_position);
                            vertex_ready.write[source_vertex] |= 2u;
                        }
                        ndc = cached_projected_positions[source_vertex];
                    } else {
                        ndc = projection.xform(cv[v]->view_position);
                    }
                    if (!(ndc.x == ndc.x) || !(ndc.y == ndc.y) || !(ndc.z == ndc.z)) {
                        valid = false;
                        break;
                    }
                    screen[v] = Xbox360Software3DVertex(
                            (ndc.x * 0.5f + 0.5f) * (float)width,
                            (0.5f - ndc.y * 0.5f) * (float)height,
                            -cv[v]->view_position.z,
                            pack_color(cv[v]->color), cv[v]->uv.x, cv[v]->uv.y);
                }
                if (valid) {
                    const double signed_screen_area =
                            ((double)screen[1].x - screen[0].x) * ((double)screen[2].y - screen[0].y) -
                            ((double)screen[1].y - screen[0].y) * ((double)screen[2].x - screen[0].x);
                    if (xbox360_software_3d_should_cull(signed_screen_area, material_cull_mode)) continue;
                    const float alpha_scissor = use_alpha_scissor ? alpha_scissor_threshold : -1.0f;
                    const bool transparent = !use_alpha_scissor &&
                            (surface_transparent || surface_albedo.a < 0.999f || texture_has_alpha ||
                            cv[0]->color.a < 0.999f || cv[1]->color.a < 0.999f || cv[2]->color.a < 0.999f);
                    if (transparent) {
                        if (gpu_backend) gpu_backend->reject_transparent_draw();
                        TransparentTriangle pending;
                        pending.vertices[0] = screen[0];
                        pending.vertices[1] = screen[1];
                        pending.vertices[2] = screen[2];
                        pending.texture = use_texture ? albedo_texture : RID();
                        pending.use_texture = use_texture;
                        pending.texture_repeat = texture_repeat;
                        pending.texture_mirrored_repeat = texture_mirrored_repeat;
                        pending.texture_filter = texture_filter;
                        pending.perspective_correct = perspective_correct;
                        pending.alpha_scissor = alpha_scissor;
                        pending.depth = xbox360_transparent_triangle_depth_key(screen[0].depth,
                                screen[1].depth, screen[2].depth);
                        transparent_triangles.push_back(pending);
                    } else {
                        bool deferred = false;
                        if (gpu_backend && !use_texture && !use_alpha_scissor) {
                            gpu_backend->submit_triangle(screen[0], screen[1], screen[2],
                                    perspective_correct, near_distance, far_distance);
                            /* MSAA resolves in render_scene, so it cannot wait. */
                            if (gpu_backend->will_present() && !renderer.multisampling()) {
                                DeferredTriangle pending;
                                pending.vertices[0] = screen[0];
                                pending.vertices[1] = screen[1];
                                pending.vertices[2] = screen[2];
                                pending.perspective_correct = perspective_correct;
                                if (deferred_triangles.empty()) deferred_renderer = renderer;
                                deferred_triangles.push_back(pending);
                                deferred = true;
                            }
                        }
                        if (!deferred) {
                            renderer.draw_triangle(screen[0], screen[1], screen[2], perspective_correct,
                                    texture_pixels, texture_width, texture_height,
                                    texture_repeat, texture_filter, texture_mirrored_repeat,
                                    alpha_scissor, use_texture ? &texture_sampling.sampling : NULL);
                        }
                    }
                }
            }
        }
        /* Each next_pass chain has at most XBOX360_MAX_MATERIAL_PASSES total
         * passes, including the base material. The history check also stops
         * self and multi-material cycles at their first repeat. */
        const int next_pass_index = xbox360_next_material_pass_index(
                material_pass, XBOX360_MAX_MATERIAL_PASSES);
        if (storage && next_pass_index >= 0) {
            const RID next_pass = storage->material_get_next_pass(surface_material);
            if (next_pass.is_valid()) {
                if (gpu_backend) gpu_backend->mark_unsupported();
                RID child_history[XBOX360_MAX_MATERIAL_PASSES];
                int child_history_count = pass_history_count;
                if (child_history_count < XBOX360_MAX_MATERIAL_PASSES &&
                        surface_material.is_valid()) {
                    child_history[child_history_count++] = surface_material;
                }
                render_mesh_instance(instance, mesh, object_transform, instance_color,
                        view_transform, projection, perspective_correct, ambient, lights,
                        next_pass, surface, next_pass_index, material_overlay_pass,
                        child_history);
            }
        }
    }
    /* material_overlay is an additional pass of the same geometry. It starts
     * its own bounded material chain after the base surface chains finish. */
    if (!material_overlay_pass && material_pass == 0 && forced_surface < 0 &&
            instance->material_overlay.is_valid()) {
        render_mesh_instance(instance, mesh, object_transform, instance_color,
                view_transform, projection, perspective_correct, ambient, lights,
                instance->material_overlay, -1, 0, true, NULL);
    }
}

bool RasterizerSceneXbox360::flush_deferred() {
    const bool background = deferred_background_pixels != 0;
    if (background) {
        /* Only a full-screen frame is deferred, at the current scene size. */
        const size_t count = (size_t)width * (size_t)height;
        for (size_t i = 0; i < count; ++i)
            deferred_background_pixels[i] = deferred_background_color;
        deferred_background_pixels = 0;
    }
    if (deferred_triangles.empty()) return background;
    for (uint32_t i = 0; i < deferred_triangles.size(); ++i) {
        const DeferredTriangle &triangle = deferred_triangles[i];
        deferred_renderer.draw_triangle(triangle.vertices[0], triangle.vertices[1],
                triangle.vertices[2], triangle.perspective_correct);
    }
    deferred_triangles.clear();
    return true;
}

void RasterizerSceneXbox360::render_scene(const Transform &p_cam_transform,
        const CameraMatrix &p_cam_projection, const int p_eye, bool p_cam_ortogonal,
        InstanceBase **p_cull_result, int p_cull_count, RID *p_light_cull_result,
        int p_light_cull_count, RID *p_reflection_probe_cull_result,
        int p_reflection_probe_cull_count, RID p_environment, RID p_shadow_atlas,
        RID p_reflection_atlas, RID p_reflection_probe, int p_reflection_probe_pass) {
    (void)p_eye;
    bool shadow_requested = p_shadow_atlas.is_valid();
    bool gpu_shadow_requested = false;
    if (storage && p_light_cull_result && p_light_cull_count > 0) {
        for (int i = 0; i < p_light_cull_count; ++i) {
            LightInstanceData *light_instance = light_instance_owner.getornull(p_light_cull_result[i]);
            if (light_instance && storage->light_has_shadow(light_instance->light)) {
                shadow_requested = true;
                gpu_shadow_requested = true;
                break;
            }
        }
    }
    if (shadow_requested && !unsupported_shadows_logged) {
        unsupported_shadows_logged = true;
        xsdk_log_write("godot 3D: shadow atlas requested but shadow maps and shadow receiving are unsupported");
    }
    if ((p_reflection_probe_cull_count > 0 || p_reflection_atlas.is_valid() ||
            p_reflection_probe.is_valid() || p_reflection_probe_pass != 0) &&
            !unsupported_reflections_logged) {
        unsupported_reflections_logged = true;
        xsdk_log_write("godot 3D: reflection probes and reflection atlases are unsupported");
    }
    if (!pixels || !depth_buffer || width <= 0 || height <= 0) return;
    const double scene_start_ms = xbox360_monotonic_ms();

    EnvironmentData *environment = environment_owner.getornull(p_environment);

    /* A shadow/reflection atlas can exist on every viewport even when no
     * visible instance uses it. Only an actual caster or active probe forces
     * the software fallback. */
    bool gpu_scene_supported = !transparent_target &&
            xbox360_xenos_sample_count_supported((uint32_t)renderer.get_sample_count()) &&
            !gpu_shadow_requested && p_reflection_probe_cull_count <= 0 &&
            !p_reflection_probe.is_valid() &&
            p_reflection_probe_pass == 0;
    uint32_t gpu_background = gpu_backend ? gpu_backend->get_clear_color() : 0xFF000000u;
    if (environment) {
        gpu_scene_supported = gpu_scene_supported &&
                (environment->background == VS::ENV_BG_CLEAR_COLOR ||
                 environment->background == VS::ENV_BG_COLOR) &&
                !environment->fog_enabled && !environment->glow_enabled &&
                !environment->ssr_enabled && !environment->ssao_enabled &&
                !environment->dof_near_enabled && !environment->dof_far_enabled &&
                environment->tonemap_mode == 0 &&
                fabsf(environment->tonemap_exposure - 1.0f) <= 0.0001f &&
                fabsf(environment->tonemap_white - 1.0f) <= 0.0001f &&
                !environment->tonemap_auto_exposure &&
                !environment->adjustment_enabled &&
                environment->ambient_sky_contribution <= 0.0f;
        if (environment->background == VS::ENV_BG_COLOR) {
            const Color background(environment->background_color.r * environment->background_energy,
                    environment->background_color.g * environment->background_energy,
                    environment->background_color.b * environment->background_energy, 1.0f);
            gpu_background = pack_color(background);
        }
        if (environment->background == VS::ENV_BG_CLEAR_COLOR) {
            gpu_background = gpu_backend ? gpu_backend->get_clear_color() : 0xFF000000u;
        }
    }
    if (gpu_backend && !gpu_backend->begin_scene(gpu_background, gpu_scene_supported)) {
        gpu_backend->mark_unsupported();
    }

    /* Reseed the sample planes from the base surfaces: an earlier clear or a
     * 2D overlay may have changed them since the last resolve. */
    renderer.sync_samples();
    /* clear_render_target already cleared this scene's depth plane. Avoid
     * writing the full 720p depth buffer a second time before rendering. */
    if (!depth_clear_provided) renderer.clear_depth();
    depth_clear_provided = false;
    ++cache_frame;
    transparent_triangles.clear();
    Color ambient(0.22f, 0.22f, 0.22f, 1.0f);
    if (environment) {
        ambient = environment->ambient_color * environment->ambient_energy;
        const float sky_contribution = CLAMP(environment->ambient_sky_contribution, 0.0f, 1.0f);
        if (sky_contribution > 0.0f) {
            float sky_linear[3] = { 0.0f, 0.0f, 0.0f };
            if (environment->sky.is_valid() && get_sky_ambient_linear(environment->sky, sky_linear)) {
                const float ambient_srgb[3] = {
                    CLAMP(environment->ambient_color.r, 0.0f, 1.0f),
                    CLAMP(environment->ambient_color.g, 0.0f, 1.0f),
                    CLAMP(environment->ambient_color.b, 0.0f, 1.0f)
                };
                float mixed_srgb[3];
                xbox360_sky_mix_ambient_srgb(ambient_srgb, sky_linear,
                        environment->background_energy, sky_contribution, mixed_srgb);
                ambient = Color(mixed_srgb[0], mixed_srgb[1], mixed_srgb[2], 1.0f) *
                        environment->ambient_energy;
            } else if (!unsupported_sky_ambient_logged) {
                unsupported_sky_ambient_logged = true;
                xsdk_log_write("godot 3D: ambient sky contribution has no usable sky panorama; using ambient colour");
            }
        }
        if (environment->background == VS::ENV_BG_CAMERA_FEED) {
            report_unsupported_environment_effect(UNSUPPORTED_ENV_CAMERA_FEED, "camera-feed backgrounds");
        } else if (environment->background == VS::ENV_BG_KEEP) {
            report_unsupported_environment_effect(UNSUPPORTED_ENV_KEEP_BACKGROUND, "keep-previous-frame backgrounds");
        }
        if (environment->background == VS::ENV_BG_SKY) {
            /* Pinned GLES3 skips sky rendering for transparent targets. */
            if (!transparent_target) {
                if (!render_sky_background(environment, environment->sky,
                        p_cam_transform, p_cam_projection)) {
                    if (!unsupported_sky_logged) {
                        unsupported_sky_logged = true;
                        xsdk_log_write("godot 3D: sky background has no usable panorama texture; using black");
                    }
                    const size_t count = (size_t)width * (size_t)height;
                    for (size_t i = 0; i < count; ++i) pixels[i] = 0xFF000000u;
                }
            }
        } else if (environment->background == VS::ENV_BG_COLOR ||
                environment->background == VS::ENV_BG_COLOR_SKY) {
            const Color bg(environment->background_color.r * environment->background_energy,
                    environment->background_color.g * environment->background_energy,
                    environment->background_color.b * environment->background_energy, 1.0f);
            const uint32_t packed = pack_color(bg);
            const size_t count = (size_t)width * (size_t)height;
            if (gpu_backend && gpu_backend->will_present() && !renderer.multisampling()) {
                /* Filling now would be wasted, and a later fallback's delayed
                 * clear would paint over it. */
                deferred_background_pixels = pixels;
                deferred_background_color = packed;
            } else {
                for (size_t i = 0; i < count; ++i) pixels[i] = packed;
            }
        }
    }

    const Transform view_transform = p_cam_transform.affine_inverse();
    Vector<RenderLight> lights;
    if (storage && p_light_cull_result && p_light_cull_count > 0) {
        for (int i = 0; i < p_light_cull_count; ++i) {
            LightInstanceData *instance = light_instance_owner.getornull(p_light_cull_result[i]);
            if (!instance || !instance->visible || !storage->owns_light(instance->light)) continue;

            RenderLight light;
            light.type = storage->light_get_type(instance->light);
            light.color = storage->light_get_color(instance->light);
            light.energy = MAX(0.0f, storage->light_get_param(instance->light, VS::LIGHT_PARAM_ENERGY));
            light.range = MAX(0.001f, storage->light_get_param(instance->light, VS::LIGHT_PARAM_RANGE) *
                    instance->transform.basis.get_axis(2).length());
            light.attenuation = MAX(0.01f, storage->light_get_param(instance->light, VS::LIGHT_PARAM_ATTENUATION));
            light.spot_angle_degrees = CLAMP(storage->light_get_param(instance->light, VS::LIGHT_PARAM_SPOT_ANGLE), 0.0f, 89.9f);
            light.spot_attenuation = MAX(0.01f, storage->light_get_param(instance->light, VS::LIGHT_PARAM_SPOT_ATTENUATION));
            light.cull_mask = storage->light_get_cull_mask(instance->light);
            light.negative = storage->light_is_negative(instance->light);
            light.position = view_transform.xform(instance->transform.origin);
            const Vector3 world_forward = -instance->transform.basis.get_axis(2);
            light.direction = view_transform.basis.xform(world_forward);
            if (light.direction.length_squared() < 1.0e-8f) light.direction = Vector3(0, 0, 1);
            else light.direction.normalize();
            lights.push_back(light);
        }
    }

    const double geometry_start_ms = xbox360_monotonic_ms();
    if (p_cull_result && p_cull_count > 0) {
        for (int i = 0; i < p_cull_count; ++i) {
            InstanceBase *instance = p_cull_result[i];
            if (!instance || !instance->visible) continue;

            /* Immediate geometry and MultiMesh instances are expanded into
             * the same CPU-prepared triangle stream below. Their supported
             * opaque/untextured surfaces can therefore share one Xenos draw. */
            if (gpu_backend && instance->base_type != VS::INSTANCE_MESH &&
                    instance->base_type != VS::INSTANCE_IMMEDIATE &&
                    instance->base_type != VS::INSTANCE_MULTIMESH) {
                gpu_backend->mark_unsupported();
            }
            if (instance->base_type == VS::INSTANCE_MESH) {
                render_mesh_instance(instance, instance->base, instance->transform,
                        Color(1.0f, 1.0f, 1.0f, 1.0f), view_transform,
                        p_cam_projection, !p_cam_ortogonal, ambient, lights);
                continue;
            }

            switch (instance->base_type) {
                case VS::INSTANCE_IMMEDIATE: {
                    const RID immediate_mesh = storage ?
                            storage->immediate_get_mesh(instance->base) : RID();
                    if (immediate_mesh.is_valid()) {
                        render_mesh_instance(instance, immediate_mesh, instance->transform,
                                Color(1.0f, 1.0f, 1.0f, 1.0f), view_transform,
                                p_cam_projection, !p_cam_ortogonal, ambient, lights);
                    } else {
                        report_unsupported_scene_instance(UNSUPPORTED_INSTANCE_IMMEDIATE,
                                "immediate geometry without stored vertices");
                    }
                    continue;
                }
                case VS::INSTANCE_PARTICLES: {
                    if (!storage || !storage->owns_particles(instance->base)) {
                        report_unsupported_scene_instance(UNSUPPORTED_INSTANCE_PARTICLES,
                                "3D particle emitter without CPU particle storage");
                        continue;
                    }
                    storage->particles_update(instance->base, frame_delta);
                    const int active_count = storage->particles_get_active_count(instance->base);
                    if (active_count <= 0) continue;
                    const int pass_count = storage->particles_get_draw_passes(instance->base);
                    const bool local_coordinates = storage->particles_uses_local_coordinates(instance->base);
                    const Transform particle_base = local_coordinates ? instance->transform :
                            storage->particles_get_emission_transform(instance->base);
                    /* Sort active particles by the requested draw order. The
                     * order is a painting order: later particles cover earlier
                     * ones, so view-depth draws the farthest first. */
                    const int draw_order = (int)storage->particles_get_draw_order(instance->base);
                    Vector<int> particle_order;
                    particle_order.resize(active_count);
                    Vector<float> particle_keys;
                    particle_keys.resize(active_count);
                    if (draw_order == XBOX360_PARTICLES_DRAW_LIFETIME) {
                        for (int i = 0; i < active_count; ++i) {
                            particle_keys.write[i] =
                                    storage->particles_get_active_remaining_lifetime(
                                            instance->base, i);
                        }
                    } else if (draw_order == XBOX360_PARTICLES_DRAW_VIEW_DEPTH) {
                        for (int i = 0; i < active_count; ++i) {
                            const Transform world = particle_base *
                                    storage->particles_get_active_transform(instance->base, i);
                            particle_keys.write[i] = view_transform.xform(world.origin).z;
                        }
                    }
                    xbox360_particle_draw_order(draw_order, active_count,
                            draw_order == XBOX360_PARTICLES_DRAW_LIFETIME ?
                            particle_keys.ptr() : NULL,
                            draw_order == XBOX360_PARTICLES_DRAW_VIEW_DEPTH ?
                            particle_keys.ptr() : NULL,
                            particle_order.ptrw());
                    for (int pass = 0; pass < pass_count; ++pass) {
                        const RID pass_mesh = storage->particles_get_draw_pass_mesh(instance->base, pass);
                        if (!pass_mesh.is_valid()) continue;
                        for (int slot = 0; slot < active_count; ++slot) {
                            const int particle_index = particle_order[slot];
                            const Transform local_transform = storage->particles_get_active_transform(
                                    instance->base, particle_index);
                            const Color particle_color = storage->particles_get_active_color(
                                    instance->base, particle_index);
                            render_mesh_instance(instance, pass_mesh,
                                    particle_base * local_transform, particle_color,
                                    view_transform, p_cam_projection, !p_cam_ortogonal,
                                    ambient, lights);
                        }
                    }
                    continue;
                }
                case VS::INSTANCE_GI_PROBE:
                    report_unsupported_scene_instance(UNSUPPORTED_INSTANCE_GI_PROBE, "GI probe");
                    continue;
                case VS::INSTANCE_LIGHTMAP_CAPTURE:
                    report_unsupported_scene_instance(UNSUPPORTED_INSTANCE_LIGHTMAP_CAPTURE, "lightmap capture");
                    continue;
                default:
                    break;
            }
            if (instance->base_type != VS::INSTANCE_MULTIMESH || !storage) continue;
            const RID mesh = storage->multimesh_get_mesh(instance->base);
            if (!mesh.is_valid()) continue;

            const int instance_count = storage->multimesh_get_instance_count(instance->base);
            const int visible_instances = storage->multimesh_get_visible_instances(instance->base);
            const int draw_count = xbox360_multimesh_visible_count(instance_count, visible_instances);
            for (int multi_index = 0; multi_index < draw_count; ++multi_index) {
                Transform local_transform;
                if (storage->multimesh_uses_2d_transform(instance->base)) {
                    const Transform2D t2 =
                            storage->multimesh_instance_get_transform_2d(instance->base, multi_index);
                    const float values[8] = {
                        t2.elements[0][0], t2.elements[1][0], 0.0f, t2.elements[2][0],
                        t2.elements[0][1], t2.elements[1][1], 0.0f, t2.elements[2][1]
                    };
                    float rows[12];
                    xbox360_multimesh_2d_to_3d_rows(values, rows);
                    Basis basis;
                    basis.elements[0][0] = rows[0]; basis.elements[0][1] = rows[1]; basis.elements[0][2] = rows[2];
                    basis.elements[1][0] = rows[4]; basis.elements[1][1] = rows[5]; basis.elements[1][2] = rows[6];
                    basis.elements[2][0] = rows[8]; basis.elements[2][1] = rows[9]; basis.elements[2][2] = rows[10];
                    local_transform = Transform(basis, Vector3(rows[3], rows[7], rows[11]));
                } else {
                    local_transform = storage->multimesh_instance_get_transform(instance->base, multi_index);
                }
                const Color instance_color =
                        storage->multimesh_instance_get_color(instance->base, multi_index);
                render_mesh_instance(instance, mesh, instance->transform * local_transform,
                        instance_color, view_transform, p_cam_projection,
                        !p_cam_ortogonal, ambient, lights);
            }
        }
    }

    const double geometry_ms = xbox360_monotonic_ms() - geometry_start_ms;
    const double transparent_start_ms = xbox360_monotonic_ms();
    /* Render opaque geometry first, then transparent triangles back-to-front.
     * Blended fragments do not write depth in the software rasterizer, so the
     * depth buffer still rejects transparent fragments hidden by opaque ones.
     * Ordering starts from the farthest-vertex key and then compares the
     * screen-space depth planes where two triangles share screen area, so an
     * overlapping but non-intersecting pair is ordered correctly. Equal depths
     * keep submission order. A depth cycle is reported once and stays
     * approximate; geometry is not split. */
    const int transparent_count = transparent_triangles.size();
    if (transparent_count > 0) {
        Vector<Xbox360TransparentOrderTriangle> transparent_keys;
        Vector<int> transparent_order;
        transparent_keys.resize(transparent_count);
        transparent_order.resize(transparent_count);
        for (int i = 0; i < transparent_count; ++i) {
            const TransparentTriangle &triangle = transparent_triangles[i];
            Xbox360TransparentOrderTriangle &key = transparent_keys.write[i];
            for (int vertex = 0; vertex < 3; ++vertex) {
                key.x[vertex] = triangle.vertices[vertex].x;
                key.y[vertex] = triangle.vertices[vertex].y;
                key.depth[vertex] = triangle.vertices[vertex].depth;
            }
        }
        const bool transparent_order_exact = xbox360_order_transparent_triangles(
                transparent_keys.ptr(), transparent_count, transparent_order.ptrw());
        if (!transparent_order_exact && !transparent_order_conflict_logged) {
            transparent_order_conflict_logged = true;
            print_verbose("Xbox 360: transparent triangles form a depth cycle; draw order is approximate");
        }
        for (int order_index = 0; order_index < transparent_count; ++order_index) {
            const int triangle_index = transparent_order[order_index];
            if (triangle_index < 0 || triangle_index >= transparent_count) continue;
            const TransparentTriangle &triangle = transparent_triangles[triangle_index];
            TextureCacheEntry *texture_entry = triangle.use_texture ? get_texture_cache(triangle.texture) : NULL;
            Xbox360TextureSamplingView<TextureCacheEntry> texture_sampling;
            if (texture_entry) texture_sampling.reset(*texture_entry);
            const uint8_t *texture_pixels = texture_entry ? texture_sampling.read.ptr() : NULL;
            renderer.draw_triangle(triangle.vertices[0], triangle.vertices[1], triangle.vertices[2],
                    triangle.perspective_correct, texture_pixels,
                    texture_entry ? texture_entry->width : 0,
                    texture_entry ? texture_entry->height : 0, triangle.texture_repeat, triangle.texture_filter,
                    triangle.texture_mirrored_repeat, triangle.alpha_scissor,
                    texture_entry ? &texture_sampling.sampling : NULL);
        }
    }
    transparent_triangles.clear();
    const double transparent_ms = xbox360_monotonic_ms() - transparent_start_ms;

    /* Collapse multisampled geometry into the base colour/depth surfaces
     * before post-processing, which reads them directly. */
    const double resolve_start_ms = xbox360_monotonic_ms();
    renderer.resolve_samples();
    const double resolve_ms = xbox360_monotonic_ms() - resolve_start_ms;
    const double post_start_ms = xbox360_monotonic_ms();

    /* CPU screen-space reflection: reconstruct view-space position and a
     * depth-gradient normal, reflect the view ray, then march it through the
     * projection and accept a depth-buffer hit. The source colour is copied so
     * pixels written by this pass do not feed later rays in the same frame. */
    if (environment && environment->ssr_enabled && depth_buffer &&
            environment->ssr_max_steps > 0) {
        const size_t pixel_count = (size_t)width * (size_t)height;
        postprocess_buffer_a.resize((int)pixel_count);
        if ((size_t)postprocess_buffer_a.size() == pixel_count) {
            memcpy(postprocess_buffer_a.ptrw(), pixels, pixel_count * sizeof(uint32_t));
            const CameraMatrix ssr_inverse_projection = p_cam_projection.inverse();
            const auto reconstruct_view_position = [&](int px, int py, float depth) -> Vector3 {
                const float ndc_x = ((float)px + 0.5f) / (float)width * 2.0f - 1.0f;
                const float ndc_y = 1.0f - ((float)py + 0.5f) / (float)height * 2.0f;
                const Vector3 ray = ssr_inverse_projection.xform(
                        Vector3(ndc_x, ndc_y, 0.0f));
                if (p_cam_ortogonal) return Vector3(ray.x, ray.y, -depth);
                if (fabsf(ray.z) <= 1.0e-8f) return Vector3(0.0f, 0.0f, -depth);
                return ray * (-depth / ray.z);
            };
            const int max_steps = CLAMP(environment->ssr_max_steps, 1, 64);
            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    const size_t index = (size_t)y * (size_t)width + (size_t)x;
                    const float center_depth = depth_buffer[index];
                    if (!(center_depth > 0.0f) || center_depth >= 3.0e38f) continue;
                    const float left_depth = x > 0 ? depth_buffer[index - 1] : center_depth;
                    const float right_depth = x + 1 < width ? depth_buffer[index + 1] : center_depth;
                    const float up_depth = y > 0 ? depth_buffer[index - (size_t)width] : center_depth;
                    const float down_depth = y + 1 < height ?
                            depth_buffer[index + (size_t)width] : center_depth;
                    const Vector3 center = reconstruct_view_position(x, y, center_depth);
                    const Vector3 left = reconstruct_view_position(x - 1, y,
                            left_depth > 0.0f && left_depth < 3.0e38f ? left_depth : center_depth);
                    const Vector3 right = reconstruct_view_position(x + 1, y,
                            right_depth > 0.0f && right_depth < 3.0e38f ? right_depth : center_depth);
                    const Vector3 up = reconstruct_view_position(x, y - 1,
                            up_depth > 0.0f && up_depth < 3.0e38f ? up_depth : center_depth);
                    const Vector3 down = reconstruct_view_position(x, y + 1,
                            down_depth > 0.0f && down_depth < 3.0e38f ? down_depth : center_depth);
                    Vector3 normal = (right - left).cross(down - up);
                    if (normal.length_squared() < 1.0e-12f) continue;
                    normal.normalize();
                    if (normal.dot(-center) < 0.0f) normal = -normal;
                    const Vector3 view_direction = center.normalized();
                    Vector3 reflection = view_direction - normal *
                            (2.0f * view_direction.dot(normal));
                    if (reflection.length_squared() < 1.0e-10f) continue;
                    reflection.normalize();
                    if (reflection.dot(normal) <= 0.0f) continue;
                    const Vector3 origin = center + normal * 0.05f;
                    float travelled = 0.0f;
                    float step_distance = 0.2f + center_depth * 0.01f;
                    bool hit = false;
                    uint32_t reflected_color = 0;
                    float hit_fraction = 0.0f;
                    for (int step = 0; step < max_steps; ++step) {
                        travelled += step_distance;
                        step_distance *= 1.08f;
                        const Vector3 sample_position = origin + reflection * travelled;
                        if (sample_position.z >= -0.01f) break;
                        const Vector3 sample_ndc = p_cam_projection.xform(sample_position);
                        if (!(sample_ndc.x >= -1.0f) || !(sample_ndc.x <= 1.0f) ||
                                !(sample_ndc.y >= -1.0f) || !(sample_ndc.y <= 1.0f)) break;
                        if (!(sample_ndc.z >= -1.0f) || !(sample_ndc.z <= 1.0f)) break;
                        const int sample_x = CLAMP((int)floorf(
                                (sample_ndc.x * 0.5f + 0.5f) * (float)width), 0, width - 1);
                        const int sample_y = CLAMP((int)floorf(
                                (0.5f - sample_ndc.y * 0.5f) * (float)height), 0, height - 1);
                        const float sampled_depth = depth_buffer[(size_t)sample_y * (size_t)width +
                                (size_t)sample_x];
                        const float expected_depth = -sample_position.z;
                        const float tolerance = MAX(0.05f,
                                expected_depth * 0.03f * (1.0f + MAX(0.0f,
                                environment->ssr_depth_tolerance)));
                        if (xbox360_ssr_depth_hit(expected_depth, sampled_depth, tolerance)) {
                            reflected_color = postprocess_buffer_a[(size_t)sample_y *
                                    (size_t)width + (size_t)sample_x];
                            hit_fraction = (float)(step + 1) / (float)max_steps;
                            hit = true;
                            break;
                        }
                    }
                    if (!hit) continue;
                    const float n_dot_v = CLAMP(normal.dot(-view_direction), 0.0f, 1.0f);
                    const float fresnel = powf(1.0f - n_dot_v, 5.0f);
                    const float roughness = environment->ssr_roughness ? 0.35f : 0.0f;
                    const float weight = xbox360_ssr_weight(hit_fraction, roughness,
                            fresnel, environment->ssr_fade_in, environment->ssr_fade_out);
                    if (weight > 0.0f) {
                        const uint32_t reflection_with_alpha = (pixels[index] & 0xFF000000u) |
                                (reflected_color & 0x00FFFFFFu);
                        pixels[index] = xbox360_lerp_argb(pixels[index], reflection_with_alpha, weight);
                    }
                }
            }
        }
    }

    /* Screen-space ambient occlusion reads the shared depth buffer. Two
     * rings approximate Godot's two SSAO radii; this is an 8-sample CPU
     * approximation, not the GLES3 multi-pass blur. */
    if (environment && environment->ssao_enabled && depth_buffer) {
        const int step = environment->ssao_quality <= 0 ? 2 :
                (environment->ssao_quality == 1 ? 3 : 4);
        static const int sample_offsets[8][2] = {
            { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 },
            { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 }
        };
        const float ao_color[3] = {
            environment->ssao_color.r, environment->ssao_color.g, environment->ssao_color.b
        };
        const size_t ssao_pixel_count = (size_t)width * (size_t)height;
        /* Two contiguous float channels plus one blur scratch channel. */
        ssao_buffer.resize(ssao_pixel_count * 3u);
        if ((size_t)ssao_buffer.size() == ssao_pixel_count * 3u) {
            float *occlusion_a = ssao_buffer.ptrw();
            float *occlusion_b = occlusion_a + ssao_pixel_count;
            float *blur_scratch = occlusion_b + ssao_pixel_count;
            for (int y = 0; y < height; ++y) {
                for (int x = 0; x < width; ++x) {
                    const size_t index = (size_t)y * (size_t)width + (size_t)x;
                    const float center_depth = depth_buffer[index];
                    if (!(center_depth > 0.0f) || center_depth >= 3.0e38f) {
                        occlusion_a[index] = 0.0f;
                        occlusion_b[index] = 0.0f;
                        continue;
                    }
                    float density1 = 0.0f;
                    float density2 = 0.0f;
                    int samples1 = 0;
                    int samples2 = 0;
                    for (int sample = 0; sample < 8; ++sample) {
                        const int sx = x + sample_offsets[sample][0] * step;
                        const int sy = y + sample_offsets[sample][1] * step;
                        if (sx < 0 || sy < 0 || sx >= width || sy >= height) continue;
                        const float sample_depth = depth_buffer[(size_t)sy * (size_t)width + (size_t)sx];
                        density1 += xbox360_ssao_occlusion(center_depth, sample_depth,
                                environment->ssao_radius, environment->ssao_bias);
                        density2 += xbox360_ssao_occlusion(center_depth, sample_depth,
                                environment->ssao_radius2, environment->ssao_bias);
                        ++samples1;
                        ++samples2;
                    }
                    occlusion_a[index] = samples1 > 0 ? density1 / (float)samples1 : 0.0f;
                    occlusion_b[index] = samples2 > 0 ? density2 / (float)samples2 : 0.0f;
                }
            }
            /* ssao_blur selects a depth-aware side radius; the bilateral
             * sharpness keeps occlusion edges across depth discontinuities. */
            const int blur_radius = environment->ssao_blur <= 0 ? 0 :
                    MIN(environment->ssao_blur, 3);
            if (blur_radius > 0) {
                xbox360_ssao_blur_channel(occlusion_a, blur_scratch, depth_buffer,
                        (int)width, (int)height, blur_radius,
                        environment->ssao_bilateral_sharpness);
                xbox360_ssao_blur_channel(occlusion_b, blur_scratch, depth_buffer,
                        (int)width, (int)height, blur_radius,
                        environment->ssao_bilateral_sharpness);
            }
            for (size_t index = 0; index < ssao_pixel_count; ++index) {
                uint32_t color = pixels[index];
                color = xbox360_apply_ssao(color, occlusion_a[index],
                        environment->ssao_intensity, ao_color);
                if (environment->ssao_radius2 > 0.0f && environment->ssao_intensity2 > 0.0f) {
                    color = xbox360_apply_ssao(color, occlusion_b[index],
                            environment->ssao_intensity2, ao_color);
                }
                pixels[index] = color;
            }
        }
    }

    /* Depth-of-field post-process: one shared box-blur radius, mixed by the
     * depth focus factor. Deliberately approximate (no bokeh kernel). */
    if (environment && depth_buffer &&
            (environment->dof_near_enabled || environment->dof_far_enabled)) {
        const float near_amount = environment->dof_near_enabled ?
                xbox360_clampf(environment->dof_near_amount, 0.0f, 1.0f) : 0.0f;
        const float far_amount = environment->dof_far_enabled ?
                xbox360_clampf(environment->dof_far_amount, 0.0f, 1.0f) : 0.0f;
        if (near_amount > 0.0f || far_amount > 0.0f) {
            const int quality = MAX(environment->dof_near_enabled ? environment->dof_near_quality : 0,
                    environment->dof_far_enabled ? environment->dof_far_quality : 0);
            int blur_radius = (int)ceilf(MAX(near_amount, far_amount) * (float)(2 + quality * 2));
            blur_radius = CLAMP(blur_radius, 1, 8);
            const size_t pixel_count = (size_t)width * (size_t)height;
            postprocess_buffer_a.resize(pixel_count);
            postprocess_buffer_b.resize(pixel_count);
            if ((size_t)postprocess_buffer_a.size() == pixel_count &&
                    (size_t)postprocess_buffer_b.size() == pixel_count) {
                xbox360_box_blur_argb(pixels, postprocess_buffer_a.ptrw(),
                        postprocess_buffer_b.ptrw(), (int)width, (int)height, blur_radius);
                for (size_t i = 0; i < pixel_count; ++i) {
                    const float depth_value = depth_buffer[i];
                    float amount = 0.0f;
                    if (near_amount > 0.0f) {
                        amount = MAX(amount, near_amount * xbox360_dof_factor(depth_value,
                                environment->dof_near_distance,
                                environment->dof_near_transition, true));
                    }
                    if (far_amount > 0.0f) {
                        amount = MAX(amount, far_amount * xbox360_dof_factor(depth_value,
                                environment->dof_far_distance,
                                environment->dof_far_transition, false));
                    }
                    if (amount > 0.0f) pixels[i] = xbox360_lerp_argb(pixels[i],
                            postprocess_buffer_a[i], amount);
                }
            }
        }
    }

    if (environment && environment->fog_enabled &&
            (environment->fog_depth_enabled || environment->fog_height_enabled)) {
        const float base_fog_color[3] = {
            environment->fog_color.r, environment->fog_color.g, environment->fog_color.b
        };
        const bool height_fog_enabled = environment->fog_height_enabled;
        Vector3 fog_sun_light_direction;
        bool has_fog_sun_light = false;
        if (environment->fog_sun_amount > 0.0f) {
            for (int light_index = 0; light_index < lights.size(); ++light_index) {
                if (lights[light_index].type == VS::LIGHT_DIRECTIONAL &&
                        !lights[light_index].negative) {
                    fog_sun_light_direction = lights[light_index].direction;
                    has_fog_sun_light = true;
                    break;
                }
            }
        }
        const bool needs_view_position = height_fog_enabled || has_fog_sun_light;
        CameraMatrix fog_inverse_projection;
        if (needs_view_position) fog_inverse_projection = p_cam_projection.inverse();
        const size_t pixel_count = (size_t)width * (size_t)height;
        for (size_t i = 0; i < pixel_count; ++i) {
            if (!depth_buffer || !(depth_buffer[i] < 3.402823466e+38F)) continue;
            const float depth_value = depth_buffer[i];
            const float depth_factor = environment->fog_depth_enabled ?
                    xbox360_fog_factor_depth(depth_value,
                            environment->fog_depth_begin, environment->fog_depth_end,
                            environment->fog_depth_curve) : 0.0f;
            float height_factor = 0.0f;
            Vector3 view_position;
            bool have_view_position = false;
            if (needs_view_position) {
                const int px = (int)(i % (size_t)width);
                const int py = (int)(i / (size_t)width);
                const float ndc_x = ((float)px + 0.5f) / (float)width * 2.0f - 1.0f;
                const float ndc_y = 1.0f - ((float)py + 0.5f) / (float)height * 2.0f;
                const Vector3 ray = fog_inverse_projection.xform(Vector3(ndc_x, ndc_y, 0.0f));
                if (p_cam_ortogonal) {
                    view_position = Vector3(ray.x, ray.y, -depth_value);
                } else if (fabsf(ray.z) > 1.0e-8f) {
                    view_position = ray * (-depth_value / ray.z);
                } else {
                    view_position = Vector3(0.0f, 0.0f, -depth_value);
                }
                have_view_position = true;
            }
            if (height_fog_enabled && have_view_position) {
                const float world_y = p_cam_transform.xform(view_position).y;
                height_factor = xbox360_fog_factor_height(world_y,
                        environment->fog_height_min, environment->fog_height_max,
                        environment->fog_height_curve);
            }
            const float factor = MAX(depth_factor, height_factor);
            if (factor <= 0.0f) continue;
            const uint32_t pixel = pixels[i];
            const float color[3] = {
                ((pixel >> 16) & 255u) / 255.0f,
                ((pixel >> 8) & 255u) / 255.0f,
                (pixel & 255u) / 255.0f
            };
            float fog_color[3] = { base_fog_color[0], base_fog_color[1], base_fog_color[2] };
            if (has_fog_sun_light && have_view_position &&
                    environment->fog_sun_amount > 0.0f) {
                const float view_direction[3] = {
                    view_position.x, view_position.y, view_position.z
                };
                const float light_direction[3] = {
                    fog_sun_light_direction.x, fog_sun_light_direction.y,
                    fog_sun_light_direction.z
                };
                const float sun_color[3] = {
                    environment->fog_sun_color.r, environment->fog_sun_color.g,
                    environment->fog_sun_color.b
                };
                float sun_fog[3];
                xbox360_fog_sun_color(fog_color, sun_color, view_direction,
                        light_direction, environment->fog_sun_amount, sun_fog);
                fog_color[0] = sun_fog[0];
                fog_color[1] = sun_fog[1];
                fog_color[2] = sun_fog[2];
            }
            if (environment->fog_depth_enabled && environment->fog_transmit_enabled) {
                const float fog_z = xbox360_fog_depth_z(depth_value,
                        environment->fog_depth_begin, environment->fog_depth_end);
                float transmitted[3];
                xbox360_fog_color_transmit(color, fog_color, fog_z,
                        environment->fog_transmit_curve, transmitted);
                fog_color[0] = transmitted[0];
                fog_color[1] = transmitted[1];
                fog_color[2] = transmitted[2];
            }
            float fogged[3];
            xbox360_apply_fog(color, fog_color, factor, fogged);
            pixels[i] = (pixel & 0xFF000000u) |
                    ((uint32_t)to_u8(fogged[0]) << 16) |
                    ((uint32_t)to_u8(fogged[1]) << 8) |
                    (uint32_t)to_u8(fogged[2]);
        }
    }

    if (environment) {
        float effective_exposure = environment->tonemap_exposure;
        if (environment->tonemap_auto_exposure) {
            const size_t pixel_count = (size_t)width * (size_t)height;
            const float target = xbox360_auto_exposure_scene_average(pixels, pixel_count);
            const float adapted = xbox360_auto_exposure_adapt(target,
                    environment->tonemap_auto_exposure_current,
                    environment->tonemap_auto_exposure_initialized,
                    environment->tonemap_auto_exposure_min,
                    environment->tonemap_auto_exposure_max,
                    environment->tonemap_auto_exposure_speed,
                    xbox360_auto_exposure_delta(frame_delta));
            environment->tonemap_auto_exposure_current = adapted;
            environment->tonemap_auto_exposure_initialized = true;
            effective_exposure = xbox360_auto_exposure_multiplier(
                    environment->tonemap_exposure, adapted,
                    environment->tonemap_auto_exposure_grey);
        }
        const bool apply_tonemap = environment->tonemap_auto_exposure ||
                environment->tonemap_mode != XBOX360_TONE_LINEAR ||
                fabsf(effective_exposure - 1.0f) > 0.0001f ||
                fabsf(environment->tonemap_white - 1.0f) > 0.0001f;
        const bool apply_adjustment = environment->adjustment_enabled;
        if (apply_tonemap || apply_adjustment) {
            const size_t pixel_count = (size_t)width * (size_t)height;
            for (size_t i = 0; i < pixel_count; ++i) {
                const uint32_t pixel = pixels[i];
                const uint32_t alpha = pixel >> 24;
                if (alpha == 0u) continue;
                const float linear[3] = {
                    xbox360_srgb_to_linear_channel(((pixel >> 16) & 255u) / 255.0f),
                    xbox360_srgb_to_linear_channel(((pixel >> 8) & 255u) / 255.0f),
                    xbox360_srgb_to_linear_channel((pixel & 255u) / 255.0f)
                };
                float tonemapped[3];
                if (apply_tonemap) {
                    xbox360_tonemap_color(linear, environment->tonemap_mode,
                            effective_exposure, environment->tonemap_white, tonemapped);
                } else {
                    tonemapped[0] = linear[0];
                    tonemapped[1] = linear[1];
                    tonemapped[2] = linear[2];
                }
                float adjusted[3];
                if (apply_adjustment) {
                    xbox360_adjust_color(tonemapped, environment->adjustment_brightness,
                            environment->adjustment_contrast, environment->adjustment_saturation,
                            adjusted);
                } else {
                    adjusted[0] = tonemapped[0];
                    adjusted[1] = tonemapped[1];
                    adjusted[2] = tonemapped[2];
                }
                pixels[i] = (alpha << 24) |
                        ((uint32_t)xbox360_float_to_u8(xbox360_linear_to_srgb_channel(adjusted[0])) << 16) |
                        ((uint32_t)xbox360_float_to_u8(xbox360_linear_to_srgb_channel(adjusted[1])) << 8) |
                        (uint32_t)xbox360_float_to_u8(xbox360_linear_to_srgb_channel(adjusted[2]));
            }
        }
    }

    /* 8-bit bloom approximation: extract bright pixels, box-blur them, then
     * combine with the requested glow blend mode. The level mask only selects
     * a blur radius because the CPU path has no multi-level mip chain. */
    if (environment && environment->glow_enabled && environment->glow_strength > 0.0f) {
        int level_bits = 0;
        for (int bit = 0; bit < 8; ++bit) {
            if (environment->glow_level_flags & (1 << bit)) ++level_bits;
        }
        int blur_radius = 2 + level_bits * 2;
        blur_radius = CLAMP(blur_radius, 2, 16);
        const size_t pixel_count = (size_t)width * (size_t)height;
        postprocess_buffer_a.resize(pixel_count);
        postprocess_buffer_b.resize(pixel_count);
        if ((size_t)postprocess_buffer_a.size() == pixel_count &&
                (size_t)postprocess_buffer_b.size() == pixel_count) {
            for (size_t i = 0; i < pixel_count; ++i) {
                postprocess_buffer_a.write[i] = xbox360_glow_extract(pixels[i],
                        environment->glow_bloom_threshold, environment->glow_strength,
                        environment->glow_hdr_luminance_cap);
            }
            /* In-place square blur: horizontal writes B, vertical reads B and
             * writes A. This keeps glow at two full-screen scratch buffers. */
            xbox360_box_blur_argb(postprocess_buffer_a.ptr(), postprocess_buffer_a.ptrw(),
                    postprocess_buffer_b.ptrw(), (int)width, (int)height, blur_radius);
            for (size_t i = 0; i < pixel_count; ++i) {
                const uint32_t glow = postprocess_buffer_a[i];
                if ((glow & 0x00FFFFFFu) == 0u) continue;
                pixels[i] = xbox360_glow_blend(pixels[i], glow,
                        environment->glow_blend_mode, environment->glow_intensity);
            }
        }
    }
    prune_texture_cache();
    const double post_ms = xbox360_monotonic_ms() - post_start_ms;
    const double scene_total_ms = xbox360_monotonic_ms() - scene_start_ms;
    xbox360_log_scene_sample(scene_total_ms, geometry_ms, transparent_ms, resolve_ms,
            post_ms, (uint32_t)MAX(0, p_cull_count),
            (uint32_t)MAX(0, transparent_count),
            gpu_backend && gpu_backend->will_present());
}

bool RasterizerSceneXbox360::free(RID p_rid) {
    if (light_instance_owner.owns(p_rid)) {
        LightInstanceData *instance = light_instance_owner.get(p_rid);
        light_instance_owner.free(p_rid);
        memdelete(instance);
        return true;
    }
    if (environment_owner.owns(p_rid)) {
        EnvironmentData *environment = environment_owner.get(p_rid);
        environment_owner.free(p_rid);
        memdelete(environment);
        return true;
    }
    return RasterizerSceneDummy::free(p_rid);
}

RasterizerXbox360::RasterizerXbox360() :
        canvas_xbox360(&storage_xbox360), scene_xbox360(&storage_xbox360) {
    scene_xbox360.set_gpu_backend(&gpu_backend);
    gpu_backend.set_reject_listener(&RasterizerXbox360::on_gpu_frame_rejected, this);
    canvas_xbox360.set_gpu_backend(&gpu_backend);
    framebuffer = 0;
    upload_buffer = 0;
    depthbuffer = 0;
    width = SCREEN_WIDTH;
    height = SCREEN_HEIGHT;
    gpu_open = false;
    display_open = false;
    texture_ready = false;
    current_render_target = RID();
    current_framebuffer = 0;
    current_depthbuffer = 0;
    current_width = SCREEN_WIDTH;
    current_height = SCREEN_HEIGHT;
    memset(&display_texture, 0, sizeof(display_texture));
}

RasterizerXbox360::~RasterizerXbox360() {
    finalize();
}

Rasterizer *_create_xbox360_rasterizer() {
    return memnew(RasterizerXbox360);
}

Rasterizer *RasterizerXbox360::_create_current() {
    return _create_xbox360_rasterizer();
}

void RasterizerXbox360::make_current() {
    _create_func = RasterizerXbox360::_create_current;
}

bool RasterizerXbox360::is_gpu_ready() {
    return get_global_gpu_ready();
}

bool RasterizerXbox360::get_gpu_clock(uint64_t &r_ticks) {
    return read_global_gpu_clock(r_ticks);
}

RasterizerCanvas *RasterizerXbox360::get_canvas() { return &canvas_xbox360; }
RasterizerStorage *RasterizerXbox360::get_storage() { return &storage_xbox360; }
RasterizerScene *RasterizerXbox360::get_scene() { return &scene_xbox360; }

void RasterizerXbox360::initialize() {
    if (get_global_gpu_ready()) return;

    size_t pixel_count = 0;
    if (!get_framebuffer_pixel_count(width, height, pixel_count)) {
        xsdk_log_write("godot: invalid software framebuffer dimensions %ux%u", (unsigned)width, (unsigned)height);
        return;
    }
    if (!framebuffer) {
        framebuffer = memnew_arr(uint32_t, pixel_count);
        if (!framebuffer) {
            xsdk_log_write("godot: unable to allocate software framebuffer");
            return;
        }
    }
    if (!upload_buffer) {
        upload_buffer = memnew_arr(uint32_t, pixel_count);
        if (!upload_buffer) {
            xsdk_log_write("godot: unable to allocate front-buffer upload staging memory");
            memdelete_arr(framebuffer);
            framebuffer = 0;
            return;
        }
    }
    for (size_t i = 0; i < pixel_count; ++i) framebuffer[i] = 0xFF000000u;
    current_render_target = RID();
    current_framebuffer = framebuffer;
    current_depthbuffer = depthbuffer;
    current_width = width;
    current_height = height;
    canvas_xbox360.configure(framebuffer, (int)width, (int)height);

    if (!gpu_open) {
        NTSTATUS status = xsdk_gpu_open();
        if (!NT_SUCCESS(status)) {
            xsdk_log_write("godot: xsdk_gpu_open failed: 0x%08X", (unsigned)status);
            return;
        }
        gpu_open = true;
    }

    uint32_t actual_width = 0;
    uint32_t actual_height = 0;
    NTSTATUS status = xsdk_present_open(XSDK_DISPLAY_720P, 3, 1, &actual_width, &actual_height);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("godot: xsdk_present_open failed: 0x%08X", (unsigned)status);
        xsdk_gpu_close();
        gpu_open = false;
        return;
    }
    display_open = true;

    size_t actual_pixel_count = 0;
    if (!get_framebuffer_pixel_count(actual_width, actual_height, actual_pixel_count) ||
            actual_width > (uint32_t)INT_MAX || actual_height > (uint32_t)INT_MAX ||
            actual_width > UINT32_MAX / sizeof(uint32_t)) {
        xsdk_log_write("godot: xsdk returned invalid display dimensions %ux%u",
                (unsigned)actual_width, (unsigned)actual_height);
        xsdk_present_close();
        display_open = false;
        xsdk_gpu_close();
        gpu_open = false;
        return;
    }

    if (actual_width != width || actual_height != height) {
        uint32_t *new_framebuffer = memnew_arr(uint32_t, actual_pixel_count);
        uint32_t *new_upload_buffer = memnew_arr(uint32_t, actual_pixel_count);
        if (!new_framebuffer || !new_upload_buffer) {
            xsdk_log_write("godot: unable to allocate %ux%u display framebuffers",
                    (unsigned)actual_width, (unsigned)actual_height);
            if (new_framebuffer) memdelete_arr(new_framebuffer);
            if (new_upload_buffer) memdelete_arr(new_upload_buffer);
            xsdk_present_close();
            display_open = false;
            xsdk_gpu_close();
            gpu_open = false;
            return;
        }
        for (size_t i = 0; i < actual_pixel_count; ++i) new_framebuffer[i] = 0xFF000000u;
        memdelete_arr(framebuffer);
        memdelete_arr(upload_buffer);
        framebuffer = new_framebuffer;
        upload_buffer = new_upload_buffer;
        width = actual_width;
        height = actual_height;
        canvas_xbox360.configure(framebuffer, (int)width, (int)height);
    }

    if (depthbuffer) {
        memdelete_arr(depthbuffer);
        depthbuffer = 0;
    }
    depthbuffer = memnew_arr(float, actual_pixel_count);
    if (!depthbuffer) {
        xsdk_log_write("godot: unable to allocate %ux%u software depth buffer",
                (unsigned)width, (unsigned)height);
        xsdk_present_close();
        display_open = false;
        xsdk_gpu_close();
        gpu_open = false;
        return;
    }
    for (size_t i = 0; i < actual_pixel_count; ++i) depthbuffer[i] = 3.402823466e+38F;
    scene_xbox360.configure(framebuffer, depthbuffer, (int)width, (int)height);

    status = xsdk_texture_init(&display_texture, XSDK_FORMAT_A8R8G8B8, width, height, 1, true);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("godot: xsdk_texture_init failed: 0x%08X", (unsigned)status);
        xsdk_present_close();
        display_open = false;
        xsdk_gpu_close();
        gpu_open = false;
        return;
    }
    texture_ready = true;
    /* Optional acceleration subset: failed shader or resource initialization
     * leaves the existing CPU renderer and presenter usable. */
    gpu_opt_in = GLOBAL_DEF("rendering/xbox360/experimental_xenos_gpu", false);
    if (gpu_opt_in && !gpu_backend.initialize(width, height)) {
        xsdk_log_write("godot: Xenos scene backend unavailable; retaining software renderer");
    }
    set_global_gpu_ready(true);
    xsdk_log_write("godot: software fallback and Xenos scene path initialized at %ux%u",
            (unsigned)width, (unsigned)height);
}

void RasterizerXbox360::begin_frame(double p_frame_step) {
    gpu_backend.begin_frame();
    scene_xbox360.discard_deferred();
    deferred_cpu_clear_pending = false;
    deferred_cpu_clear_pixels = 0;
    deferred_cpu_clear_depth = 0;
    deferred_cpu_clear_pixel_count = 0;
    gpu_screen_blit_deferred = false;
    gpu_screen_target = RID();
    (void)p_frame_step;
    /* Every frame starts on the display target; each active Godot Viewport
     * explicitly switches to its independent software surface before drawing. */
    set_current_render_target(RID());
    const float frame_delta = (float)CLAMP(p_frame_step, 0.0, 0.1);
    scene_xbox360.set_frame_delta(frame_delta);
    canvas_xbox360.set_frame_delta(frame_delta);
    storage_xbox360.particles_begin_frame();
    /* Initialize the display surface opaque once. Per-frame clearing belongs
     * to Godot's clear_render_target call, so Viewport clear_mode=NEVER keeps
     * its contents instead of being silently erased here. The scene pass
     * clears its own depth buffer immediately before drawing. */
    canvas_xbox360.begin_frame();
    configure_current_render_target();
}

void RasterizerXbox360::flush_current_render_target() {
    if (current_render_target.is_valid()) {
        /* Accepted Xenos frames resolve directly to the presentation buffer. */
        if (current_render_target == gpu_screen_target && gpu_backend.will_present()) return;
        storage_xbox360.render_target_update_texture(current_render_target);
    }
}

void RasterizerXbox360::apply_deferred_cpu_clear() {
    if (!deferred_cpu_clear_pending || !deferred_cpu_clear_pixels ||
            !deferred_cpu_clear_depth || deferred_cpu_clear_pixel_count == 0) return;
    for (uint32_t i = 0; i < deferred_cpu_clear_pixel_count; ++i) {
        deferred_cpu_clear_pixels[i] = deferred_cpu_clear_color;
        deferred_cpu_clear_depth[i] = FLT_MAX;
    }
    deferred_cpu_clear_pending = false;
    deferred_cpu_clear_pixels = 0;
    deferred_cpu_clear_depth = 0;
    deferred_cpu_clear_pixel_count = 0;
}

/* Once an operation rejects the GPU frame, reconstruct the CPU colour/depth
 * starting point before replaying the saved opaque triangles. */
void RasterizerXbox360::on_gpu_frame_rejected(void *p_self) {
    RasterizerXbox360 *self = static_cast<RasterizerXbox360 *>(p_self);
    const bool clear_was_deferred = self->deferred_cpu_clear_pending;
    const bool blit_was_deferred = self->gpu_screen_blit_deferred;
    self->apply_deferred_cpu_clear();
    const bool replayed = self->scene_xbox360.flush_deferred();
    if ((replayed || clear_was_deferred || blit_was_deferred) &&
            self->gpu_screen_target.is_valid()) {
        self->storage_xbox360.render_target_update_texture(self->gpu_screen_target);
    }
    if (blit_was_deferred) {
        RasterizerStorageXbox360::RenderTargetData *target =
                self->storage_xbox360.render_target_get_data(self->gpu_screen_target);
        if (target && target->pixels && target->width == (int)self->width &&
                target->height == (int)self->height) {
            memcpy(self->framebuffer, target->pixels,
                    (size_t)self->width * (size_t)self->height * sizeof(uint32_t));
        }
        self->gpu_screen_blit_deferred = false;
    }
}

void RasterizerXbox360::configure_current_render_target() {
    scene_xbox360.reset_depth_clear_provided();
    current_framebuffer = framebuffer;
    current_depthbuffer = depthbuffer;
    current_width = width;
    current_height = height;
    bool transparent_target = false;
    if (current_render_target.is_valid()) {
        RasterizerStorageXbox360::RenderTargetData *target =
                storage_xbox360.render_target_get_data(current_render_target);
        if (target && target->pixels && target->depth && target->width > 0 && target->height > 0) {
            current_framebuffer = target->pixels;
            current_depthbuffer = target->depth;
            current_width = (uint32_t)target->width;
            current_height = (uint32_t)target->height;
            transparent_target = (target->flags &
                    (1u << RasterizerStorage::RENDER_TARGET_TRANSPARENT)) != 0;
        } else {
            current_render_target = RID();
        }
    }
    canvas_xbox360.set_transparent_target(transparent_target);
    canvas_xbox360.configure(current_framebuffer, (int)current_width, (int)current_height);
    scene_xbox360.set_transparent_target(transparent_target);
    scene_xbox360.configure(current_framebuffer, current_depthbuffer,
            (int)current_width, (int)current_height);
    RasterizerStorageXbox360::RenderTargetData *sample_target =
            current_render_target.is_valid() ?
            storage_xbox360.render_target_get_data(current_render_target) : NULL;
    scene_xbox360.set_sample_surfaces(
            sample_target ? sample_target->msaa_color : NULL,
            sample_target ? sample_target->msaa_depth : NULL,
            sample_target ? sample_target->msaa_samples : 1);
}

/* True for the one full-screen target per frame the opt-in Xenos path accepts. */
bool RasterizerXbox360::claim_gpu_screen_target(RID p_render_target) {
    if (!gpu_opt_in) return false;
    if (gpu_screen_target.is_valid()) return gpu_screen_target == p_render_target;
    RasterizerStorageXbox360::RenderTargetData *target =
            storage_xbox360.render_target_get_data(p_render_target);
    if (!target || !xbox360_gpu_screen_target(target->width, target->height, (int)width, (int)height,
            (target->flags & (1u << RasterizerStorage::RENDER_TARGET_TRANSPARENT)) != 0,
            (target->flags & (1u << RasterizerStorage::RENDER_TARGET_VFLIP)) != 0)) return false;
    gpu_screen_target = p_render_target;
    return true;
}

void RasterizerXbox360::set_current_render_target(RID p_render_target) {
    if (p_render_target.is_valid() && !claim_gpu_screen_target(p_render_target))
        gpu_backend.reject_nested_viewport();
    if (current_render_target == p_render_target) return;
    flush_current_render_target();
    current_render_target = p_render_target;
    if (p_render_target.is_valid()) {
        RasterizerStorageXbox360::RenderTargetData *target =
                storage_xbox360.render_target_get_data(p_render_target);
        if (!target || !target->pixels || !target->depth) {
            xsdk_log_write("godot: invalid or unallocated render target selected");
            current_render_target = RID();
        } else {
            /* Rendering the viewport does not mean a consumer sampled it. */
        }
    }
    configure_current_render_target();
}

void RasterizerXbox360::restore_render_target(bool p_3d_was_drawn) {
    /* The software color/depth surfaces remain resident while CanvasItems are
     * drawn. Publish the scene result so ViewportTexture reads have a coherent
     * image even if a later CanvasItem samples the same target. */
    if (p_3d_was_drawn) flush_current_render_target();
    configure_current_render_target();
}

void RasterizerXbox360::clear_render_target(const Color &p_color) {
    if (!current_framebuffer || current_width == 0 || current_height == 0) return;
    /* Flatten the requested clear colour over the display's black backdrop.
     * This keeps the main screen opaque, allowing subsequent straight-alpha
     * source-over draws to produce the expected visible RGB values. */
    Color clear_color = p_color;
    RasterizerStorageXbox360::RenderTargetData *active_target =
            current_render_target.is_valid() ?
            storage_xbox360.render_target_get_data(current_render_target) : NULL;
    const bool transparent_target = active_target &&
            (active_target->flags & (1u << RasterizerStorage::RENDER_TARGET_TRANSPARENT));
    if (!transparent_target) {
        clear_color = Color(p_color.r * p_color.a, p_color.g * p_color.a,
                p_color.b * p_color.a, 1.0f);
    }
    const uint32_t color = color_to_argb(clear_color);
    if (gpu_backend.is_initialized()) {
        if (current_render_target.is_valid() && !claim_gpu_screen_target(current_render_target))
            gpu_backend.reject_nested_viewport();
        else gpu_backend.set_clear_color(color);
    }

    const size_t count = (size_t)current_width * (size_t)current_height;
    const bool gpu_clear_can_be_deferred = gpu_opt_in && gpu_backend.is_initialized() &&
            gpu_backend.is_frame_supported() && !gpu_backend.will_present() &&
            current_render_target.is_valid() && current_render_target == gpu_screen_target &&
            active_target && !transparent_target && active_target->msaa_samples <= 1 &&
            current_framebuffer == active_target->pixels &&
            current_depthbuffer == active_target->depth &&
            current_width == width && current_height == height &&
            count == (size_t)width * (size_t)height && count <= UINT32_MAX;
    if (gpu_clear_can_be_deferred) {
        /* The accepted Xenos frame clears colour/depth in eDRAM. The CPU
         * surfaces are only needed if a later operation rejects that frame. */
        deferred_cpu_clear_pending = true;
        deferred_cpu_clear_color = color;
        deferred_cpu_clear_pixels = current_framebuffer;
        deferred_cpu_clear_depth = current_depthbuffer;
        deferred_cpu_clear_pixel_count = (uint32_t)count;
        scene_xbox360.mark_depth_clear_provided();
        return;
    }

    for (size_t i = 0; i < count; ++i) current_framebuffer[i] = color;
    if (current_depthbuffer) {
        for (size_t i = 0; i < count; ++i) current_depthbuffer[i] = FLT_MAX;
    }
    scene_xbox360.mark_depth_clear_provided();
}

void RasterizerXbox360::blit_render_target_to_screen(RID p_render_target,
        const Rect2 &p_screen_rect, int p_screen) {
    const bool full_screen_gpu_blit = gpu_opt_in && gpu_backend.will_present() &&
            p_render_target == gpu_screen_target &&
            p_screen_rect == Rect2(0, 0, width, height);
    if (full_screen_gpu_blit) {
        /* The GPU resolve already writes this exact image into the front
         * buffer. Avoid publishing a CPU ViewportTexture and blending every
         * pixel back over the display framebuffer. */
        gpu_screen_blit_deferred = true;
        return;
    }
    if (!gpu_opt_in || p_render_target != gpu_screen_target ||
            p_screen_rect != Rect2(0, 0, width, height)) gpu_backend.reject_screen_blit();
    /* A frame with no scene never rejects, so the delayed clear is still due. */
    if (p_render_target == gpu_screen_target) apply_deferred_cpu_clear();
    (void)p_screen;
    if (!framebuffer || width == 0 || height == 0) return;
    RasterizerStorageXbox360::RenderTargetData *target =
            storage_xbox360.render_target_get_data(p_render_target);
    if (!target || !target->pixels || target->width <= 0 || target->height <= 0) return;
    storage_xbox360.render_target_update_texture(p_render_target);

    /* Opaque, full-size, non-flipped targets are a direct copy rather than a
     * per-pixel source-over operation. Retain the general path for all other
     * rectangles, alpha modes and viewport transforms. */
    if (!(target->flags & (1u << RasterizerStorage::RENDER_TARGET_TRANSPARENT)) &&
            !(target->flags & (1u << RasterizerStorage::RENDER_TARGET_VFLIP)) &&
            target->width == (int)width && target->height == (int)height &&
            p_screen_rect == Rect2(0, 0, width, height)) {
        const size_t pixel_count = (size_t)width * (size_t)height;
        if (target->pixels != framebuffer)
            memcpy(framebuffer, target->pixels, pixel_count * sizeof(uint32_t));
        return;
    }

    const float left = p_screen_rect.position.x;
    const float top = p_screen_rect.position.y;
    const float rect_width = p_screen_rect.size.x;
    const float rect_height = p_screen_rect.size.y;
    if (!(rect_width > 0.0f) || !(rect_height > 0.0f)) return;
    const double right = (double)left + rect_width;
    const double bottom = (double)top + rect_height;
    if (!(left == left) || !(top == top) || !(right == right) || !(bottom == bottom) ||
            left > FLT_MAX || left < -FLT_MAX || top > FLT_MAX || top < -FLT_MAX ||
            right > FLT_MAX || right < -FLT_MAX || bottom > FLT_MAX || bottom < -FLT_MAX) return;

    /* Clamp in floating point before conversion: an off-screen rectangle may
     * contain finite coordinates far outside the integer pixel range. */
    const float clipped_left = (float)CLAMP((double)left, 0.0, (double)width);
    const float clipped_top = (float)CLAMP((double)top, 0.0, (double)height);
    const float clipped_right = (float)CLAMP(right, 0.0, (double)width);
    const float clipped_bottom = (float)CLAMP(bottom, 0.0, (double)height);
    const int start_x = (int)floorf(clipped_left);
    const int start_y = (int)floorf(clipped_top);
    const int end_x = (int)ceilf(clipped_right);
    const int end_y = (int)ceilf(clipped_bottom);
    if (start_x >= end_x || start_y >= end_y) return;

    const bool flip = (target->flags & (1u << RasterizerStorage::RENDER_TARGET_VFLIP)) != 0;
    for (int y = start_y; y < end_y; ++y) {
        const int source_y = xbox360_viewport_sample_coordinate(y, top, rect_height, target->height, flip);
        if (source_y < 0) continue;
        for (int x = start_x; x < end_x; ++x) {
            const int source_x = xbox360_viewport_sample_coordinate(x, left, rect_width, target->width, false);
            if (source_x < 0) continue;
            const uint32_t source = target->pixels[(size_t)source_y * (size_t)target->width + (size_t)source_x];
            uint32_t &destination = framebuffer[(size_t)y * (size_t)width + (size_t)x];
            destination = xbox360_argb_source_over(source, destination);
        }
    }
}

void RasterizerXbox360::output_lens_distorted_to_screen(RID p_render_target, const Rect2 &p_screen_rect,
        float p_k1, float p_k2, const Vector2 &p_eye_center, float p_oversample) {
    gpu_backend.reject_screen_blit();
    (void)p_render_target;
    (void)p_screen_rect;
    (void)p_k1;
    (void)p_k2;
    (void)p_eye_center;
    (void)p_oversample;
}

void RasterizerXbox360::set_boot_image(const Ref<Image> &p_image, const Color &p_color,
        bool p_scale, bool p_use_filter) {
    (void)p_use_filter;
    if (!framebuffer || width == 0 || height == 0) return;

    /* Godot shows its boot logo before the main scene is ready. The dummy
     * rasterizer dropped this call, so a console started with a black screen
     * until the first scene frame. Paint the image, show it at once, and let
     * the scene pass replace it. */
    const size_t pixel_count = (size_t)width * (size_t)height;
    const uint32_t background = color_to_argb(p_color);
    for (size_t i = 0; i < pixel_count; ++i) framebuffer[i] = background;

    Ref<Image> image = p_image;
    if (image.is_valid() && !image->empty()) {
        if (image->get_format() != Image::FORMAT_RGBA8) {
            image = image->duplicate();
            if (image.is_valid()) image->convert(Image::FORMAT_RGBA8);
        }
    }
    if (image.is_valid() && image->get_format() == Image::FORMAT_RGBA8 &&
            image->get_width() > 0 && image->get_height() > 0) {
        image->lock();
        const int image_width = image->get_width();
        const int image_height = image->get_height();
        float scale = 1.0f;
        if (p_scale) {
            /* Keep the image aspect ratio and fit it inside the screen. */
            scale = MIN((float)width / (float)image_width,
                    (float)height / (float)image_height);
        }
        const int draw_width = MAX(1, (int)((float)image_width * scale));
        const int draw_height = MAX(1, (int)((float)image_height * scale));
        const int offset_x = ((int)width - draw_width) / 2;
        const int offset_y = ((int)height - draw_height) / 2;
        for (int y = 0; y < draw_height; ++y) {
            const int dest_y = offset_y + y;
            if (dest_y < 0 || dest_y >= (int)height) continue;
            const int source_y = CLAMP((int)((float)y / scale), 0, image_height - 1);
            for (int x = 0; x < draw_width; ++x) {
                const int dest_x = offset_x + x;
                if (dest_x < 0 || dest_x >= (int)width) continue;
                const int source_x = CLAMP((int)((float)x / scale), 0, image_width - 1);
                const Color source = image->get_pixel(source_x, source_y);
                if (source.a <= 0.0f) continue;
                const size_t target = (size_t)dest_y * (size_t)width + (size_t)dest_x;
                if (source.a >= 1.0f) {
                    framebuffer[target] = color_to_argb(source);
                } else {
                    const uint32_t under = framebuffer[target];
                    const float inverse = 1.0f - source.a;
                    const Color mixed(
                            (((under >> 16) & 255u) / 255.0f) * inverse + source.r * source.a,
                            (((under >> 8) & 255u) / 255.0f) * inverse + source.g * source.a,
                            ((under & 255u) / 255.0f) * inverse + source.b * source.a,
                            1.0f);
                    framebuffer[target] = color_to_argb(mixed);
                }
            }
        }
        image->unlock();
    }

    present_frame();
}

void RasterizerXbox360::present_frame() {
    if (!display_open || !texture_ready || !framebuffer || !upload_buffer) return;
    const double call_start_ms = xbox360_monotonic_ms();
    uint32_t address = 0;
    const NTSTATUS status = xsdk_present_begin(&address, PRESENT_TIMEOUT_MS);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("godot: xsdk_present_begin failed: 0x%08X", (unsigned)status);
        /* No presentation buffer was acquired, so the GPU cannot consume this
         * frame. Reconstruct the CPU image now instead of carrying staged
         * geometry/clear state into the next frame. */
        apply_deferred_cpu_clear();
        (void)scene_xbox360.flush_deferred();
        if (gpu_screen_blit_deferred) {
            RasterizerStorageXbox360::RenderTargetData *target =
                    storage_xbox360.render_target_get_data(gpu_screen_target);
            if (target && target->pixels && target->width == (int)width &&
                    target->height == (int)height) {
                storage_xbox360.render_target_update_texture(gpu_screen_target);
                memcpy(framebuffer, target->pixels,
                        (size_t)width * (size_t)height * sizeof(uint32_t));
            }
            gpu_screen_blit_deferred = false;
        }
        return;
    }
    const double begin_wait_ms = xbox360_monotonic_ms() - call_start_ms;
    if (gpu_backend.present(address)) {
        /* The frame was resolved to the real presentation buffer. Retire the
         * CPU replay copy: a later fallback must never replay a GPU-presented
         * frame. */
        scene_xbox360.discard_deferred();
        deferred_cpu_clear_pending = false;
        deferred_cpu_clear_pixels = 0;
        deferred_cpu_clear_depth = 0;
        deferred_cpu_clear_pixel_count = 0;
        gpu_screen_blit_deferred = false;
        xsdk_present_end();
        xbox360_log_present_sample(xbox360_monotonic_ms() - call_start_ms,
                begin_wait_ms, 0.0, 0.0, true);
        return;
    }

    /* A late submit failure may occur after we skipped the CPU clear and
     * full-screen blit. Reconstruct the framebuffer before the software
     * presenter reads it. Earlier rejections have already replayed the same
     * deferred triangles, so flush_deferred() is safe and idempotent. */
    apply_deferred_cpu_clear();
    (void)scene_xbox360.flush_deferred();
    if (gpu_screen_blit_deferred) {
        RasterizerStorageXbox360::RenderTargetData *target =
                storage_xbox360.render_target_get_data(gpu_screen_target);
        if (target && target->pixels && target->width == (int)width &&
                target->height == (int)height) {
            storage_xbox360.render_target_update_texture(gpu_screen_target);
            memcpy(framebuffer, target->pixels, (size_t)width * (size_t)height * sizeof(uint32_t));
        }
        gpu_screen_blit_deferred = false;
    }
    volatile uint32_t *front_buffer = xsdk_present_pixels(address);
    if (!front_buffer) {
        xsdk_log_write("godot: xsdk_present_pixels returned null for address 0x%08X", (unsigned)address);
        xsdk_present_end();
        xbox360_log_present_sample(xbox360_monotonic_ms() - call_start_ms,
                begin_wait_ms, 0.0, 0.0, false);
        return;
    }
    xsdk_texture_attach(&display_texture, front_buffer);
    const size_t pixel_count = (size_t)width * (size_t)height;
    const double convert_start_ms = xbox360_monotonic_ms();
    for (size_t i = 0; i < pixel_count; ++i) {
        upload_buffer[i] = xbox360_argb_to_frontbuffer_word(framebuffer[i]);
    }
    const double convert_ms = xbox360_monotonic_ms() - convert_start_ms;
    const double upload_start_ms = xbox360_monotonic_ms();
    xsdk_texture_upload_rows(&display_texture, 0, 0, height, upload_buffer,
            (uint32_t)(width * sizeof(uint32_t)));
    const double upload_ms = xbox360_monotonic_ms() - upload_start_ms;
    xsdk_present_end();
    xbox360_log_present_sample(xbox360_monotonic_ms() - call_start_ms,
            begin_wait_ms, convert_ms, upload_ms, false);
}

void RasterizerXbox360::end_frame(bool p_swap_buffers) {
    if (current_render_target.is_valid()) set_current_render_target(RID());
    if (p_swap_buffers) present_frame();
}

void RasterizerXbox360::finalize() {
    /* Stop other threads from sampling the GPU clock before the device closes. */
    set_global_gpu_ready(false);
    gpu_backend.finalize();
    if (display_open) {
        xsdk_present_close();
        display_open = false;
    }
    if (gpu_open) {
        const NTSTATUS close_status = xsdk_gpu_close();
        if (!NT_SUCCESS(close_status)) {
            xsdk_log_write("godot: xsdk_gpu_close failed during finalization: 0x%08X",
                    (unsigned)close_status);
        }
        gpu_open = false;
    }
    /* A timed-out fence remains outstanding until xsdk has actually torn the
     * device down. Only now is it safe to forget the fence guard. */
    gpu_backend.device_closed();
    texture_ready = false;
    current_render_target = RID();
    current_framebuffer = 0;
    current_depthbuffer = 0;
    if (framebuffer) {
        memdelete_arr(framebuffer);
        framebuffer = 0;
    }
    if (depthbuffer) {
        memdelete_arr(depthbuffer);
        depthbuffer = 0;
    }
    scene_xbox360.configure(0, 0, 0, 0);
    if (upload_buffer) {
        memdelete_arr(upload_buffer);
        upload_buffer = 0;
    }
}
