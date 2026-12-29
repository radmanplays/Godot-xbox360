#ifndef XENOS_GPU_BACKEND_H
#define XENOS_GPU_BACKEND_H

#include <stdint.h>

#include "software_3d.h"
#include "xenos_frame_plan.h"
#include "xenos_fence_guard.h"
#include "xenos_index_stream.h"
#include "xsdk/gpu.h"
#include "xsdk/shader.h"

/*
 * Early Xenos hardware rasterizer for a deliberately narrow Godot 3D subset.
 *
 * The scene renderer still performs Godot transforms, clipping and vertex
 * lighting on the CPU. This backend uploads the resulting screen-space
 * vertices and lets Xenos perform triangle rasterization and depth testing.
 * Unsupported frames use the existing software renderer instead.
 */
class Xbox360XenosGpuBackend {
public:
    enum {
        /* 49,152 * 20-byte vertices = 960 KiB per slot, 2.81 MiB total.
         * Stay below the 65,535 auto-indexed vertex-count ceiling. */
        /* The frame-plan capacity bounds index entries, not unique vertices.
         * All indices are 16-bit and stay below the xSDK 65,535 draw limit. */
        GPU_VERTEX_CAPACITY = 49152,
        GPU_HASH_CAPACITY = 131072,
        GPU_INDEX_BUFFER_BYTES = GPU_VERTEX_CAPACITY * 2,
        GPU_BACKGROUND_VERTICES = 6,
        GPU_FRAME_WAIT_MS = 1000,
        GPU_FRAME_SLOTS = XBOX360_XENOS_FRAME_SLOT_COUNT
    };

private:
    struct GpuVertex {
        float position[4];
        uint32_t color_rgba;
    };

    XsdkShader vertex_shader;
    XsdkShader pixel_shader;
    volatile uint32_t *vertex_buffers[GPU_FRAME_SLOTS];
    volatile uint32_t *index_buffers[GPU_FRAME_SLOTS];
    Xbox360XenosVertexIndexer vertex_indexer;
    uint32_t pending_index;
    bool pending_index_valid;
    Xbox360XenosFenceGuard frame_fences[GPU_FRAME_SLOTS];
    uint32_t frame_slot;
    bool frame_slot_ready;
    uint32_t width;
    uint32_t height;
    uint32_t clear_color;
    bool initialized;
    uint32_t stats_frames;
    XsdkGpuStats previous_stats;
    uint32_t last_system_draws;
    uint32_t last_resolve_clear_color;
    uint32_t frame_background_vertices;
    uint32_t background_quads_drawn;
    uint32_t background_quads_reused;
    uint32_t previous_background_quads_drawn;
    uint32_t previous_background_quads_reused;
    bool previous_frame_resolved;
    bool reuse_edram_clear_candidate;
    bool vertex_shader_loaded;
    bool pixel_shader_loaded;
    Xbox360XenosFramePlan frame_plan;

    XsdkDepthStencilState background_depth_state;
    XsdkDepthStencilState scene_depth_state;
    XsdkRasterState raster_state;
    XsdkBlendState blend_state;

    bool append_vertex(float x, float y, float z, float w, uint32_t argb);
    bool append_index(uint32_t index);
    bool append_background(uint32_t argb);
    bool append_screen_vertex(const Xbox360Software3DVertex &vertex,
            bool p_perspective, float p_near, float p_far);

public:
    Xbox360XenosGpuBackend();

    bool initialize(uint32_t p_width, uint32_t p_height);
    void begin_frame();
    void set_clear_color(uint32_t p_argb);
    uint32_t get_clear_color() const { return clear_color; }
    void mark_unsupported();
    /* A CanvasItem draw cannot be recorded by the early mesh-only backend. */
    void reject_canvas_item();
    void reject_screen_blit();
    void reject_nested_viewport();
    void reject_transparent_draw();
    bool begin_scene(uint32_t p_background_argb, bool p_supported);
    void submit_triangle(const Xbox360Software3DVertex &a,
            const Xbox360Software3DVertex &b, const Xbox360Software3DVertex &c,
            bool p_perspective_correct, float p_near, float p_far);
    // Returns true once the Xenos path has been attempted. False means the
    // software presenter should be used; true means it must not overwrite a
    // possibly in-flight GPU resolve with a CPU upload.
    bool present(uint32_t p_front_buffer_address);
    void finalize();
    void device_closed();

    bool is_initialized() const { return initialized; }
    /* True while the CPU picture of this frame would be overwritten. */
    bool will_present() const {
        return initialized && frame_slot_ready &&
                frame_plan.is_supported() && frame_plan.scene_started();
    }
    void set_reject_listener(void (*p_listener)(void *), void *p_data) {
        frame_plan.set_reject_listener(p_listener, p_data);
    }
    bool is_frame_supported() const { return frame_plan.is_supported(); }
    uint32_t get_frame_rejection_mask() const { return frame_plan.rejection_mask_value(); }
};

#endif
