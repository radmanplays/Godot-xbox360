#include "audio_frame_converter.h"
#include "controller_input_helpers.h"
#include "timer_helpers.h"
#include <assert.h>
#include <math.h>
#include <stdint.h>

int main() {
    const int32_t stereo[] = { INT32_MIN, INT32_MAX, 0, 1073741824 };
    float frame[12] = {};
    godot_interleaved_to_xsdk_planar(stereo, 2, frame, 2);
    /* Verify 5.1 source interleaving is re-laid out into xsdk's
     * planar FL, FR, C, LFE, BL, BR order without channel swapping. */
    const int32_t surround[] = {
        INT32_MIN, 0, INT32_MAX, 1073741824, -1073741824, INT32_MAX,
        INT32_MAX, INT32_MIN, 0, INT32_MIN, 0, -1073741824
    };
    float surround_frame[12] = {};
    godot_interleaved_to_xsdk_planar(surround, 6, surround_frame, 2);
    assert(surround_frame[0] == -1.0f);
    assert(surround_frame[1] > 0.999f);
    assert(surround_frame[2] == 0.0f);
    assert(surround_frame[3] == -1.0f);
    assert(surround_frame[4] > 0.999f && surround_frame[4] <= 1.0f);
    assert(surround_frame[5] == 0.0f);
    assert(surround_frame[6] > 0.49f && surround_frame[6] < 0.51f);
    assert(surround_frame[7] == -1.0f);
    assert(surround_frame[8] < -0.49f && surround_frame[8] > -0.51f);
    assert(surround_frame[9] == 0.0f);
    assert(surround_frame[10] > 0.999f && surround_frame[10] <= 1.0f);
    assert(surround_frame[11] < -0.49f && surround_frame[11] > -0.51f);
    assert(frame[0] == -1.0f);
    assert(frame[1] == 0.0f);
    assert(frame[2] > 0.999f && frame[2] <= 1.0f);
    assert(frame[3] > 0.49f && frame[3] < 0.51f);
    for (int i = 4; i < 12; ++i) assert(frame[i] == 0.0f);
    /* Match Windows XInput's 10-count analog center deadzone and preserve
     * every subsequent raw value change; InputMap still controls action deadzones. */
    assert(xbox360_axis_needs_event(0.0f, 0.0001f));
    assert(xbox360_axis_needs_event(0.5f, 0.49f));
    assert(!xbox360_axis_needs_event(0.5f, 0.5f));
    assert(!xbox360_axis_needs_event(NAN, 1.0f));
    bool pressed = false;
    assert(xbox360_button_transition(0x0000u, 0x1000u, 0x1000u, pressed) && pressed);
    assert(!xbox360_button_transition(0x1000u, 0x1000u, 0x1000u, pressed));
    assert(xbox360_controller_connection_transition(false, false) ==
            XBOX360_CONTROLLER_CONNECTION_UNCHANGED);
    assert(xbox360_controller_connection_transition(false, true) ==
            XBOX360_CONTROLLER_CONNECTED);
    assert(xbox360_controller_connection_transition(true, true) ==
            XBOX360_CONTROLLER_CONNECTION_UNCHANGED);
    assert(xbox360_controller_connection_transition(true, false) ==
            XBOX360_CONTROLLER_DISCONNECTED);
    assert(xbox360_button_transition(0x1000u, 0x0000u, 0x1000u, pressed) && !pressed);
    assert(xbox360_stick_axis_to_godot(9, false) == 0.0f);
    assert(xbox360_stick_axis_to_godot(-9, false) == 0.0f);
    assert(xbox360_stick_axis_to_godot(10, false) > 0.0f);
    assert(xbox360_stick_axis_to_godot(-10, false) < 0.0f);
    assert(xbox360_stick_axis_to_godot(INT16_MIN, false) == -1.0f);
    assert(xbox360_stick_axis_to_godot(INT16_MAX, false) == 1.0f);
    assert(xbox360_stick_axis_to_godot(INT16_MIN, true) == 1.0f);
    assert(xbox360_stick_axis_to_godot(INT16_MAX, true) == -1.0f);
    assert(!xbox360_vibration_expired(100, 100, 0.0f));
    assert(!xbox360_vibration_expired(999999, 0, 1.0f));
    assert(xbox360_vibration_expired(1000000, 0, 1.0f));
    assert(xbox360_vibration_expired(1000001, 0, 1.0f));
    assert(!xbox360_vibration_expired(100, 200, 0.1f));
    assert(!xbox360_vibration_expired(1000000, 0, NAN));
    assert(xbox360_trigger_axis_index(0) == 4);
    assert(xbox360_trigger_axis_index(1) == 5);
    assert(xbox360_trigger_axis_index(2) == -1);
    assert(xbox360_trigger_to_float(0) == -1.0f);
    assert(xbox360_trigger_to_float(9) == -1.0f);
    assert(xbox360_trigger_to_float(10) > -1.0f);
    assert(xbox360_trigger_to_float(127) < 0.0f);
    assert(xbox360_trigger_to_float(128) > 0.0f);
    assert(xbox360_trigger_to_float(255) == 1.0f);
    assert(xbox360_vibration_to_motor(0.0f) == 0);
    assert(xbox360_vibration_to_motor(0.5f) == 32768);
    assert(xbox360_vibration_to_motor(1.0f) == 65535);
    assert(xbox360_vibration_to_motor(1.5f) == 65535);
    assert(xbox360_vibration_to_motor(-0.5f) == 0);
    assert(xbox360_vibration_to_motor(NAN) == 0);

    Xbox360CalendarTime calendar = xbox360_unix_seconds_to_calendar(0);
    assert(calendar.year == 1970 && calendar.month == 1 && calendar.day == 1);
    assert(calendar.weekday == 4 && calendar.hour == 0 && calendar.minute == 0 && calendar.second == 0);
    calendar = xbox360_unix_seconds_to_calendar(-1);
    assert(calendar.year == 1969 && calendar.month == 12 && calendar.day == 31);
    assert(calendar.weekday == 3 && calendar.hour == 23 && calendar.minute == 59 && calendar.second == 59);
    calendar = xbox360_unix_seconds_to_calendar(951782400);
    assert(calendar.year == 2000 && calendar.month == 2 && calendar.day == 29 && calendar.weekday == 2);
    calendar = xbox360_unix_seconds_to_calendar(2147483647);
    assert(calendar.year == 2038 && calendar.month == 1 && calendar.day == 19);
    assert(calendar.hour == 3 && calendar.minute == 14 && calendar.second == 7);
    calendar = xbox360_unix_seconds_to_calendar(4107542400LL);
    assert(calendar.year == 2100 && calendar.month == 3 && calendar.day == 1 && calendar.weekday == 1);
    calendar = xbox360_unix_seconds_to_calendar(13574563200LL);
    assert(calendar.year == 2400 && calendar.month == 2 && calendar.day == 29 && calendar.weekday == 2);

    assert(xbox360_timespec_to_usec(1, 500000000) == 1500000);
    assert(xbox360_timespec_to_usec(-1, 0) == 0);
    assert(xbox360_timespec_to_usec(1, -1) == 0);
    assert(xbox360_monotonic_elapsed_usec(1000, 1500) == 500);
    assert(xbox360_monotonic_elapsed_usec(1500, 1000) == 0);
    assert(xbox360_monotonic_clamp_usec(100, 200) == 200);
    assert(xbox360_monotonic_clamp_usec(250, 200) == 250);
    assert(xbox360_gpu_ticks_to_usec(0) == 0);
    assert(xbox360_gpu_ticks_to_usec(1995) == 4);
    assert(xbox360_gpu_ticks_to_usec(49875) == 100);
    assert(xbox360_gpu_ticks_to_usec(1995ULL * 1000000ULL) == 4000000ULL);
    assert(xbox360_gpu_ticks_to_usec(UINT64_MAX) > 0);
    assert(xbox360_zone_is_daylight(2));
    assert(!xbox360_zone_is_daylight(1));
    assert(!xbox360_zone_is_daylight(0));
    assert(xbox360_effective_windows_bias(300, 0, -60, 1) == 300);
    assert(xbox360_effective_windows_bias(300, 0, -60, 2) == 240);
    assert(xbox360_effective_windows_bias(-60, 0, 0, 0) == -60);
    assert(xbox360_windows_bias_to_godot(300) == -300);
    assert(xbox360_windows_bias_to_godot(-60) == 60);
    assert(xbox360_windows_bias_to_local_seconds(300) == -18000);
    assert(xbox360_windows_bias_to_local_seconds(-60) == 3600);
    return 0;
}
