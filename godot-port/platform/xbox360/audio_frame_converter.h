#ifndef GODOT_XBOX360_AUDIO_FRAME_CONVERTER_H
#define GODOT_XBOX360_AUDIO_FRAME_CONVERTER_H

#include <stdbool.h>
#include <stdint.h>

/* Convert Godot's interleaved signed Q31 samples to xsdk's planar float frame.
 * xsdk always consumes 6 planar channels; stereo builds leave channels 2..5 silent.
 */
static inline float godot_q31_to_float(int32_t sample) {
    return (float)((double)sample / 2147483648.0);
}

static inline void godot_interleaved_to_xsdk_planar(
        const int32_t *source, uint32_t source_channels, float *destination, uint32_t frame_samples) {
    for (uint32_t channel = 0; channel < 6; channel++) {
        for (uint32_t sample = 0; sample < frame_samples; sample++) {
            destination[channel * frame_samples + sample] =
                    channel < source_channels ? godot_q31_to_float(source[sample * source_channels + channel]) : 0.0f;
        }
    }
}

static inline float xbox360_stick_axis_to_godot(int16_t value, bool invert) {
    float normalized = (float)value / 32767.0f;
    if (normalized < -1.0f) normalized = -1.0f;
    if (normalized > 1.0f) normalized = 1.0f;
    return invert ? -normalized : normalized;
}

/* Convert Godot's normalized motor magnitude to XAM's unsigned 16-bit motor speed. */
static inline uint16_t xbox360_vibration_to_motor(float magnitude) {
    if (!(magnitude >= 0.0f)) return 0; // Also rejects NaN.
    if (magnitude > 1.0f) magnitude = 1.0f;
    return (uint16_t)(magnitude * 65535.0f + 0.5f);
}

/* Godot's standard joypad trigger axis is -1 at rest and +1 fully pressed. */
static inline float xbox360_trigger_to_float(uint8_t value) {
    return ((float)value / 127.5f) - 1.0f;
}

#endif
