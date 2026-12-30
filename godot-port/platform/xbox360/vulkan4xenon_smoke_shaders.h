#ifndef XBOX360_VULKAN4XENON_SMOKE_SHADERS_H
#define XBOX360_VULKAN4XENON_SMOKE_SHADERS_H

#include <stdint.h>

extern const uint32_t xbox360_v4x_triangle_vert_spirv[];
extern const uint32_t xbox360_v4x_triangle_frag_spirv[];
extern const uint32_t xbox360_v4x_texture_vert_spirv[];
extern const uint32_t xbox360_v4x_texture_frag_spirv[];
extern const uint32_t xbox360_v4x_matrix_index_vert_spirv[];
enum {
    XBOX360_V4X_TRIANGLE_VERT_SPIRV_BYTES = 840,
    XBOX360_V4X_TRIANGLE_FRAG_SPIRV_BYTES = 372,
    XBOX360_V4X_TEXTURE_VERT_SPIRV_BYTES = 888,
    XBOX360_V4X_TEXTURE_FRAG_SPIRV_BYTES = 556,
    XBOX360_V4X_MATRIX_INDEX_VERT_SPIRV_BYTES = 1716
};

#endif
