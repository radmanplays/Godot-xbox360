#include "software_3d.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdint.h>
#include <vector>

/* Host-only software rasterizer microbenchmark. This deliberately measures a
 * 720p perspective-correct textured quad and depth clear, not a complete
 * Godot frame and not Xbox 360/PowerPC performance. Build with -O3. */
int main(int argc, char **argv) {
    const int width = 1280;
    const int height = 720;
    const int texture_width = 512;
    const int texture_height = 512;
    const int frames = argc > 1 ? std::atoi(argv[1]) : 60;
    if (frames <= 0) return 2;

    std::vector<uint32_t> pixels((size_t)width * (size_t)height);
    std::vector<float> depth((size_t)width * (size_t)height);
    std::vector<uint8_t> texture((size_t)texture_width * (size_t)texture_height * 4);
    for (size_t i = 0; i < texture.size(); i += 4) {
        texture[i + 0] = 128;
        texture[i + 1] = 160;
        texture[i + 2] = 220;
        texture[i + 3] = 255;
    }

    Xbox360Software3D renderer;
    renderer.configure(pixels.data(), depth.data(), width, height);
    const Xbox360Software3DVertex a(0, 0, 2, 0xFFFFFFFFu, 0, 0);
    const Xbox360Software3DVertex b((float)width, 0, 4, 0xFFFFFFFFu, 1, 0);
    const Xbox360Software3DVertex c((float)width, (float)height, 4, 0xFFFFFFFFu, 1, 1);
    const Xbox360Software3DVertex d(0, (float)height, 2, 0xFFFFFFFFu, 0, 1);

    size_t submitted_triangles = 0;
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        renderer.clear_depth();
        if (renderer.draw_triangle(a, b, c, true, texture.data(), texture_width, texture_height, true)) {
            ++submitted_triangles;
        }
        if (renderer.draw_triangle(a, c, d, true, texture.data(), texture_width, texture_height, true)) {
            ++submitted_triangles;
        }
    }
    const std::chrono::steady_clock::time_point end = std::chrono::steady_clock::now();

    const double elapsed_ms = std::chrono::duration<double, std::milli>(end - start).count();
    const double frame_ms = elapsed_ms / (double)frames;
    const double frames_per_second = frame_ms > 0.0 ? 1000.0 / frame_ms : 0.0;
    std::printf("%dx%d perspective textured quad: %.2f ms/frame, %.1f FPS, %lu triangle submissions\n",
            width, height, frame_ms, frames_per_second, (unsigned long)submitted_triangles);
    return submitted_triangles == (size_t)frames * 2 ? 0 : 1;
}
