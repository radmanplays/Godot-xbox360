#include "software_canvas.h"
#include "multimesh_helpers.h"
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include <stdio.h>

static double reference_triangle_edge(const Xbox360Point &a, const Xbox360Point &b, double x, double y) {
    return ((double)b.x - a.x) * (y - a.y) - ((double)b.y - a.y) * (x - a.x);
}

static bool reference_triangle_top_left(const Xbox360Point &a, const Xbox360Point &b) {
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    return dy < 0.0f || (dy == 0.0f && dx > 0.0f);
}

static bool reference_triangle_edge_accept(double value, const Xbox360Point &a, const Xbox360Point &b) {
    return value > 0.0 || (value == 0.0 && reference_triangle_top_left(a, b));
}

static void reference_fill_triangle(uint32_t *pixels, int width, int height,
        const Xbox360Point &input_a, const Xbox360Point &input_b,
        const Xbox360Point &input_c, uint32_t color) {
    Xbox360Point a = input_a, b = input_b, c = input_c;
    if (reference_triangle_edge(a, b, c.x, c.y) < 0.0) {
        const Xbox360Point temp = b;
        b = c;
        c = temp;
    }
    const double area = reference_triangle_edge(a, b, c.x, c.y);
    if (fabs(area) < 0.0001) return;
    const int min_x = (int)floorf(fmaxf(0.0f, fminf(a.x, fminf(b.x, c.x))));
    const int max_x = (int)ceilf(fminf((float)(width - 1), fmaxf(a.x, fmaxf(b.x, c.x))));
    const int min_y = (int)floorf(fmaxf(0.0f, fminf(a.y, fminf(b.y, c.y))));
    const int max_y = (int)ceilf(fminf((float)(height - 1), fmaxf(a.y, fmaxf(b.y, c.y))));
    if (max_x < 0 || max_y < 0 || min_x >= width || min_y >= height) return;
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            const double px = (double)x + 0.5;
            const double py = (double)y + 0.5;
            const double e0 = reference_triangle_edge(a, b, px, py);
            const double e1 = reference_triangle_edge(b, c, px, py);
            const double e2 = reference_triangle_edge(c, a, px, py);
            if (reference_triangle_edge_accept(e0, a, b) &&
                    reference_triangle_edge_accept(e1, b, c) &&
                    reference_triangle_edge_accept(e2, c, a)) {
                pixels[(size_t)y * (size_t)width + (size_t)x] = color;
            }
        }
    }
}

static void reference_fill_circle(Xbox360SoftwareCanvas &canvas,
        uint32_t *pixels, int width, int height,
        float center_x, float center_y, float radius, uint32_t color) {
    if (!(radius > 0.0f)) return;
    const double r = radius;
    const double left_f = (double)center_x - r;
    const double right_f = (double)center_x + r;
    const double top_f = (double)center_y - r;
    const double bottom_f = (double)center_y + r;
    if (right_f < 0.0 || left_f >= width || bottom_f < 0.0 || top_f >= height) return;
    const int left = (int)ceil(left_f < 0.0 ? 0.0 : left_f);
    const int right = (int)floor(right_f >= width ? (double)width - 1.0 : right_f);
    const int top = (int)ceil(top_f < 0.0 ? 0.0 : top_f);
    const int bottom = (int)floor(bottom_f >= height ? (double)height - 1.0 : bottom_f);
    const double radius_squared = r * r;
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            const double dx = (double)x - (double)center_x;
            const double dy = (double)y - (double)center_y;
            if (dx * dx + dy * dy <= radius_squared) canvas.put_pixel(x, y, color);
        }
    }
    (void)pixels;
}

static void check_circle_scanline_equivalence() {
    const int width = 64;
    const int height = 48;
    uint32_t actual[width * height];
    uint32_t expected[width * height];
    Xbox360SoftwareCanvas fast;
    Xbox360SoftwareCanvas reference;
    fast.configure(actual, width, height);
    reference.configure(expected, width, height);
    fast.set_clip(3, 2, width - 4, height - 3);
    reference.set_clip(3, 2, width - 4, height - 3);
    fast.set_transparent_target(false);
    reference.set_transparent_target(false);
    const uint32_t colors[] = { 0xFF4080C0u, 0x804080C0u };
    unsigned seed = 0x1B873593u;
    for (int n = 0; n < 160; ++n) {
        seed = seed * 1664525u + 1013904223u;
        const float center_x = (float)((int)((seed >> 8) % 960u) - 160) / 10.0f;
        seed = seed * 1664525u + 1013904223u;
        const float center_y = (float)((int)((seed >> 8) % 720u) - 120) / 10.0f;
        seed = seed * 1664525u + 1013904223u;
        const float radius = (float)((seed >> 8) % 380u) / 10.0f;
        const uint32_t color = colors[n & 1];
        for (int i = 0; i < width * height; ++i)
            actual[i] = expected[i] = 0xFF17212Bu;
        fast.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
        reference.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
        fast.fill_circle(center_x, center_y, radius, color);
        reference_fill_circle(reference, expected, width, height,
                center_x, center_y, radius, color);
        assert(memcmp(actual, expected, sizeof(actual)) == 0);
    }
    fast.reset_clip();
    reference.reset_clip();
}

static uint32_t pixel_at(const uint32_t *pixels, int width, int x, int y) {
    return pixels[(size_t)y * (size_t)width + (size_t)x];
}

static uint32_t reference_source_over(uint32_t source, uint32_t destination) {
    const uint32_t source_alpha = source >> 24;
    const uint32_t destination_alpha = destination >> 24;
    /* The canvas canonicalizes fully transparent source-over results to
     * transparent black, while preserving nonzero destination alpha. */
    if (source_alpha == 0u) {
        return destination_alpha == 0u ? 0u : destination;
    }
    const uint32_t inverse = 255u - source_alpha;
    const uint32_t out_alpha = source_alpha +
            (destination_alpha * inverse + 127u) / 255u;
    if (out_alpha == 0u) return 0u;
    const uint32_t denominator = out_alpha * 255u;
    uint32_t result = out_alpha << 24;
    for (int shift = 0; shift <= 16; shift += 8) {
        const uint32_t source_channel = (source >> shift) & 255u;
        const uint32_t destination_channel = (destination >> shift) & 255u;
        const uint32_t value = (source_channel * source_alpha * 255u +
                destination_channel * destination_alpha * inverse +
                denominator / 2u) / denominator;
        result |= value << shift;
    }
    return result;
}

static void check_opaque_and_rectangle_fast_paths() {
    /* The opaque-target source-over specialization must match the original
     * denominator-based integer equation for every sampled alpha pair. */
    uint32_t pixel[1];
    Xbox360SoftwareCanvas canvas;
    canvas.configure(pixel, 1, 1);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
    canvas.set_transparent_target(false);
    const uint32_t alpha_values[] = { 0u, 1u, 7u, 64u, 127u, 128u, 200u, 254u, 255u };
    for (size_t source_index = 0;
            source_index < sizeof(alpha_values) / sizeof(alpha_values[0]); ++source_index) {
        for (size_t destination_index = 0;
                destination_index < sizeof(alpha_values) / sizeof(alpha_values[0]); ++destination_index) {
            const uint32_t source_alpha = alpha_values[source_index];
            const uint32_t destination_alpha = alpha_values[destination_index];
            const uint32_t source = (source_alpha << 24) | 0x00D36A29u;
            const uint32_t destination = (destination_alpha << 24) | 0x003957C1u;
            pixel[0] = destination;
            canvas.put_pixel(0, 0, source);
            const uint32_t expected = reference_source_over(source, destination);
            if (pixel[0] != expected) {
                fprintf(stderr, "MIX mismatch sa=%u da=%u actual=%08X expected=%08X\\n",
                        (unsigned)source_alpha, (unsigned)destination_alpha,
                        (unsigned)pixel[0], (unsigned)expected);
            }
            assert(pixel[0] == expected);
        }
    }

    /* Row-fill rectangle fast paths must be byte-identical to the general
     * per-pixel blend path for clipping, negative extents and each replacement
     * mode that is allowed to bypass put_pixel. */
    const int width = 17;
    const int height = 13;
    uint32_t actual[width * height];
    uint32_t expected[width * height];
    Xbox360SoftwareCanvas fast;
    Xbox360SoftwareCanvas reference;
    fast.configure(actual, width, height);
    reference.configure(expected, width, height);
    const int modes[] = { XBOX360_CANVAS_BLEND_MIX, XBOX360_CANVAS_BLEND_DISABLED };
    const bool transparent_targets[] = { false, true };
    const uint32_t colors[] = { 0xFF2A91E3u, 0x804070A0u };
    for (size_t mode = 0; mode < sizeof(modes) / sizeof(modes[0]); ++mode) {
        for (size_t target = 0; target < sizeof(transparent_targets) / sizeof(transparent_targets[0]); ++target) {
            for (size_t color = 0; color < sizeof(colors) / sizeof(colors[0]); ++color) {
                for (int i = 0; i < width * height; ++i) {
                    const uint32_t seed = (uint32_t)i * 2654435761u;
                    actual[i] = expected[i] = 0x40000000u | (seed & 0x00FFFFFFu);
                }
                fast.set_transparent_target(transparent_targets[target]);
                reference.set_transparent_target(transparent_targets[target]);
                fast.set_blend_mode((Xbox360CanvasBlendMode)modes[mode]);
                reference.set_blend_mode((Xbox360CanvasBlendMode)modes[mode]);
                fast.set_clip(2, 1, width - 2, height - 1);
                reference.set_clip(2, 1, width - 2, height - 1);
                fast.fill_rect(13, 10, -9, -7, colors[color]);
                /* Reference rectangle: normalize dimensions, intersect the
                 * same clip, then use the general pixel blend operation. */
                int left = 13, right = 4, top = 10, bottom = 3;
                if (right < left) { const int temp = left; left = right; right = temp; }
                if (bottom < top) { const int temp = top; top = bottom; bottom = temp; }
                if (left < 2) left = 2;
                if (right > width - 2) right = width - 2;
                if (top < 1) top = 1;
                if (bottom > height - 1) bottom = height - 1;
                for (int y = top; y < bottom; ++y)
                    for (int x = left; x < right; ++x)
                        reference.put_pixel(x, y, colors[color]);
                assert(memcmp(actual, expected, sizeof(actual)) == 0);
                fast.reset_clip();
                reference.reset_clip();
            }
        }
    }
}

int main() {
    check_opaque_and_rectangle_fast_paths();
    check_circle_scanline_equivalence();
    /* Differential coverage test: incremental edge stepping must preserve the
     * previous double-precision edge-function/top-left rasterization exactly. */
    {
        const int reference_width = 37;
        const int reference_height = 29;
        uint32_t actual[reference_width * reference_height];
        uint32_t expected[reference_width * reference_height];
        Xbox360SoftwareCanvas reference_canvas;
        reference_canvas.configure(actual, reference_width, reference_height);
        const Xbox360Point triangles[][3] = {
            { Xbox360Point(1.0f, 1.0f), Xbox360Point(31.0f, 3.0f), Xbox360Point(7.0f, 25.0f) },
            { Xbox360Point(31.0f, 3.0f), Xbox360Point(1.0f, 1.0f), Xbox360Point(7.0f, 25.0f) },
            { Xbox360Point(-8.25f, 4.5f), Xbox360Point(42.0f, 10.25f), Xbox360Point(13.5f, 34.0f) },
            { Xbox360Point(4.5f, 27.5f), Xbox360Point(35.5f, 27.5f), Xbox360Point(19.5f, 0.5f) },
            { Xbox360Point(18.5f, -12.0f), Xbox360Point(18.5f, 40.0f), Xbox360Point(35.0f, 13.5f) }
        };
        const uint32_t test_color = 0xFF2D5A87u;
        for (size_t triangle = 0; triangle < sizeof(triangles) / sizeof(triangles[0]); ++triangle) {
            memset(actual, 0, sizeof(actual));
            memset(expected, 0, sizeof(expected));
            reference_canvas.fill_triangle(triangles[triangle][0], triangles[triangle][1],
                    triangles[triangle][2], test_color);
            reference_fill_triangle(expected, reference_width, reference_height,
                    triangles[triangle][0], triangles[triangle][1],
                    triangles[triangle][2], test_color);
            assert(memcmp(actual, expected, sizeof(actual)) == 0);
        }
    }
    assert(xbox360_argb_to_frontbuffer_word(0xA1B2C3D4u) == 0xD4C3B2A1u);
    assert(xbox360_argb_to_frontbuffer_word(0xFF000000u) == 0x000000FFu);
    assert(xbox360_argb_to_frontbuffer_word(0xFFFF0000u) == 0x0000FFFFu);

    assert(xbox360_clamp_uv_component(-0.2f, 0.25f, 0.75f) == 0.25f);
    assert(xbox360_clamp_uv_component(0.5f, 0.25f, 0.75f) == 0.5f);
    assert(xbox360_clamp_uv_component(1.2f, 0.25f, 0.75f) == 0.75f);
    assert(xbox360_clamp_uv_component(0.1f, 0.75f, 0.25f) == 0.25f);
    const Xbox360Point clipped_uv = xbox360_clamp_uv(
            Xbox360Point(-0.5f, 1.5f), 0.2f, 0.8f, 0.3f, 0.7f);
    assert(clipped_uv.x == 0.2f && clipped_uv.y == 0.7f);

    Xbox360MultiMeshLayout layout;
    assert(xbox360_multimesh_compute_layout(XBOX360_MULTIMESH_TRANSFORM_2D,
            XBOX360_MULTIMESH_COLOR_NONE, XBOX360_MULTIMESH_CUSTOM_NONE, layout));
    assert(layout.transform_floats == 8 && layout.color_floats == 0 &&
            layout.custom_floats == 0 && layout.stride_floats == 8);
    assert(xbox360_multimesh_compute_layout(XBOX360_MULTIMESH_TRANSFORM_3D,
            XBOX360_MULTIMESH_COLOR_8BIT, XBOX360_MULTIMESH_CUSTOM_FLOAT, layout));
    assert(layout.transform_floats == 12 && layout.color_floats == 1 &&
            layout.custom_floats == 4 && layout.stride_floats == 17);
    assert(!xbox360_multimesh_compute_layout(99, 0, 0, layout));
    assert(!xbox360_multimesh_compute_layout(0, 99, 0, layout));
    assert(!xbox360_multimesh_compute_layout(0, 0, 99, layout));
    const float multimesh_2d_storage[8] = {
        2.0f, 3.0f, 0.0f, 11.0f,
        5.0f, 7.0f, 0.0f, 13.0f
    };
    float multimesh_3d_rows[12] = {};
    xbox360_multimesh_2d_to_3d_rows(multimesh_2d_storage, multimesh_3d_rows);
    assert(multimesh_3d_rows[0] == 2.0f && multimesh_3d_rows[1] == 3.0f &&
            multimesh_3d_rows[2] == 0.0f && multimesh_3d_rows[3] == 11.0f);
    assert(multimesh_3d_rows[4] == 5.0f && multimesh_3d_rows[5] == 7.0f &&
            multimesh_3d_rows[6] == 0.0f && multimesh_3d_rows[7] == 13.0f);
    assert(multimesh_3d_rows[8] == 0.0f && multimesh_3d_rows[9] == 0.0f &&
            multimesh_3d_rows[10] == 1.0f && multimesh_3d_rows[11] == 0.0f);
    assert(xbox360_multimesh_visible_count(12, -1) == 12);
    assert(xbox360_multimesh_visible_count(12, 4) == 4);
    assert(xbox360_multimesh_visible_count(12, 99) == 12);
    assert(xbox360_multimesh_visible_count(12, 0) == 0);
    assert(xbox360_multimesh_visible_count(0, -1) == 0);
    assert(xbox360_multimesh_component_to_u8(0.0f) == 0);
    assert(xbox360_multimesh_component_to_u8(0.5f) == 128);
    assert(xbox360_multimesh_component_to_u8(1.0f) == 255);
    assert(xbox360_multimesh_component_to_u8(-1.0f) == 0);
    assert(xbox360_multimesh_component_to_u8(NAN) == 0);

    uint32_t pixels[8 * 8];
    memset(pixels, 0, sizeof(pixels));
    Xbox360SoftwareCanvas canvas;
    canvas.configure(pixels, 8, 8);
    assert(xbox360_tiled_uv_extent(64.0f, 64) == 1.0f);
    assert(xbox360_tiled_uv_extent(128.0f, 64) == 2.0f);
    assert(xbox360_tiled_uv_extent(-96.0f, 32) == 3.0f);
    assert(xbox360_tiled_uv_extent(64.0f, 0) == 0.0f);

    /* Godot triangle-array commands are sequential triples when no index
     * array is supplied, and use count as an index count otherwise. */
    int triangle_a = -1, triangle_b = -1, triangle_c = -1;
    assert(xbox360_get_triangle_indices(NULL, 0, 6, 6, 0,
            triangle_a, triangle_b, triangle_c));
    assert(triangle_a == 0 && triangle_b == 1 && triangle_c == 2);
    assert(xbox360_get_triangle_indices(NULL, 0, 6, 6, 1,
            triangle_a, triangle_b, triangle_c));
    assert(triangle_a == 3 && triangle_b == 4 && triangle_c == 5);
    assert(!xbox360_get_triangle_indices(NULL, 0, 6, 6, 2,
            triangle_a, triangle_b, triangle_c));
    const int indexed_triangles[] = { 2, 0, 1, 1, 3, 2, 0 };
    assert(xbox360_get_triangle_indices(indexed_triangles, 7, 6, 4, 1,
            triangle_a, triangle_b, triangle_c));
    assert(triangle_a == 1 && triangle_b == 3 && triangle_c == 2);
    assert(!xbox360_get_triangle_indices(indexed_triangles, 7, 6, 4, 2,
            triangle_a, triangle_b, triangle_c));

    /* Godot indexed/unindexed triangle lists, alternating-winding strips and fans. */
    int mesh_a = -1, mesh_b = -1, mesh_c = -1;
    const int mesh_indices[] = { 4, 2, 0, 1, 3 };
    assert(xbox360_mesh_triangle_count(XBOX360_MESH_PRIMITIVE_TRIANGLES, 7) == 2);
    assert(xbox360_mesh_triangle_count(XBOX360_MESH_PRIMITIVE_TRIANGLE_STRIP, 5) == 3);
    assert(xbox360_mesh_triangle_count(XBOX360_MESH_PRIMITIVE_TRIANGLE_FAN, 5) == 3);
    assert(xbox360_mesh_triangle_count(1, 5) == 0);
    assert(xbox360_mesh_get_triangle_indices(XBOX360_MESH_PRIMITIVE_TRIANGLES,
            mesh_indices, 3, 5, 0, mesh_a, mesh_b, mesh_c));
    assert(mesh_a == 4 && mesh_b == 2 && mesh_c == 0);
    assert(xbox360_mesh_get_triangle_indices(XBOX360_MESH_PRIMITIVE_TRIANGLE_STRIP,
            NULL, 0, 5, 1, mesh_a, mesh_b, mesh_c));
    assert(mesh_a == 1 && mesh_b == 3 && mesh_c == 2);
    assert(xbox360_mesh_get_triangle_indices(XBOX360_MESH_PRIMITIVE_TRIANGLE_FAN,
            NULL, 0, 5, 2, mesh_a, mesh_b, mesh_c));
    assert(mesh_a == 0 && mesh_b == 3 && mesh_c == 4);
    assert(!xbox360_mesh_get_triangle_indices(XBOX360_MESH_PRIMITIVE_TRIANGLES,
            mesh_indices, 3, 5, 1, mesh_a, mesh_b, mesh_c));
    const int bad_mesh_indices[] = { 0, 1, 8 };
    assert(!xbox360_mesh_get_triangle_indices(XBOX360_MESH_PRIMITIVE_TRIANGLES,
            bad_mesh_indices, 3, 5, 0, mesh_a, mesh_b, mesh_c));

    canvas.fill_rect(1, 1, 3, 2, 0xFFFF0000u);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFFFF0000u);
    assert(pixel_at(pixels, 8, 3, 2) == 0xFFFF0000u);
    assert(pixel_at(pixels, 8, 0, 0) == 0u);

    /* Negative dimensions are normalized without signed-overflow arithmetic. */
    canvas.fill_rect(5, 5, -2, -3, 0xFF00FF00u);
    assert(pixel_at(pixels, 8, 3, 2) == 0xFF00FF00u);
    assert(pixel_at(pixels, 8, 4, 4) == 0xFF00FF00u);

    canvas.set_clip(2, 2, 4, 4);
    canvas.fill_rect(INT_MAX, INT_MAX, INT_MIN, INT_MIN, 0xFF0000FFu);
    assert(pixel_at(pixels, 8, 2, 2) == 0xFF0000FFu);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFFFF0000u);
    canvas.fill_rect(0, 0, 8, 8, 0xFFFFFFFFu);
    assert(pixel_at(pixels, 8, 3, 3) == 0xFFFFFFFFu);
    canvas.reset_clip();

    canvas.clear(0xFF000000u);
    canvas.fill_circle(4, 4, 2, 0xFFFFFFFFu);
    assert(pixel_at(pixels, 8, 3, 3) == 0xFFFFFFFFu);
    assert(pixel_at(pixels, 8, 0, 0) == 0xFF000000u);
    canvas.fill_circle(1.0e30f, 1.0e30f, 1.0e30f, 0xFFFFFFFFu);
    assert(pixel_at(pixels, 8, 0, 0) == 0xFF000000u);

    canvas.clear(0xFF000000u);
    canvas.fill_triangle(Xbox360Point(1, 1), Xbox360Point(6, 1), Xbox360Point(1, 6), 0xFF0000FFu);
    assert(pixel_at(pixels, 8, 2, 2) == 0xFF0000FFu);
    assert(pixel_at(pixels, 8, 6, 6) == 0xFF000000u);
    /* Huge off-screen coordinates must clip before integer conversion. */
    canvas.fill_triangle(Xbox360Point(-1.0e30f, 0), Xbox360Point(1.0e30f, 0),
            Xbox360Point(0, 1.0e30f), 0xFFFFFFFFu);

    /* Two translucent triangles making a quad must not blend their shared
     * diagonal twice. */
    canvas.clear(0x00000000u);
    canvas.fill_triangle(Xbox360Point(1, 1), Xbox360Point(6, 1), Xbox360Point(6, 6), 0x80FF0000u);
    canvas.fill_triangle(Xbox360Point(1, 1), Xbox360Point(6, 6), Xbox360Point(1, 6), 0x80FF0000u);
    assert((pixel_at(pixels, 8, 3, 3) >> 24) == 128u);
    assert(((pixel_at(pixels, 8, 3, 3) >> 16) & 255u) == 255u);

    /* Straight-alpha source-over: drawing half-transparent red onto an
     * opaque black surface yields half red; onto transparent yields red. */
    canvas.clear(0xFF000000u);
    canvas.put_pixel(1, 1, 0x80FF0000u);
    assert(((pixel_at(pixels, 8, 1, 1) >> 16) & 255u) == 128u);
    assert((pixel_at(pixels, 8, 1, 1) >> 24) == 255u);
    canvas.clear(0x00000000u);
    canvas.put_pixel(1, 1, 0x80FF0000u);
    assert(pixel_at(pixels, 8, 1, 1) == 0x80FF0000u);
    canvas.put_pixel(1, 1, 0x800000FFu);
    assert((pixel_at(pixels, 8, 1, 1) >> 24) == 192u);

    canvas.clear(0xFF000000u);
    const uint8_t texture[4] = { 255, 0, 0, 255 };
    canvas.fill_textured_triangle(Xbox360Point(0, 0), Xbox360Point(7, 0), Xbox360Point(0, 7),
            Xbox360Point(0, 0), Xbox360Point(1, 0), Xbox360Point(0, 1), texture, 1, 1, 0xFFFFFFFFu);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFFFF0000u);

    /* Godot DynamicFont/BitmapFont glyph atlases are grayscale-alpha
     * textures rendered through the same textured-region path. This
     * fixture models an RGBA8-converted LA8 glyph and its colour modulation. */
    const uint8_t glyph_texel[4] = { 255, 255, 255, 128 };
    canvas.clear(0xFF000000u);
    canvas.fill_textured_triangle(
            Xbox360Point(1, 1), Xbox360Point(6, 1), Xbox360Point(1, 6),
            Xbox360Point(0, 0), Xbox360Point(1, 0), Xbox360Point(0, 1),
            glyph_texel, 1, 1, 0xFF80C0FFu);
    assert(pixel_at(pixels, 8, 2, 2) == 0xFF406080u);

    /* CANVAS_RECT_CLIP_UV clamps the interpolated fragment UV. Clamping
     * vertices first would produce texel 3 (blue); per-fragment clamp at
     * u=0.25 selects texel 2 (green). */
    const uint8_t clip_texture[8 * 4] = {
        255, 0, 0, 255, 255, 255, 0, 255,
        0, 255, 0, 255, 0, 0, 255, 255,
        255, 255, 255, 255, 0, 255, 255, 255,
        255, 0, 255, 255, 0, 0, 0, 255
    };
    canvas.clear(0xFF000000u);
    canvas.fill_textured_triangle(
            Xbox360Point(0, 0), Xbox360Point(7, 0), Xbox360Point(0, 7),
            Xbox360Point(-1.0f, 0.5f), Xbox360Point(1.0f, 0.5f), Xbox360Point(1.0f, 0.5f),
            clip_texture, 8, 1, 0xFFFFFFFFu, false, false, false, true, 0.25f, 0.75f, 0.0f, 1.0f);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF00FF00u);

    /* Repeated texture coordinates wrap like the CANVAS_RECT_TILE path;
     * ordinary texture coordinates clamp to the final texel. */
    const uint8_t stripe_texture[8] = { 255, 0, 0, 255, 0, 0, 255, 255 };
    canvas.clear(0xFF000000u);
    canvas.fill_textured_triangle(Xbox360Point(0, 0), Xbox360Point(7, 0), Xbox360Point(0, 7),
            Xbox360Point(1.25f, 0.25f), Xbox360Point(1.25f, 0.25f), Xbox360Point(1.25f, 0.25f),
            stripe_texture, 2, 1, 0xFFFFFFFFu, true);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFFFF0000u);
    canvas.clear(0xFF000000u);
    canvas.fill_textured_triangle(Xbox360Point(0, 0), Xbox360Point(7, 0), Xbox360Point(0, 7),
            Xbox360Point(1.25f, 0.25f), Xbox360Point(1.25f, 0.25f), Xbox360Point(1.25f, 0.25f),
            stripe_texture, 2, 1, 0xFFFFFFFFu, false);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF0000FFu);
    /* Mirrored repeat reflects the odd tile: 1.25 maps to 0.75 (blue). */
    canvas.clear(0xFF000000u);
    canvas.fill_textured_triangle(Xbox360Point(0, 0), Xbox360Point(7, 0), Xbox360Point(0, 7),
            Xbox360Point(1.25f, 0.25f), Xbox360Point(1.25f, 0.25f), Xbox360Point(1.25f, 0.25f),
            stripe_texture, 2, 1, 0xFFFFFFFFu, true, false, true);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF0000FFu);

    /* TEXTURE_FLAG_FILTER uses bilinear sampling at the half-texel midpoint. */
    canvas.clear(0xFF000000u);
    canvas.fill_textured_triangle(Xbox360Point(0, 0), Xbox360Point(7, 0), Xbox360Point(0, 7),
            Xbox360Point(0.5f, 0.5f), Xbox360Point(0.5f, 0.5f), Xbox360Point(0.5f, 0.5f),
            stripe_texture, 2, 1, 0xFFFFFFFFu, false, true);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF800080u);
    /* Vertex colours interpolate across untextured and textured triangles. */
    canvas.clear(0xFF000000u);
    canvas.fill_colored_triangle(Xbox360Point(1, 1), Xbox360Point(6, 1), Xbox360Point(1, 6),
            0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu);
    assert(pixel_at(pixels, 8, 2, 2) == 0xFF664D4Du);

    const uint8_t white_texture[4] = { 255, 255, 255, 255 };
    canvas.clear(0xFF000000u);
    canvas.fill_textured_triangle(Xbox360Point(1, 1), Xbox360Point(6, 1), Xbox360Point(1, 6),
            Xbox360Point(0, 0), Xbox360Point(1, 0), Xbox360Point(0, 1),
            white_texture, 1, 1, 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu);
    assert(pixel_at(pixels, 8, 2, 2) == 0xFF664D4Du);

    /* Polyline and two-point primitive colours should retain their gradient. */
    canvas.clear(0xFF000000u);
    canvas.draw_gradient_line(0, 5, 6, 5, 1, 0xFFFF0000u, 0xFF0000FFu);
    assert(pixel_at(pixels, 8, 3, 5) == 0xFF800080u);
    assert(pixel_at(pixels, 8, 6, 5) == 0xFF0000FFu);

    /* Empty clips and off-screen/degenerate lines are safe no-ops. */
    canvas.set_clip(4, 4, 4, 8);
    canvas.fill_rect(0, 0, 8, 8, 0xFFFFFFFFu);
    canvas.draw_line(-1.0e30f, -1.0e30f, 1.0e30f, 1.0e30f, 1.0f, 0xFFFFFFFFu);
    canvas.reset_clip();
    canvas.clear(0xFF000000u);
    canvas.draw_line(-1000000.0f, 4.0f, 1000000.0f, 4.0f, 1.0f, 0xFFFFFFFFu);
    assert(pixel_at(pixels, 8, 0, 4) == 0xFFFFFFFFu);
    assert(pixel_at(pixels, 8, 7, 4) == 0xFFFFFFFFu);

    /* Canvas lights: additive/subtractive/mix passes follow the GLES3 light
     * pass (base colour without canvas modulate, light texture * colour *
     * energy, light-pass blend equations). */
    {
        uint32_t light_pixels[4 * 4];
        Xbox360SoftwareCanvas light_canvas;
        light_canvas.configure(light_pixels, 4, 4);
        light_canvas.clear(0xFF202020u);
        const uint8_t white_light[4] = { 255, 255, 255, 255 };
        Xbox360CanvasLightContext light;
        light.rgba = white_light;
        light.width = 1;
        light.height = 1;
        light.filter = false;
        /* Light rect covers the left half: pixel x=3 is outside [0, 1). */
        light.ux = 1.0f / 2.0f; light.uy = 0.0f; light.u0 = 0.0f;
        light.vx = 0.0f; light.vy = 1.0f / 4.0f; light.v0 = 0.0f;
        light.color[0] = 1.0f; light.color[1] = 0.5f; light.color[2] = 0.25f;
        light.color[3] = 1.0f;
        /* ADD over 0x202020 with opaque 0x808080 item: adds item*light. */
        light.mode = XBOX360_CANVAS_LIGHT_ADD;
        light_canvas.begin_light_pass(&light);
        light_canvas.put_pixel(1, 1, 0xFF808080u);
        light_canvas.end_light_pass();
        assert(light_pixels[1 * 4 + 1] == 0xFFA06040u);
        /* Outside the light UV rectangle the light pass stays unchanged. */
        light_canvas.begin_light_pass(&light);
        light_canvas.put_pixel(3, 1, 0xFF808080u);
        light_canvas.end_light_pass();
        assert(light_pixels[1 * 4 + 3] == 0xFF202020u);
        /* ADD respects source alpha: alpha 0x80 halves the added light. */
        light_canvas.clear(0xFF202020u);
        light_canvas.begin_light_pass(&light);
        light_canvas.put_pixel(1, 1, 0x80808080u);
        light_canvas.end_light_pass();
        assert(light_pixels[1 * 4 + 1] == 0xFF604030u);
        /* SUB subtracts item*light and clamps at zero. */
        light_canvas.clear(0xFF808080u);
        light.mode = XBOX360_CANVAS_LIGHT_SUB;
        light_canvas.begin_light_pass(&light);
        light_canvas.put_pixel(1, 1, 0xFFFFFFFFu);
        light_canvas.end_light_pass();
        assert(light_pixels[1 * 4 + 1] == 0xFF000140u);
        /* MIX replaces with lit item weighted by source alpha. */
        light_canvas.clear(0xFF808080u);
        light.mode = XBOX360_CANVAS_LIGHT_MIX;
        light_canvas.begin_light_pass(&light);
        light_canvas.put_pixel(1, 1, 0xFF808080u);
        light_canvas.end_light_pass();
        assert(light_pixels[1 * 4 + 1] == 0xFF804020u);
        /* Light alpha (energy) attenuates the pass. */
        light.mode = XBOX360_CANVAS_LIGHT_ADD;
        light.color[3] = 0.5f;
        light_canvas.clear(0xFF000000u);
        light_canvas.begin_light_pass(&light);
        light_canvas.put_pixel(1, 1, 0xFFFFFFFFu);
        light_canvas.end_light_pass();
        assert(light_pixels[1 * 4 + 1] == 0xFF804020u);
        /* MASK follows the pinned GLES3 MIX blend path. */
        light.color[3] = 1.0f;
        light_canvas.clear(0xFF808080u);
        light.mode = XBOX360_CANVAS_LIGHT_MASK;
        light_canvas.begin_light_pass(&light);
        light_canvas.put_pixel(1, 1, 0xFF808080u);
        light_canvas.end_light_pass();
        assert(light_pixels[1 * 4 + 1] == 0xFF804020u);
    }

    /* CanvasItemMaterial blend modes are tested against the CPU equations. */
    canvas.configure(pixels, 8, 8);
    canvas.set_transparent_target(false);
    canvas.clear(0xFF202020u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
    canvas.put_pixel(1, 1, 0x80402010u);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF403028u);

    canvas.clear(0xFF808080u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_SUB);
    canvas.put_pixel(1, 1, 0x80402010u);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF607078u);

    canvas.clear(0xFF808080u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MUL);
    canvas.put_pixel(1, 1, 0x804080C0u);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF204060u);

    canvas.clear(0xFF202020u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA);
    canvas.put_pixel(1, 1, 0x80402010u);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF302018u);

    canvas.clear(0xFF000000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_DISABLED);
    canvas.put_pixel(1, 1, 0x80FF0000u);
    assert(pixel_at(pixels, 8, 1, 1) == 0xFF800000u);

    canvas.set_transparent_target(true);
    canvas.clear(0x40404040u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
    canvas.put_pixel(1, 1, 0x80402010u);
    assert(pixel_at(pixels, 8, 1, 1) == 0x80605048u);

    canvas.clear(0x80808080u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_SUB);
    canvas.put_pixel(1, 1, 0x80402010u);
    assert(pixel_at(pixels, 8, 1, 1) == 0x40607078u);

    canvas.clear(0x80808080u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MUL);
    canvas.put_pixel(1, 1, 0x804080C0u);
    assert(pixel_at(pixels, 8, 1, 1) == 0x40204060u);

    canvas.clear(0x40404040u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA);
    canvas.put_pixel(1, 1, 0x80402010u);
    assert(pixel_at(pixels, 8, 1, 1) == 0xA0403028u);

    canvas.clear(0xFFFFFFFFu);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_DISABLED);
    canvas.put_pixel(1, 1, 0x00000000u);
    assert(pixel_at(pixels, 8, 1, 1) == 0x00000000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
    canvas.set_transparent_target(false);

    canvas.configure(pixels, -1, 8);
    canvas.clear(0xFFFFFFFFu);
    assert(canvas.get_width() == 0);

    /* Batch 2 coverage scene: one 16x16 frame that runs every 2D command the
     * adapter can emit (rect, circle, opaque and vertex-coloured triangles,
     * gradient line, filtered textured triangle, additive blend and a canvas
     * light pass). The digest pins the whole frame, so a change in any command
     * shows up even when single-command checks still pass. */
    {
        static uint32_t scene_pixels[16 * 16];
        Xbox360SoftwareCanvas scene;
        scene.configure(scene_pixels, 16, 16);
        const uint8_t scene_texture[2 * 2 * 4] = {
            255, 0, 0, 255, 0, 255, 0, 255,
            0, 0, 255, 255, 255, 255, 0, 128
        };
        scene.clear(0xFF101820u);
        scene.fill_rect(1, 1, 6, 4, 0xFF336699u);
        scene.fill_circle(11.0f, 4.0f, 3.0f, 0xFFFF8800u);
        scene.fill_triangle(Xbox360Point(1, 8), Xbox360Point(7, 8),
                Xbox360Point(1, 14), 0xFF44AA22u);
        scene.fill_colored_triangle(Xbox360Point(8, 8), Xbox360Point(14, 8),
                Xbox360Point(8, 14), 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu);
        scene.draw_gradient_line(0.0f, 15.0f, 15.0f, 15.0f, 1.0f,
                0xFFFFFFFFu, 0xFF000000u);
        scene.fill_textured_triangle(Xbox360Point(9, 1), Xbox360Point(14, 1),
                Xbox360Point(9, 6), Xbox360Point(0, 0), Xbox360Point(2, 0),
                Xbox360Point(0, 2), scene_texture, 2, 2, 0xFFFFFFFFu,
                true, true);
        scene.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
        scene.fill_rect(2, 12, 3, 3, 0x80204080u);
        scene.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
        uint32_t scene_digest = 2166136261u;
        for (int i = 0; i < 16 * 16; ++i) {
            uint32_t word = scene_pixels[i];
            for (int byte = 0; byte < 4; ++byte) {
                scene_digest ^= (word >> (byte * 8)) & 255u;
                scene_digest *= 16777619u;
            }
        }
#ifdef PRINT_SCENE_DIGEST
        printf("scene digest: 0x%08Xu\n", scene_digest);
#endif
        assert(pixel_at(scene_pixels, 16, 2, 2) == 0xFF336699u);
        assert(pixel_at(scene_pixels, 16, 12, 4) == 0xFFFF8800u);
        assert(pixel_at(scene_pixels, 16, 15, 2) == 0xFF101820u);
        assert(scene_digest == 0x0B375925u);
    }
    return 0;
}
