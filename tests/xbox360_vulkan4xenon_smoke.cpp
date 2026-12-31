#include "vulkan4xenon_gpu_device.h"

#include "xsdk/log.h"

// One full device lifetime: initialize, show the triangle, shut down.
static bool run_cycle() {
    Xbox360GpuDevice::Config config;
    config.width = 1280;
    config.height = 720;
    config.max_frame_vertices = 32768;
    config.memory_budget_bytes = 32u * 1024u * 1024u;

    Xbox360Vulkan4xenonGpuDevice device;
    Xbox360GpuDevice::Capabilities capabilities;
    Xbox360GpuDevice::Result result = device.initialize(config);
    if (result != Xbox360GpuDevice::RESULT_OK) {
        xsdk_log_write("Vulkan4xenon adapter smoke: initialize failed (%u)", (unsigned)result);
        device.shutdown();
        return false;
    }
    device.get_capabilities(capabilities);
    xsdk_log_write("Vulkan4xenon capabilities: %ux%u, vertices=%u, memory=%u",
            (unsigned)capabilities.max_width, (unsigned)capabilities.max_height,
            (unsigned)capabilities.max_frame_vertices,
            (unsigned)capabilities.max_memory_budget_bytes);

    /* The same pinned triangle used by Vulkan4xenon's console test suite:
     * interpolated red at top, green at bottom-left, blue at bottom-right. */
    Xbox360GpuDevice::Vertex triangle[3] = {};
    triangle[0].position[0] = 0.0f;
    triangle[0].position[1] = -0.75f;
    triangle[0].position[2] = 0.1f;
    triangle[0].position[3] = 1.0f;
    triangle[0].color[0] = 1.0f;
    triangle[0].color[3] = 1.0f;

    triangle[1].position[0] = -0.75f;
    triangle[1].position[1] = 0.75f;
    triangle[1].position[2] = 0.1f;
    triangle[1].position[3] = 1.0f;
    triangle[1].color[1] = 1.0f;
    triangle[1].color[3] = 1.0f;

    triangle[2].position[0] = 0.75f;
    triangle[2].position[1] = 0.75f;
    triangle[2].position[2] = 0.1f;
    triangle[2].position[3] = 1.0f;
    triangle[2].color[2] = 1.0f;
    triangle[2].color[3] = 1.0f;

    /* Exercise the original frame-local upload path once before using a
     * revisioned, persistent GPU vertex resource for the visible loop. */
    result = device.begin_frame();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.clear(0xFF202040u);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.draw_opaque_triangles(triangle, 3);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.submit_and_present();

    Xbox360GpuDevice::ResourceReference vertex_buffer;
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.create_vertex_buffer(triangle, 3, &vertex_buffer);

    /* Exercise the persistent non-indexed draw path before adding indices. */
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.begin_frame();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.clear(0xFF202040u);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.draw_opaque_vertex_buffer(vertex_buffer, 3);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.submit_and_present();

    const uint32_t triangle_indices[3] = { 0, 1, 2 };
    Xbox360GpuDevice::ResourceReference index_buffer;
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.create_index_buffer(triangle_indices, 3, &index_buffer);

    // Approximately 3 s of visible frames, drawing a persistent indexed mesh.
    // Both resource revisions remain pinned until their submission fence retires.
    for (int frame = 0; frame < 179 && result == Xbox360GpuDevice::RESULT_OK; ++frame) {
        result = device.begin_frame();
        if (result == Xbox360GpuDevice::RESULT_OK)
            result = device.clear(0xFF202040u);
        if (result == Xbox360GpuDevice::RESULT_OK)
            result = device.draw_opaque_indexed_triangles(vertex_buffer, index_buffer, 3);
        if (result == Xbox360GpuDevice::RESULT_OK)
            result = device.submit_and_present();
    }

    /* Replace both same-sized resource revisions, draw the replacements, then retire. */
    Xbox360GpuDevice::ResourceReference updated_vertex_buffer;
    Xbox360GpuDevice::ResourceReference updated_index_buffer;
    if (result == Xbox360GpuDevice::RESULT_OK) {
        Xbox360GpuDevice::Vertex updated_triangle[3];
        for (int i = 0; i < 3; ++i) updated_triangle[i] = triangle[i];
        updated_triangle[0].position[1] = -0.65f;
        result = device.update_vertex_buffer(vertex_buffer.handle, updated_triangle, 3,
                &updated_vertex_buffer);
    }
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.update_index_buffer(index_buffer.handle, triangle_indices, 3,
                &updated_index_buffer);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.begin_frame();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.clear(0xFF202040u);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.draw_opaque_indexed_triangles(
                updated_vertex_buffer, updated_index_buffer, 3);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.submit_and_present();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.destroy_index_buffer(updated_index_buffer.handle);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.destroy_vertex_buffer(updated_vertex_buffer.handle);

    /* A 2x2 RGBA8 checkerboard exercises upload, transition, descriptor and
     * sampled-texture shaders. Replace it after the draw is pinned in the
     * current frame: revision 1 must survive until that frame's fence retires. */
    const uint8_t texture_pixels_a[16] = {
        255, 255, 255, 255,   32, 96, 224, 255,
        32, 224, 96, 255,     255, 192, 32, 255
    };
    const uint8_t texture_pixels_b[16] = {
        224, 48, 48, 255,     32, 208, 112, 255,
        32, 96, 224, 255,     255, 224, 64, 255
    };
    Xbox360GpuDevice::TextureVertex textured_triangle[3] = {};
    textured_triangle[0].position[0] = 0.0f;
    textured_triangle[0].position[1] = -0.75f;
    textured_triangle[0].position[2] = 0.1f;
    textured_triangle[0].position[3] = 1.0f;
    textured_triangle[0].uv[0] = 0.5f;
    textured_triangle[0].uv[1] = 0.0f;
    textured_triangle[1].position[0] = -0.75f;
    textured_triangle[1].position[1] = 0.75f;
    textured_triangle[1].position[2] = 0.1f;
    textured_triangle[1].position[3] = 1.0f;
    textured_triangle[1].uv[0] = 0.0f;
    textured_triangle[1].uv[1] = 1.0f;
    textured_triangle[2].position[0] = 0.75f;
    textured_triangle[2].position[1] = 0.75f;
    textured_triangle[2].position[2] = 0.1f;
    textured_triangle[2].position[3] = 1.0f;
    textured_triangle[2].uv[0] = 1.0f;
    textured_triangle[2].uv[1] = 1.0f;

    Xbox360GpuDevice::ResourceReference texture;
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.create_texture_rgba8(2, 2, texture_pixels_a, 8, false, &texture);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.begin_frame();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.clear(0xFF202040u);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.draw_opaque_textured_triangles(textured_triangle, 3, texture);

    Xbox360GpuDevice::ResourceReference updated_texture;
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.update_texture_rgba8(texture.handle, 2, 2,
                texture_pixels_b, 8, true, &updated_texture);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.submit_and_present();

    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.begin_frame();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.clear(0xFF202040u);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.draw_opaque_textured_triangles(textured_triangle, 3, updated_texture);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.submit_and_present();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.destroy_texture(updated_texture.handle);

    /* Exercise the pinned matrix-index vertex shader. This is a 3x4 affine
     * transform (orthographic/model-space slice), not perspective MVP. */
    const Xbox360GpuDevice::TransformVertex affine_triangle[3] = {
        { { 0.0f, -0.75f, 0.1f, 1.0f }, 0.0f },
        { { -0.75f, 0.75f, 0.1f, 1.0f }, 0.0f },
        { { 0.75f, 0.75f, 0.1f, 1.0f }, 0.0f }
    };
    const float affine_rows[12] = {
        0.7f, 0.0f, 0.0f, 0.0f,
        0.0f, 0.7f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f
    };
    const float affine_color[4] = { 1.0f, 0.55f, 0.1f, 1.0f };
    if ((capabilities.feature_mask & Xbox360GpuDevice::FEATURE_AFFINE_TRANSFORMS) != 0) {
        if (result == Xbox360GpuDevice::RESULT_OK)
            result = device.begin_frame();
        if (result == Xbox360GpuDevice::RESULT_OK)
            result = device.clear(0xFF202040u);
        if (result == Xbox360GpuDevice::RESULT_OK)
            result = device.draw_affine_opaque_triangles(
                    affine_triangle, 3, affine_rows, affine_color);
        if (result == Xbox360GpuDevice::RESULT_OK)
            result = device.submit_and_present();
    } else {
        xsdk_log_write("Vulkan4xenon affine transform capability unavailable; smoke slice skipped");
    }

    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.wait_idle(10000);

    xsdk_log_write("Vulkan4xenon adapter smoke: cycle %s (%u)",
            result == Xbox360GpuDevice::RESULT_OK ? "PASS" : "FAIL", (unsigned)result);
    device.shutdown();
    return result == Xbox360GpuDevice::RESULT_OK;
}

int main() {
    xsdk_log_write("Godot Vulkan4xenon device-adapter smoke test");
    for (int cycle = 0; cycle < 3; ++cycle) {
        if (!run_cycle()) return 1;
    }
    xsdk_log_write("Vulkan4xenon adapter smoke: PASS");
    return 0;
}
