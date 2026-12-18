#ifndef GODOT_XBOX360_MULTIMESH_HELPERS_H
#define GODOT_XBOX360_MULTIMESH_HELPERS_H

#include <stdint.h>

enum {
    XBOX360_MULTIMESH_TRANSFORM_2D = 0,
    XBOX360_MULTIMESH_TRANSFORM_3D = 1,
    XBOX360_MULTIMESH_COLOR_NONE = 0,
    XBOX360_MULTIMESH_COLOR_8BIT = 1,
    XBOX360_MULTIMESH_COLOR_FLOAT = 2,
    XBOX360_MULTIMESH_CUSTOM_NONE = 0,
    XBOX360_MULTIMESH_CUSTOM_8BIT = 1,
    XBOX360_MULTIMESH_CUSTOM_FLOAT = 2
};

struct Xbox360MultiMeshLayout {
    int transform_floats;
    int color_floats;
    int custom_floats;
    int stride_floats;
};

static inline bool xbox360_multimesh_compute_layout(int transform_format,
        int color_format, int custom_format, Xbox360MultiMeshLayout &layout) {
    if (transform_format == XBOX360_MULTIMESH_TRANSFORM_2D) layout.transform_floats = 8;
    else if (transform_format == XBOX360_MULTIMESH_TRANSFORM_3D) layout.transform_floats = 12;
    else return false;

    if (color_format == XBOX360_MULTIMESH_COLOR_NONE) layout.color_floats = 0;
    else if (color_format == XBOX360_MULTIMESH_COLOR_8BIT) layout.color_floats = 1;
    else if (color_format == XBOX360_MULTIMESH_COLOR_FLOAT) layout.color_floats = 4;
    else return false;

    if (custom_format == XBOX360_MULTIMESH_CUSTOM_NONE) layout.custom_floats = 0;
    else if (custom_format == XBOX360_MULTIMESH_CUSTOM_8BIT) layout.custom_floats = 1;
    else if (custom_format == XBOX360_MULTIMESH_CUSTOM_FLOAT) layout.custom_floats = 4;
    else return false;

    layout.stride_floats = layout.transform_floats +
            layout.color_floats + layout.custom_floats;
    return layout.stride_floats > 0;
}

static inline int xbox360_multimesh_visible_count(int instance_count, int visible_instances) {
    if (instance_count <= 0) return 0;
    if (visible_instances < 0) return instance_count;
    return visible_instances < instance_count ? visible_instances : instance_count;
}

static inline uint8_t xbox360_multimesh_component_to_u8(float value) {
    if (!(value == value) || value <= 0.0f) return 0;
    if (value >= 1.0f) return 255;
    const int rounded = (int)(value * 255.0f + 0.5f);
    return (uint8_t)(rounded < 0 ? 0 : (rounded > 255 ? 255 : rounded));
}


/* Convert Godot's eight-float 2D transform storage into a 3x4 row-major
 * 3D affine matrix. This matches Transform2D's basis layout and is shared
 * by 3D scene instances and transformed AABB construction. */
static inline void xbox360_multimesh_2d_to_3d_rows(const float input[8], float output[12]) {
    output[0] = input[0];
    output[1] = input[1];
    output[2] = 0.0f;
    output[3] = input[3];
    output[4] = input[4];
    output[5] = input[5];
    output[6] = 0.0f;
    output[7] = input[7];
    output[8] = 0.0f;
    output[9] = 0.0f;
    output[10] = 1.0f;
    output[11] = 0.0f;
}

#endif
