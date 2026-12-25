#include "xenos_frame_plan.h"

#include <assert.h>
#include <stdint.h>

int main() {
    Xbox360XenosFramePlan plan;

    /* An unavailable device can never become submit-ready. */
    plan.begin_frame(false, 32);
    assert(!plan.is_supported());
    assert(!plan.begin_scene(true));
    assert(!plan.can_append(1));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_GPU_UNAVAILABLE) != 0);

    /* A clear plus an integral triangle list is eligible. */
    plan.begin_frame(true, 12);
    assert(plan.is_supported());
    assert(!plan.begin_scene(true)); /* NEVER/keep-previous frames are not GPU-safe. */
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_MISSING_CLEAR) != 0);

    plan.begin_frame(true, 12);
    assert(plan.record_clear());
    assert(plan.record_clear()); /* Repeated pre-scene clear updates are allowed. */
    assert(plan.is_supported());
    assert(plan.begin_scene(true));
    assert(plan.can_append(6));
    assert(plan.record_vertices(6));
    assert(plan.can_append(3));
    assert(plan.record_vertices(3));
    assert(plan.can_submit(6));
    assert(plan.vertex_count() == 9);

    /* Triangle-list completeness is checked before submission. */
    plan.begin_frame(true, 16);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.record_vertices(1));
    assert(!plan.can_submit(6));

    /* Capacity exhaustion rejects the whole frame without increasing count. */
    plan.begin_frame(true, 9);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.can_append(3));
    assert(plan.record_vertices(3));
    assert(!plan.can_append(1));
    assert(!plan.record_vertices(1));
    assert(plan.vertex_count() == 9);
    assert(!plan.can_submit(6));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_VERTEX_CAPACITY) != 0);

    /* Rejection is sticky, even if later draws are otherwise valid. */
    plan.begin_frame(true, 32);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    plan.reject(XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE);
    assert(!plan.is_supported());
    assert(!plan.can_append(3));
    assert(!plan.record_vertices(3));
    assert(!plan.can_submit(6));

    /* Duplicate scene recording is an ordering error, not a second clear. */
    plan.begin_frame(true, 32);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(!plan.begin_scene(true));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_INVALID_ORDER) != 0);
    assert(!plan.can_submit(6));

    /* Geometry may not be recorded before a scene has established its clear. */
    plan.begin_frame(true, 32);
    assert(!plan.record_vertices(1));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_INVALID_ORDER) != 0);
    return 0;
}
