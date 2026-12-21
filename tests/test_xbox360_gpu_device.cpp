#include <assert.h>
#include <string.h>

#include "xbox360_gpu_device.h"

class RecordingDevice : public Xbox360GpuDevice {
    Config config;
    Capabilities caps;
    bool initialized;
    bool recording;
    bool rejected;
    bool submitted;
    uint32_t vertices;
public:
    RecordingDevice() : initialized(false), recording(false), rejected(false),
            submitted(false), vertices(0) {}

    Result initialize(const Config &p_config) {
        if (initialized || p_config.width == 0 || p_config.height == 0 ||
                p_config.max_frame_vertices < 3) return RESULT_INVALID_ARGUMENT;
        config = p_config;
        caps.feature_mask = FEATURE_OPAQUE_TRIANGLES | FEATURE_DEPTH_TEST;
        caps.max_width = 1280;
        caps.max_height = 720;
        caps.max_frame_vertices = config.max_frame_vertices;
        caps.max_color_attachments = 1;
        caps.presentation = true;
        caps.fifo_present = true;
        initialized = true;
        return RESULT_OK;
    }

    void get_capabilities(Capabilities &out) const { out = caps; }

    Result begin_frame() {
        if (!initialized || recording) return RESULT_INVALID_STATE;
        recording = true;
        rejected = false;
        submitted = false;
        vertices = 0;
        return RESULT_OK;
    }

    Result clear(uint32_t) {
        if (!recording) return RESULT_INVALID_STATE;
        return RESULT_OK;
    }

    Result draw_opaque_triangles(const Vertex *data, uint32_t count) {
        if (!recording) return RESULT_INVALID_STATE;
        if (!data || count == 0 || count % 3 != 0) {
            rejected = true;
            return RESULT_INVALID_ARGUMENT;
        }
        if (count > config.max_frame_vertices - vertices) {
            rejected = true;
            return RESULT_OUT_OF_MEMORY;
        }
        vertices += count;
        return RESULT_OK;
    }

    Result submit_and_present() {
        if (!recording) return RESULT_INVALID_STATE;
        recording = false;
        if (rejected) return RESULT_UNSUPPORTED;
        submitted = true;
        return RESULT_OK;
    }

    void abort_frame() { recording = false; rejected = true; }
    Result wait_idle(uint32_t) { return initialized ? RESULT_OK : RESULT_INVALID_STATE; }
    void shutdown() {
        recording = false;
        initialized = false;
        submitted = false;
    }
    bool was_submitted() const { return submitted; }
};

int main() {
    RecordingDevice device;
    Xbox360GpuDevice::Config config;
    config.width = 1280;
    config.height = 720;
    config.max_frame_vertices = 6;
    assert(device.initialize(config) == Xbox360GpuDevice::RESULT_OK);

    Xbox360GpuDevice::Capabilities caps;
    device.get_capabilities(caps);
    assert(caps.presentation);
    assert(caps.fifo_present);
    assert(caps.max_frame_vertices == 6);
    assert((caps.feature_mask & Xbox360GpuDevice::FEATURE_OPAQUE_TRIANGLES) != 0);

    Xbox360GpuDevice::Vertex triangle[3];
    memset(triangle, 0, sizeof(triangle));
    assert(device.begin_frame() == Xbox360GpuDevice::RESULT_OK);
    assert(device.clear(0xFF203040u) == Xbox360GpuDevice::RESULT_OK);
    assert(device.draw_opaque_triangles(triangle, 3) == Xbox360GpuDevice::RESULT_OK);
    assert(device.submit_and_present() == Xbox360GpuDevice::RESULT_OK);
    assert(device.was_submitted());

    // A capacity failure rejects the entire frame; no partial present.
    assert(device.begin_frame() == Xbox360GpuDevice::RESULT_OK);
    assert(device.draw_opaque_triangles(triangle, 3) == Xbox360GpuDevice::RESULT_OK);
    assert(device.draw_opaque_triangles(triangle, 3) == Xbox360GpuDevice::RESULT_OK);
    assert(device.draw_opaque_triangles(triangle, 3) == Xbox360GpuDevice::RESULT_OUT_OF_MEMORY);
    assert(device.submit_and_present() == Xbox360GpuDevice::RESULT_UNSUPPORTED);
    assert(!device.was_submitted());

    device.abort_frame();
    assert(device.wait_idle(100) == Xbox360GpuDevice::RESULT_OK);
    device.shutdown();
    assert(device.begin_frame() == Xbox360GpuDevice::RESULT_INVALID_STATE);
    return 0;
}
