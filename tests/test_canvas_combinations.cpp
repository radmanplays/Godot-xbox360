#include "software_canvas.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>

/* Combination fixtures for the software canvas. tests/test_software_canvas.cpp
 * checks one command at a time; this file checks what happens when commands
 * are combined: painter order across overlapping items, the single clip
 * rectangle, clip replacement, texture sampling under a clip and blend-mode
 * transitions in draw order. The canvas keeps no clip stack, so the fixtures
 * pin that a second set_clip replaces the first instead of intersecting it. */

static const int WIDTH = 12;
static const int HEIGHT = 12;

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
    Xbox360SoftwareCanvas canvas;
    canvas.configure(pixels, WIDTH, HEIGHT);

    /* 1. Painter order: three opaque rectangles overlap, so the last draw wins
     * in the overlap and earlier colours stay outside it. Redrawing the first
     * rectangle moves it back on top, which proves the order is the draw
     * order and not an item sort. */
    canvas.clear(0xFF000000u);
    canvas.fill_rect(1, 1, 6, 6, 0xFF112233u);
    canvas.fill_rect(3, 3, 6, 6, 0xFF445566u);
    canvas.fill_rect(5, 5, 6, 6, 0xFF778899u);
    assert(pixel_at(pixels, 2, 2) == 0xFF112233u);
    assert(pixel_at(pixels, 4, 4) == 0xFF445566u);
    assert(pixel_at(pixels, 7, 7) == 0xFF778899u);
    assert(pixel_at(pixels, 11, 11) == 0xFF000000u);
    canvas.fill_rect(1, 1, 6, 6, 0xFF112233u);
    assert(pixel_at(pixels, 4, 4) == 0xFF112233u);
    assert(pixel_at(pixels, 6, 6) == 0xFF112233u);

    /* 2. One clip rectangle holds back every command, and reset_clip restores
     * the whole target for the next item. */
    canvas.clear(0xFF000000u);
    canvas.set_clip(2, 2, 6, 6);
    canvas.fill_rect(0, 0, WIDTH, HEIGHT, 0xFFFF0000u);
    assert(pixel_at(pixels, 2, 2) == 0xFFFF0000u);
    assert(pixel_at(pixels, 5, 5) == 0xFFFF0000u);
    assert(pixel_at(pixels, 1, 1) == 0xFF000000u);
    assert(pixel_at(pixels, 6, 6) == 0xFF000000u);
    canvas.reset_clip();
    canvas.fill_rect(0, 0, WIDTH, HEIGHT, 0xFF00FF00u);
    assert(pixel_at(pixels, 0, 0) == 0xFF00FF00u);
    assert(pixel_at(pixels, 11, 11) == 0xFF00FF00u);

    /* 3. A second set_clip replaces the first rectangle; it does not intersect
     * with it. Nested clips need a clip stack, which the canvas does not have. */
    canvas.clear(0xFF000000u);
    canvas.set_clip(2, 2, 8, 8);
    canvas.set_clip(4, 4, WIDTH, HEIGHT);
    canvas.fill_rect(0, 0, WIDTH, HEIGHT, 0xFFFF0000u);
    assert(pixel_at(pixels, 4, 4) == 0xFFFF0000u);
    assert(pixel_at(pixels, 11, 11) == 0xFFFF0000u);
    assert(pixel_at(pixels, 3, 3) == 0xFF000000u);
    canvas.reset_clip();

    /* 4. A textured item under a clip writes texels only inside the clip. The
     * triangle covers the whole target, so a pixel outside the clip but inside
     * the triangle must keep the cleared colour. */
    {
        const uint8_t texel[4] = { 32, 192, 64, 255 };
        canvas.clear(0xFF000000u);
        canvas.set_clip(2, 2, 6, 6);
        canvas.fill_textured_triangle(
                Xbox360Point(0, 0), Xbox360Point(WIDTH, 0), Xbox360Point(0, HEIGHT),
                Xbox360Point(0, 0), Xbox360Point(1, 0), Xbox360Point(0, 1),
                texel, 1, 1, 0xFFFFFFFFu);
        assert(pixel_at(pixels, 3, 3) == 0xFF20C040u);
        assert(pixel_at(pixels, 1, 1) == 0xFF000000u);
        assert(pixel_at(pixels, 6, 3) == 0xFF000000u);
        assert(pixel_at(pixels, 9, 9) == 0xFF000000u);
        canvas.reset_clip();
    }

    /* 5. Blend modes apply in draw order at one pixel. Each step uses an opaque
     * source except the last, so the expected words follow the CPU equations
     * directly. */
    canvas.clear(0xFF000000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
    canvas.put_pixel(1, 1, 0xFFFF0000u);
    assert(pixel_at(pixels, 1, 1) == 0xFFFF0000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
    canvas.put_pixel(1, 1, 0xFF008000u);
    assert(pixel_at(pixels, 1, 1) == 0xFFFF8000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MUL);
    canvas.put_pixel(1, 1, 0xFF808080u);
    assert(pixel_at(pixels, 1, 1) == 0xFF804000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_SUB);
    canvas.put_pixel(1, 1, 0xFF404040u);
    assert(pixel_at(pixels, 1, 1) == 0xFF400000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_PREMULTIPLIED_ALPHA);
    canvas.put_pixel(1, 1, 0x80FFFFFFu);
    assert(pixel_at(pixels, 1, 1) == 0xFFA08080u);
    canvas.set_transparent_target(true);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_DISABLED);
    canvas.put_pixel(1, 1, 0x00000000u);
    assert(pixel_at(pixels, 1, 1) == 0x00000000u);
    canvas.set_transparent_target(false);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);

    /* 6. A blend mode and a clip together: the additive rectangle changes
     * pixels only inside the clip, and the destination alpha of an opaque
     * target is unchanged. */
    canvas.clear(0xFF000000u);
    canvas.set_clip(2, 2, 6, 6);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
    canvas.fill_rect(0, 0, WIDTH, HEIGHT, 0xFF404040u);
    assert(pixel_at(pixels, 3, 3) == 0xFF404040u);
    assert(pixel_at(pixels, 1, 1) == 0xFF000000u);
    assert(pixel_at(pixels, 6, 6) == 0xFF000000u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
    canvas.reset_clip();

    /* 7. One combined frame: overlapping rectangles, then a clipped
     * translucent fill, then additive and multiply rectangles inside the same
     * clip. The digest pins the whole 12x12 result, so a change in painter
     * order, clip bounds or blend equations shows up even when the single
     * checks still pass. */
    canvas.clear(0xFF101010u);
    canvas.fill_rect(0, 0, 8, 8, 0xFF203040u);
    canvas.fill_rect(4, 4, 8, 8, 0xFF405060u);
    canvas.set_clip(2, 2, 10, 10);
    canvas.fill_rect(0, 0, WIDTH, HEIGHT, 0x80C02010u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
    canvas.fill_rect(6, 6, 4, 4, 0xFF102030u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MUL);
    canvas.fill_rect(8, 8, 2, 2, 0xFF808080u);
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
    canvas.reset_clip();
    assert(pixel_at(pixels, 1, 1) == 0xFF203040u);
    assert(pixel_at(pixels, 3, 3) == 0xFF702828u);
    assert(pixel_at(pixels, 9, 9) == 0xFF482C34u);
    assert(pixel_at(pixels, 6, 6) == 0xFF905868u);
    assert(pixel_at(pixels, 10, 10) == 0xFF405060u);
    assert(pixel_at(pixels, 11, 11) == 0xFF405060u);
    assert(pixel_at(pixels, 0, 11) == 0xFF101010u);
    const uint32_t combination_digest = fnv1a(pixels, WIDTH * HEIGHT);
#ifdef PRINT_SCENE_DIGEST
    printf("canvas combination digest: 0x%08Xu\n", combination_digest);
#endif
    assert(combination_digest == 0x0E2A71C5u);
    return 0;
}
