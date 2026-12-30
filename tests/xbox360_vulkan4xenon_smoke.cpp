#include "vulkan4xenon_gpu_device.h"

#include "xsdk/log.h"

int main() {
    xsdk_log_write("Godot Vulkan4xenon device-adapter smoke test");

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
        return 1;
    }
    device.get_capabilities(capabilities);
    xsdk_log_write("Vulkan4xenon capabilities: %ux%u, vertices=%u, memory=%u",
            (unsigned)capabilities.max_width, (unsigned)capabilities.max_height,
            (unsigned)capabilities.max_frame_vertices,
            (unsigned)capabilities.max_memory_budget_bytes);

    result = device.begin_frame();
    if (result == Xbox360GpuDevice::RESULT_OK) {
        /* Xbox360GpuDevice::clear accepts packed AARRGGBB. */
        result = device.clear(0xFF202040u);
    }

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

    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.draw_opaque_triangles(triangle, 3);
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.submit_and_present();
    if (result == Xbox360GpuDevice::RESULT_OK)
        result = device.wait_idle(10000);

    xsdk_log_write("Vulkan4xenon adapter smoke: %s (%u)",
            result == Xbox360GpuDevice::RESULT_OK ? "PASS" : "FAIL", (unsigned)result);
    device.shutdown();
    return result == Xbox360GpuDevice::RESULT_OK ? 0 : 1;
}
