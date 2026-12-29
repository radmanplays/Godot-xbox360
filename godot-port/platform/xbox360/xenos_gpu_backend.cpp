/**************************************************************************/
/*  xenos_gpu_backend.cpp                                                 */
/**************************************************************************/

#include "xenos_gpu_backend.h"
#include "xenos_triangle_shaders.h"
#include "xenos_vertex_format.h"

#include "xsdk/log.h"

#include <float.h>
#include <stddef.h>
#include <string.h>

namespace {

static const uint32_t XENOS_VERTEX_STRIDE = 5u * sizeof(uint32_t);
static const uint32_t XENOS_VERTEX_BUFFER_BYTES =
        (uint32_t)Xbox360XenosGpuBackend::GPU_VERTEX_CAPACITY * XENOS_VERTEX_STRIDE;
static const uint32_t XENOS_INDEX_BUFFER_BYTES =
        (uint32_t)Xbox360XenosGpuBackend::GPU_INDEX_BUFFER_BYTES;

static const XsdkVertexElement xenos_vertex_layout[] = {
    { XSDK_USAGE_POSITION, 0, XSDK_VERTEX_FLOAT4, 0, 0, { 0, 0, 0, 0 }, false },
    /* xSDK's tested big-endian byte layout: RGBA bytes plus W,Z,Y,X picks. */
    { XSDK_USAGE_COLOR, 0, XSDK_VERTEX_UBYTE4N, 0, 4u * sizeof(float),
            { XSDK_COMPONENT_W, XSDK_COMPONENT_Z, XSDK_COMPONENT_Y, XSDK_COMPONENT_X }, false },
};
static const uint32_t xenos_vertex_strides[] = { XENOS_VERTEX_STRIDE };

static bool xenos_float_is_finite(float p_value) {
    return p_value == p_value && p_value <= FLT_MAX && p_value >= -FLT_MAX;
}

} // namespace

Xbox360XenosGpuBackend::Xbox360XenosGpuBackend() {
    memset(&vertex_shader, 0, sizeof(vertex_shader));
    memset(&pixel_shader, 0, sizeof(pixel_shader));
    memset(&background_depth_state, 0, sizeof(background_depth_state));
    memset(&scene_depth_state, 0, sizeof(scene_depth_state));
    memset(&raster_state, 0, sizeof(raster_state));
    memset(&blend_state, 0, sizeof(blend_state));
    for (uint32_t i = 0; i < GPU_FRAME_SLOTS; ++i) {
        vertex_buffers[i] = NULL;
        index_buffers[i] = NULL;
    }
    pending_index = 0;
    pending_index_valid = false;
    frame_slot = GPU_FRAME_SLOTS - 1;
    frame_slot_ready = false;
    width = 0;
    height = 0;
    clear_color = 0xFF000000u;
    initialized = false;
    stats_frames = 0;
    memset(&previous_stats, 0, sizeof(previous_stats));
    last_system_draws = 0;
    last_resolve_clear_color = 0xFF000000u;
    frame_background_vertices = 0;
    background_quads_drawn = 0;
    background_quads_reused = 0;
    previous_background_quads_drawn = 0;
    previous_background_quads_reused = 0;
    previous_frame_resolved = false;
    reuse_edram_clear_candidate = false;
    vertex_shader_loaded = false;
    pixel_shader_loaded = false;
}

bool Xbox360XenosGpuBackend::initialize(uint32_t p_width, uint32_t p_height) {
    if (initialized) return true;
    if (p_width == 0 || p_height == 0 || p_width > 1280 || p_height > 720) {
        xsdk_log_write("godot xenos: refusing unsupported target size %ux%u",
                (unsigned)p_width, (unsigned)p_height);
        return false;
    }

    /* Xenos eDRAM has 2048 tiles. A normal target consumes one tile range for
     * colour and an equally sized range for depth. */
    const uint32_t target_tiles = xsdk_gpu_target_tiles(p_width, p_height);
    if (target_tiles == 0 || target_tiles > XSDK_EDRAM_TILES / 2u) {
        xsdk_log_write("godot xenos: %ux%u exceeds the colour/depth eDRAM budget",
                (unsigned)p_width, (unsigned)p_height);
        return false;
    }

    NTSTATUS status = xsdk_shader_load(&vertex_shader, triangle_vertex_shader_container,
            sizeof(triangle_vertex_shader_container));
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("godot xenos: vertex shader load failed: 0x%08X", (unsigned)status);
        return false;
    }
    vertex_shader_loaded = true;

    status = xsdk_shader_load(&pixel_shader, triangle_pixel_shader_container,
            sizeof(triangle_pixel_shader_container));
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("godot xenos: pixel shader load failed: 0x%08X", (unsigned)status);
        finalize();
        return false;
    }
    pixel_shader_loaded = true;

    status = xsdk_shader_set_vertex_layout(&vertex_shader, xenos_vertex_layout,
            (uint32_t)(sizeof(xenos_vertex_layout) / sizeof(xenos_vertex_layout[0])),
            xenos_vertex_strides);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("godot xenos: vertex layout patch failed: 0x%08X", (unsigned)status);
        finalize();
        return false;
    }

    if (!vertex_indexer.initialize(GPU_VERTEX_CAPACITY, GPU_HASH_CAPACITY)) {
        xsdk_log_write("godot xenos: unable to allocate the frame-local vertex indexer");
        finalize();
        return false;
    }

    for (uint32_t i = 0; i < GPU_FRAME_SLOTS; ++i) {
        vertex_buffers[i] = (volatile uint32_t *)xsdk_gpu_alloc(XENOS_VERTEX_BUFFER_BYTES);
        index_buffers[i] = (volatile uint32_t *)xsdk_gpu_alloc(XENOS_INDEX_BUFFER_BYTES);
        if (!vertex_buffers[i] || !index_buffers[i]) {
            xsdk_log_write("godot xenos: unable to allocate frame slot %u (vertex %u, index %u bytes)",
                    (unsigned)i, (unsigned)XENOS_VERTEX_BUFFER_BYTES,
                    (unsigned)XENOS_INDEX_BUFFER_BYTES);
            finalize();
            return false;
        }
    }

    XsdkDepthStencil background_depth;
    memset(&background_depth, 0, sizeof(background_depth));
    background_depth.depth_test = true;
    background_depth.depth_write = true;
    background_depth.depth_compare = XSDK_COMPARE_ALWAYS;
    xsdk_gpu_depth_stencil_state(&background_depth_state, &background_depth);

    XsdkDepthStencil scene_depth;
    memset(&scene_depth, 0, sizeof(scene_depth));
    scene_depth.depth_test = true;
    scene_depth.depth_write = true;
    scene_depth.depth_compare = XSDK_COMPARE_LESS;
    xsdk_gpu_depth_stencil_state(&scene_depth_state, &scene_depth);

    XsdkRaster raster;
    memset(&raster, 0, sizeof(raster));
    raster.cull = XSDK_CULL_NONE;
    raster.fill = XSDK_FILL_SOLID;
    xsdk_gpu_raster_state(&raster_state, &raster);

    XsdkBlend blend;
    memset(&blend, 0, sizeof(blend));
    blend.color_source = XSDK_BLEND_ONE;
    blend.color_dest = XSDK_BLEND_ZERO;
    blend.color_op = XSDK_BLEND_OP_ADD;
    blend.alpha_source = XSDK_BLEND_ONE;
    blend.alpha_dest = XSDK_BLEND_ZERO;
    blend.alpha_op = XSDK_BLEND_OP_ADD;
    blend.write_mask = XSDK_WRITE_ALL;
    xsdk_gpu_blend_state(&blend_state, &blend);

    width = p_width;
    height = p_height;
    initialized = true;
    begin_frame();
    xsdk_log_write("godot xenos: opaque triangle rasterizer initialized at %ux%u",
            (unsigned)width, (unsigned)height);
    return true;
}

void Xbox360XenosGpuBackend::begin_frame() {
    frame_slot = (frame_slot + 1u) % GPU_FRAME_SLOTS;
    frame_slot_ready = initialized;
    Xbox360XenosFenceGuard &slot_fence = frame_fences[frame_slot];
    if (frame_slot_ready && slot_fence.is_pending()) {
        const uint32_t fence = slot_fence.fence();
        if (!xsdk_gpu_fence_done(fence)) {
            const NTSTATUS status = xsdk_gpu_wait(fence, GPU_FRAME_WAIT_MS);
            if (!NT_SUCCESS(status)) {
                xsdk_log_write("godot xenos: frame slot %u fence %u timed out: 0x%08X; disabling GPU draws",
                        (unsigned)frame_slot, (unsigned)fence, (unsigned)status);
                initialized = false;
                frame_slot_ready = false;
            }
        }
        if (frame_slot_ready) slot_fence.complete();
    }
    /* Snapshot the xSDK counters each frame. This is a CPU-side window
     * close/reopen, not a GPU wait. XSDK_GPU_STATS.system_draws increments when
     * XAM submits Guide commands that overwrite eDRAM between title frames. */
    reuse_edram_clear_candidate = false;
    if (initialized) {
        XsdkGpuStats current_stats;
        memset(&current_stats, 0, sizeof(current_stats));
        xsdk_gpu_stats(&current_stats);
        reuse_edram_clear_candidate = previous_frame_resolved &&
                current_stats.system_draws == last_system_draws;
        last_system_draws = current_stats.system_draws;
        if (++stats_frames >= 300u) {
            xsdk_log_write("XENOS PERF: frames=300 swaps=%u system_draws=%u waits=%u waited_us=%llu kicks=%u dwords=%llu bg_drawn=%u bg_reused=%u swap_fence=%u landed=%u",
                    (unsigned)(current_stats.swaps - previous_stats.swaps),
                    (unsigned)(current_stats.system_draws - previous_stats.system_draws),
                    (unsigned)(current_stats.waits - previous_stats.waits),
                    (unsigned long long)(current_stats.waited_us - previous_stats.waited_us),
                    (unsigned)(current_stats.kicks - previous_stats.kicks),
                    (unsigned long long)(current_stats.dwords - previous_stats.dwords),
                    (unsigned)(background_quads_drawn - previous_background_quads_drawn),
                    (unsigned)(background_quads_reused - previous_background_quads_reused),
                    (unsigned)current_stats.swap_fence,
                    (unsigned)current_stats.swap_fence_landed);
            previous_stats = current_stats;
            previous_background_quads_drawn = background_quads_drawn;
            previous_background_quads_reused = background_quads_reused;
            stats_frames = 0;
        }
    }
    frame_background_vertices = 0;
    /* Three vertex buffers match the three display buffers. The GPU can keep
     * up to two resolves queued while the CPU prepares later frames; wait only
     * when a slot is about to be reused, never immediately after submission. */
    frame_plan.begin_frame(frame_slot_ready, GPU_VERTEX_CAPACITY);
    vertex_indexer.reset();
    pending_index = 0;
    pending_index_valid = false;
    clear_color = 0xFF000000u;
}

void Xbox360XenosGpuBackend::set_clear_color(uint32_t p_argb) {
    /* Only accelerate frames for which Godot explicitly requested a clear.
     * This preserves Viewport clear_mode=NEVER and keep-previous semantics. */
    (void)frame_plan.record_clear(p_argb);
    clear_color = p_argb;
}

void Xbox360XenosGpuBackend::mark_unsupported() {
    frame_plan.reject(XBOX360_XENOS_REJECT_UNSUPPORTED_FEATURE);
}

void Xbox360XenosGpuBackend::reject_canvas_item() {
    (void)frame_plan.record_canvas_item();
}

void Xbox360XenosGpuBackend::reject_screen_blit() {
    (void)frame_plan.record_screen_blit();
}

void Xbox360XenosGpuBackend::reject_nested_viewport() {
    (void)frame_plan.record_nested_viewport();
}

void Xbox360XenosGpuBackend::reject_transparent_draw() {
    (void)frame_plan.record_transparent_draw();
}

bool Xbox360XenosGpuBackend::append_index(uint32_t p_index) {
    if (p_index >= GPU_VERTEX_CAPACITY || !index_buffers[frame_slot] || !frame_slot_ready) {
        frame_plan.reject(XBOX360_XENOS_REJECT_VERTEX_CAPACITY);
        return false;
    }

    /* The plan's bounded stream count is the number of 16-bit index entries.
     * Two indices are written together as one volatile big-endian 32-bit word
     * because xsdk GPU memory must not receive ordinary 16-bit stores. */
    const uint32_t index_offset = frame_plan.vertex_count();
    if (!frame_plan.record_vertices(1)) return false;
    volatile uint32_t *indices = index_buffers[frame_slot];
    if ((index_offset & 1u) == 0u) {
        pending_index = p_index;
        pending_index_valid = true;
    } else {
        if (!pending_index_valid) {
            frame_plan.reject(XBOX360_XENOS_REJECT_INVALID_ORDER);
            return false;
        }
        indices[index_offset >> 1] = xbox360_xenos_pack_indices_be(
                (uint16_t)pending_index, (uint16_t)p_index);
        pending_index_valid = false;
    }
    return true;
}

bool Xbox360XenosGpuBackend::append_vertex(
        float p_x, float p_y, float p_z, float p_w, uint32_t p_argb) {
    static_assert(sizeof(GpuVertex) == XENOS_VERTEX_STRIDE,
            "Xenos vertex layout and upload stride must agree");
    static_assert(sizeof(Xbox360XenosVertexKey) == XENOS_VERTEX_STRIDE,
            "Xenos vertex key and GPU vertex layouts must agree");
    if (!vertex_buffers[frame_slot] || !index_buffers[frame_slot] || !frame_slot_ready ||
            frame_fences[frame_slot].blocks_gpu_buffer_writes() || !frame_plan.can_append(1)) {
        frame_plan.reject(XBOX360_XENOS_REJECT_VERTEX_CAPACITY);
        return false;
    }
    if (!xenos_float_is_finite(p_x) || !xenos_float_is_finite(p_y) ||
            !xenos_float_is_finite(p_z) || !xenos_float_is_finite(p_w) || p_w <= 0.0f) {
        frame_plan.reject(XBOX360_XENOS_REJECT_INVALID_VERTEX);
        return false;
    }

    const float clip_x = p_x * p_w;
    const float clip_y = p_y * p_w;
    const float clip_z = p_z * p_w;
    if (!xenos_float_is_finite(clip_x) || !xenos_float_is_finite(clip_y) ||
            !xenos_float_is_finite(clip_z)) {
        frame_plan.reject(XBOX360_XENOS_REJECT_INVALID_VERTEX);
        return false;
    }

    GpuVertex candidate;
    candidate.position[0] = clip_x;
    candidate.position[1] = clip_y;
    candidate.position[2] = clip_z;
    candidate.position[3] = p_w;
    candidate.color_rgba = xbox360_xenos_pack_argb_ubyte4n(p_argb);
    Xbox360XenosVertexKey key;
    memcpy(key.words, &candidate, sizeof(candidate));

    uint32_t vertex_index = 0;
    bool inserted = false;
    if (!vertex_indexer.find_or_insert(key, vertex_index, inserted)) {
        frame_plan.reject(XBOX360_XENOS_REJECT_VERTEX_CAPACITY);
        return false;
    }
    if (inserted) {
        volatile GpuVertex *vertices = (volatile GpuVertex *)vertex_buffers[frame_slot];
        volatile GpuVertex &vertex = vertices[vertex_index];
        vertex.position[0] = clip_x;
        vertex.position[1] = clip_y;
        vertex.position[2] = clip_z;
        vertex.position[3] = p_w;
        vertex.color_rgba = candidate.color_rgba;
    }
    return append_index(vertex_index);
}

bool Xbox360XenosGpuBackend::append_background(uint32_t p_argb) {
    /* Reserve the whole clear quad logically before writing any vertices. */
    if (!frame_plan.can_append(GPU_BACKGROUND_VERTICES)) {
        frame_plan.reject(XBOX360_XENOS_REJECT_VERTEX_CAPACITY);
        return false;
    }
    /* The first two triangles clear colour and depth without depending on the
     * contents left in eDRAM by XAM or an earlier application frame. */
    return append_vertex(-1.0f,  1.0f, 1.0f, 1.0f, p_argb) &&
            append_vertex( 1.0f,  1.0f, 1.0f, 1.0f, p_argb) &&
            append_vertex( 1.0f, -1.0f, 1.0f, 1.0f, p_argb) &&
            append_vertex(-1.0f,  1.0f, 1.0f, 1.0f, p_argb) &&
            append_vertex( 1.0f, -1.0f, 1.0f, 1.0f, p_argb) &&
            append_vertex(-1.0f, -1.0f, 1.0f, 1.0f, p_argb);
}

bool Xbox360XenosGpuBackend::begin_scene(uint32_t p_background_argb, bool p_supported) {
    const bool opaque_background = (p_background_argb >> 24) == 0xFFu;
    if (!frame_plan.begin_scene(p_supported && opaque_background)) return false;

    /* Every successful resolve copies the frame and clears eDRAM colour and
     * depth. Reuse that clear when XAM did not draw since the previous swap
     * and both the scene and resolve clear colours are unchanged. Otherwise
     * redraw the full-screen quad to establish known colour/depth contents. */
    const bool can_reuse_clear = xbox360_xenos_can_reuse_resolved_clear(
            reuse_edram_clear_candidate, last_resolve_clear_color,
            p_background_argb, clear_color);
    frame_background_vertices = can_reuse_clear ? 0u : GPU_BACKGROUND_VERTICES;
    return frame_background_vertices == 0u || append_background(p_background_argb);
}

bool Xbox360XenosGpuBackend::append_screen_vertex(
        const Xbox360Software3DVertex &p_vertex, bool p_perspective, float p_near, float p_far) {
    if (!xenos_float_is_finite(p_vertex.x) || !xenos_float_is_finite(p_vertex.y) ||
            !xenos_float_is_finite(p_vertex.depth) || p_vertex.depth <= 0.0f ||
            !xenos_float_is_finite(p_near) || !xenos_float_is_finite(p_far) ||
            p_near <= 0.0f || p_far <= p_near || (p_vertex.color >> 24) != 0xFFu) {
        mark_unsupported();
        return false;
    }

    const float reciprocal_range = 1.0f / (p_far - p_near);
    float z = 0.0f;
    if (p_perspective) {
        z = (p_far * reciprocal_range) -
                (p_far * p_near * reciprocal_range) / p_vertex.depth;
    } else {
        z = (p_vertex.depth - p_near) * reciprocal_range;
    }
    if (!xenos_float_is_finite(z)) {
        mark_unsupported();
        return false;
    }
    if (z < 0.0f) z = 0.0f;
    if (z > 1.0f) z = 1.0f;

    const float x = (p_vertex.x * (2.0f / (float)width)) - 1.0f;
    const float y = 1.0f - (p_vertex.y * (2.0f / (float)height));
    if (!xenos_float_is_finite(x) || !xenos_float_is_finite(y)) {
        mark_unsupported();
        return false;
    }
    /* Keep view-space depth as clip W. The hardware then perspective-
     * corrects interpolated vertex colours exactly as the software path does. */
    const float clip_w = p_perspective ? p_vertex.depth : 1.0f;
    return append_vertex(x, y, z, clip_w, p_vertex.color);
}

void Xbox360XenosGpuBackend::submit_triangle(const Xbox360Software3DVertex &a,
        const Xbox360Software3DVertex &b, const Xbox360Software3DVertex &c,
        bool p_perspective_correct, float p_near, float p_far) {
    if (!frame_plan.is_supported() || !frame_plan.scene_started()) return;
    /* Preflight capacity for the entire triangle before writing its first
     * vertex, so capacity exhaustion cannot leave a partial primitive. */
    if (!frame_plan.can_append(3)) {
        frame_plan.reject(XBOX360_XENOS_REJECT_VERTEX_CAPACITY);
        return;
    }
    const uint32_t first_vertex = frame_plan.vertex_count();
    if (!append_screen_vertex(a, p_perspective_correct, p_near, p_far) ||
            !append_screen_vertex(b, p_perspective_correct, p_near, p_far) ||
            !append_screen_vertex(c, p_perspective_correct, p_near, p_far)) {
        mark_unsupported();
        return;
    }
    (void)frame_plan.record_opaque_triangles(first_vertex, 3);
}

bool Xbox360XenosGpuBackend::present(uint32_t p_front_buffer_address) {
    /* Seal the high-level operation trace only after the scene/canvas/target
     * callbacks have completed for this Godot frame. */
    (void)frame_plan.seal_frame();
    if (!initialized || !frame_slot_ready ||
            !frame_plan.can_submit(frame_background_vertices) || !vertex_buffers[frame_slot]) {
        return false;
    }

    const uint32_t index_count = frame_plan.vertex_count();
    const uint32_t vertex_count = vertex_indexer.get_vertex_count();
    const uint32_t vertex_bytes = vertex_count * XENOS_VERTEX_STRIDE;
    const uint32_t index_bytes = ((index_count + 1u) & ~1u) * sizeof(uint16_t);
    if (pending_index_valid) {
        /* Pad the final odd index to a complete write-combined dword. The draw
         * count excludes this pad and remains bounded by the frame plan. */
        volatile uint32_t *indices = index_buffers[frame_slot];
        indices[index_count >> 1] = xbox360_xenos_pack_indices_be(
                (uint16_t)pending_index, 0u);
        pending_index_valid = false;
    }
    if (vertex_bytes > 0 || index_bytes > 0) {
        __asm__ volatile("sync" ::: "memory");
        if (vertex_bytes > 0) {
            xsdk_gpu_invalidate(xsdk_gpu_address(vertex_buffers[frame_slot]), vertex_bytes);
        }
        if (index_bytes > 0) {
            xsdk_gpu_invalidate(xsdk_gpu_address(index_buffers[frame_slot]), index_bytes);
        }
    }

    xsdk_gpu_set_resolve_clears(true, true);
    xsdk_gpu_set_depth_clear(1.0f, 0);
    xsdk_gpu_set_target(width, height);
    xsdk_gpu_set_viewport(0.0f, 0.0f, (float)width, (float)height, 0.0f, 1.0f);
    xsdk_gpu_set_scissor(0, 0, width, height);
    xsdk_gpu_set_raster(&raster_state);
    xsdk_gpu_set_blend(&blend_state);
    xsdk_gpu_set_shaders(&vertex_shader, &pixel_shader);
    if (vertex_count > 0) {
        xsdk_gpu_set_vertices(0, xsdk_gpu_address(vertex_buffers[frame_slot]), vertex_bytes);
    }

    const uint32_t index_address = xsdk_gpu_address(index_buffers[frame_slot]);
    if (frame_background_vertices > 0) {
        xsdk_gpu_set_depth_stencil(&background_depth_state);
        xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, index_address,
                frame_background_vertices, false);
    }
    if (index_count > frame_background_vertices) {
        /* The frame background is six indices (12 bytes), so the scene index
         * list still begins on xSDK's required four-byte boundary. Vertex
         * indices continue to address the same deduplicated stream. */
        const uint32_t scene_index_address =
                index_address + frame_background_vertices * sizeof(uint16_t);
        xsdk_gpu_set_depth_stencil(&scene_depth_state);
        xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST, scene_index_address,
                index_count - frame_background_vertices, false);
    }

    xsdk_gpu_resolve(p_front_buffer_address, width, height, clear_color);
    if (frame_background_vertices == 0u) {
        ++background_quads_reused;
    } else {
        ++background_quads_drawn;
    }
    last_resolve_clear_color = clear_color;
    previous_frame_resolved = true;
    const uint32_t submitted_fence = xsdk_gpu_fence();
    if (!frame_fences[frame_slot].begin(submitted_fence)) {
        /* The frame has already been resolved. Without a usable fence,
         * no later wait can prove that its buffers are no longer in use. */
        resource_lifetime_guard.mark_untracked_submission();
        xsdk_log_write("godot xenos: frame slot %u has no usable fence; retaining GPU allocations until device close",
                (unsigned)frame_slot);
        initialized = false;
        return true;
    }
    /* xsdk_present_end() queues the resolved front buffer and its own display
     * fence. Keep this submission asynchronous; the slot fence is waited only
     * when this vertex buffer is selected again. */
    return true;
}

void Xbox360XenosGpuBackend::finalize() {
    bool can_release_resources = true;
    for (uint32_t i = 0; i < GPU_FRAME_SLOTS; ++i) {
        Xbox360XenosFenceGuard &slot_fence = frame_fences[i];
        if (!slot_fence.is_pending()) continue;
        const uint32_t fence = slot_fence.fence();
        bool drained = xsdk_gpu_fence_done(fence);
        NTSTATUS status = 0;
        if (!drained) {
            status = xsdk_gpu_wait(fence, GPU_FRAME_WAIT_MS * 5u);
            drained = NT_SUCCESS(status);
        }
        if (drained) {
            slot_fence.complete();
        } else {
            xsdk_log_write("godot xenos: final frame slot %u drain failed: 0x%08X; leaving allocations for device close",
                    (unsigned)i, (unsigned)status);
            can_release_resources = false;
        }
    }

    can_release_resources = resource_lifetime_guard.can_release_resources(can_release_resources);
    if (can_release_resources) {
        for (uint32_t i = 0; i < GPU_FRAME_SLOTS; ++i) {
            if (vertex_buffers[i]) xsdk_gpu_free(vertex_buffers[i]);
            if (index_buffers[i]) xsdk_gpu_free(index_buffers[i]);
        }
        if (pixel_shader_loaded) xsdk_shader_free(&pixel_shader);
        if (vertex_shader_loaded) xsdk_shader_free(&vertex_shader);
    } else if (resource_lifetime_guard.has_untracked_submission()) {
        xsdk_log_write("godot xenos: retaining GPU allocations after an untracked submission until device close");
    }
    /* If any drain failed or a submission had no usable fence, xsdk_gpu_close()
     * local handles so a repeated finalize cannot free them after close. CPU
     * indexer storage is independent of queued GPU reads and can always go. */
    for (uint32_t i = 0; i < GPU_FRAME_SLOTS; ++i) {
        vertex_buffers[i] = NULL;
        index_buffers[i] = NULL;
    }
    vertex_indexer.finalize();
    pending_index = 0;
    pending_index_valid = false;
    pixel_shader_loaded = false;
    vertex_shader_loaded = false;
    initialized = false;
    frame_slot_ready = false;
    frame_background_vertices = 0;
    previous_frame_resolved = false;
    reuse_edram_clear_candidate = false;
    background_quads_drawn = 0;
    background_quads_reused = 0;
    previous_background_quads_drawn = 0;
    previous_background_quads_reused = 0;
    stats_frames = 0;
    memset(&previous_stats, 0, sizeof(previous_stats));
    frame_plan.begin_frame(false, 0);
    width = 0;
    height = 0;
}

void Xbox360XenosGpuBackend::device_closed() {
    for (uint32_t i = 0; i < GPU_FRAME_SLOTS; ++i)
        frame_fences[i].reset_after_device_close();
    resource_lifetime_guard.reset_after_device_close();
}
