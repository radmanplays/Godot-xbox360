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
    return 0;
}
