#ifndef XBOX360_COMPILE_STUB_XSDK_TEXTURE_H
#define XBOX360_COMPILE_STUB_XSDK_TEXTURE_H
#include <stdint.h>
#include "xsdk/gpu.h"
typedef struct { int placeholder; } XsdkTexture;
enum { XSDK_FORMAT_A8R8G8B8 = 0 };
#ifdef __cplusplus
extern "C" {
#endif
NTSTATUS xsdk_texture_init(XsdkTexture *texture, int format, int width, int height,
        int levels, int tiled);
void xsdk_texture_attach(XsdkTexture *texture, volatile uint32_t *pixels);
void xsdk_texture_upload_rows(XsdkTexture *texture, int x, int y, int rows,
        const void *pixels, int pitch);
#ifdef __cplusplus
}
#endif
#endif
