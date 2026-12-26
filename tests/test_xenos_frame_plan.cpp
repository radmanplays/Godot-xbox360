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
    
    /* A cleared scene with no geometry must not submit. */
    plan.begin_frame(true, 32);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(!plan.can_submit(0));
    assert(!plan.can_submit(3));
    assert(plan.is_supported());
    assert(plan.record_vertices(0));
    assert(plan.vertex_count() == 0);

    /* A zero-vertex-capacity frame is rejected at begin. */
    plan.begin_frame(true, 0);
    assert(!plan.is_supported());
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_VERTEX_CAPACITY) != 0);
    assert(!plan.record_clear());

    /* A clear after the scene started is an ordering error. */
    plan.begin_frame(true, 9);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(9));
    assert(!plan.record_clear());
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_INVALID_ORDER) != 0);
    assert(!plan.can_submit(9));

    /* All vertices may be background when the list is complete. */
    plan.begin_frame(true, 9);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(9));
    assert(plan.can_submit(9));
    assert(plan.can_submit(6));
    assert(!plan.can_submit(12));

    /* CanvasItems, screen blits, nested Viewports and transparent draws each
     * reject the frame with a named reason and never record. */
    const uint32_t extra_reasons[4] = {
        XBOX360_XENOS_REJECT_CANVAS_ITEM,
        XBOX360_XENOS_REJECT_SCREEN_BLIT,
        XBOX360_XENOS_REJECT_NESTED_VIEWPORT,
        XBOX360_XENOS_REJECT_TRANSPARENT_DRAW
    };
    for (int i = 0; i < 4; ++i) {
        plan.begin_frame(true, 9);
        assert(plan.record_clear());
        assert(plan.begin_scene(true));
        assert(plan.record_vertices(6));
        bool recorded = true;
        if (i == 0) recorded = plan.record_canvas_item();
        else if (i == 1) recorded = plan.record_screen_blit();
        else if (i == 2) recorded = plan.record_nested_viewport();
        else recorded = plan.record_transparent_draw();
        assert(!recorded);
        assert((plan.rejection_mask_value() & extra_reasons[i]) != 0);
        assert(!plan.is_supported());
        assert(!plan.can_append(3));
        assert(!plan.can_submit(6));
        assert(plan.vertex_count() == 6);
    }

    /* Rejections accumulate: a frame that hits two different limits reports
     * both reasons and stays rejected after the second one. */
    plan.begin_frame(true, 9);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(9));
    plan.reject(XBOX360_XENOS_REJECT_TRANSPARENT_DRAW);
    plan.reject(XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE);
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_TRANSPARENT_DRAW) != 0);
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE) != 0);
    assert(!plan.can_submit(9));

    /* reject(0) falls back to the unsupported-feature reason. */
    plan.begin_frame(true, 9);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    plan.reject(0);
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE) != 0);
    assert(!plan.can_append(3));
return 0;
}
