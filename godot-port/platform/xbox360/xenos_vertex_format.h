#ifndef XENOS_VERTEX_FORMAT_H
#define XENOS_VERTEX_FORMAT_H

#include <stdint.h>

/*
 * Convert Godot's 0xAARRGGBB word into the PPC-memory byte order expected by
 * XSDK_VERTEX_UBYTE4N plus XSDK_COMPONENT_W, Z, Y, X.
 *
 * The packed word is 0xRRGGBBAA. On the PowerPC's big-endian stores its memory
 * bytes are R,G,B,A; the documented component remap reverses the fetch lanes
 * back into the shader's float4 RGBA input. This matches xSDK's
 * tests/test_vertex.c picked UBYTE4N case.
 */
static inline uint32_t xbox360_xenos_pack_argb_ubyte4n(uint32_t p_argb) {
    return (((p_argb >> 16) & 0xFFu) << 24) |
            (((p_argb >> 8) & 0xFFu) << 16) |
            ((p_argb & 0xFFu) << 8) |
            ((p_argb >> 24) & 0xFFu);
}

#endif
