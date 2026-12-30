#include "rendering_features.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdint.h>
#include <vector>

/*
 * Host-only nearest RGBA8 sampler benchmark.
 * Compare xbox360_sample_texture_rgba8's direct byte-to-ARGB path against the
 * previous generic byte->float->byte path on the exact same texels and UVs.
 * This is a CPU microbenchmark, not a full Godot frame or console FPS.
 */
static uint32_t sample_nearest_reference(const Xbox360TextureMipLevel &level,
        double u, double v, bool repeat, bool mirrored_repeat) {
    u = xbox360_texture_wrap_coordinate_double(u, repeat, mirrored_repeat);
    v = xbox360_texture_wrap_coordinate_double(v, repeat, mirrored_repeat);
    float rgba[4];
    xbox360_sample_mip_level(level, u, v, repeat, mirrored_repeat, false, false, rgba);
    return ((uint32_t)xbox360_float_to_u8(rgba[3]) << 24) |
            ((uint32_t)xbox360_float_to_u8(rgba[0]) << 16) |
            ((uint32_t)xbox360_float_to_u8(rgba[1]) << 8) |
            (uint32_t)xbox360_float_to_u8(rgba[2]);
}

int main(int argc, char **argv) {
    const int width = 1280;
    const int height = 720;
    const int texture_width = 256;
    const int texture_height = 256;
    const int frames = argc > 1 ? std::atoi(argv[1]) : 20;
    if (frames <= 0) return 2;

    std::vector<uint8_t> texture((size_t)texture_width * texture_height * 4);
    for (int y = 0; y < texture_height; ++y) {
        for (int x = 0; x < texture_width; ++x) {
            uint8_t *pixel = &texture[((size_t)y * texture_width + x) * 4];
            pixel[0] = (uint8_t)(x * 255 / texture_width);
            pixel[1] = (uint8_t)(y * 255 / texture_height);
            pixel[2] = (uint8_t)((x * 17 + y * 31) & 255);
            pixel[3] = (uint8_t)((x + y) & 255);
        }
    }

    const Xbox360TextureMipLevel level(texture.data(), texture_width, texture_height);
    Xbox360TextureSampling sampling;
    sampling.mips = &level;
    sampling.mip_count = 1;
    sampling.repeat = true;
    sampling.filter = false;
    sampling.srgb_to_linear = false;

    uint64_t fast_checksum = 0;
    const std::chrono::steady_clock::time_point fast_start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        for (int y = 0; y < height; ++y) {
            const double v = ((double)((y + frame * 13) % height) + 0.5) / height;
            for (int x = 0; x < width; ++x) {
                const double u = ((double)((x + frame * 29) % width) + 0.5) / width;
                fast_checksum += xbox360_sample_texture_rgba8(sampling, u, v, 0.0f);
            }
        }
    }
    const std::chrono::steady_clock::time_point fast_end = std::chrono::steady_clock::now();
    const double fast_ms = std::chrono::duration<double, std::milli>(
            fast_end - fast_start).count() / (double)frames;

    uint64_t reference_checksum = 0;
    const std::chrono::steady_clock::time_point reference_start = std::chrono::steady_clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        for (int y = 0; y < height; ++y) {
            const double v = ((double)((y + frame * 13) % height) + 0.5) / height;
            for (int x = 0; x < width; ++x) {
                const double u = ((double)((x + frame * 29) % width) + 0.5) / width;
                reference_checksum += sample_nearest_reference(level, u, v, true, false);
            }
        }
    }
    const std::chrono::steady_clock::time_point reference_end = std::chrono::steady_clock::now();
    const double reference_ms = std::chrono::duration<double, std::milli>(
            reference_end - reference_start).count() / (double)frames;

    if (fast_checksum != reference_checksum) {
        std::fprintf(stderr, "nearest sampler mismatch: fast=%llu reference=%llu\n",
                (unsigned long long)fast_checksum, (unsigned long long)reference_checksum);
        return 1;
    }
    const double speedup = fast_ms > 0.0 ? reference_ms / fast_ms : 0.0;
    const double samples_per_second = fast_ms > 0.0 ?
            ((double)width * height * 1000.0) / fast_ms : 0.0;
    std::printf("1280x720 nearest RGBA8 sampler: direct %.2f ms/frame, generic %.2f ms/frame, "
            "%.2fx speedup, %.1f M samples/s (checksum=%llu)\n",
            fast_ms, reference_ms, speedup, samples_per_second / 1000000.0,
            (unsigned long long)fast_checksum);
    std::printf("Nearest sampler throughput: %.1f million samples/s\n",
            samples_per_second / 1000000.0);
    return 0;
}
