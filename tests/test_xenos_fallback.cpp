#include "xenos_fallback.h"

#include <assert.h>
#include <float.h>
#include <stdint.h>

int main() {
    uint32_t pixels[4] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
    float depth[4] = { 1.0f, 2.0f, 3.0f, 4.0f };
    const uint32_t clear = 0xFF204060u;

    assert(xbox360_apply_deferred_cpu_clear(pixels, depth, 4u, clear));
    for (uint32_t i = 0; i < 4u; ++i) {
        assert(pixels[i] == clear);
        assert(depth[i] == FLT_MAX);
    }

    /* Invalid deferred snapshots must be harmless and must not partially
     * clear either plane. */
    pixels[0] = 0xFFABCDEFu;
    depth[0] = 12.0f;
    assert(!xbox360_apply_deferred_cpu_clear(0, depth, 4u, clear));
    assert(!xbox360_apply_deferred_cpu_clear(pixels, 0, 4u, clear));
    assert(!xbox360_apply_deferred_cpu_clear(pixels, depth, 0u, clear));
    assert(pixels[0] == 0xFFABCDEFu);
    assert(depth[0] == 12.0f);
    return 0;
}
