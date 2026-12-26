#ifndef XENOS_FRAME_PLAN_H
#define XENOS_FRAME_PLAN_H

#include <stdint.h>

/* Sticky reasons that make a recorded frame ineligible for Xenos submission.
 * Keep these values independent of xsdk status codes for deterministic host tests. */
enum Xbox360XenosFrameRejectReason {
    XBOX360_XENOS_REJECT_NONE = 0,
    XBOX360_XENOS_REJECT_GPU_UNAVAILABLE = 1u << 0,
    XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE = 1u << 1,
    XBOX360_XENOS_REJECT_INVALID_ORDER = 1u << 2,
    XBOX360_XENOS_REJECT_VERTEX_CAPACITY = 1u << 3,
    XBOX360_XENOS_REJECT_INVALID_VERTEX = 1u << 4,
    XBOX360_XENOS_REJECT_SUBMISSION_FAILURE = 1u << 5,
    XBOX360_XENOS_REJECT_MISSING_CLEAR = 1u << 6,
    XBOX360_XENOS_REJECT_CANVAS_ITEM = 1u << 7,
    XBOX360_XENOS_REJECT_SCREEN_BLIT = 1u << 8,
    XBOX360_XENOS_REJECT_NESTED_VIEWPORT = 1u << 9,
    XBOX360_XENOS_REJECT_TRANSPARENT_DRAW = 1u << 10
};

/*
 * Host-testable frame acceptance and vertex-budget contract for the early
 * Xenos backend. Rejection is sticky for the remainder of a frame: a partial
 * GPU command list can never be submitted after an unsupported draw appears.
 */
class Xbox360XenosFramePlan {
    uint32_t vertex_capacity_value;
    uint32_t vertex_count_value;
    uint32_t rejection_mask;
    bool gpu_ready;
    bool scene_started_value;
    bool clear_requested;

public:
    Xbox360XenosFramePlan() :
            vertex_capacity_value(0), vertex_count_value(0), rejection_mask(0),
            gpu_ready(false), scene_started_value(false), clear_requested(false) {}

    void begin_frame(bool p_gpu_ready, uint32_t p_vertex_capacity) {
        vertex_capacity_value = p_vertex_capacity;
        vertex_count_value = 0;
        rejection_mask = p_gpu_ready ? (uint32_t)XBOX360_XENOS_REJECT_NONE :
                (uint32_t)XBOX360_XENOS_REJECT_GPU_UNAVAILABLE;
        gpu_ready = p_gpu_ready && p_vertex_capacity > 0;
        scene_started_value = false;
        clear_requested = false;
        if (p_gpu_ready && p_vertex_capacity == 0)
            rejection_mask |= XBOX360_XENOS_REJECT_VERTEX_CAPACITY;
    }

    bool record_clear() {
        if (!gpu_ready || rejection_mask != XBOX360_XENOS_REJECT_NONE) return false;
        if (scene_started_value || vertex_count_value > 0) {
            reject(XBOX360_XENOS_REJECT_INVALID_ORDER);
            return false;
        }
        clear_requested = true;
        return true;
    }

    bool begin_scene(bool p_supported) {
        if (!gpu_ready || rejection_mask != XBOX360_XENOS_REJECT_NONE) return false;
        if (scene_started_value) {
            reject(XBOX360_XENOS_REJECT_INVALID_ORDER);
            return false;
        }
        if (!clear_requested) {
            reject(XBOX360_XENOS_REJECT_MISSING_CLEAR);
            return false;
        }
        scene_started_value = true;
        if (!p_supported) {
            reject(XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE);
            return false;
        }
        return true;
    }

    void reject(uint32_t p_reason) {
        rejection_mask |= p_reason ? p_reason : (uint32_t)XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE;
    }

    bool can_append(uint32_t p_vertex_count) const {
        return gpu_ready && scene_started_value &&
                rejection_mask == XBOX360_XENOS_REJECT_NONE &&
                p_vertex_count <= vertex_capacity_value - vertex_count_value;
    }

    bool record_vertices(uint32_t p_vertex_count) {
        if (!gpu_ready) {
            reject(XBOX360_XENOS_REJECT_GPU_UNAVAILABLE);
            return false;
        }
        if (!scene_started_value) {
            reject(XBOX360_XENOS_REJECT_INVALID_ORDER);
            return false;
        }
        if (rejection_mask != XBOX360_XENOS_REJECT_NONE) return false;
        if (p_vertex_count > vertex_capacity_value - vertex_count_value) {
            reject(XBOX360_XENOS_REJECT_VERTEX_CAPACITY);
            return false;
        }
        vertex_count_value += p_vertex_count;
        return true;
    }

    /* The early Xenos backend records opaque mesh triangles only. CanvasItems,
     * screen blits, nested Viewports and transparent draws each reject the
     * current frame with a named reason, so whole-frame preflight tests can
     * assert why a frame stayed on the CPU path. All four calls return false
     * because none of them can be recorded. */
    bool record_canvas_item() {
        reject(XBOX360_XENOS_REJECT_CANVAS_ITEM);
        return false;
    }

    bool record_screen_blit() {
        reject(XBOX360_XENOS_REJECT_SCREEN_BLIT);
        return false;
    }

    bool record_nested_viewport() {
        reject(XBOX360_XENOS_REJECT_NESTED_VIEWPORT);
        return false;
    }

    bool record_transparent_draw() {
        reject(XBOX360_XENOS_REJECT_TRANSPARENT_DRAW);
        return false;
    }

    bool can_submit(uint32_t p_background_vertex_count) const {
        return gpu_ready && scene_started_value &&
                rejection_mask == XBOX360_XENOS_REJECT_NONE &&
                vertex_count_value >= p_background_vertex_count &&
                p_background_vertex_count > 0 &&
                ((vertex_count_value - p_background_vertex_count) % 3u) == 0u;
    }

    bool is_supported() const {
        return gpu_ready && rejection_mask == XBOX360_XENOS_REJECT_NONE;
    }
    bool scene_started() const { return scene_started_value; }
    uint32_t vertex_count() const { return vertex_count_value; }
    uint32_t vertex_capacity() const { return vertex_capacity_value; }
    uint32_t rejection_mask_value() const { return rejection_mask; }
};

#endif
