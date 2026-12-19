#include "controller_input_helpers.h"
#include <assert.h>
#include <stdint.h>

int main() {
    const uint32_t success = 0;
    const uint32_t disconnected = 0x48Fu; /* xsdk kernel.h: ERROR_DEVICE_NOT_CONNECTED */
    const uint32_t transient = 0xC0000001u;
    assert(xbox360_controller_poll_action(success, success, disconnected) ==
            XBOX360_CONTROLLER_POLL_STATE);
    assert(xbox360_controller_poll_action(disconnected, success, disconnected) ==
            XBOX360_CONTROLLER_POLL_DISCONNECTED);
    assert(xbox360_controller_poll_action(transient, success, disconnected) ==
            XBOX360_CONTROLLER_POLL_RETRY);
    assert(xbox360_controller_poll_action(0x00000102u, success, disconnected) ==
            XBOX360_CONTROLLER_POLL_RETRY);
    assert(xbox360_controller_connection_transition(false, true) == XBOX360_CONTROLLER_CONNECTED);
    assert(xbox360_controller_connection_transition(true, false) == XBOX360_CONTROLLER_DISCONNECTED);
    assert(xbox360_controller_connection_transition(true, true) == XBOX360_CONTROLLER_CONNECTION_UNCHANGED);
    return 0;
}
