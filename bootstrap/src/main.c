#include <stdbool.h>
#include <stdint.h>

#include "xsdk/gpu.h"
#include "xsdk/kernel.h"
#include "xsdk/log.h"
#include "xsdk/present.h"
#include "xsdk/splash.h"

/* The display mode is fixed for this first bring-up target. */
enum {
    SPLASH_DURATION_MS = 1200,
    FRAME_WAIT_MS = 5000,
    FRONT_BUFFERS = 2,
    SWAP_INTERVAL = 1,
};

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
    return 0xFF182030u;
}

static bool present_clear_frame(uint32_t width, uint32_t height, uint32_t color) {
    uint32_t address = 0;
    const NTSTATUS status = xsdk_present_begin(&address, FRAME_WAIT_MS);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: present_begin failed: 0x%08X", (unsigned)status);
        return false;
    }

    /* xsdk's resolve helper clears the current eDRAM target and resolves it to the front buffer. */
    xsdk_gpu_resolve(address, width, height, color);
    xsdk_present_end();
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

    status = xsdk_present_open(XSDK_DISPLAY_720P, FRONT_BUFFERS, SWAP_INTERVAL, &width, &height);
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: xsdk_present_open failed: 0x%08X", (unsigned)status);
        xsdk_gpu_close();
        return 1;
    }

    if (width == 0 || height == 0) {
        xsdk_log_write("bootstrap: xsdk returned invalid display dimensions %ux%u",
                (unsigned)width, (unsigned)height);
        xsdk_present_close();
        xsdk_gpu_close();
        return 1;
    }

    xsdk_log_write("bootstrap: display is %ux%u", (unsigned)width, (unsigned)height);
    xsdk_log_write("bootstrap: A/B/X/Y change the screen colour; Back exits");

    while (true) {
        uint16_t buttons = 0;
        (void)read_controller_buttons(&buttons);
        if (buttons & INPUT_GAMEPAD_BACK) break;
        if (!present_clear_frame(width, height, color_for_input(buttons))) break;
    }

    xsdk_present_close();
    status = xsdk_gpu_close();
    if (!NT_SUCCESS(status)) {
        xsdk_log_write("bootstrap: xsdk_gpu_close failed: 0x%08X", (unsigned)status);
        return 1;
    }

    xsdk_log_write("godot-xbox360 bootstrap: clean exit");
    return 0;
}
