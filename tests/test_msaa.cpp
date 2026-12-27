/* Host tests for CPU multisample storage, rasterization and resolve. */
#include <assert.h>
#include <float.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#include "software_3d.h"

namespace {

const uint32_t WHITE = 0xFFFFFFFFu;
const uint32_t BLACK = 0xFF000000u;

struct Surface {
    int width;
    int height;
    int samples;
    std::vector<uint32_t> color;
    std::vector<float> depth;
    std::vector<uint32_t> sample_color;
    std::vector<float> sample_depth;
    Xbox360Software3D rasterizer;

    Surface(int p_width, int p_height, int p_samples) :
            width(p_width), height(p_height), samples(p_samples) {
        const size_t count = (size_t)width * (size_t)height;
        color.assign(count, BLACK);
        depth.assign(count, FLT_MAX);
        rasterizer.configure(color.data(), depth.data(), width, height);
        if (samples > 1) {
            sample_color.assign(count * (size_t)samples, BLACK);
            sample_depth.assign(count * (size_t)samples, FLT_MAX);
            rasterizer.set_sample_buffers(sample_color.data(), sample_depth.data(), samples);
        }
    }

    uint32_t at(int x, int y) const { return color[(size_t)y * (size_t)width + (size_t)x]; }
    float depth_at(int x, int y) const { return depth[(size_t)y * (size_t)width + (size_t)x]; }
};

void test_sample_offsets() {
    for (int count = 2; count <= 4; count += 2) {
        float seen[4][2];
        for (int sample = 0; sample < count; ++sample) {
            float x = -1.0f;
            float y = -1.0f;
            xbox360_msaa_sample_offset(sample, count, &x, &y);
            assert(x >= 0.0f && x < 1.0f);
            assert(y >= 0.0f && y < 1.0f);
            for (int other = 0; other < sample; ++other) {
                assert(!(seen[other][0] == x && seen[other][1] == y));
            }
            seen[sample][0] = x;
            seen[sample][1] = y;
        }
    }
    float x = 0.0f;
    float y = 0.0f;
    xbox360_msaa_sample_offset(7, 8, &x, &y);
    assert(x == 0.5f && y == 0.5f);
    xbox360_msaa_sample_offset(-1, 4, &x, &y);
    assert(x == 0.375f && y == 0.125f);
    xbox360_msaa_sample_offset(0, 4, NULL, NULL);
}

void test_resolve_average_and_depth() {
    const uint32_t samples[4] = { 0xFF000000u, 0xFFFF0000u, 0xFF00FF00u, 0xFF0000FFu };
    const uint32_t resolved = xbox360_resolve_msaa_samples(samples, 4);
    /* Channel order in the packed colour is A, R, G, B. Every colour channel
     * is 255 in exactly one sample, so it resolves to 255 / 4 = 64. Alpha is
     * 255 in all samples and stays 255. */
    assert(((resolved >> 24) & 255u) == 255u);
    assert(((resolved >> 16) & 255u) == 64u);
    assert(((resolved >> 8) & 255u) == 64u);
    assert((resolved & 255u) == 64u);
    assert(xbox360_resolve_msaa_samples(NULL, 4) == 0xFF000000u);
    assert(xbox360_resolve_msaa_samples(samples, 0) == 0xFF000000u);
}

void test_multisample_edge_is_antialiased() {
    /* A triangle whose diagonal edge cuts one pixel column. The multisampled
     * frame must contain a partially covered pixel, which a single-sample
     * raster cannot produce with opaque colours. */
    const int size = 8;
    Surface single(size, size, 1);
    Surface multisample(size, size, 4);
    const Xbox360Software3DVertex a(0.0f, 0.0f, 1.0f, WHITE);
    const Xbox360Software3DVertex b((float)size, 0.0f, 1.0f, WHITE);
    const Xbox360Software3DVertex c(0.0f, (float)size, 1.0f, WHITE);
    assert(single.rasterizer.draw_triangle(a, b, c, false));
    assert(multisample.rasterizer.draw_triangle(a, b, c, false));
    assert(multisample.rasterizer.get_sample_count() == 4);
    assert(multisample.rasterizer.resolve_samples());

    bool single_partial = false;
    bool resolved_partial = false;
    int resolved_dark = 0;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const uint32_t single_pixel = single.at(x, y);
            if (((single_pixel >> 16) & 255u) > 0u &&
                    ((single_pixel >> 16) & 255u) < 255u) single_partial = true;
            const uint32_t pixel = multisample.at(x, y);
            const uint32_t red = (pixel >> 16) & 255u;
            if (red > 0u && red < 255u) resolved_partial = true;
            /* Coverage is per sample: an uncovered sample keeps the clear
             * colour, so a resolved pixel cannot be brighter than the clear
             * value unless a sample wrote it. */
            if (red == 0u) ++resolved_dark;
        }
    }
    assert(!single_partial);
    assert(resolved_partial);
    assert(resolved_dark > 0);
    /* The fully covered corner pixel stays opaque white. */
    assert(multisample.at(0, 0) == WHITE);
    assert(single.at(0, 0) == WHITE);
}

void test_multisample_depth_and_idempotent_resolve() {
    const int size = 4;
    Surface surface(size, size, 2);
    const Xbox360Software3DVertex near_a(0.0f, 0.0f, 2.0f, WHITE);
    const Xbox360Software3DVertex near_b((float)size, 0.0f, 2.0f, WHITE);
    const Xbox360Software3DVertex near_c(0.0f, (float)size, 2.0f, WHITE);
    const Xbox360Software3DVertex far_a(0.0f, 0.0f, 6.0f, 0xFF0000FFu);
    const Xbox360Software3DVertex far_b((float)size, 0.0f, 6.0f, 0xFF0000FFu);
    const Xbox360Software3DVertex far_c(0.0f, (float)size, 6.0f, 0xFF0000FFu);
    assert(surface.rasterizer.draw_triangle(far_a, far_b, far_c, false));
    assert(surface.rasterizer.draw_triangle(near_a, near_b, near_c, false));
    assert(surface.rasterizer.resolve_samples());
    const float resolved_depth = surface.depth_at(0, 0);
    assert(resolved_depth < 3.0f);
    const uint32_t first_pixel = surface.at(0, 0);
    assert(surface.rasterizer.resolve_samples());
    assert(surface.at(0, 0) == first_pixel);
    assert(surface.depth_at(0, 0) == resolved_depth);
}

void test_clear_and_sync_sample_state() {
    const int size = 2;
    Surface surface(size, size, 4);
    surface.rasterizer.clear_samples(0xFF336699u);
    assert(surface.at(0, 0) == 0xFF336699u);
    assert(surface.depth_at(1, 1) >= 3.402823466e+38F);
    /* A base-only change is picked up by sync_samples before the next pass. */
    surface.color[3] = BLACK;
    surface.rasterizer.sync_samples();
    assert(surface.rasterizer.resolve_samples());
    assert(surface.at(1, 1) == BLACK);
    /* A single-sample rasterizer ignores the sample API. */
    Surface single(size, size, 1);
    assert(single.rasterizer.get_sample_count() == 1);
    assert(!single.rasterizer.resolve_samples());
    single.rasterizer.set_sample_buffers(NULL, NULL, 4);
    assert(single.rasterizer.get_sample_count() == 1);
}

} // namespace

int main() {
    test_sample_offsets();
    test_resolve_average_and_depth();
    test_multisample_edge_is_antialiased();
    test_multisample_depth_and_idempotent_resolve();
    test_clear_and_sync_sample_state();
    printf("MSAA host tests passed\n");
    return 0;
}
