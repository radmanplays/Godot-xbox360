#ifndef XENOS_FENCE_GUARD_H
#define XENOS_FENCE_GUARD_H

#include <stdint.h>

/* Match the three front buffers opened by RasterizerXbox360. The presentation
 * queue can hold two frames while the third buffer is being rendered. */
enum { XBOX360_XENOS_FRAME_SLOT_COUNT = 3 };

/*
 * Tracks the lifetime boundary for one Xenos submission. A timeout is not
 * completion: callers must not overwrite a vertex buffer while its fence is
 * outstanding. Each presentation slot owns one independent guard.
 */
class Xbox360XenosFenceGuard {
    uint32_t fence_value;
    bool pending;

public:
    Xbox360XenosFenceGuard() : fence_value(0), pending(false) {}

    bool begin(uint32_t p_fence) {
        if (pending || p_fence == 0) return false;
        fence_value = p_fence;
        pending = true;
        return true;
    }

    bool is_pending() const { return pending; }
    uint32_t fence() const { return pending ? fence_value : 0; }

    bool blocks_gpu_buffer_writes() const { return pending; }
    bool blocks_cpu_fallback_upload() const { return pending; }

    void complete() {
        pending = false;
        fence_value = 0;
    }

    /* Only valid after the xsdk device has been closed. */
    void reset_after_device_close() { complete(); }
};

#endif
