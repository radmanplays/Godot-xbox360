#ifndef GODOT_XBOX360_NINE_PATCH_HELPERS_H
#define GODOT_XBOX360_NINE_PATCH_HELPERS_H

#include <float.h>
#include <math.h>

enum {
    XBOX360_NINE_PATCH_STRETCH = 0,
    XBOX360_NINE_PATCH_TILE = 1,
    XBOX360_NINE_PATCH_TILE_FIT = 2
};

enum {
    XBOX360_NINE_PATCH_LEFT = 0,
    XBOX360_NINE_PATCH_CENTER = 1,
    XBOX360_NINE_PATCH_RIGHT = 2
};

struct Xbox360NinePatchAxisSegment {
    float destination_begin;
    float destination_end;
    float source_begin;
    float source_end;
    int band;
};

static inline float xbox360_nine_patch_scale_ratio(float source_width, float source_height,
        float destination_width, float destination_height) {
    if (!(source_width > 0.0f) || !(source_height > 0.0f) ||
            !(destination_width > 0.0f) || !(destination_height > 0.0f) ||
            source_width > FLT_MAX || source_height > FLT_MAX ||
            destination_width > FLT_MAX || destination_height > FLT_MAX) {
        return 1.0f;
    }
    float ratio = source_width / destination_width;
    const float vertical_ratio = source_height / destination_height;
    if (vertical_ratio > ratio) ratio = vertical_ratio;
    return ratio > 1.0f ? ratio : 1.0f;
}

/* Clamp nine-patch margins to the source extent. Negative, NaN and infinite
 * margins become 0; when both borders on an axis do not fit, they keep their
 * ratio but are scaled to the source size so the center and border source
 * rectangles can never overlap or sample outside the texture. Returns true
 * when the output differs from the input. */
static inline bool xbox360_nine_patch_clamp_margins(const float margins[4],
        float source_width, float source_height, float out[4]) {
    if (!margins || !out) return false;
    for (int i = 0; i < 4; ++i) {
        out[i] = (margins[i] == margins[i] && margins[i] > 0.0f &&
                margins[i] < FLT_MAX) ? margins[i] : 0.0f;
    }
    if (!(source_width > 0.0f)) { out[0] = out[2] = 0.0f; }
    if (!(source_height > 0.0f)) { out[1] = out[3] = 0.0f; }
    const float horizontal = out[0] + out[2];
    if (source_width > 0.0f && horizontal > source_width) {
        const float scale = source_width / horizontal;
        out[0] *= scale;
        out[2] *= scale;
    }
    const float vertical = out[1] + out[3];
    if (source_height > 0.0f && vertical > source_height) {
        const float scale = source_height / vertical;
        out[1] *= scale;
        out[3] *= scale;
    }
    for (int i = 0; i < 4; ++i) {
        if (out[i] != margins[i]) return true;
    }
    return false;
}

/* Returns -1 for invalid arguments or capacity overflow, otherwise the number
 * of non-empty segments written. The center band follows Godot 3.5's canvas
 * shader semantics: stretch, source-sized tiles, or rounded tile-fit count. */
static inline int xbox360_nine_patch_build_axis(float destination_extent,
        float source_extent, float margin_begin, float margin_end, int axis_mode,
        Xbox360NinePatchAxisSegment *segments, int capacity, float scale_ratio = 1.0f) {
    if (!segments || capacity <= 0 ||
            !(destination_extent == destination_extent) ||
            !(source_extent == source_extent) ||
            !(margin_begin == margin_begin) || !(margin_end == margin_end) ||
            destination_extent > FLT_MAX || destination_extent < -FLT_MAX ||
            source_extent > FLT_MAX || source_extent < -FLT_MAX ||
            margin_begin > FLT_MAX || margin_begin < -FLT_MAX ||
            margin_end > FLT_MAX || margin_end < -FLT_MAX ||
            !(scale_ratio > 0.0f) || scale_ratio > FLT_MAX) {
        return -1;
    }
    if (destination_extent <= 0.0f || source_extent <= 0.0f) return 0;

    /* Godot's default ninepatch scaling mode divides the screen-space
     * border widths by a shared ratio while retaining their source extents.
     * Fixed mode passes scale_ratio=1. If margins overlap, the leading border
     * wins exactly as in the upstream shader's if/else-if mapping. */
    const float scaled_margin_begin = margin_begin / scale_ratio;
    const float scaled_margin_end = margin_end / scale_ratio;
    const float destination_begin_margin = scaled_margin_begin > 0.0f ?
            (scaled_margin_begin < destination_extent ? scaled_margin_begin : destination_extent) : 0.0f;
    const float destination_end_available = destination_extent - destination_begin_margin;
    const float destination_end_margin = scaled_margin_end > 0.0f ?
            (scaled_margin_end < destination_end_available ? scaled_margin_end : destination_end_available) : 0.0f;

    int count = 0;
    if (destination_begin_margin > 0.0f) {
        if (count >= capacity) return -1;
        segments[count].destination_begin = 0.0f;
        segments[count].destination_end = destination_begin_margin;
        segments[count].source_begin = 0.0f;
        segments[count].source_end = destination_begin_margin * scale_ratio;
        segments[count].band = XBOX360_NINE_PATCH_LEFT;
        ++count;
    }

    const float destination_center_begin = destination_begin_margin;
    const float destination_center_size =
            destination_extent - destination_begin_margin - destination_end_margin;
    const float source_center_begin = margin_begin;
    const float source_center_size = source_extent - margin_begin - margin_end;

    if (destination_center_size > 0.0f && source_center_size > 0.0f) {
        if (axis_mode != XBOX360_NINE_PATCH_TILE &&
                axis_mode != XBOX360_NINE_PATCH_TILE_FIT) {
            if (count >= capacity) return -1;
            segments[count].destination_begin = destination_center_begin;
            segments[count].destination_end = destination_center_begin + destination_center_size;
            segments[count].source_begin = source_center_begin;
            segments[count].source_end = source_center_begin + source_center_size;
            segments[count].band = XBOX360_NINE_PATCH_CENTER;
            ++count;
        } else {
            const float ratio = destination_center_size / source_center_size;
            if (!(ratio > 0.0f) || ratio > (float)(capacity - count)) return -1;
            int repeat_count;
            if (axis_mode == XBOX360_NINE_PATCH_TILE) {
                repeat_count = (int)ceilf(ratio);
            } else {
                repeat_count = (int)floorf(ratio + 0.5f);
                if (repeat_count < 1) repeat_count = 1;
            }
            if (repeat_count < 1 || repeat_count > capacity - count) return -1;

            if (axis_mode == XBOX360_NINE_PATCH_TILE) {
                float offset = 0.0f;
                for (int i = 0; i < repeat_count; ++i) {
                    const float remaining = destination_center_size - offset;
                    const float tile_size = remaining < source_center_size ?
                            remaining : source_center_size;
                    if (!(tile_size > 0.0f) || count >= capacity) return -1;
                    segments[count].destination_begin = destination_center_begin + offset;
                    segments[count].destination_end = destination_center_begin + offset + tile_size;
                    segments[count].source_begin = source_center_begin;
                    segments[count].source_end = source_center_begin + tile_size;
                    segments[count].band = XBOX360_NINE_PATCH_CENTER;
                    ++count;
                    offset += tile_size;
                }
            } else {
                const float tile_size = destination_center_size / (float)repeat_count;
                for (int i = 0; i < repeat_count; ++i) {
                    if (count >= capacity) return -1;
                    segments[count].destination_begin =
                            destination_center_begin + (float)i * tile_size;
                    segments[count].destination_end =
                            destination_center_begin + (float)(i + 1) * tile_size;
                    segments[count].source_begin = source_center_begin;
                    segments[count].source_end = source_center_begin + source_center_size;
                    segments[count].band = XBOX360_NINE_PATCH_CENTER;
                    ++count;
                }
            }
        }
    }

    if (destination_end_margin > 0.0f) {
        if (count >= capacity) return -1;
        segments[count].destination_begin = destination_extent - destination_end_margin;
        segments[count].destination_end = destination_extent;
        segments[count].source_begin = source_extent - destination_end_margin * scale_ratio;
        segments[count].source_end = source_extent;
        segments[count].band = XBOX360_NINE_PATCH_RIGHT;
        ++count;
    }
    return count;
}

#endif
