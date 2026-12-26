#include "nine_patch_helpers.h"
#include <assert.h>
#include <math.h>

int main() {
    Xbox360NinePatchAxisSegment segments[16];

    int count = xbox360_nine_patch_build_axis(
            180.0f, 100.0f, 10.0f, 10.0f,
            XBOX360_NINE_PATCH_STRETCH, segments, 16);
    assert(count == 3);
    assert(segments[0].band == XBOX360_NINE_PATCH_LEFT);
    assert(segments[0].destination_begin == 0.0f && segments[0].destination_end == 10.0f);
    assert(segments[0].source_begin == 0.0f && segments[0].source_end == 10.0f);
    assert(segments[1].band == XBOX360_NINE_PATCH_CENTER);
    assert(segments[1].destination_begin == 10.0f && segments[1].destination_end == 170.0f);
    assert(segments[1].source_begin == 10.0f && segments[1].source_end == 90.0f);
    assert(segments[2].band == XBOX360_NINE_PATCH_RIGHT);
    assert(segments[2].destination_begin == 170.0f && segments[2].destination_end == 180.0f);
    assert(segments[2].source_begin == 90.0f && segments[2].source_end == 100.0f);

    count = xbox360_nine_patch_build_axis(
            190.0f, 100.0f, 10.0f, 10.0f,
            XBOX360_NINE_PATCH_TILE, segments, 16);
    assert(count == 5);
    assert(segments[1].destination_end - segments[1].destination_begin == 80.0f);
    assert(segments[1].source_begin == 10.0f && segments[1].source_end == 90.0f);
    assert(segments[3].destination_end - segments[3].destination_begin == 10.0f);
    assert(segments[3].source_begin == 10.0f && segments[3].source_end == 20.0f);

    count = xbox360_nine_patch_build_axis(
            190.0f, 100.0f, 10.0f, 10.0f,
            XBOX360_NINE_PATCH_TILE_FIT, segments, 16);
    assert(count == 4);
    assert(fabsf((segments[1].destination_end - segments[1].destination_begin) - 85.0f) < 0.001f);
    assert(segments[1].source_begin == 10.0f && segments[1].source_end == 90.0f);
    assert(fabsf((segments[2].destination_end - segments[2].destination_begin) - 85.0f) < 0.001f);

    count = xbox360_nine_patch_build_axis(
            12.0f, 100.0f, 10.0f, 10.0f,
            XBOX360_NINE_PATCH_STRETCH, segments, 16);
    assert(count == 2);
    assert(segments[0].destination_end == 10.0f);
    assert(segments[1].destination_begin == 10.0f && segments[1].destination_end == 12.0f);
    assert(segments[1].source_begin == 98.0f && segments[1].source_end == 100.0f);

    assert(xbox360_nine_patch_build_axis(
            100.0f, 100.0f, 10.0f, 10.0f,
            XBOX360_NINE_PATCH_TILE, segments, 2) == -1);
    assert(xbox360_nine_patch_build_axis(
            NAN, 100.0f, 10.0f, 10.0f,
            XBOX360_NINE_PATCH_STRETCH, segments, 16) == -1);
    assert(xbox360_nine_patch_build_axis(
            100.0f, 100.0f, 10.0f, 10.0f,
            XBOX360_NINE_PATCH_TILE, 0, 16) == -1);
    assert(xbox360_nine_patch_build_axis(
            100.0f, 100.0f, -10.0f, 10.0f,
            XBOX360_NINE_PATCH_STRETCH, segments, 16) == 2);

    /* Godot's default ninepatch mode (1) scales border widths by the maximum
     * source/destination ratio across both axes. Fixed mode uses ratio 1. */
    assert(xbox360_nine_patch_scale_ratio(40.0f, 20.0f, 20.0f, 10.0f) == 2.0f);
    assert(xbox360_nine_patch_scale_ratio(20.0f, 10.0f, 40.0f, 20.0f) == 1.0f);
    assert(xbox360_nine_patch_scale_ratio(0.0f, 10.0f, 20.0f, 10.0f) == 1.0f);
    Xbox360NinePatchAxisSegment scaled_segments[4];
    const int scaled_count = xbox360_nine_patch_build_axis(
            20.0f, 40.0f, 8.0f, 8.0f, XBOX360_NINE_PATCH_STRETCH,
            scaled_segments, 4, 2.0f);
    assert(scaled_count == 3);
    assert(scaled_segments[0].destination_begin == 0.0f);
    assert(scaled_segments[0].destination_end == 4.0f);
    assert(scaled_segments[0].source_begin == 0.0f);
    assert(scaled_segments[0].source_end == 8.0f);
    assert(scaled_segments[1].destination_begin == 4.0f);
    assert(scaled_segments[1].destination_end == 16.0f);
    assert(scaled_segments[1].source_begin == 8.0f);
    assert(scaled_segments[1].source_end == 32.0f);
    assert(scaled_segments[2].destination_begin == 16.0f);
    assert(scaled_segments[2].destination_end == 20.0f);
    assert(scaled_segments[2].source_begin == 32.0f);
    assert(scaled_segments[2].source_end == 40.0f);

    
    /* Border margins are clamped to the source extent and invalid values
     * become zero, so border and center source rectangles never overlap. */
    float margins[4] = { 10.0f, 20.0f, 9.0f, 13.0f };
    float clamped[4];
    assert(!xbox360_nine_patch_clamp_margins(margins, 100.0f, 80.0f, clamped));
    assert(clamped[0] == 10.0f && clamped[1] == 20.0f && clamped[2] == 9.0f && clamped[3] == 13.0f);
    float overlapping[4] = { 80.0f, 50.0f, 80.0f, 50.0f };
    assert(xbox360_nine_patch_clamp_margins(overlapping, 100.0f, 80.0f, clamped));
    assert(fabsf(clamped[0] + clamped[2] - 100.0f) < 0.001f);
    assert(fabsf(clamped[1] + clamped[3] - 80.0f) < 0.001f);
    assert(fabsf(clamped[0] - 50.0f) < 0.001f && fabsf(clamped[1] - 40.0f) < 0.001f);
    float invalid[4] = { -5.0f, NAN, INFINITY, 7.0f };
    assert(xbox360_nine_patch_clamp_margins(invalid, 32.0f, 32.0f, clamped));
    assert(clamped[0] == 0.0f && clamped[1] == 0.0f && clamped[2] == 0.0f && clamped[3] == 7.0f);
    float zero_source[4] = { 4.0f, 4.0f, 4.0f, 4.0f };
    assert(xbox360_nine_patch_clamp_margins(zero_source, 0.0f, 0.0f, clamped));
    assert(clamped[0] == 0.0f && clamped[1] == 0.0f && clamped[2] == 0.0f && clamped[3] == 0.0f);
    assert(!xbox360_nine_patch_clamp_margins(nullptr, 32.0f, 32.0f, clamped));
return 0;
}
