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
    XBOX360_XENOS_REJECT_TRANSPARENT_DRAW = 1u << 10,
    XBOX360_XENOS_REJECT_COMMAND_CAPACITY = 1u << 11
};

/* A resolve with both clears enabled leaves colour and depth ready for
 * the next frame. Reuse is safe only when XAM did not draw since that resolve
 * and both the scene and next resolve request the same clear colour. */
static inline bool xbox360_xenos_can_reuse_resolved_clear(bool p_resolve_clear_valid,
        uint32_t p_previous_resolve_clear, uint32_t p_scene_background,
        uint32_t p_next_resolve_clear) {
    return p_resolve_clear_valid &&
            p_scene_background == p_previous_resolve_clear &&
            p_next_resolve_clear == p_previous_resolve_clear;
}

/* The direct Xenos path has no multisample resolve implementation. */
static inline bool xbox360_xenos_sample_count_supported(uint32_t p_sample_count) {
    return p_sample_count == 1u;
}

/* Typed high-level operations observed while Godot renders a frame. The GPU
 * backend still emits one packed opaque triangle-list draw; this ledger is a
 * bounded preflight trace, not a replayable general-purpose command buffer. */
enum Xbox360XenosFrameCommandType {
    XBOX360_XENOS_COMMAND_CLEAR,
    XBOX360_XENOS_COMMAND_BEGIN_SCENE,
    XBOX360_XENOS_COMMAND_OPAQUE_TRIANGLES,
    XBOX360_XENOS_COMMAND_REJECTED_OPERATION
};

struct Xbox360XenosFrameCommand {
    Xbox360XenosFrameCommandType type;
    uint32_t first_vertex;
    uint32_t vertex_count;
    uint32_t value;
};

/*
 * Host-testable frame acceptance and bounded operation ledger for the early
 * Xenos backend. Rejection is sticky for the remainder of a frame: a partial
 * GPU command list can never be submitted after an unsupported draw appears.
 */
class Xbox360XenosFramePlan {
public:
    enum { MAX_COMMANDS = 256 };

private:
    uint32_t vertex_capacity_value;
    uint32_t vertex_count_value;
    uint32_t rejection_mask;
    uint32_t command_count_value;
    Xbox360XenosFrameCommand commands[MAX_COMMANDS];
    bool gpu_ready;
    bool scene_started_value;
    bool clear_requested;
    bool sealed;

    void (*reject_listener)(void *) = 0;
    void *reject_listener_data = 0;

    bool append_command(Xbox360XenosFrameCommandType p_type,
            uint32_t p_first_vertex, uint32_t p_vertex_count, uint32_t p_value) {
        if (sealed) {
            rejection_mask |= XBOX360_XENOS_REJECT_INVALID_ORDER;
            return false;
        }
        if (command_count_value >= MAX_COMMANDS) {
            rejection_mask |= XBOX360_XENOS_REJECT_COMMAND_CAPACITY;
            return false;
        }
        Xbox360XenosFrameCommand &command = commands[command_count_value++];
        command.type = p_type;
        command.first_vertex = p_first_vertex;
        command.vertex_count = p_vertex_count;
        command.value = p_value;
        return true;
    }

public:
    Xbox360XenosFramePlan() :
            vertex_capacity_value(0), vertex_count_value(0), rejection_mask(0),
            command_count_value(0), gpu_ready(false), scene_started_value(false),
            clear_requested(false), sealed(false) {}

    void begin_frame(bool p_gpu_ready, uint32_t p_vertex_capacity) {
        vertex_capacity_value = p_vertex_capacity;
        vertex_count_value = 0;
        rejection_mask = p_gpu_ready ? (uint32_t)XBOX360_XENOS_REJECT_NONE :
                (uint32_t)XBOX360_XENOS_REJECT_GPU_UNAVAILABLE;
        command_count_value = 0;
        gpu_ready = p_gpu_ready && p_vertex_capacity > 0;
        scene_started_value = false;
        clear_requested = false;
        sealed = false;
        if (p_gpu_ready && p_vertex_capacity == 0)
            rejection_mask |= XBOX360_XENOS_REJECT_VERTEX_CAPACITY;
    }

    /* Told as soon as an unsealed frame falls back to the CPU. */
    void set_reject_listener(void (*p_listener)(void *), void *p_data) {
        reject_listener = p_listener;
        reject_listener_data = p_data;
    }

    bool record_clear(uint32_t p_argb = 0xFF000000u) {
        if (!gpu_ready || rejection_mask != XBOX360_XENOS_REJECT_NONE) return false;
        if (scene_started_value || vertex_count_value > 0) {
            reject(XBOX360_XENOS_REJECT_INVALID_ORDER);
            return false;
        }
        /* Multiple clear updates before the scene collapse to the last value,
         * matching the backend's single full-screen background quad. */
        if (command_count_value > 0 &&
                commands[command_count_value - 1].type == XBOX360_XENOS_COMMAND_CLEAR) {
            commands[command_count_value - 1].value = p_argb;
            clear_requested = true;
            return true;
        }
        if (!append_command(XBOX360_XENOS_COMMAND_CLEAR, 0, 0, p_argb)) return false;
        clear_requested = true;
        return true;
    }

    bool begin_scene(bool p_supported) {
        if (!gpu_ready || rejection_mask != XBOX360_XENOS_REJECT_NONE || sealed) return false;
        if (scene_started_value) {
            reject(XBOX360_XENOS_REJECT_INVALID_ORDER);
            return false;
        }
        if (!clear_requested) {
            reject(XBOX360_XENOS_REJECT_MISSING_CLEAR);
            return false;
        }
        if (!p_supported) {
            reject(XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE);
            return false;
        }
        if (!append_command(XBOX360_XENOS_COMMAND_BEGIN_SCENE, 0, 0, 0)) return false;
        scene_started_value = true;
        return true;
    }

    void reject(uint32_t p_reason) {
        if (p_reason == 0) p_reason = XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE;
        const uint32_t new_reasons = p_reason & ~rejection_mask;
        rejection_mask |= p_reason;
        if (new_reasons != 0 && !sealed) {
            (void)append_command(XBOX360_XENOS_COMMAND_REJECTED_OPERATION, 0, 0, new_reasons);
            if (reject_listener) reject_listener(reject_listener_data);
        } else if (sealed) {
            rejection_mask |= XBOX360_XENOS_REJECT_INVALID_ORDER;
        }
    }

    bool can_append(uint32_t p_vertex_count) const {
        return gpu_ready && !sealed && scene_started_value &&
                rejection_mask == XBOX360_XENOS_REJECT_NONE &&
                p_vertex_count <= vertex_capacity_value - vertex_count_value;
    }

    bool record_vertices(uint32_t p_vertex_count) {
        if (!gpu_ready) {
            reject(XBOX360_XENOS_REJECT_GPU_UNAVAILABLE);
            return false;
        }
        if (sealed) {
            reject(XBOX360_XENOS_REJECT_INVALID_ORDER);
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

    /* Adjacent opaque triangles share one typed command entry. The GPU backend
     * consumes their contiguous vertices in a single triangle-list draw. */
    bool record_opaque_triangles(uint32_t p_first_vertex, uint32_t p_vertex_count) {
        if (!gpu_ready || sealed || !scene_started_value ||
                rejection_mask != XBOX360_XENOS_REJECT_NONE ||
                p_vertex_count == 0 || (p_vertex_count % 3u) != 0u ||
                p_first_vertex > vertex_count_value ||
                p_vertex_count > vertex_count_value - p_first_vertex) {
            reject(sealed ? XBOX360_XENOS_REJECT_INVALID_ORDER :
                    XBOX360_XENOS_REJECT_INVALID_VERTEX);
            return false;
        }
        if (command_count_value > 0) {
            Xbox360XenosFrameCommand &last = commands[command_count_value - 1];
            if (last.type == XBOX360_XENOS_COMMAND_OPAQUE_TRIANGLES &&
                    last.first_vertex + last.vertex_count == p_first_vertex) {
                last.vertex_count += p_vertex_count;
                return true;
            }
        }
        return append_command(XBOX360_XENOS_COMMAND_OPAQUE_TRIANGLES,
                p_first_vertex, p_vertex_count, 0);
    }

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

    /* Called only after Godot has finished collecting the frame's scene,
     * canvas, target and screen operations. It is idempotent for presentation
     * helpers that may ask more than once. */
    bool seal_frame() {
        sealed = true;
        return rejection_mask == XBOX360_XENOS_REJECT_NONE;
    }

    bool can_submit(uint32_t p_background_vertex_count) const {
        return gpu_ready && sealed && scene_started_value &&
                rejection_mask == XBOX360_XENOS_REJECT_NONE &&
                vertex_count_value >= p_background_vertex_count &&
                ((vertex_count_value - p_background_vertex_count) % 3u) == 0u;
    }

    bool command_at(uint32_t p_index, Xbox360XenosFrameCommand &out) const {
        if (p_index >= command_count_value) return false;
        out = commands[p_index];
        return true;
    }

    bool is_supported() const {
        return gpu_ready && rejection_mask == XBOX360_XENOS_REJECT_NONE;
    }
    bool scene_started() const { return scene_started_value; }
    bool is_sealed() const { return sealed; }
    uint32_t vertex_count() const { return vertex_count_value; }
    uint32_t vertex_capacity() const { return vertex_capacity_value; }
    uint32_t rejection_mask_value() const { return rejection_mask; }
    uint32_t command_count() const { return command_count_value; }
};

#endif
