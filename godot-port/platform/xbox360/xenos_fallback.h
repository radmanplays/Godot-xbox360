#ifndef XBOX360_XENOS_FALLBACK_H
#define XBOX360_XENOS_FALLBACK_H

#include <float.h>
#include <stdint.h>

/* Reconstruct the CPU colour/depth clear skipped by an eligible Xenos frame.
 * Return false without touching memory when the deferred snapshot is invalid. */
static inline bool xbox360_apply_deferred_cpu_clear(uint32_t *p_pixels,
        float *p_depth, uint32_t p_pixel_count, uint32_t p_color) {
    if (!p_pixels || !p_depth || p_pixel_count == 0u) return false;
    for (uint32_t i = 0; i < p_pixel_count; ++i) {
        p_pixels[i] = p_color;
        p_depth[i] = FLT_MAX;
    }
    return true;
}

#endif
