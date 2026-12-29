#include "viewport_helpers.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>

int main() {
    assert(xbox360_gpu_screen_target(1280, 720, 1280, 720, false, false));
    assert(!xbox360_gpu_screen_target(640, 360, 1280, 720, false, false));
    assert(!xbox360_gpu_screen_target(1280, 720, 1280, 720, true, false));
    assert(!xbox360_gpu_screen_target(1280, 720, 1280, 720, false, true));
    assert(xbox360_viewport_target_sampleable(false, 1280, 720));
    assert(!xbox360_viewport_target_sampleable(true, 1280, 720));
    assert(!xbox360_viewport_target_sampleable(false, 0, 720));
    assert(!xbox360_viewport_target_sampleable(false, 1280, 0));
    assert(xbox360_viewport_sample_coordinate(0, 0.0f, 4.0f, 2, false) == 0);
    assert(xbox360_viewport_sample_coordinate(1, 0.0f, 4.0f, 2, false) == 0);
    assert(xbox360_viewport_sample_coordinate(2, 0.0f, 4.0f, 2, false) == 1);
    assert(xbox360_viewport_sample_coordinate(3, 0.0f, 4.0f, 2, false) == 1);
    assert(xbox360_viewport_sample_coordinate(0, 0.0f, 4.0f, 2, true) == 1);
    assert(xbox360_viewport_sample_coordinate(3, 0.0f, 4.0f, 2, true) == 0);
    assert(xbox360_viewport_sample_coordinate(-1, 0.0f, 4.0f, 2, false) == -1);
    assert(xbox360_viewport_sample_coordinate(4, 0.0f, 4.0f, 2, false) == -1);
    assert(xbox360_viewport_sample_coordinate(1, 0.0f, 0.0f, 2, false) == -1);
    assert(xbox360_viewport_sample_coordinate(1, NAN, 4.0f, 2, false) == -1);
    assert(xbox360_viewport_sample_coordinate(1, 0.0f, 4.0f, 0, false) == -1);

    assert(xbox360_argb_source_over(0x00000000u, 0xFF102030u) == 0xFF102030u);
    assert(xbox360_argb_source_over(0xFFABCDEFu, 0xFF102030u) == 0xFFABCDEFu);
    assert(xbox360_argb_source_over(0x80FF0000u, 0xFF000000u) == 0xFF800000u);
    assert(xbox360_argb_source_over(0x80FF0000u, 0x00000000u) == 0x80FF0000u);
    assert(xbox360_argb_source_over(0x800000FFu, 0x80FF0000u) == 0xC05500AAu);
    return 0;
}
