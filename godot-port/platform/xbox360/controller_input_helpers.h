#ifndef GODOT_XBOX360_CONTROLLER_INPUT_HELPERS_H
#define GODOT_XBOX360_CONTROLLER_INPUT_HELPERS_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* Preserve the full stick range. Godot's InputMap action deadzone is the
 * user-configurable filtering layer, so the platform does not impose a
 * controller-specific radial deadzone that would also alter raw axis reads. */
static inline bool xbox360_axis_needs_event(float previous, float current) {
    if (!(previous == previous) || !(current == current)) return false;
    /* XInput's packet number already gates hardware changes; compare the
     * normalized values exactly instead of adding a second, wider deadzone. */
    return previous != current;
}

static inline bool xbox360_button_transition(uint16_t previous, uint16_t current,
        uint16_t mask, bool &pressed) {
    const bool was_pressed = (previous & mask) != 0;
    const bool is_pressed = (current & mask) != 0;
    if (was_pressed == is_pressed) return false;
    pressed = is_pressed;
    return true;
}

static inline bool xbox360_vibration_expired(uint64_t now_usec, uint64_t start_usec, float duration_seconds) {
    if (!(duration_seconds > 0.0f) || now_usec < start_usec) return false;
    return (double)(now_usec - start_usec) >= (double)duration_seconds * 1000000.0;
}

static inline int xbox360_trigger_axis_index(int trigger_index) {
    if (trigger_index == 0) return 4;
    if (trigger_index == 1) return 5;
    return -1;
}

enum Xbox360ControllerPollAction {
    XBOX360_CONTROLLER_POLL_STATE,
    XBOX360_CONTROLLER_POLL_DISCONNECTED,
    XBOX360_CONTROLLER_POLL_RETRY
};

static inline Xbox360ControllerPollAction xbox360_controller_poll_action(
        uint32_t result, uint32_t success_code, uint32_t disconnected_code) {
    if (result == success_code) return XBOX360_CONTROLLER_POLL_STATE;
    if (result == disconnected_code) return XBOX360_CONTROLLER_POLL_DISCONNECTED;
    return XBOX360_CONTROLLER_POLL_RETRY;
}

enum Xbox360ControllerConnectionTransition {
    XBOX360_CONTROLLER_CONNECTION_UNCHANGED,
    XBOX360_CONTROLLER_CONNECTED,
    XBOX360_CONTROLLER_DISCONNECTED
};

static inline Xbox360ControllerConnectionTransition xbox360_controller_connection_transition(
        bool was_connected, bool state_available) {
    if (was_connected == state_available) return XBOX360_CONTROLLER_CONNECTION_UNCHANGED;
    return state_available ? XBOX360_CONTROLLER_CONNECTED : XBOX360_CONTROLLER_DISCONNECTED;
}

#endif
