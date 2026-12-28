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
        FEATURE_OFFSCREEN_TARGETS = 1u << 4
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

    /* Validate the first-slice frame contract without depending on a native
     * graphics API. An adapter must call this after querying real device limits
     * and before allocating resources or beginning a frame. */
    static Result validate_config(const Config &config, const Capabilities &capabilities,
            uint32_t required_features) {
        if (config.width == 0 || config.height == 0 ||
                config.max_frame_vertices < 6 || (config.max_frame_vertices % 3u) != 0u ||
                config.memory_budget_bytes == 0) {
            return RESULT_INVALID_ARGUMENT;
        }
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
        return RESULT_OK;
    }

    struct Vertex {
        float position[4];
        float color[4];
    };

    virtual ~Xbox360GpuDevice() {}

    // Initialization is all-or-nothing. On failure, shutdown() must be safe.
    virtual Result initialize(const Config &config) = 0;
    virtual void get_capabilities(Capabilities &capabilities) const = 0;

    // begin_frame starts a private recording transaction. No display writes
    // are permitted before submit_and_present().
    virtual Result begin_frame() = 0;
    virtual Result clear(uint32_t rgba8) = 0;
    virtual Result draw_opaque_triangles(const Vertex *vertices, uint32_t vertex_count) = 0;

    // Submit and present the complete frame. If any earlier call failed,
    // this must refuse submission so the CPU reference remains authoritative.
    virtual Result submit_and_present() = 0;
    virtual void abort_frame() = 0;
    virtual Result wait_idle(uint32_t timeout_ms) = 0;
    virtual void shutdown() = 0;
};

#endif
