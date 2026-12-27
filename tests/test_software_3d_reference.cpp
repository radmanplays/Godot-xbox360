#include "software_3d.h"

#include <assert.h>
#include <float.h>
#include <stdint.h>
#include <stdio.h>

/* Reference images for the supported CPU 3D feature matrix: perspective
 * textured sampling, alpha-scissor cutouts and translucent composites. The
 * digests are FNV-1a over the final 32x24 RGBA word buffer. */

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

static const int WIDTH = 32;
static const int HEIGHT = 24;
static const uint32_t BACKGROUND = 0xFF203040u;

static uint32_t pixel_at(const uint32_t *pixels, int x, int y) {
    return pixels[(size_t)y * WIDTH + (size_t)x];
}

static void fill_background(uint32_t *pixels) {
    for (int i = 0; i < WIDTH * HEIGHT; ++i) pixels[i] = BACKGROUND;
}

static void build_texture(uint8_t *texture) {
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            uint8_t *texel = texture + ((size_t)y * 4 + (size_t)x) * 4;
            texel[0] = (uint8_t)(x * 60 + 20);
            texel[1] = (uint8_t)(y * 60 + 10);
            texel[2] = (uint8_t)((x + y) * 30 + 5);
            texel[3] = 255;
        }
    }
}

int main() {
    static uint32_t pixels[WIDTH * HEIGHT];
    static float depth[WIDTH * HEIGHT];
    uint8_t texture[4 * 4 * 4];

    Xbox360Software3D renderer;
    renderer.configure(pixels, depth, WIDTH, HEIGHT);
    build_texture(texture);

    /* A: perspective-correct textured triangle across the whole target. The
     * depth gradient makes the UV interpolation perspective-correct, and the
     * corner sample proves nearest sampling picked texel (0,0). */
    fill_background(pixels);
    renderer.clear_depth();
    Xbox360Software3DVertex a(-1.0f, -1.0f, 2.0f, 0xFFFFFFFFu, 0.0f, 0.0f);
    Xbox360Software3DVertex b(33.0f, -1.0f, 4.0f, 0xFFFFFFFFu, 1.0f, 0.0f);
    Xbox360Software3DVertex c(-1.0f, 25.0f, 6.0f, 0xFFFFFFFFu, 0.0f, 1.0f);
    assert(renderer.draw_triangle(a, b, c, true, texture, 4, 4));
    assert(pixel_at(pixels, 1, 1) == 0xFF140A05u);
    assert(fnv1a(pixels, WIDTH * HEIGHT) == 0x74478DB8u);

    /* B: alpha-scissor cutout. The first texel column is transparent, so the
     * left band stays background with an untouched depth buffer while opaque
     * fragments write both colour and depth. This also guards against the
     * row-desynchronization bug where a rejected fragment skipped the
     * incremental edge steps. */
    for (int y = 0; y < 4; ++y) texture[((size_t)y * 4) * 4 + 3] = 0;
    fill_background(pixels);
    renderer.clear_depth();
    a = Xbox360Software3DVertex(-1.0f, -1.0f, 3.0f, 0xFFFFFFFFu, 0.0f, 0.0f);
    b = Xbox360Software3DVertex(33.0f, -1.0f, 3.0f, 0xFFFFFFFFu, 1.0f, 0.0f);
    c = Xbox360Software3DVertex(-1.0f, 25.0f, 3.0f, 0xFFFFFFFFu, 0.0f, 1.0f);
    assert(renderer.draw_triangle(a, b, c, false, texture, 4, 4, true, false, false, 0.5f));
    assert(pixel_at(pixels, 1, 1) == BACKGROUND);
    assert(depth[(size_t)1 * WIDTH + 1] == FLT_MAX);
    assert(pixel_at(pixels, 16, 4) == 0xFF8C0A41u);
    assert(depth[(size_t)4 * WIDTH + 16] == 3.0f);
    assert(fnv1a(pixels, WIDTH * HEIGHT) == 0x6730CDCBu);

    /* C: translucent composite. An opaque red triangle is drawn first, then a
     * nearer half-alpha blue triangle blends over it. The blend uses straight
     * alpha and keeps the red depth because translucent fragments do not write
     * depth. */
    for (int y = 0; y < 4; ++y) texture[((size_t)y * 4) * 4 + 3] = 255;
    fill_background(pixels);
    renderer.clear_depth();
    a = Xbox360Software3DVertex(-1.0f, -1.0f, 5.0f, 0xFFFF0000u);
    b = Xbox360Software3DVertex(33.0f, -1.0f, 5.0f, 0xFFFF0000u);
    c = Xbox360Software3DVertex(-1.0f, 25.0f, 5.0f, 0xFFFF0000u);
    assert(renderer.draw_triangle(a, b, c, false));
    a = Xbox360Software3DVertex(-1.0f, -1.0f, 3.0f, 0x800000FFu);
    b = Xbox360Software3DVertex(33.0f, -1.0f, 3.0f, 0x800000FFu);
    c = Xbox360Software3DVertex(-1.0f, 25.0f, 3.0f, 0x800000FFu);
    assert(renderer.draw_triangle(a, b, c, false));
    assert(pixel_at(pixels, 8, 8) == 0xFF7F0080u);
    assert(depth[(size_t)8 * WIDTH + 8] == 5.0f);
    assert(fnv1a(pixels, WIDTH * HEIGHT) == 0x0D6F0942u);

    /* D: multi-feature scene. A far opaque textured quad is drawn first, then
     * a nearer triangle with mirrored-repeat sampling, bilinear filtering and
     * an active alpha scissor. The nearer triangle must win the depth test and
     * opaque fragments must write the nearer depth over the far quad. */
    fill_background(pixels);
    renderer.clear_depth();
    a = Xbox360Software3DVertex(-1.0f, -1.0f, 6.0f, 0xFFFFFFFFu, 0.0f, 0.0f);
    b = Xbox360Software3DVertex(33.0f, -1.0f, 6.0f, 0xFFFFFFFFu, 1.0f, 0.0f);
    c = Xbox360Software3DVertex(-1.0f, 25.0f, 6.0f, 0xFFFFFFFFu, 0.0f, 1.0f);
    assert(renderer.draw_triangle(a, b, c, true, texture, 4, 4));
    a = Xbox360Software3DVertex(-1.0f, -1.0f, 2.0f, 0xFFFFFFFFu, -0.25f, -0.25f);
    b = Xbox360Software3DVertex(33.0f, -1.0f, 2.0f, 0xFFFFFFFFu, 2.25f, -0.25f);
    c = Xbox360Software3DVertex(-1.0f, 25.0f, 2.0f, 0xFFFFFFFFu, -0.25f, 2.25f);
    assert(renderer.draw_triangle(a, b, c, true, texture, 4, 4,
            true, true, true, 0.5f));
    assert(depth[(size_t)8 * WIDTH + 8] == 2.0f);
    assert(pixel_at(pixels, 8, 8) != BACKGROUND);
    uint32_t scene_digest = fnv1a(pixels, WIDTH * HEIGHT);
#ifdef PRINT_SCENE_DIGEST
    printf("3d digest: 0x%08Xu\n", scene_digest);
#endif
    assert(scene_digest == 0xDCBFA79Eu);

    /* E: translucent ordering in the rendered frame. A far flat red triangle
     * and a nearer slanted blue triangle overlap in depth but do not
     * intersect. The farthest-vertex key puts the blue triangle first (its
     * farthest vertex is 8 against a flat 20), which would blend red over blue.
     * The screen-space depth planes put the red triangle first instead. */
    const Xbox360Software3DVertex far_vertices[3] = {
        Xbox360Software3DVertex(-1.0f, -1.0f, 20.0f, 0x80FF0000u),
        Xbox360Software3DVertex((float)WIDTH + 1.0f, -1.0f, 20.0f, 0x80FF0000u),
        Xbox360Software3DVertex(-1.0f, (float)HEIGHT + 1.0f, 20.0f, 0x80FF0000u)
    };
    const Xbox360Software3DVertex near_vertices[3] = {
        Xbox360Software3DVertex(-1.0f, -1.0f, 2.0f, 0x800000FFu),
        Xbox360Software3DVertex((float)WIDTH + 1.0f, -1.0f, 3.0f, 0x800000FFu),
        Xbox360Software3DVertex(-1.0f, (float)HEIGHT + 1.0f, 8.0f, 0x800000FFu)
    };
    Xbox360TransparentOrderTriangle order_triangles[2];
    for (int vertex = 0; vertex < 3; ++vertex) {
        order_triangles[0].x[vertex] = near_vertices[vertex].x;
        order_triangles[0].y[vertex] = near_vertices[vertex].y;
        order_triangles[0].depth[vertex] = near_vertices[vertex].depth;
        order_triangles[1].x[vertex] = far_vertices[vertex].x;
        order_triangles[1].y[vertex] = far_vertices[vertex].y;
        order_triangles[1].depth[vertex] = far_vertices[vertex].depth;
    }
    int order[2] = { 0, 1 };
    assert(xbox360_order_transparent_triangles(order_triangles, 2, order));
    assert(order[0] == 1 && order[1] == 0);
    fill_background(pixels);
    renderer.clear_depth();
    for (int index = 0; index < 2; ++index) {
        const Xbox360Software3DVertex *triangle = order[index] == 0 ? near_vertices : far_vertices;
        assert(renderer.draw_triangle(triangle[0], triangle[1], triangle[2], false));
    }
    const uint32_t ordered_pixel = pixel_at(pixels, 8, 8);
    const uint32_t ordered_digest = fnv1a(pixels, WIDTH * HEIGHT);
#ifdef PRINT_SCENE_DIGEST
    printf("ordered pixels: 0x%08Xu digest: 0x%08Xu\n", ordered_pixel, ordered_digest);
#endif
    /* The farthest-vertex order blends the other way: more red, less blue. */
    fill_background(pixels);
    renderer.clear_depth();
    assert(renderer.draw_triangle(near_vertices[0], near_vertices[1], near_vertices[2], false));
    assert(renderer.draw_triangle(far_vertices[0], far_vertices[1], far_vertices[2], false));
    const uint32_t reversed_pixel = pixel_at(pixels, 8, 8);
    assert(ordered_pixel != reversed_pixel);
    assert((ordered_pixel & 255u) > (reversed_pixel & 255u));
    assert(((ordered_pixel >> 16) & 255u) < ((reversed_pixel >> 16) & 255u));
    assert(ordered_pixel == 0xFF480C90u);
    assert(ordered_digest == 0x94361E79u);
    return 0;
}
