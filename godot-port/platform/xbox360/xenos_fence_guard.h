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


/* A submission without a usable fence cannot prove when the GPU stops
 * referencing its buffers or shader containers. Keep all native allocations
 * alive until xsdk_gpu_close() has completed. */
class Xbox360XenosResourceLifetimeGuard {
    bool untracked_submission;
public:
    Xbox360XenosResourceLifetimeGuard() : untracked_submission(false) {}
    void mark_untracked_submission() { untracked_submission = true; }
    bool can_release_resources(bool p_all_fences_drained) const {
        return p_all_fences_drained && !untracked_submission;
    }
    bool has_untracked_submission() const { return untracked_submission; }
    void reset_after_device_close() { untracked_submission = false; }
};

#endif
