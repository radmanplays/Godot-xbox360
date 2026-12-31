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
        if (initialized) return RESULT_INVALID_STATE;
        caps.feature_mask = FEATURE_OPAQUE_TRIANGLES | FEATURE_DEPTH_TEST;
        caps.max_width = 1280;
        caps.max_height = 720;
        caps.max_frame_vertices = 32768;
        caps.max_color_attachments = 1;
        caps.max_memory_budget_bytes = 32u * 1024u * 1024u;
        caps.presentation = true;
        caps.fifo_present = true;
        const Result validation = validate_config(p_config, caps,
                FEATURE_OPAQUE_TRIANGLES | FEATURE_DEPTH_TEST);
        if (validation != RESULT_OK) return validation;
        config = p_config;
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

static Xbox360GpuDevice::Capabilities make_capabilities() {
    Xbox360GpuDevice::Capabilities caps;
    caps.feature_mask = Xbox360GpuDevice::FEATURE_OPAQUE_TRIANGLES |
            Xbox360GpuDevice::FEATURE_DEPTH_TEST;
    caps.max_width = 1280;
    caps.max_height = 720;
    caps.max_frame_vertices = 32768;
    caps.max_color_attachments = 1;
    caps.max_memory_budget_bytes = 32u * 1024u * 1024u;
    caps.presentation = true;
    caps.fifo_present = true;
    return caps;
}

static void test_capability_and_resource_limits() {
    typedef Xbox360GpuDevice Device;
    const uint32_t required = Device::FEATURE_OPAQUE_TRIANGLES | Device::FEATURE_DEPTH_TEST;
    Device::Capabilities caps = make_capabilities();
    Device::Config defaults;
    assert(Device::validate_config(defaults, caps, required) == Device::RESULT_OK);
    assert(Device::required_vertex_bytes(6) == 6u * sizeof(Device::Vertex));

    /* A nominal device-wide budget must also fit the CPU-visible vertex
     * staging allocation before native resources are created. */
    Device::Config over_budget = defaults;
    over_budget.max_frame_vertices = 32768;
    over_budget.memory_budget_bytes = (uint32_t)(Device::required_vertex_bytes(32768) - 1u);
    assert(Device::validate_config(over_budget, caps, required) == Device::RESULT_OUT_OF_MEMORY);
    over_budget.memory_budget_bytes = (uint32_t)Device::required_vertex_bytes(32768);
    assert(Device::validate_config(over_budget, caps, required) == Device::RESULT_OK);

    Device::Config config;
    config.width = 1280;
    config.height = 720;
    config.max_frame_vertices = 32766;
    config.memory_budget_bytes = 32u * 1024u * 1024u;

    assert(Device::validate_config(config, caps, required) == Device::RESULT_OK);

    Device::Config invalid = config;
    invalid.width = 0;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_INVALID_ARGUMENT);
    invalid = config;
    invalid.height = 0;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_INVALID_ARGUMENT);
    invalid = config;
    invalid.max_frame_vertices = 3;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_INVALID_ARGUMENT);
    invalid = config;
    invalid.max_frame_vertices = 5;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_INVALID_ARGUMENT);
    invalid = config;
    invalid.memory_budget_bytes = 0;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_INVALID_ARGUMENT);

    invalid = config;
    invalid.width = caps.max_width + 1;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_UNSUPPORTED);
    invalid = config;
    invalid.height = caps.max_height + 1;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_UNSUPPORTED);
    invalid = config;
    invalid.max_frame_vertices = caps.max_frame_vertices + 3;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_UNSUPPORTED);
    invalid = config;
    invalid.memory_budget_bytes = caps.max_memory_budget_bytes + 1;
    assert(Device::validate_config(invalid, caps, required) == Device::RESULT_UNSUPPORTED);

    Device::Capabilities unsupported = caps;
    unsupported.feature_mask &= ~Device::FEATURE_DEPTH_TEST;
    assert(Device::validate_config(config, unsupported, required) == Device::RESULT_UNSUPPORTED);
    unsupported = caps;
    unsupported.presentation = false;
    assert(Device::validate_config(config, unsupported, required) == Device::RESULT_UNSUPPORTED);
    unsupported = caps;
    unsupported.fifo_present = false;
    assert(Device::validate_config(config, unsupported, required) == Device::RESULT_UNSUPPORTED);
    unsupported = caps;
    unsupported.max_color_attachments = 0;
    assert(Device::validate_config(config, unsupported, required) == Device::RESULT_UNSUPPORTED);
    unsupported = caps;
    unsupported.max_memory_budget_bytes = 0;
    assert(Device::validate_config(config, unsupported, required) == Device::RESULT_UNSUPPORTED);
}

int main() {
    test_capability_and_resource_limits();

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
    assert(caps.max_frame_vertices == 32768);
    assert(caps.max_memory_budget_bytes == 32u * 1024u * 1024u);
    assert((caps.feature_mask & Xbox360GpuDevice::FEATURE_OPAQUE_TRIANGLES) != 0);

    // Reject a config that exceeds device dimensions before allocating or recording.
    Xbox360GpuDevice::Config oversized = config;
    oversized.width = 1281;
    RecordingDevice rejected_device;
    assert(rejected_device.initialize(oversized) == Xbox360GpuDevice::RESULT_UNSUPPORTED);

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
