#include "texture_helpers.h"
#include <assert.h>
#include <math.h>
int main() {
    assert(fabsf(xbox360_texture_wrap_coordinate(1.25f, true, false) - 0.25f) < 0.0001f);
    assert(fabsf(xbox360_texture_wrap_coordinate(-0.25f, true, false) - 0.75f) < 0.0001f);
    assert(fabsf(xbox360_texture_wrap_coordinate(1.25f, false, true) - 0.75f) < 0.0001f);
    assert(fabsf(xbox360_texture_wrap_coordinate(2.25f, false, true) - 0.25f) < 0.0001f);
    assert(fabsf(xbox360_texture_wrap_coordinate(-0.25f, false, true) - 0.25f) < 0.0001f);
    assert(fabs(xbox360_texture_wrap_coordinate_double(1.25, false, true) - 0.75) < 0.000001);
    assert(fabs(xbox360_texture_wrap_coordinate_double(-1.25, false, true) - 0.75) < 0.000001);
    assert(xbox360_texture_wrap_coordinate(1.25f, false, false) == 1.0f);
    assert(xbox360_texture_wrap_coordinate(-0.25f, false, false) == 0.0f);
    return 0;
}
