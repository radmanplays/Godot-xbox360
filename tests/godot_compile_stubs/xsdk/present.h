#ifndef XBOX360_COMPILE_STUB_XSDK_PRESENT_H
#define XBOX360_COMPILE_STUB_XSDK_PRESENT_H
#include <stdint.h>
#include "xsdk/gpu.h"
#ifdef __cplusplus
extern "C" {
#endif
NTSTATUS xsdk_present_open(int mode, int buffer_count, int wait_vblank,
        uint32_t *width, uint32_t *height);
void xsdk_present_close(void);
NTSTATUS xsdk_present_begin(uint32_t *address, uint32_t timeout_ms);
volatile uint32_t *xsdk_present_pixels(uint32_t address);
void xsdk_present_end(void);
#ifdef __cplusplus
}
#endif
#endif
