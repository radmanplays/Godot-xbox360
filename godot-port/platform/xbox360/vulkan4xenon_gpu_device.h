#ifndef XBOX360_VULKAN4XENON_GPU_DEVICE_H
#define XBOX360_VULKAN4XENON_GPU_DEVICE_H

#include "xbox360_gpu_device.h"

/*
 * First Vulkan4xenon adapter slice. The public class exposes only the
 * API-neutral Xbox360GpuDevice contract; all Vulkan handles stay in the
 * implementation. This adapter currently supports one 1280x720 display,
 * one opaque RGBA8 triangle-list pass, D24S8 depth and FIFO presentation.
 */
class Xbox360Vulkan4xenonGpuDevice : public Xbox360GpuDevice {
    struct State;
    State *state;
    Capabilities capabilities;
    Config config;

    Result create_instance_and_surface();
    Result query_capabilities();
    Result create_device_and_swapchain();
    Result create_render_resources();
    Result create_command_resources();
    int find_native_vertex_buffer(const ResourceReference &reference) const;
    int find_native_index_buffer(const ResourceReference &reference) const;
    int find_native_texture(const ResourceReference &reference) const;
    void collect_retired_resources();
    void cancel_frame_resource_pin();
    void cancel_frame_index_pin();
    void cancel_frame_texture_pin();

public:
    Xbox360Vulkan4xenonGpuDevice();
    virtual ~Xbox360Vulkan4xenonGpuDevice();

    virtual Result initialize(const Config &config);
    virtual void get_capabilities(Capabilities &capabilities) const;
    virtual Result begin_frame();
    virtual Result clear(uint32_t argb8);
    virtual Result draw_opaque_triangles(const Vertex *vertices, uint32_t vertex_count);
    virtual Result create_vertex_buffer(const Vertex *vertices, uint32_t vertex_count,
            ResourceReference *out_reference);
    virtual Result update_vertex_buffer(const ResourceHandle &handle,
            const Vertex *vertices, uint32_t vertex_count,
            ResourceReference *out_reference);
    virtual Result destroy_vertex_buffer(const ResourceHandle &handle);
    virtual Result draw_opaque_vertex_buffer(const ResourceReference &reference,
            uint32_t vertex_count);
    virtual Result create_index_buffer(const uint32_t *indices, uint32_t index_count,
            ResourceReference *out_reference);
    virtual Result update_index_buffer(const ResourceHandle &handle,
            const uint32_t *indices, uint32_t index_count,
            ResourceReference *out_reference);
    virtual Result destroy_index_buffer(const ResourceHandle &handle);
    virtual Result draw_opaque_indexed_triangles(const ResourceReference &vertex_buffer,
            const ResourceReference &index_buffer, uint32_t index_count);
    virtual Result create_texture_rgba8(uint32_t width, uint32_t height,
            const uint8_t *rgba_pixels, uint32_t row_stride, bool linear_filter,
            ResourceReference *out_reference);
    virtual Result update_texture_rgba8(const ResourceHandle &handle,
            uint32_t width, uint32_t height, const uint8_t *rgba_pixels,
            uint32_t row_stride, bool linear_filter,
            ResourceReference *out_reference);
    virtual Result destroy_texture(const ResourceHandle &handle);
    virtual Result draw_opaque_textured_triangles(const TextureVertex *vertices,
            uint32_t vertex_count, const ResourceReference &texture);
    virtual Result draw_affine_opaque_triangles(const TransformVertex *vertices,
            uint32_t vertex_count, const float transform_rows[12],
            const float color_rgba[4]);
    virtual Result submit_and_present();
    virtual void abort_frame();
    virtual Result wait_idle(uint32_t timeout_ms);
    virtual void shutdown();

    uint32_t recorded_vertex_count() const;
};

#endif
