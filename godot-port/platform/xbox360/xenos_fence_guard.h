#ifndef XENOS_FENCE_GUARD_H
#define XENOS_FENCE_GUARD_H

#include <stdint.h>

/*
 * Tracks the lifetime boundary for a single in-flight Xenos submission.
 * A timeout is not completion: callers must not overwrite the vertex buffer
 * or CPU-upload into the same present target while the fence is outstanding.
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
