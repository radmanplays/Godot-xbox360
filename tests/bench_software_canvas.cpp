#include "software_canvas.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdint.h>
#include <vector>

/* Host-only 2D software canvas microbenchmark. It measures opaque and alpha
 * textured triangles on a 720p ARGB32 framebuffer, not a full Godot frame or
 * PowerPC console performance. Build with -O3. */
int main(int argc, char **argv) {
    const int width = 1280;
    const int height = 720;
    const int texture_width = 256;
    const int texture_height = 256;
    const int frames = argc > 1 ? std::atoi(argv[1]) : 60;
    if (frames <= 0) return 2;

    std::vector<uint32_t> pixels((size_t)width * (size_t)height);
    std::vector<uint8_t> texture((size_t)texture_width * (size_t)texture_height * 4);
    for (int y = 0; y < texture_height; ++y) {
        for (int x = 0; x < texture_width; ++x) {
            uint8_t *pixel = &texture[((size_t)y * texture_width + x) * 4];
            pixel[0] = (uint8_t)(x * 255 / texture_width);
            pixel[1] = (uint8_t)(y * 255 / texture_height);
            pixel[2] = (uint8_t)((x ^ y) & 255);
            pixel[3] = 255;
        }
    }

    Xbox360SoftwareCanvas canvas;
    canvas.configure(pixels.data(), width, height);
    const Xbox360Point a(0.0f, 0.0f);
    const Xbox360Point b((float)width, 0.0f);
    const Xbox360Point c((float)width, (float)height);
    const Xbox360Point d(0.0f, (float)height);
    const Xbox360Point uv_a(0.0f, 0.0f), uv_b(1.0f, 0.0f), uv_c(1.0f, 1.0f), uv_d(0.0f, 1.0f);

    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        canvas.clear(0xFF101820u);
        canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
        canvas.fill_textured_triangle(a, b, c, uv_a, uv_b, uv_c,
                texture.data(), texture_width, texture_height, 0xFFFFFFFFu, true, true);
        canvas.fill_textured_triangle(a, c, d, uv_a, uv_c, uv_d,
                texture.data(), texture_width, texture_height, 0xFFFFFFFFu, true, true);
        canvas.set_blend_mode(XBOX360_CANVAS_BLEND_ADD);
        canvas.set_clip(64, 64, width - 64, height - 64);
        canvas.fill_rect(100, 100, 300, 200, 0x40204080u);
        canvas.reset_clip();
    }
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();
    const double elapsed_ms = std::chrono::duration<double, std::milli>(end - start).count();
    const double frame_ms = elapsed_ms / (double)frames;
    std::printf("%dx%d 2D textured + blended canvas: %.2f ms/frame, %.1f FPS, %zu framebuffer bytes\n",
            width, height, frame_ms, frame_ms > 0.0 ? 1000.0 / frame_ms : 0.0,
            pixels.size() * sizeof(uint32_t));
    canvas.set_blend_mode(XBOX360_CANVAS_BLEND_MIX);
    const uint32_t opaque_rect_color = 0xFF336699u;
    const std::chrono::steady_clock::time_point fast_fill_start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        canvas.fill_rect(0, 0, width, height, opaque_rect_color);
    }
    const std::chrono::steady_clock::time_point fast_fill_end = std::chrono::steady_clock::now();
    const double fast_fill_ms = std::chrono::duration<double, std::milli>(
            fast_fill_end - fast_fill_start).count() / (double)frames;

    const std::chrono::steady_clock::time_point general_fill_start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) canvas.put_pixel(x, y, opaque_rect_color);
        }
    }
    const std::chrono::steady_clock::time_point general_fill_end = std::chrono::steady_clock::now();
    const double general_fill_ms = std::chrono::duration<double, std::milli>(
            general_fill_end - general_fill_start).count() / (double)frames;
    std::printf("720p opaque rectangle: row fill %.2f ms/frame, per-pixel %.2f ms/frame, %.2fx speedup\\n",
            fast_fill_ms, general_fill_ms,
            fast_fill_ms > 0.0 ? general_fill_ms / fast_fill_ms : 0.0);
    return 0;
}
