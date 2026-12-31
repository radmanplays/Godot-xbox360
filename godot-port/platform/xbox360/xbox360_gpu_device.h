#ifndef XBOX360_GPU_DEVICE_H
#define XBOX360_GPU_DEVICE_H

#include <stdint.h>

/*
 * API-neutral device boundary for experimental Xbox 360 GPU renderers.
 *
 * This header deliberately contains no Vulkan, Vulkan4xenon or xsdk types.
 * Implementations own all native handles and must not expose them to Godot.
 * A frame is submitted only after every operation has been accepted; callers
 * retain the CPU reference frame until submit_and_present() succeeds.
 */
class Xbox360GpuDevice {
public:
    enum Result {
        RESULT_OK,
        RESULT_UNSUPPORTED,
        RESULT_OUT_OF_MEMORY,
        RESULT_DEVICE_LOST,
        RESULT_INVALID_STATE,
        RESULT_INVALID_ARGUMENT,
        RESULT_SUBMISSION_FAILED
    };

    enum Feature {
        FEATURE_OPAQUE_TRIANGLES = 1u << 0,
        FEATURE_DEPTH_TEST = 1u << 1,
        FEATURE_RGBA8_TEXTURES = 1u << 2,
        FEATURE_ALPHA_BLEND = 1u << 3,
        FEATURE_OFFSCREEN_TARGETS = 1u << 4,
        FEATURE_PERSISTENT_VERTEX_BUFFERS = 1u << 5,
        FEATURE_INDEXED_TRIANGLES = 1u << 6,
        FEATURE_TEXTURED_TRIANGLES = 1u << 7,
        FEATURE_AFFINE_TRANSFORMS = 1u << 8
    };

    struct Config {
        uint32_t width;
        uint32_t height;
        uint32_t max_frame_vertices;
        uint32_t memory_budget_bytes;

        Config() : width(1280), height(720), max_frame_vertices(32768),
                memory_budget_bytes(32u * 1024u * 1024u) {}
    };

    struct Capabilities {
        uint32_t feature_mask;
        uint32_t max_width;
        uint32_t max_height;
        uint32_t max_frame_vertices;
        uint32_t max_color_attachments;
        uint32_t max_memory_budget_bytes;
        bool presentation;
        bool fifo_present;

        Capabilities() : feature_mask(0), max_width(0), max_height(0),
                max_frame_vertices(0), max_color_attachments(0),
                max_memory_budget_bytes(0), presentation(false), fifo_present(false) {}
    };

    struct Vertex {
        float position[4];
        float color[4];
    };

    struct TextureVertex {
        float position[4];
        float uv[2];
    };

    /*
     * Vertex for the pinned 3x4 affine-transform shader. matrix_index selects
     * one of four 3x4 rows/colour records in the adapter's small UBO. The first
     * slice accepts only matrix_index == 0 per frame.
     */
    struct TransformVertex {
        float position[4];
        float matrix_index;
    };

    struct ResourceHandle {
        uint32_t slot;
        uint32_t generation;

        ResourceHandle() : slot(0xffffffffu), generation(0) {}
        bool is_valid() const { return slot != 0xffffffffu && generation != 0; }
    };

    struct ResourceReference {
        ResourceHandle handle;
        uint32_t revision;

        ResourceReference() : revision(0) {}
        bool is_valid() const { return handle.is_valid() && revision != 0; }
    };

    /* Validate the first-slice frame contract without depending on a native
     * graphics API. Account for the CPU-visible vertex staging allocation
     * before an adapter creates any Vulkan/xSDK objects. */
    static uint64_t required_vertex_bytes(uint32_t vertex_count) {
        return (uint64_t)vertex_count * (uint64_t)sizeof(Vertex);
    }

    static Result validate_config(const Config &config, const Capabilities &capabilities,
            uint32_t required_features) {
        if (config.width == 0 || config.height == 0 ||
                config.max_frame_vertices < 6 || config.memory_budget_bytes == 0) {
            return RESULT_INVALID_ARGUMENT;
        }
        const uint64_t vertex_bytes = required_vertex_bytes(config.max_frame_vertices);
        if (vertex_bytes > config.memory_budget_bytes) return RESULT_OUT_OF_MEMORY;
        if (capabilities.max_width == 0 || capabilities.max_height == 0 ||
                capabilities.max_frame_vertices < 6 ||
                capabilities.max_memory_budget_bytes == 0 ||
                capabilities.max_color_attachments == 0 ||
                !capabilities.presentation || !capabilities.fifo_present ||
                (capabilities.feature_mask & required_features) != required_features ||
                config.width > capabilities.max_width ||
                config.height > capabilities.max_height ||
                config.max_frame_vertices > capabilities.max_frame_vertices ||
                config.memory_budget_bytes > capabilities.max_memory_budget_bytes) {
            return RESULT_UNSUPPORTED;
        }
        if (vertex_bytes > capabilities.max_memory_budget_bytes) return RESULT_OUT_OF_MEMORY;
        return RESULT_OK;
    }

    virtual ~Xbox360GpuDevice() {}

    // Initialization is all-or-nothing. On failure, shutdown() must be safe.
    virtual Result initialize(const Config &config) = 0;
    virtual void get_capabilities(Capabilities &capabilities) const = 0;

    // begin_frame starts a private recording transaction. No display writes
    // are permitted before submit_and_present().
    virtual Result begin_frame() = 0;
    // Clear to packed opaque AARRGGBB; the initial adapter rejects alpha != 255.
    virtual Result clear(uint32_t argb8) = 0;
    virtual Result draw_opaque_triangles(const Vertex *vertices, uint32_t vertex_count) = 0;

    /*
     * Optional persistent vertex-buffer API. The default methods keep older
     * adapters source-compatible and report unsupported. A reference names
     * an immutable buffer revision; callers must retain it through frame
     * submission and may update/destroy the logical handle while older
     * revisions remain pinned by recorded or in-flight frames.
     */
    virtual Result create_vertex_buffer(const Vertex *vertices, uint32_t vertex_count,
            ResourceReference *out_reference) {
        (void)vertices;
        (void)vertex_count;
        if (out_reference) *out_reference = ResourceReference();
        return RESULT_UNSUPPORTED;
    }
    virtual Result update_vertex_buffer(const ResourceHandle &handle,
            const Vertex *vertices, uint32_t vertex_count,
            ResourceReference *out_reference) {
        (void)handle;
        (void)vertices;
        (void)vertex_count;
        if (out_reference) *out_reference = ResourceReference();
        return RESULT_UNSUPPORTED;
    }
    virtual Result destroy_vertex_buffer(const ResourceHandle &handle) {
        (void)handle;
        return RESULT_UNSUPPORTED;
    }
    virtual Result draw_opaque_vertex_buffer(const ResourceReference &reference,
            uint32_t vertex_count) {
        (void)reference;
        (void)vertex_count;
        return RESULT_UNSUPPORTED;
    }

    virtual Result create_index_buffer(const uint32_t *indices, uint32_t index_count,
            ResourceReference *out_reference) {
        (void)indices;
        (void)index_count;
        if (out_reference) *out_reference = ResourceReference();
        return RESULT_UNSUPPORTED;
    }
    virtual Result update_index_buffer(const ResourceHandle &handle,
            const uint32_t *indices, uint32_t index_count,
            ResourceReference *out_reference) {
        (void)handle;
        (void)indices;
        (void)index_count;
        if (out_reference) *out_reference = ResourceReference();
        return RESULT_UNSUPPORTED;
    }
    virtual Result destroy_index_buffer(const ResourceHandle &handle) {
        (void)handle;
        return RESULT_UNSUPPORTED;
    }
    virtual Result draw_opaque_indexed_triangles(const ResourceReference &vertex_buffer,
            const ResourceReference &index_buffer, uint32_t index_count) {
        (void)vertex_buffer;
        (void)index_buffer;
        (void)index_count;
        return RESULT_UNSUPPORTED;
    }

    virtual Result create_texture_rgba8(uint32_t width, uint32_t height,
            const uint8_t *rgba_pixels, uint32_t row_stride, bool linear_filter,
            ResourceReference *out_reference) {
        (void)width;
        (void)height;
        (void)rgba_pixels;
        (void)row_stride;
        (void)linear_filter;
        if (out_reference) *out_reference = ResourceReference();
        return RESULT_UNSUPPORTED;
    }
    virtual Result update_texture_rgba8(const ResourceHandle &handle,
            uint32_t width, uint32_t height, const uint8_t *rgba_pixels,
            uint32_t row_stride, bool linear_filter,
            ResourceReference *out_reference) {
        (void)handle;
        (void)width;
        (void)height;
        (void)rgba_pixels;
        (void)row_stride;
        (void)linear_filter;
        if (out_reference) *out_reference = ResourceReference();
        return RESULT_UNSUPPORTED;
    }
    virtual Result destroy_texture(const ResourceHandle &handle) {
        (void)handle;
        return RESULT_UNSUPPORTED;
    }
    virtual Result draw_opaque_textured_triangles(const TextureVertex *vertices,
            uint32_t vertex_count, const ResourceReference &texture) {
        (void)vertices;
        (void)vertex_count;
        (void)texture;
        return RESULT_UNSUPPORTED;
    }

    /*
     * Apply one 3x4 affine transform in the vertex shader. transform_rows is
     * row-major (3 rows x 4 floats) and color_rgba is the opaque output colour.
     * This is not a perspective/MVP transform; callers must supply positions
     * already in a compatible affine clip-space coordinate system.
     */
    virtual Result draw_affine_opaque_triangles(const TransformVertex *vertices,
            uint32_t vertex_count, const float transform_rows[12],
            const float color_rgba[4]) {
        (void)vertices;
        (void)vertex_count;
        (void)transform_rows;
        (void)color_rgba;
        return RESULT_UNSUPPORTED;
    }

    // Submit and present the complete frame. If any earlier call failed,
    // this must refuse submission so the CPU reference remains authoritative.
    virtual Result submit_and_present() = 0;
    virtual void abort_frame() = 0;
    virtual Result wait_idle(uint32_t timeout_ms) = 0;
    virtual void shutdown() = 0;
};

#endif
