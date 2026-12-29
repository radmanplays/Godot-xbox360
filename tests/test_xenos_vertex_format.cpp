#include "xenos_vertex_format.h"

#include <assert.h>
#include <stdint.h>

int main() {
    /* Known channel ramps establish the PPC-memory RGBA order. */
    assert(xbox360_xenos_pack_argb_ubyte4n(0xFF112233u) == 0x112233FFu);
    assert(xbox360_xenos_pack_argb_ubyte4n(0x80402010u) == 0x40201080u);
    assert(xbox360_xenos_pack_argb_ubyte4n(0x00000000u) == 0x00000000u);
    assert(xbox360_xenos_pack_argb_ubyte4n(0xFFFFFFFFu) == 0xFFFFFFFFu);

    /* Each source channel is preserved in the packed word's R,G,B,A lanes. */
    for (uint32_t value = 0; value <= 255u; ++value) {
        const uint32_t argb = 0xA5000000u | (value << 16) | (value << 8) | value;
        const uint32_t packed = xbox360_xenos_pack_argb_ubyte4n(argb);
        assert((packed >> 24) == value);
        assert(((packed >> 16) & 255u) == value);
        assert(((packed >> 8) & 255u) == value);
        assert((packed & 255u) == 0xA5u);
    }
    return 0;
}
