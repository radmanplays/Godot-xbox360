#ifndef GODOT_XBOX360_VIEWPORT_HELPERS_H
#define GODOT_XBOX360_VIEWPORT_HELPERS_H

#include <float.h>
#include <math.h>
#include <stdint.h>

/* Map a destination pixel center into a nearest-neighbour source coordinate.
 * Return -1 for pixels outside the destination rectangle or invalid geometry. */
static inline int xbox360_viewport_sample_coordinate(int destination_coordinate,
        float destination_origin, float destination_extent, int source_extent, bool flip) {
    if (source_extent <= 0 || !(destination_extent > 0.0f) ||
            !(destination_origin == destination_origin) ||
            !(destination_extent == destination_extent) ||
            destination_origin > FLT_MAX || destination_origin < -FLT_MAX ||
            destination_extent > FLT_MAX) return -1;
    const float normalized = ((float)destination_coordinate + 0.5f - destination_origin) /
            destination_extent;
    if (!(normalized >= 0.0f) || !(normalized < 1.0f)) return -1;
    const float coordinate = flip ? (1.0f - normalized) : normalized;
    int sample = (int)(coordinate * (float)source_extent);
    if (sample < 0) sample = 0;
    if (sample >= source_extent) sample = source_extent - 1;
    return sample;
}

/* Godot renders the main viewport off screen and blits it. The Xenos path can
 * stand in for that only when the target maps 1:1 onto the display. */
static inline bool xbox360_gpu_screen_target(int width, int height, int screen_width,
        int screen_height, bool transparent, bool vflip) {
    return width == screen_width && height == screen_height && width > 0 && height > 0 &&
            !transparent && !vflip;
}

/* A ViewportTexture is sampleable only when it has a real surface and the
 * engine has not set RENDER_TARGET_NO_SAMPLING. */
static inline bool xbox360_viewport_target_sampleable(bool no_sampling, int width, int height) {
    return !no_sampling && width > 0 && height > 0;
}

/* Straight-alpha source-over composition for ARGB8888 software targets. */
static inline uint32_t xbox360_argb_source_over(uint32_t source, uint32_t destination) {
    const uint32_t source_alpha = source >> 24;
    if (source_alpha == 0) return destination;
    if (source_alpha == 255) return source;
    const uint32_t destination_alpha = destination >> 24;
    const uint32_t inverse = 255 - source_alpha;
    const uint32_t output_alpha = source_alpha +
            (destination_alpha * inverse + 127) / 255;
    if (output_alpha == 0) return 0;
    const uint32_t denominator = output_alpha * 255;
    uint32_t result = output_alpha << 24;
    for (int shift = 0; shift <= 16; shift += 8) {
        const uint32_t source_channel = (source >> shift) & 255;
        const uint32_t destination_channel = (destination >> shift) & 255;
        const uint32_t channel = (source_channel * source_alpha * 255 +
                destination_channel * destination_alpha * inverse + denominator / 2) / denominator;
        result |= channel << shift;
    }
    return result;
}

#endif
