#include "software_3d.h"

#include <assert.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

static uint32_t pixel_at(const uint32_t *pixels, int width, int x, int y) {
    return pixels[(size_t)y * (size_t)width + (size_t)x];
}

/* Span clipping may skip only uncovered columns: every pixel centre clearly
 * inside a triangle is drawn, and nothing clearly outside it is. */
static void check_span_coverage() {
    const int size = 48;
    uint32_t pixels[size * size];
    float depth[size * size];
    Xbox360Software3D renderer;
    renderer.configure(pixels, depth, size, size);
    unsigned seed = 7;
    for (int n = 0; n < 400; ++n) {
        float p[6];
        for (int i = 0; i < 6; ++i) {
            seed = seed * 1103515245u + 12345u;
            p[i] = (float)((seed >> 16) % 960) / 10.0f - 24.0f;
        }
        for (int i = 0; i < size * size; ++i) pixels[i] = 0;
        renderer.clear_depth();
        renderer.draw_triangle(Xbox360Software3DVertex(p[0], p[1], 1, 0xFF112233u),
                Xbox360Software3DVertex(p[2], p[3], 1, 0xFF112233u),
                Xbox360Software3DVertex(p[4], p[5], 1, 0xFF112233u));
        const double area = (p[2] - p[0]) * (double)(p[5] - p[1]) - (p[3] - p[1]) * (double)(p[4] - p[0]);
        if (area > -1.0 && area < 1.0) continue;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                bool inside = true, outside = false;
                for (int e = 0; e < 3; ++e) {
                    const float *from = p + 2 * e, *to = p + 2 * ((e + 1) % 3);
                    double side = (to[0] - from[0]) * (y + 0.5 - from[1]) -
                            (to[1] - from[1]) * (x + 0.5 - from[0]);
                    if (area < 0.0) side = -side;
                    inside = inside && side > 0.001;
                    outside = outside || side < -0.001;
                }
                if (inside) assert(pixels[y * size + x] == 0xFF112233u);
                if (outside) assert(pixels[y * size + x] == 0u);
            }
        }
    }
}

static void check_flat_opaque_fast_path() {
    const int width = 96;
    const int height = 64;
    uint32_t fast_pixels[width * height];
    uint32_t reference_pixels[width * height];
    float fast_depth[width * height];
    float reference_depth[width * height];
    Xbox360Software3D fast;
    Xbox360Software3D reference;
    fast.configure(fast_pixels, fast_depth, width, height);
    reference.configure(reference_pixels, reference_depth, width, height);

    unsigned seed = 0xC001D00Du;
    for (int frame = 0; frame < 5; ++frame) {
        for (int i = 0; i < width * height; ++i) {
            fast_pixels[i] = reference_pixels[i] = 0xFF182028u;
        }
        fast.clear_depth();
        reference.clear_depth();
        for (int triangle = 0; triangle < 180; ++triangle) {
            float p[6];
            for (int i = 0; i < 6; ++i) {
                seed = seed * 1664525u + 1013904223u;
                p[i] = (float)((seed >> 8) % 1280u) / 10.0f - 16.0f;
            }
            seed = seed * 1664525u + 1013904223u;
            const float depth = 0.5f + (float)((seed >> 8) % 700u) / 100.0f;
            const uint32_t color = 0xFF000000u | ((seed >> 8) & 0x00FFFFFFu);
            const Xbox360Software3DVertex a(p[0], p[1], depth, color);
            const Xbox360Software3DVertex b(p[2], p[3], depth + 0.125f, color);
            const Xbox360Software3DVertex c(p[4], p[5], depth + 0.25f, color);
            const bool perspective = (triangle & 1) != 0;
            const bool fast_wrote = fast.draw_triangle(a, b, c, perspective);
            /* alpha_scissor=0 forces the general fragment path without rejecting
             * any opaque fragment, providing a pixel/depth reference. */
            const bool reference_wrote = reference.draw_triangle(a, b, c, perspective,
                    NULL, 0, 0, true, false, false, 0.0f);
            assert(fast_wrote == reference_wrote);
        }
        assert(memcmp(fast_pixels, reference_pixels, sizeof(fast_pixels)) == 0);
        for (int i = 0; i < width * height; ++i) {
            const float difference = fabsf(fast_depth[i] - reference_depth[i]);
            const float tolerance = 0.0001f * (1.0f + fabsf(reference_depth[i]));
            assert(difference <= tolerance);
        }
    }
}

int main() {
    check_span_coverage();
    check_flat_opaque_fast_path();
    assert(!xbox360_software_3d_should_cull(1.0, XBOX360_SOFTWARE_3D_CULL_BACK));
    assert(xbox360_software_3d_should_cull(-1.0, XBOX360_SOFTWARE_3D_CULL_BACK));
    assert(xbox360_software_3d_should_cull(1.0, XBOX360_SOFTWARE_3D_CULL_FRONT));
    assert(!xbox360_software_3d_should_cull(-1.0, XBOX360_SOFTWARE_3D_CULL_FRONT));
    assert(!xbox360_software_3d_should_cull(1.0, XBOX360_SOFTWARE_3D_CULL_DISABLED));

    uint32_t pixels[16 * 16];
    float depth[16 * 16];
    Xbox360Software3D renderer;
    renderer.configure(pixels, depth, 16, 16);

    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    const Xbox360Software3DVertex red_a(2, 2, 5, 0xFFFF0000u);
    const Xbox360Software3DVertex red_b(14, 2, 5, 0xFFFF0000u);
    const Xbox360Software3DVertex red_c(2, 14, 5, 0xFFFF0000u);
    assert(renderer.draw_triangle(red_a, red_b, red_c));
    assert(pixel_at(pixels, 16, 4, 4) == 0xFFFF0000u);
    assert(pixel_at(pixels, 16, 14, 14) == 0xFF000000u);

    /* A nearer triangle wins independently of submission order. */
    const Xbox360Software3DVertex blue_a(2, 2, 2, 0xFF0000FFu);
    const Xbox360Software3DVertex blue_b(14, 2, 2, 0xFF0000FFu);
    const Xbox360Software3DVertex blue_c(2, 14, 2, 0xFF0000FFu);
    assert(renderer.draw_triangle(blue_a, blue_b, blue_c));
    assert(!renderer.draw_triangle(red_a, red_b, red_c));
    assert(pixel_at(pixels, 16, 4, 4) == 0xFF0000FFu);

    /* Equal-depth later geometry cannot punch through the z buffer. */
    assert(!renderer.draw_triangle(blue_a, blue_b, blue_c));

    /* Orthographic mode interpolates color and depth linearly. */
    renderer.clear_depth();
    const Xbox360Software3DVertex gradient_a(1, 1, 3, 0xFFFF0000u);
    const Xbox360Software3DVertex gradient_b(15, 1, 3, 0xFF00FF00u);
    const Xbox360Software3DVertex gradient_c(1, 15, 3, 0xFF0000FFu);
    assert(renderer.draw_triangle(gradient_a, gradient_b, gradient_c, false));
    const uint32_t center = pixel_at(pixels, 16, 4, 4);
    assert(((center >> 16) & 255u) > 0u);
    assert(((center >> 8) & 255u) > 0u);
    assert((center & 255u) > 0u);

    /* A shared translucent edge is covered exactly once: no cracks and no
     * doubled source-over blend along the diagonal. */
    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    const Xbox360Software3DVertex q0(2, 2, 2, 0x80FF0000u);
    const Xbox360Software3DVertex q1(10, 2, 2, 0x80FF0000u);
    const Xbox360Software3DVertex q2(10, 10, 2, 0x80FF0000u);
    const Xbox360Software3DVertex q3(2, 10, 2, 0x80FF0000u);
    assert(renderer.draw_triangle(q0, q1, q2, false));
    assert(renderer.draw_triangle(q0, q2, q3, false));
    for (int y = 2; y < 10; ++y) {
        for (int x = 2; x < 10; ++x) {
            assert(pixel_at(pixels, 16, x, y) == 0xFF800000u);
        }
    }

    /* Fully transparent fragments do not write depth; partially transparent
     * fragments blend without hiding another transparent fragment at the
     * same depth. Opaque geometry still establishes the depth value. */
    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    const Xbox360Software3DVertex clear_a(2, 2, 2, 0x00FF0000u);
    const Xbox360Software3DVertex clear_b(14, 2, 2, 0x00FF0000u);
    const Xbox360Software3DVertex clear_c(2, 14, 2, 0x00FF0000u);
    assert(!renderer.draw_triangle(clear_a, clear_b, clear_c, false));
    assert(pixel_at(pixels, 16, 4, 4) == 0xFF000000u);
    assert(depth[4 * 16 + 4] > 1.0e30f);
    const Xbox360Software3DVertex half_red_a(2, 2, 2, 0x80FF0000u);
    const Xbox360Software3DVertex half_red_b(14, 2, 2, 0x80FF0000u);
    const Xbox360Software3DVertex half_red_c(2, 14, 2, 0x80FF0000u);
    const Xbox360Software3DVertex half_green_a(2, 2, 2, 0x8000FF00u);
    const Xbox360Software3DVertex half_green_b(14, 2, 2, 0x8000FF00u);
    const Xbox360Software3DVertex half_green_c(2, 14, 2, 0x8000FF00u);
    assert(renderer.draw_triangle(half_red_a, half_red_b, half_red_c, false));
    assert(renderer.draw_triangle(half_green_a, half_green_b, half_green_c, false));
    assert(pixel_at(pixels, 16, 4, 4) == 0xFF408000u);
    assert(depth[4 * 16 + 4] > 1.0e30f);
    assert(renderer.draw_triangle(blue_a, blue_b, blue_c, false));
    assert(pixel_at(pixels, 16, 4, 4) == 0xFF0000FFu);
    assert(fabsf(depth[4 * 16 + 4] - 2.0f) < 0.00001f);

    /* Texture reads use RGBA8 data, wrap or clamp UVs as selected, and
     * multiply the sampled texel by the interpolated vertex/material colour. */
    const uint8_t rgba[16] = {
        255, 0, 0, 255,    0, 255, 0, 255,
        0, 0, 255, 255,    255, 255, 255, 255
    };
    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    const Xbox360Software3DVertex ta(1, 1, 2, 0xFFFFFFFFu, 1.25f, 0.25f);
    const Xbox360Software3DVertex tb(14, 1, 2, 0xFFFFFFFFu, 1.25f, 0.25f);
    const Xbox360Software3DVertex tc(1, 14, 2, 0xFFFFFFFFu, 1.25f, 0.25f);
    assert(renderer.draw_triangle(ta, tb, tc, false, rgba, 2, 2, false));
    assert(pixel_at(pixels, 16, 3, 3) == 0xFF00FF00u); // clamped to texel (1,0)

    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    assert(renderer.draw_triangle(ta, tb, tc, false, rgba, 2, 2, true));
    assert(pixel_at(pixels, 16, 3, 3) == 0xFFFF0000u); // wrapped to texel (0,0)

    /* Mirrored repeat reflects u=1.25 to 0.75, selecting the green top-right texel. */
    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    assert(renderer.draw_triangle(ta, tb, tc, false, rgba, 2, 2, true, false, true));
    assert(pixel_at(pixels, 16, 3, 3) == 0xFF00FF00u);

    /* The 3D material sampler honors TEXTURE_FLAG_FILTER; the normalized
     * center coordinate bilinearly averages all four 2x2 texels. */
    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    const Xbox360Software3DVertex center_uv_a(1, 1, 2, 0xFFFFFFFFu, 0.5f, 0.5f);
    const Xbox360Software3DVertex center_uv_b(14, 1, 2, 0xFFFFFFFFu, 0.5f, 0.5f);
    const Xbox360Software3DVertex center_uv_c(1, 14, 2, 0xFFFFFFFFu, 0.5f, 0.5f);
    assert(renderer.draw_triangle(center_uv_a, center_uv_b, center_uv_c,
            false, rgba, 2, 2, false, true));
    assert(pixel_at(pixels, 16, 3, 3) == 0xFF808080u);

    /* Finite source UVs can overflow during perspective interpolation when
     * paired with a very near depth. The sampler must reject the resulting
     * infinity before converting it to an integer texel coordinate. */
    for (size_t i = 0; i < 16 * 16; ++i) pixels[i] = 0xFF000000u;
    renderer.clear_depth();
    const Xbox360Software3DVertex huge_uv_a(1, 1, 0.001f, 0xFFFFFFFFu, 3.402823466e+38F, 0.0f);
    const Xbox360Software3DVertex huge_uv_b(14, 1, 0.001f, 0xFFFFFFFFu, 3.402823466e+38F, 0.0f);
    const Xbox360Software3DVertex huge_uv_c(1, 14, 0.001f, 0xFFFFFFFFu, 3.402823466e+38F, 0.0f);
    assert(renderer.draw_triangle(huge_uv_a, huge_uv_b, huge_uv_c, true, rgba, 2, 2, true));
    assert(pixel_at(pixels, 16, 3, 3) == 0xFFFFFFFFu);

    /* Coordinates far outside the viewport clip safely before integer casts. */
    renderer.clear_depth();
    const Xbox360Software3DVertex huge_a(-1.0e30f, -1.0e30f, 4, 0xFFFFFFFFu);
    const Xbox360Software3DVertex huge_b(1.0e30f, -1.0e30f, 4, 0xFFFFFFFFu);
    const Xbox360Software3DVertex huge_c(0, 1.0e30f, 4, 0xFFFFFFFFu);
    assert(renderer.draw_triangle(huge_a, huge_b, huge_c, false));

    /* Degenerate, invalid-depth and non-finite triangles are rejected. */
    const Xbox360Software3DVertex flat_a(1, 1, 1, 0xFFFFFFFFu);
    const Xbox360Software3DVertex flat_b(2, 2, 1, 0xFFFFFFFFu);
    const Xbox360Software3DVertex flat_c(3, 3, 1, 0xFFFFFFFFu);
    assert(!renderer.draw_triangle(flat_a, flat_b, flat_c));
    const Xbox360Software3DVertex behind_a(1, 1, -1, 0xFFFFFFFFu);
    assert(!renderer.draw_triangle(behind_a, flat_b, flat_c));
    const Xbox360Software3DVertex nan_a(1.0f / 0.0f, 1, 1, 0xFFFFFFFFu);
    assert(!renderer.draw_triangle(nan_a, flat_b, flat_c));

    renderer.configure(0, 0, 16, 16);
    assert(renderer.get_width() == 0);
    return 0;
}
