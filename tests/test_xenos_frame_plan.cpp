#include "xenos_frame_plan.h"

#include <assert.h>
#include <stdint.h>

static void count_rejection(void *p_count) {
    ++*static_cast<int *>(p_count);
}

int main() {
    /* Resolved eDRAM is reusable only when the previous frame actually
     * resolved, XAM did not invalidate the clear, and both clear colours stay
     * unchanged. */
    assert(xbox360_xenos_can_reuse_resolved_clear(true,
            0xFF202020u, 0xFF202020u, 0xFF202020u));
    assert(!xbox360_xenos_can_reuse_resolved_clear(false,
            0xFF202020u, 0xFF202020u, 0xFF202020u));
    assert(!xbox360_xenos_can_reuse_resolved_clear(true,
            0xFF202020u, 0xFF404040u, 0xFF202020u));
    assert(!xbox360_xenos_can_reuse_resolved_clear(true,
            0xFF202020u, 0xFF202020u, 0xFF404040u));

    /* The direct Xenos path only supports single-sample scene targets. */
    assert(xbox360_xenos_sample_count_supported(1));
    assert(!xbox360_xenos_sample_count_supported(0));
    assert(!xbox360_xenos_sample_count_supported(2));
    assert(!xbox360_xenos_sample_count_supported(4));

    /* The listener fires while the frame can still fall back, not after seal. */
    {
        Xbox360XenosFramePlan listened;
        int rejections = 0;
        listened.set_reject_listener(&count_rejection, &rejections);
        listened.begin_frame(true, 12);
        assert(listened.record_clear());
        assert(listened.begin_scene(true));
        assert(rejections == 0);
        listened.record_canvas_item();
        listened.record_canvas_item();
        assert(rejections == 1);
        listened.seal_frame();
        listened.record_screen_blit();
        assert(rejections == 1);
    }

    Xbox360XenosFramePlan plan;
    Xbox360XenosFrameCommand command;

    /* An unavailable device can never become submit-ready. */
    plan.begin_frame(false, 32);
    assert(!plan.is_supported());
    assert(!plan.begin_scene(true));
    assert(!plan.can_append(1));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_GPU_UNAVAILABLE) != 0);

    /* A scene without an explicit clear remains on the CPU path. */
    plan.begin_frame(true, 12);
    assert(plan.is_supported());
    assert(!plan.begin_scene(true));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_MISSING_CLEAR) != 0);

    /* Typed trace records the last clear, scene begin and one coalesced draw. */
    plan.begin_frame(true, 18);
    assert(plan.record_clear(0xFF112233u));
    assert(plan.record_clear(0xFF445566u));
    assert(plan.command_count() == 1);
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6)); /* Internal full-screen clear quad. */
    assert(plan.record_vertices(3));
    assert(plan.record_opaque_triangles(6, 3));
    assert(plan.record_vertices(3));
    assert(plan.record_opaque_triangles(9, 3)); /* Adjacent draw is coalesced. */
    assert(plan.command_count() == 3);
    assert(plan.command_at(0, command));
    assert(command.type == XBOX360_XENOS_COMMAND_CLEAR);
    assert(command.value == 0xFF445566u);
    assert(plan.command_at(1, command));
    assert(command.type == XBOX360_XENOS_COMMAND_BEGIN_SCENE);
    assert(plan.command_at(2, command));
    assert(command.type == XBOX360_XENOS_COMMAND_OPAQUE_TRIANGLES);
    assert(command.first_vertex == 6);
    assert(command.vertex_count == 6);
    assert(!plan.can_submit(6)); /* Submission is forbidden before sealing. */
    assert(plan.seal_frame());
    assert(plan.seal_frame()); /* Presentation helpers may seal idempotently. */
    assert(plan.can_submit(6));
    assert(plan.vertex_count() == 12);

    /* A successfully resolved previous frame may leave the same clear in
     * eDRAM. In that case the next frame can record only scene triangles;
     * a zero-vertex background is a valid, sealed submission plan. */
    plan.begin_frame(true, 12);
    assert(plan.record_clear(0xFF202020u));
    assert(plan.begin_scene(true));
    assert(plan.seal_frame());
    assert(plan.can_submit(0));
    assert(plan.vertex_count() == 0);

    plan.begin_frame(true, 12);
    assert(plan.record_clear(0xFF202020u));
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(3));
    assert(plan.record_opaque_triangles(0, 3));
    assert(plan.seal_frame());
    assert(plan.can_submit(0));
    assert(plan.vertex_count() == 3);

    /* A non-triangle tail cannot be submitted, even after the frame is sealed. */
    plan.begin_frame(true, 16);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.record_vertices(1));
    assert(plan.seal_frame());
    assert(!plan.can_submit(6));

    /* The Xenos backend's expanded 49,152-vertex slot can hold the full
     * clear quad plus 16,382 opaque triangles without exceeding the 16-bit
     * vertex-count ceiling used by the current auto-indexed draw path. */
    plan.begin_frame(true, 49152);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.can_append(49146));
    assert(plan.record_vertices(49146));
    assert(!plan.can_append(1));
    assert(plan.vertex_count() == 49152);
    assert(plan.seal_frame());
    assert(plan.can_submit(6));

    /* Capacity exhaustion rejects the whole frame without wrapping counters. */
    plan.begin_frame(true, 9);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.record_vertices(3));
    assert(!plan.record_vertices(1));
    assert(plan.vertex_count() == 9);
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_VERTEX_CAPACITY) != 0);
    assert(!plan.seal_frame());
    assert(!plan.can_submit(6));

    /* Sticky rejections cover late CanvasItems, blits, viewports and alpha draws. */
    const uint32_t extra_reasons[4] = {
        XBOX360_XENOS_REJECT_CANVAS_ITEM,
        XBOX360_XENOS_REJECT_SCREEN_BLIT,
        XBOX360_XENOS_REJECT_NESTED_VIEWPORT,
        XBOX360_XENOS_REJECT_TRANSPARENT_DRAW
    };
    for (int i = 0; i < 4; ++i) {
        plan.begin_frame(true, 18);
        assert(plan.record_clear());
        assert(plan.begin_scene(true));
        assert(plan.record_vertices(6));
        assert(plan.record_vertices(3));
        assert(plan.record_opaque_triangles(6, 3));
        bool recorded = true;
        if (i == 0) recorded = plan.record_canvas_item();
        else if (i == 1) recorded = plan.record_screen_blit();
        else if (i == 2) recorded = plan.record_nested_viewport();
        else recorded = plan.record_transparent_draw();
        assert(!recorded);
        assert((plan.rejection_mask_value() & extra_reasons[i]) != 0);
        assert(!plan.is_supported());
        assert(!plan.seal_frame());
        assert(!plan.can_submit(6));
        assert(plan.command_at(plan.command_count() - 1, command));
        assert(command.type == XBOX360_XENOS_COMMAND_REJECTED_OPERATION);
        assert((command.value & extra_reasons[i]) != 0);
    }

    /* A typed command ledger overflow fails closed before GPU submission. */
    plan.begin_frame(true, 2048);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    for (uint32_t i = 0; i < Xbox360XenosFramePlan::MAX_COMMANDS - 2; ++i) {
        const uint32_t first_vertex = plan.vertex_count();
        assert(plan.record_vertices(6));
        assert(plan.record_opaque_triangles(first_vertex, 3));
    }
    assert(plan.command_count() == Xbox360XenosFramePlan::MAX_COMMANDS);
    const uint32_t overflow_first_vertex = plan.vertex_count();
    assert(plan.record_vertices(6));
    assert(!plan.record_opaque_triangles(overflow_first_vertex, 3));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_COMMAND_CAPACITY) != 0);
    assert(!plan.seal_frame());
    assert(!plan.can_submit(6));

    /* Sealing prevents late geometry; a late unsupported operation also poisons the frame. */
    plan.begin_frame(true, 12);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.seal_frame());
    assert(!plan.record_vertices(3));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_INVALID_ORDER) != 0);
    assert(!plan.can_submit(6));

    plan.begin_frame(true, 12);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.seal_frame());
    plan.reject(XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE);
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE) != 0);
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_INVALID_ORDER) != 0);
    assert(!plan.can_submit(6));

    /* A clear-only frame is valid; a frame with no clear vertices is not. */
    plan.begin_frame(true, 12);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(plan.seal_frame());
    assert(plan.can_submit(6));
    plan.begin_frame(true, 12);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.seal_frame());
    assert(!plan.can_submit(6));

    plan.begin_frame(true, 12);
    assert(plan.record_clear());
    assert(plan.begin_scene(true));
    assert(plan.record_vertices(6));
    assert(!plan.record_opaque_triangles(6, 4));
    assert((plan.rejection_mask_value() & XBOX360_XENOS_REJECT_INVALID_VERTEX) != 0);
    assert(!plan.seal_frame());

    return 0;
}
