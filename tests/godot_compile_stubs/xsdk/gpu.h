#ifndef XBOX360_COMPILE_STUB_XSDK_GPU_H
#define XBOX360_COMPILE_STUB_XSDK_GPU_H
#include <stdint.h>
typedef int32_t NTSTATUS;
#define NT_SUCCESS(status) ((status) >= 0)
#ifdef __cplusplus
extern "C" {
#endif
uint64_t xsdk_gpu_clock(void);
NTSTATUS xsdk_gpu_open(void);
void xsdk_gpu_close(void);
#ifdef __cplusplus
}
#endif
#endif
