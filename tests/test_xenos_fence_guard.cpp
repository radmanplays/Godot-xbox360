#include "xenos_fence_guard.h"

#include <assert.h>
#include <stdint.h>

int main() {
    Xbox360XenosFenceGuard guard;

    assert(!guard.is_pending());
    assert(guard.fence() == 0);
    assert(!guard.blocks_gpu_buffer_writes());
    assert(!guard.blocks_cpu_fallback_upload());

    /* A submitted frame retains the exact fence that owns the GPU buffers. */
    assert(guard.begin(17));
    assert(guard.is_pending());
    assert(guard.fence() == 17);
    assert(guard.blocks_gpu_buffer_writes());
    assert(guard.blocks_cpu_fallback_upload());

    /* A second submission cannot replace an outstanding fence. */
    assert(!guard.begin(18));
    assert(guard.fence() == 17);

    /* A timeout is represented by leaving the guard pending. */
    assert(guard.is_pending());
    assert(guard.blocks_gpu_buffer_writes());
    assert(guard.blocks_cpu_fallback_upload());

    /* Only a confirmed completion allows CPU fallback or buffer reuse. */
    guard.complete();
    assert(!guard.is_pending());
    assert(guard.fence() == 0);
    assert(!guard.blocks_gpu_buffer_writes());
    assert(!guard.blocks_cpu_fallback_upload());

    assert(guard.begin(19));
    guard.reset_after_device_close();
    assert(!guard.is_pending());
    assert(guard.fence() == 0);
    assert(!guard.begin(0));

    /* An unresolved submission without a fence must retain native resources
     * until device close; draining the other slot fences is not sufficient. */
    Xbox360XenosResourceLifetimeGuard lifetime;
    assert(lifetime.can_release_resources(true));
    assert(!lifetime.can_release_resources(false));
    lifetime.mark_untracked_submission();
    assert(lifetime.has_untracked_submission());
    assert(!lifetime.can_release_resources(true));
    assert(!lifetime.can_release_resources(false));
    lifetime.reset_after_device_close();
    assert(!lifetime.has_untracked_submission());
    assert(lifetime.can_release_resources(true));
    /* Three independently fenced slots permit two frames to remain queued.
     * A slot is not reusable until its own fence has completed. */
    Xbox360XenosFenceGuard slots[XBOX360_XENOS_FRAME_SLOT_COUNT];
    uint32_t slot = XBOX360_XENOS_FRAME_SLOT_COUNT - 1;
    for (uint32_t frame = 0; frame < XBOX360_XENOS_FRAME_SLOT_COUNT; ++frame) {
        slot = (slot + 1) % XBOX360_XENOS_FRAME_SLOT_COUNT;
        assert(!slots[slot].is_pending());
        assert(slots[slot].begin(100 + frame));
    }
    slot = (slot + 1) % XBOX360_XENOS_FRAME_SLOT_COUNT;
    assert(slots[slot].is_pending());
    assert(slots[slot].blocks_gpu_buffer_writes());
    slots[slot].complete();
    assert(slots[slot].begin(200));
    for (uint32_t i = 0; i < XBOX360_XENOS_FRAME_SLOT_COUNT; ++i)
        slots[i].reset_after_device_close();
    return 0;
}
