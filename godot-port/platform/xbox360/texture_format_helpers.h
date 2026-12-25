#ifndef GODOT_XBOX360_TEXTURE_FORMAT_HELPERS_H
#define GODOT_XBOX360_TEXTURE_FORMAT_HELPERS_H

/* Classification of Godot 3.5.3 `Image::Format` values for the CPU texture
 * cache. The numeric values follow the pinned `core/image.h` enum order so the
 * helper stays independent of engine headers and can run in host tests.
 *
 * DECODED means a CPU block decoder turns the image into RGBA8.
 * UNSUPPORTED means the cache must reject the image with an explicit
 * diagnostic instead of relying on the generic decompression failure path. */

enum Xbox360TextureFormatSupport {
    XBOX360_TEXTURE_FORMAT_NATIVE = 0,
    XBOX360_TEXTURE_FORMAT_DECODED = 1,
    XBOX360_TEXTURE_FORMAT_UNSUPPORTED = 2
};

enum {
    XBOX360_IMAGE_FORMAT_RGBE9995 = 16,
    XBOX360_IMAGE_FORMAT_DXT1 = 17,
    XBOX360_IMAGE_FORMAT_RGTC_RG = 21,
    XBOX360_IMAGE_FORMAT_BPTC_RGBA = 22,
    XBOX360_IMAGE_FORMAT_BPTC_RGBF = 23,
    XBOX360_IMAGE_FORMAT_BPTC_RGBFU = 24,
    XBOX360_IMAGE_FORMAT_PVRTC2 = 25,
    XBOX360_IMAGE_FORMAT_PVRTC4A = 28,
    XBOX360_IMAGE_FORMAT_ETC = 29,
    XBOX360_IMAGE_FORMAT_ETC2_RGB8A1 = 36,
    XBOX360_IMAGE_FORMAT_MAX = 37
};

static inline int xbox360_texture_format_support(int format) {
    /* BC1-BC5, BPTC BC7 and the ETC/ETC2 family have CPU block decoders. */
    if (format >= XBOX360_IMAGE_FORMAT_DXT1 && format <= XBOX360_IMAGE_FORMAT_BPTC_RGBA) {
        return XBOX360_TEXTURE_FORMAT_DECODED;
    }
    if (format >= XBOX360_IMAGE_FORMAT_ETC && format <= XBOX360_IMAGE_FORMAT_ETC2_RGB8A1) {
        return XBOX360_TEXTURE_FORMAT_DECODED;
    }
    /* BPTC BC6H float formats and PVRTC have no CPU decoder in this port. */
    if (format >= XBOX360_IMAGE_FORMAT_BPTC_RGBF && format <= XBOX360_IMAGE_FORMAT_PVRTC4A) {
        return XBOX360_TEXTURE_FORMAT_UNSUPPORTED;
    }
    /* Uncompressed formats are converted by Image::convert(). */
    if (format >= 0 && format <= XBOX360_IMAGE_FORMAT_RGBE9995) {
        return XBOX360_TEXTURE_FORMAT_NATIVE;
    }
    return XBOX360_TEXTURE_FORMAT_UNSUPPORTED;
}

static inline const char *xbox360_texture_format_name(int format) {
    switch (format) {
        case XBOX360_IMAGE_FORMAT_BPTC_RGBF: return "BPTC RGBF (BC6H float)";
        case XBOX360_IMAGE_FORMAT_BPTC_RGBFU: return "BPTC RGBFU (BC6H unsigned float)";
        case XBOX360_IMAGE_FORMAT_PVRTC2: return "PVRTC2";
        case 26: return "PVRTC2A";
        case 27: return "PVRTC4";
        case XBOX360_IMAGE_FORMAT_PVRTC4A: return "PVRTC4A";
        default: break;
    }
    return "unknown compressed format";
}

#endif
