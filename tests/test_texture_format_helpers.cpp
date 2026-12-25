#include "texture_format_helpers.h"

#include <assert.h>
#include <string.h>

int main() {
    /* Uncompressed formats are converted after caching, not block-decoded. */
    for (int format = 0; format <= 16; ++format) {
        assert(xbox360_texture_format_support(format) == XBOX360_TEXTURE_FORMAT_NATIVE);
    }

    /* BC1-BC5 and BPTC BC7 have CPU decoders. */
    for (int format = 17; format <= 22; ++format) {
        assert(xbox360_texture_format_support(format) == XBOX360_TEXTURE_FORMAT_DECODED);
    }

    /* BPTC BC6H float and every PVRTC variant are explicitly rejected. */
    for (int format = 23; format <= 28; ++format) {
        assert(xbox360_texture_format_support(format) == XBOX360_TEXTURE_FORMAT_UNSUPPORTED);
    }
    assert(strcmp(xbox360_texture_format_name(23), "BPTC RGBF (BC6H float)") == 0);
    assert(strcmp(xbox360_texture_format_name(24), "BPTC RGBFU (BC6H unsigned float)") == 0);
    assert(strcmp(xbox360_texture_format_name(25), "PVRTC2") == 0);
    assert(strcmp(xbox360_texture_format_name(26), "PVRTC2A") == 0);
    assert(strcmp(xbox360_texture_format_name(27), "PVRTC4") == 0);
    assert(strcmp(xbox360_texture_format_name(28), "PVRTC4A") == 0);

    /* ETC1 and the ETC2/EAC family are decoded. */
    for (int format = 29; format <= 36; ++format) {
        assert(xbox360_texture_format_support(format) == XBOX360_TEXTURE_FORMAT_DECODED);
    }

    /* FORMAT_MAX, out-of-range and negative values cannot be cached. */
    assert(xbox360_texture_format_support(37) == XBOX360_TEXTURE_FORMAT_UNSUPPORTED);
    assert(xbox360_texture_format_support(255) == XBOX360_TEXTURE_FORMAT_UNSUPPORTED);
    assert(xbox360_texture_format_support(-1) == XBOX360_TEXTURE_FORMAT_UNSUPPORTED);
    assert(strcmp(xbox360_texture_format_name(37), "unknown compressed format") == 0);
    return 0;
}
