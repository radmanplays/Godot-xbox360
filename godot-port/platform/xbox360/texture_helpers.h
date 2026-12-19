#ifndef GODOT_XBOX360_TEXTURE_HELPERS_H
#define GODOT_XBOX360_TEXTURE_HELPERS_H
#include <math.h>
static inline float xbox360_texture_wrap_coordinate(float value, bool repeat, bool mirrored_repeat) {
    if (mirrored_repeat) {
        const float tile = floorf(value);
        float fraction = value - tile;
        if (fmodf(fabsf(tile), 2.0f) >= 1.0f) fraction = 1.0f - fraction;
        return fraction;
    }
    if (repeat) return value - floorf(value);
    if (value < 0.0f) return 0.0f;
    if (value > 1.0f) return 1.0f;
    return value;
}
static inline double xbox360_texture_wrap_coordinate_double(double value, bool repeat, bool mirrored_repeat) {
    if (mirrored_repeat) {
        const double tile = floor(value);
        double fraction = value - tile;
        if (fmod(fabs(tile), 2.0) >= 1.0) fraction = 1.0 - fraction;
        return fraction;
    }
    if (repeat) return value - floor(value);
    if (value < 0.0) return 0.0;
    if (value > 1.0) return 1.0;
    return value;
}
#endif
