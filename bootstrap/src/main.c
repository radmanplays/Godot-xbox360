#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/shader.h"
#include "xsdk/splash.h"

#include "xenos_triangle_shaders.h"

/* This bootstrap is a real Xenos draw smoke test, separate from Godot's CPU
 * reference renderer. A resolved framebuffer alone does not exercise shaders
 * or triangle setup, so this title submits an actual coloured triangle. */
enum {
    SPLASH_DURATION_MS = 1200,
    FRAME_WAIT_MS = 5000,
    FRONT_BUFFERS = 2,
    SWAP_INTERVAL = 1,
    TRIANGLE_VERTEX_COUNT = 3,
    TRIANGLE_FLOATS_PER_VERTEX = 8,
    TRIANGLE_COLOR_OFFSET = 4,
    DISPLAY_CLEAR_ARGB = 0xFF182030u,
};

static const XsdkVertexElement triangle_layout[] = {
    { .usage = XSDK_USAGE_POSITION, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4,
      .stream = 0, .offset_bytes = 0 },
    { .usage = XSDK_USAGE_COLOR, .usage_index = 0, .format = XSDK_VERTEX_FLOAT4,
      .stream = 0, .offset_bytes = TRIANGLE_COLOR_OFFSET * sizeof(float) },
};
static const uint32_t triangle_stream_strides[] = {
    TRIANGLE_FLOATS_PER_VERTEX * sizeof(float)
};

static XsdkShader triangle_vertex_shader;
static XsdkShader triangle_pixel_shader;
static volatile uint32_t *triangle_vertices;
static bool triangle_vertex_loaded;
static bool triangle_pixel_loaded;

static bool read_controller_buttons(uint16_t *buttons) {
    INPUT_STATE state = { 0 };
    if (XamInputGetState(0, 0, &state) != ERROR_SUCCESS) {
        *buttons = 0;
        return false;
    }
    *buttons = state.gamepad.buttons;
    return true;
}

static uint32_t color_for_input(uint16_t buttons) {
    if (buttons & INPUT_GAMEPAD_A) return 0xFF1E8A45u;
    if (buttons & INPUT_GAMEPAD_B) return 0xFF9A2B2Bu;
    if (buttons & INPUT_GAMEPAD_X) return 0xFF2457A6u;
    if (buttons & INPUT_GAMEPAD_Y) return 0xFFB88A20u;
    return 0xFFE0E0E0u;
}

static void set_triangle_color(uint32_t argb) {
    if (!triangle_vertices) return;
    const float red = (float)((argb >> 16) & 255u) / 255.0f;
    const float green = (float)((argb >> 8) & 255u) / 255.0f;
    const float blue = (float)(argb & 255u) / 255.0f;
    const float alpha = (float)((argb >> 24) & 255u) / 255.0f;
    volatile float *const values = (volatile float *)triangle_vertices;
    for (uint32_t vertex = 0; vertex < TRIANGLE_VERTEX_COUNT; ++vertex) {
        const uint32_t offset = vertex * TRIANGLE_FLOATS_PER_VERTEX + TRIANGLE_COLOR_OFFSET;
        values[offset + 0] = red;
        values[offset + 1] = green;
        values[offset + 2] = blue;
        values[offset + 3] = alpha;
    }
    __asm__ volatile("sync" ::: "memory");
    xsdk_gpu_invalidate(xsdk_gpu_address(triangle_vertices),
            TRIANGLE_VERTEX_COUNT * TRIANGLE_FLOATS_PER_VERTEX * sizeof(float));
}

static bool initialize_triangle(void) {
    const float initial_vertices[TRIANGLE_VERTEX_COUNT][TRIANGLE_FLOATS_PER_VERTEX] = {
        {  0.00f,  0.68f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f },
        { -0.66f, -0.58f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f },
        {  0.66f, -0.58f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f },
    };
    uint32_t vertex_words[TRIANGLE_VERTEX_COUNT * TRIANGLE_FLOATS_PER_VERTEX];
    memcpy(vertex_words, initial_vertices, sizeof initial_vertices);

    NTSTATUS status = xsdk_shader_load(&triangle_vertex_shader,
            triangle_vertex_shader_container, sizeof triangle_vertex_shader_container);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: vertex shader load failed: 0x%08X", (unsigned)status);
        return false;
    }
    triangle_vertex_loaded = true;

    status = xsdk_shader_load(&triangle_pixel_shader,
            triangle_pixel_shader_container, sizeof triangle_pixel_shader_container);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: pixel shader load failed: 0x%08X", (unsigned)status);
        return false;
    }
    triangle_pixel_loaded = true;

    status = xsdk_shader_set_vertex_layout(&triangle_vertex_shader, triangle_layout,
            (uint32_t)(sizeof triangle_layout / sizeof triangle_layout[0]),
            triangle_stream_strides);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: vertex layout patch failed: 0x%08X", (unsigned)status);
        return false;
    }

    triangle_vertices = xsdk_gpu_alloc(sizeof initial_vertices);
    if (!triangle_vertices) {
        xsdk_log_write("bootstrap: triangle vertex allocation failed");
        return false;
    }
    for (uint32_t i = 0; i < (uint32_t)(sizeof vertex_words / sizeof vertex_words[0]); ++i)
        triangle_vertices[i] = vertex_words[i];
    __asm__ volatile("sync" ::: "memory");
    xsdk_gpu_invalidate(xsdk_gpu_address(triangle_vertices), sizeof initial_vertices);
    return true;
}

static void shutdown_triangle(void) {
    if (triangle_vertices) {
        xsdk_gpu_free(triangle_vertices);
        triangle_vertices = NULL;
    }
    if (triangle_pixel_loaded) {
        xsdk_shader_free(&triangle_pixel_shader);
        triangle_pixel_loaded = false;
    }
    if (triangle_vertex_loaded) {
        xsdk_shader_free(&triangle_vertex_shader);
        triangle_vertex_loaded = false;
    }
}

static bool present_triangle_frame(uint32_t width, uint32_t height, uint32_t color) {
    uint32_t address = 0;
    const NTSTATUS status = xsdk_present_begin(&address, FRAME_WAIT_MS);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: present_begin failed: 0x%08X", (unsigned)status);
        return false;
    }

    set_triangle_color(color);
    xsdk_gpu_set_target(width, height);
    xsdk_gpu_set_shaders(&triangle_vertex_shader, &triangle_pixel_shader);
    xsdk_gpu_set_vertices(0, xsdk_gpu_address(triangle_vertices),
            TRIANGLE_VERTEX_COUNT * TRIANGLE_FLOATS_PER_VERTEX * sizeof(float));
    xsdk_gpu_draw(XSDK_PRIMITIVE_TRIANGLE_LIST, TRIANGLE_VERTEX_COUNT);
    xsdk_gpu_resolve(address, width, height, DISPLAY_CLEAR_ARGB);
    const NTSTATUS fence_status = xsdk_gpu_wait(xsdk_gpu_fence(), FRAME_WAIT_MS);
    xsdk_present_end();

    if (!NT_SUCCESS(fence_status)) {
        xsdk_log_write("bootstrap: Xenos triangle draw fence failed: 0x%08X",
                (unsigned)fence_status);
        return false;
    }
    return true;
}

int main(void) {
    uint32_t width = 0;
    uint32_t height = 0;

    xsdk_log_write("godot-xbox360 bootstrap: starting");
    xsdk_splash_show(SPLASH_DURATION_MS);

    NTSTATUS status = xsdk_gpu_open();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: xsdk_gpu_open failed: 0x%08X", (unsigned)status);
        return 1;
    }

    if (!initialize_triangle()) {
        shutdown_triangle();
        (void)xsdk_gpu_close();
        return 1;
    }

    status = xsdk_present_open(XSDK_DISPLAY_720P, FRONT_BUFFERS, SWAP_INTERVAL, &width, &height);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: xsdk_present_open failed: 0x%08X", (unsigned)status);
        shutdown_triangle();
        (void)xsdk_gpu_close();
        return 1;
    }

    if (width == 0 || height == 0) {
        xsdk_log_write("bootstrap: xsdk returned invalid display dimensions %ux%u",
                (unsigned)width, (unsigned)height);
        xsdk_present_close();
        shutdown_triangle();
        (void)xsdk_gpu_close();
        return 1;
    }

    xsdk_log_write("bootstrap: display is %ux%u", (unsigned)width, (unsigned)height);
    xsdk_log_write("bootstrap: Xenos GPU triangle active; A/B/X/Y change its colour; Back exits");

    while (true) {
        uint16_t buttons = 0;
        (void)read_controller_buttons(&buttons);
        if (buttons & INPUT_GAMEPAD_BACK) break;
        if (!present_triangle_frame(width, height, color_for_input(buttons))) break;
    }

    xsdk_present_close();
    shutdown_triangle();
    status = xsdk_gpu_close();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: xsdk_gpu_close failed: 0x%08X", (unsigned)status);
        return 1;
    }

    xsdk_log_write("godot-xbox360 bootstrap: clean exit");
    return 0;
}
