#include "software_3d.h"
#include "software_canvas.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Mixed 2D/3D composition fixture. The scene pass and the canvas pass share one
 * colour target, exactly like the Xbox 360 rasterizer, which draws the 3D scene
 * first and then the CanvasItems over it. The fixture checks three things:
 *  - the 2D pass paints over the 3D pixels it covers and leaves the rest alone,
 *  - the 2D clip limits the 2D pass and not the 3D pass,
 *  - the 2D pass never touches the 3D depth buffer.
 * This is a host fixture over the two CPU rasterizers, not a Godot scene
 * captured through the VisualServer path. */

static const int WIDTH = 24;
static const int HEIGHT = 24;
static const uint32_t BACKGROUND = 0xFF203040u;

static uint32_t pixel_at(const uint32_t *pixels, int x, int y) {
    return pixels[(size_t)y * (size_t)WIDTH + (size_t)x];
}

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

int main() {
    static uint32_t pixels[WIDTH * HEIGHT];
    static float depth[WIDTH * HEIGHT];
    static float depth_before[WIDTH * HEIGHT];
    const uint8_t quad_texture[4] = { 0x40, 0x50, 0x60, 255 };

    /* 3D pass: a full-target textured quad at depth 6, then an opaque green
     * quad over the left half at depth 2. The green quad must win the depth
     * test and the depth buffer must record it. */
    for (int i = 0; i < WIDTH * HEIGHT; ++i) pixels[i] = BACKGROUND;
    Xbox360Software3D renderer;
    renderer.configure(pixels, depth, WIDTH, HEIGHT);
    renderer.clear_depth();
    Xbox360Software3DVertex a(-1.0f, -1.0f, 6.0f, 0xFFFFFFFFu, 0.0f, 0.0f);
    Xbox360Software3DVertex b((float)WIDTH + 1.0f, -1.0f, 6.0f, 0xFFFFFFFFu, 1.0f, 0.0f);
    Xbox360Software3DVertex c(-1.0f, (float)HEIGHT + 1.0f, 6.0f, 0xFFFFFFFFu, 0.0f, 1.0f);
    assert(renderer.draw_triangle(a, b, c, true, quad_texture, 1, 1));
    a = Xbox360Software3DVertex((float)WIDTH + 1.0f, -1.0f, 6.0f, 0xFFFFFFFFu, 1.0f, 0.0f);
    b = Xbox360Software3DVertex((float)WIDTH + 1.0f, (float)HEIGHT + 1.0f, 6.0f, 0xFFFFFFFFu, 1.0f, 1.0f);
    c = Xbox360Software3DVertex(-1.0f, (float)HEIGHT + 1.0f, 6.0f, 0xFFFFFFFFu, 0.0f, 1.0f);
    assert(renderer.draw_triangle(a, b, c, true, quad_texture, 1, 1));
    a = Xbox360Software3DVertex(0.0f, 0.0f, 2.0f, 0xFF00FF00u);
    b = Xbox360Software3DVertex((float)WIDTH / 2.0f, 0.0f, 2.0f, 0xFF00FF00u);
    c = Xbox360Software3DVertex((float)WIDTH / 2.0f, (float)HEIGHT, 2.0f, 0xFF00FF00u);
    assert(renderer.draw_triangle(a, b, c, false));
    a = Xbox360Software3DVertex(0.0f, 0.0f, 2.0f, 0xFF00FF00u);
    b = Xbox360Software3DVertex((float)WIDTH / 2.0f, (float)HEIGHT, 2.0f, 0xFF00FF00u);
    c = Xbox360Software3DVertex(0.0f, (float)HEIGHT, 2.0f, 0xFF00FF00u);
    assert(renderer.draw_triangle(a, b, c, false));

    assert(pixel_at(pixels, 2, 2) == 0xFF00FF00u);
    assert(pixel_at(pixels, 14, 2) == 0xFF405060u);
    assert(depth[(size_t)2 * WIDTH + 2] == 2.0f);
    /* Perspective interpolation leaves a small float error on the far depth. */
    assert(fabsf(depth[(size_t)2 * WIDTH + 14] - 6.0f) < 1.0e-4f);
    memcpy(depth_before, depth, sizeof(depth));

    /* 2D pass over the same colour target. The clip makes the big translucent
     * fill and the additive rectangle bottom-right only. */
    Xbox360SoftwareCanvas canvas;
    canvas.configure(pixels, WIDTH, HEIGHT);
    canvas.set_clip(12, 12, WIDTH, HEIGHT);
    canvas.fill_rect(0, 0, WIDTH, HEIGHT, 0xFF336699u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
    canvas.fill_rect(12, 12, 6, 6, 0x80FF0000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
    canvas.reset_clip();

    /* CanvasItems drawn after the reset cover 3D pixels again. */
    canvas.fill_rect(0, 0, 4, 4, 0xFFAA0000u);
    canvas.draw_line(4.0f, 10.0f, 20.0f, 10.0f, 1.0f, 0xFFFFFFFFu);

    /* The clipped fill covers the bottom-right quadrant only. */
    assert(pixel_at(pixels, 20, 20) == 0xFF336699u);
    assert(pixel_at(pixels, 23, 11) == 0xFF405060u);
    /* The additive rectangle sits inside the clip over the fill. */
    assert(pixel_at(pixels, 13, 13) == 0xFFB36699u);
    /* A later unclipped rectangle paints over the 3D triangle. */
    assert(pixel_at(pixels, 2, 2) == 0xFFAA0000u);
    /* The 2D line paints over the 3D quad outside the earlier clip. */
    assert(pixel_at(pixels, 10, 10) == 0xFFFFFFFFu);
    assert(pixel_at(pixels, 20, 10) == 0xFFFFFFFFu);
    /* 3D pixels that no CanvasItem covers keep their scene colour. */
    assert(pixel_at(pixels, 14, 2) == 0xFF405060u);
    assert(pixel_at(pixels, 8, 3) == 0xFF00FF00u);
    /* The 2D pass does not write depth. */
    for (int i = 0; i < WIDTH * HEIGHT; ++i) {
        assert(depth[i] == depth_before[i]);
    }

    const uint32_t composition_digest = fnv1a(pixels, WIDTH * HEIGHT);
#ifdef PRINT_SCENE_DIGEST
    printf("mixed composition digest: 0x%08Xu\n", composition_digest);
#endif
    assert(composition_digest == 0x40DCAA6Cu);
    return 0;
}
