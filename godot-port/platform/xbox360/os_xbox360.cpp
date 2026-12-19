/**************************************************************************/
/*  os_xbox360.cpp                                                        */
/**************************************************************************/
/* Godot Engine - Xbox 360 xsdk platform OS implementation.               */
/* Copyright (c) 2014-present Godot Engine contributors.                  */
/* This file is distributed under the MIT license; see LICENSE.           */
/**************************************************************************/

#include "os_xbox360.h"

#include "core/print_string.h"
#include "rasterizer_xbox360.h"
#include "main/main.h"
#include "servers/audio_server.h"
#include "servers/visual/visual_server_raster.h"
#include "xsdk/kernel.h"
#include "xsdk/xam.h"
#include "xsdk/gpu.h"
#include "xsdk/log.h"
#include "xsdk/system.h"
#include "xsdk/thread.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio_driver_xsdk.h"
#include "audio_frame_converter.h"
#include "controller_input_helpers.h"
#include "user_data_path.h"
#include "save_lifecycle_helpers.h"
#include "timer_helpers.h"
#include "xam_dialog_helpers.h"
#include "xam_dialog_lifecycle_helpers.h"
#include "locale_helpers.h"
#include "core/os/input_event.h"

static const uint64_t WINDOWS_TO_UNIX_EPOCH_100NS = 116444736000000000ULL;
static AudioDriverXsdk xbox360_audio_driver;

static Vector<uint16_t> xbox360_string_to_utf16(const String &p_text) {
    const size_t character_count = (size_t)p_text.length();
    const size_t encoded_length = xbox360_utf16_encoded_length(p_text.c_str(), character_count);
    Vector<uint16_t> result;
    result.resize((int)encoded_length + 1);
    size_t written = 0;
    if (!xbox360_utf16_encode(p_text.c_str(), character_count,
            result.ptrw(), encoded_length + 1, &written)) {
        result.ptrw()[0] = 0;
        return result;
    }
    result.ptrw()[written] = 0;
    return result;
}

static String xbox360_string_from_utf16(const Vector<uint16_t> &p_text) {
    String result;
    const uint16_t *text = p_text.ptr();
    size_t length = 0;
    while (length < (size_t)p_text.size() && text[length] != 0) ++length;
    size_t index = 0;
    while (index < length) {
        result += (CharType)xbox360_utf16_decode_next(text, length, &index);
    }
    return result;
}

static uint32_t xbox360_dialog_user_index() {
    uint32_t user_index = XSDK_XAM_USER_NONE;
    char gamertag[XSDK_XAM_GAMERTAG_BYTES];
    const uint32_t status = xsdk_xam_signed_in_user(&user_index, gamertag);
    if (status != ERROR_SUCCESS && status != ERROR_NO_SUCH_USER) {
        xsdk_log_write("godot: could not query signed-in user for XAM dialog (0x%08X)", status);
        return XSDK_XAM_USER_NONE;
    }
    return user_index;
}

enum {
    XBOX360_XAM_MESSAGE_BOX_MAX_BUTTONS = 4,
    XBOX360_XAM_KEYBOARD_TEXT_CHARS = 1024,
};

static int32_t get_console_bias_west_minutes(bool *r_is_daylight = nullptr) {
    TIME_ZONE_INFORMATION info;
    memset(&info, 0, sizeof(info));
    const uint32_t zone_id = GetTimeZoneInformation(&info);
    if (r_is_daylight) *r_is_daylight = xbox360_zone_is_daylight(zone_id);
    return xbox360_effective_windows_bias(info.bias, info.standard_bias,
            info.daylight_bias, zone_id);
}
static bool xbox360_audio_registered = false;

static const uint16_t XBOX360_USER_DATA_DISPLAY_NAME[] = {
    'G', 'o', 'd', 'o', 't', ' ', 'U', 's', 'e', 'r', ' ', 'D', 'a', 't', 'a', 0
};

static uint32_t xbox360_wait_for_save(XsdkSave *p_save, uint32_t p_status) {
    if (xbox360_save_wait_action(p_status, ERROR_IO_PENDING, ERROR_IO_INCOMPLETE, false) !=
            XBOX360_SAVE_WAIT_START) return p_status;
    uint32_t wait_intervals = 0;
    do {
        p_status = xsdk_save_wait(p_save, 30000);
        if (xbox360_save_wait_action(p_status, ERROR_IO_PENDING, ERROR_IO_INCOMPLETE, true) ==
                XBOX360_SAVE_WAIT_AGAIN) {
            ++wait_intervals;
            xsdk_log_write("godot: XAM save operation remains pending after %u seconds",
                    (unsigned)(wait_intervals * 30U));
        }
    } while (xbox360_save_wait_action(p_status, ERROR_IO_PENDING, ERROR_IO_INCOMPLETE, true) ==
            XBOX360_SAVE_WAIT_AGAIN);
    return p_status;
}

struct Xbox360ButtonMapping {
    uint16_t xsdk_mask;
    int godot_button;
};

static const Xbox360ButtonMapping BUTTON_MAP[] = {
    { INPUT_GAMEPAD_A, JOY_XBOX_A },
    { INPUT_GAMEPAD_B, JOY_XBOX_B },
    { INPUT_GAMEPAD_X, JOY_XBOX_X },
    { INPUT_GAMEPAD_Y, JOY_XBOX_Y },
    { INPUT_GAMEPAD_LEFT_SHOULDER, JOY_L },
    { INPUT_GAMEPAD_RIGHT_SHOULDER, JOY_R },
    { INPUT_GAMEPAD_LEFT_THUMB, JOY_L3 },
    { INPUT_GAMEPAD_RIGHT_THUMB, JOY_R3 },
    { INPUT_GAMEPAD_BACK, JOY_SELECT },
    { INPUT_GAMEPAD_START, JOY_START },
    { INPUT_GAMEPAD_DPAD_UP, JOY_DPAD_UP },
    { INPUT_GAMEPAD_DPAD_DOWN, JOY_DPAD_DOWN },
    { INPUT_GAMEPAD_DPAD_LEFT, JOY_DPAD_LEFT },
    { INPUT_GAMEPAD_DPAD_RIGHT, JOY_DPAD_RIGHT },
    { INPUT_GAMEPAD_GUIDE, JOY_GUIDE },
};

OS_Xbox360::OS_Xbox360() {
    visual_server = nullptr;
    main_loop = nullptr;
    input = nullptr;
    memset(&user_data_save, 0, sizeof(user_data_save));
    user_data_mounted = false;
    force_quit = false;
    for (int device = 0; device < 4; ++device) {
        controller_connected[device] = false;
        controller_last_error[device] = 0;
        controller_vibration_last_error[device] = 0;
        last_buttons[device] = 0;
        last_vibration_timestamp[device] = 0;
        last_vibration_left[device] = 0;
        last_vibration_right[device] = 0;
        for (int axis = 0; axis < 6; ++axis) last_axes[device][axis] = 0.0f;
    }
    ticks_start_usec = 0;
    gpu_ticks_active = false;
    gpu_ticks_start = 0;
    gpu_ticks_offset_usec = 0;
    gpu_ticks_last_usec = 0;
    memset(&xam_dialog_overlapped, 0, sizeof(xam_dialog_overlapped));
    xam_dialog_active = false;
    xam_dialog_is_keyboard = false;
    xam_dialog_has_callback = false;
    xam_dialog_pressed = 0;
    xam_dialog_object = ObjectID();
    
    video_mode = VideoMode(1280, 720, true, false);
    if (!xbox360_audio_registered) {
        AudioDriverManager::add_driver(&xbox360_audio_driver);
        xbox360_audio_registered = true;
    }
}

OS_Xbox360::~OS_Xbox360() {
}

void OS_Xbox360::initialize_core() {
    /* Keep the common Unix services (thread setup, file access, clock setup
     * and optional networking registration) in the base implementation. */
    OS_Unix::initialize_core();
    (void)xsdk_system_ui_open();
    mount_user_data();
    ticks_mutex.lock();
    struct timespec ticks_start;
    memset(&ticks_start, 0, sizeof(ticks_start));
    if (clock_gettime(CLOCK_MONOTONIC, &ticks_start) == 0) {
        ticks_start_usec = xbox360_timespec_to_usec(ticks_start.tv_sec, ticks_start.tv_nsec);
    } else {
        ticks_start_usec = 0;
    }
    gpu_ticks_active = false;
    gpu_ticks_start = 0;
    gpu_ticks_offset_usec = 0;
    gpu_ticks_last_usec = 0;
    ticks_mutex.unlock();
}

Error OS_Xbox360::initialize(const VideoMode &p_desired, int p_video_driver, int p_audio_driver) {
    video_mode = p_desired;
    video_mode.width = 1280;
    video_mode.height = 720;
    video_mode.fullscreen = true;
    main_loop = nullptr;
    force_quit = false;

    // The restricted software 2D/3D renderer uses xsdk presentation.
    RasterizerXbox360::make_current();
    visual_server = memnew(VisualServerRaster);
    visual_server->init();
    if (!RasterizerXbox360::is_gpu_ready()) {
        xsdk_log_write("godot: visual server initialized without a ready display backend");
        visual_server->finish();
        memdelete(visual_server);
        visual_server = nullptr;
        return ERR_CANT_CREATE;
    }

    input = memnew(InputDefault);
    /* The controller is announced only after XamInputGetState succeeds. This
     * avoids exposing a phantom connected pad when the console has none. */
    for (int device = 0; device < 4; ++device) controller_connected[device] = false;

    AudioDriverManager::initialize(p_audio_driver);
    (void)p_video_driver;
    return OK;
}

void OS_Xbox360::finalize() {
    /* Main::cleanup() calls AudioServer::finish() before OS::finalize().
     * That finishes each registered AudioDriverXsdk and joins its worker
     * thread before the platform services below are released. */
    if (main_loop) {
        memdelete(main_loop);
        main_loop = nullptr;
    }
    if (visual_server) {
        visual_server->finish();
        memdelete(visual_server);
        visual_server = nullptr;
    }
    if (input) {
        for (int device = 0; device < 4; ++device) {
            if (controller_connected[device]) release_controller_state(device);
        }
        memdelete(input);
        input = nullptr;
    }
}

void OS_Xbox360::finalize_core() {
    /* Main and the resource servers have finished using user:// by this point.
     * XAM flushes the content package before releasing the save: drive. */
    unmount_user_data();
    OS_Unix::finalize_core();
}

bool OS_Xbox360::mount_user_data() {
    if (user_data_mounted) return true;

    uint32_t user_index = XSDK_XAM_USER_NONE;
    char gamertag[XSDK_XAM_GAMERTAG_BYTES];
    const uint32_t sign_in_status = xsdk_xam_signed_in_user(&user_index, gamertag);
    if (sign_in_status != ERROR_SUCCESS && sign_in_status != ERROR_NO_SUCH_USER) {
        xsdk_log_write("godot: could not query signed-in user for persistent storage (0x%08X)", sign_in_status);
        return false;
    }

    /* A no-profile save is supported by XAM. Saves are isolated by the XEX
     * title ID, so one package provides this title's user:// namespace. */
    const uint32_t mount_status = xbox360_wait_for_save(&user_data_save,
            xsdk_save_mount(&user_data_save, user_index, "save", "godot_user_data",
                    XBOX360_USER_DATA_DISPLAY_NAME));
    if (mount_status != ERROR_SUCCESS) {
        xsdk_log_write("godot: could not mount persistent user data (0x%08X)", mount_status);
        return false;
    }

    user_data_mounted = true;
    xsdk_log_write("godot: persistent user:// storage mounted on save:/ (user %u)", user_index);
    return true;
}

void OS_Xbox360::unmount_user_data() {
    if (!user_data_mounted) return;

    const uint32_t status = xbox360_wait_for_save(&user_data_save,
            xsdk_save_unmount(&user_data_save));
    const uint32_t flush_status = user_data_save.flush_result;
    if (!xbox360_save_unmount_succeeded(status, flush_status, ERROR_SUCCESS)) {
        xsdk_log_write("godot: failed to flush and unmount persistent user data (close 0x%08X, flush 0x%08X)",
                status, flush_status);
    }
    user_data_mounted = false;
}

void OS_Xbox360::set_main_loop(MainLoop *p_main_loop) {
    main_loop = p_main_loop;
    if (input) input->set_main_loop(p_main_loop);
}

void OS_Xbox360::delete_main_loop() {
    if (main_loop) {
        memdelete(main_loop);
        main_loop = nullptr;
    }
}

void OS_Xbox360::send_button(int p_device, int p_button, bool p_pressed) {
    if (!input) return;
    Ref<InputEventJoypadButton> event = memnew(InputEventJoypadButton);
    event->set_device(p_device);
    event->set_button_index(p_button);
    event->set_pressed(p_pressed);
    event->set_pressure(p_pressed ? 1.0f : 0.0f);
    input->parse_input_event(event);
}

void OS_Xbox360::send_axis(int p_device, int p_axis, float p_value) {
    if (!input) return;
    Ref<InputEventJoypadMotion> event = memnew(InputEventJoypadMotion);
    event->set_device(p_device);
    event->set_axis(p_axis);
    event->set_axis_value(p_value);
    input->parse_input_event(event);
}

void OS_Xbox360::release_controller_state(int p_device) {
    if (!input || p_device < 0 || p_device >= 4) return;
    for (unsigned int i = 0; i < sizeof(BUTTON_MAP) / sizeof(BUTTON_MAP[0]); i++) {
        if (last_buttons[p_device] & BUTTON_MAP[i].xsdk_mask) {
            send_button(p_device, BUTTON_MAP[i].godot_button, false);
        }
    }
    for (int i = 0; i < 6; i++) {
        const float neutral_value = xbox360_axis_neutral_value(i);
        if (last_axes[p_device][i] != neutral_value) {
            send_axis(p_device, i < 4 ? i : xbox360_trigger_axis_index(i - 4), neutral_value);
        }
        last_axes[p_device][i] = neutral_value;
    }
    last_buttons[p_device] = 0;
    input->stop_joy_vibration(p_device);
    controller_vibration_last_error[p_device] = ERROR_SUCCESS;
    INPUT_VIBRATION vibration = {};
    XamInputSetState((uint32_t)p_device, 0, &vibration);
    last_vibration_timestamp[p_device] = input->get_joy_vibration_timestamp(p_device);
    last_vibration_left[p_device] = 0;
    last_vibration_right[p_device] = 0;
}

void OS_Xbox360::update_controller_vibration(int p_device) {
    if (!input || p_device < 0 || p_device >= 4 || !controller_connected[p_device]) return;

    Vector2 strength = input->get_joy_vibration_strength(p_device);
    const float duration = input->get_joy_vibration_duration(p_device);
    uint64_t timestamp = input->get_joy_vibration_timestamp(p_device);
    const uint64_t now = get_ticks_usec();
    if (xbox360_vibration_expired(now, timestamp, duration)) {
        input->stop_joy_vibration(p_device);
        strength = Vector2();
        timestamp = input->get_joy_vibration_timestamp(p_device);
    }

    /* Godot weak vibration is the small/high-frequency motor; strong is the
     * large/low-frequency motor on the Xbox 360 controller. */
    const uint16_t left_motor = xbox360_vibration_to_motor(strength.y);
    const uint16_t right_motor = xbox360_vibration_to_motor(strength.x);
    if (timestamp == last_vibration_timestamp[p_device] &&
            left_motor == last_vibration_left[p_device] &&
            right_motor == last_vibration_right[p_device]) return;

    INPUT_VIBRATION vibration;
    vibration.left_motor_speed = left_motor;
    vibration.right_motor_speed = right_motor;
    const uint32_t result = XamInputSetState((uint32_t)p_device, 0, &vibration);
    if (result == ERROR_SUCCESS) {
        last_vibration_timestamp[p_device] = timestamp;
        last_vibration_left[p_device] = left_motor;
        last_vibration_right[p_device] = right_motor;
        controller_vibration_last_error[p_device] = ERROR_SUCCESS;
    } else if (controller_vibration_last_error[p_device] != result) {
        xsdk_log_write("godot input: XamInputSetState(%d) failed: 0x%08X", p_device, result);
        controller_vibration_last_error[p_device] = result;
    }
}

void OS_Xbox360::poll_controller() {
    if (!input) return;
    for (int device = 0; device < 4; ++device) {
        INPUT_STATE state;
        memset(&state, 0, sizeof(state));
        const uint32_t result = XamInputGetState((uint32_t)device, 0, &state);
        const Xbox360ControllerPollAction poll_action = xbox360_controller_poll_action(
                result, ERROR_SUCCESS, ERROR_DEVICE_NOT_CONNECTED);
        if (poll_action == XBOX360_CONTROLLER_POLL_DISCONNECTED) {
            if (controller_connected[device]) {
                release_controller_state(device);
                input->joy_connection_changed(device, false, "Xbox 360 Controller", "xbox360-xsdk");
                controller_connected[device] = false;
            }
            controller_last_error[device] = ERROR_SUCCESS;
            continue;
        }
        if (poll_action == XBOX360_CONTROLLER_POLL_RETRY) {
            /* Keep vibration deadlines independent of state-read errors; do not
             * synthesize button/axis releases for a transient XAM failure. */
            update_controller_vibration(device);
            if (controller_last_error[device] != result) {
                xsdk_log_write("godot input: XamInputGetState(%d) failed: 0x%08X; retaining controller state",
                        device, result);
                controller_last_error[device] = result;
            }
            continue;
        }
        controller_last_error[device] = ERROR_SUCCESS;
        const Xbox360ControllerConnectionTransition connection =
                xbox360_controller_connection_transition(controller_connected[device], true);
        if (connection == XBOX360_CONTROLLER_CONNECTED) {
            input->joy_connection_changed(device, true, "Xbox 360 Controller", "xbox360-xsdk");
            controller_connected[device] = true;
            last_vibration_timestamp[device] = 0;
        }

        const uint16_t buttons = state.gamepad.buttons;
        for (unsigned int i = 0; i < sizeof(BUTTON_MAP) / sizeof(BUTTON_MAP[0]); i++) {
            bool is_pressed = false;
            if (xbox360_button_transition(last_buttons[device], buttons,
                        BUTTON_MAP[i].xsdk_mask, is_pressed)) {
                send_button(device, BUTTON_MAP[i].godot_button, is_pressed);
            }
        }
        last_buttons[device] = buttons;

        const float axes[6] = {
            xbox360_stick_axis_to_godot(state.gamepad.thumb_lx, false),
            xbox360_stick_axis_to_godot(state.gamepad.thumb_ly, true),
            xbox360_stick_axis_to_godot(state.gamepad.thumb_rx, false),
            xbox360_stick_axis_to_godot(state.gamepad.thumb_ry, true),
            xbox360_trigger_to_float(state.gamepad.left_trigger),
            xbox360_trigger_to_float(state.gamepad.right_trigger),
        };
        const int godot_axes[6] = { JOY_AXIS_0, JOY_AXIS_1, JOY_AXIS_2, JOY_AXIS_3,
                xbox360_trigger_axis_index(0), xbox360_trigger_axis_index(1) };
        for (int i = 0; i < 6; i++) {
            if (xbox360_axis_needs_event(last_axes[device][i], axes[i])) {
                send_axis(device, godot_axes[i], axes[i]);
                last_axes[device][i] = axes[i];
            }
        }

        update_controller_vibration(device);

        // Start + Back on controller 0 is the runtime shell's deliberate exit chord.
        if (device == 0 &&
                (buttons & (INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK)) ==
                (INPUT_GAMEPAD_START | INPUT_GAMEPAD_BACK)) {
            force_quit = true;
        }
    }
}

void OS_Xbox360::run() {
    if (!main_loop) return;
    force_quit = false;
    main_loop->init();
    bool quit_requested = false;
    while (!xbox360_xam_dialog_should_exit(quit_requested, force_quit, xam_dialog_active)) {
        const bool system_ui_open = xsdk_system_ui_open();
        poll_xam_dialog();
        if (!system_ui_open) poll_controller();
        if (Main::iteration()) quit_requested = true;
        /* XAM owns the overlapped structure and keyboard buffer until its
         * completion event is observed. Keep presenting while it is pending. */
        if (xbox360_xam_dialog_should_exit(quit_requested, force_quit, xam_dialog_active)) break;
    }
    main_loop->finish();
}

void OS_Xbox360::debug_break() {
    /* POSIX signal delivery is not available in xsdk. Do not inherit the
     * Unix SIGTRAP path; keep the diagnostic in the title log instead. */
    xsdk_log_write("godot: debug break requested; POSIX SIGTRAP is unavailable on Xbox 360");
}

void OS_Xbox360::alert(const String &p_alert, const String &p_title) {
    xsdk_log_write("Godot alert [%s]: %s", p_title.utf8().get_data(), p_alert.utf8().get_data());
}

String OS_Xbox360::get_stdin_string(bool p_block) {
    (void)p_block;
    return String();
}

Point2 OS_Xbox360::get_mouse_position() const { return Point2(); }
int OS_Xbox360::get_mouse_button_state() const { return 0; }
OS::MouseMode OS_Xbox360::get_mouse_mode() const { return MOUSE_MODE_VISIBLE; }
void OS_Xbox360::set_mouse_mode(MouseMode p_mode) { (void)p_mode; }
void OS_Xbox360::warp_mouse_position(const Point2 &p_to) { (void)p_to; }
void OS_Xbox360::set_window_title(const String &p_title) { (void)p_title; }

void OS_Xbox360::set_video_mode(const VideoMode &p_video_mode, int p_screen) {
    (void)p_screen;
    video_mode = p_video_mode;
    video_mode.width = 1280;
    video_mode.height = 720;
    video_mode.fullscreen = true;
}

OS::VideoMode OS_Xbox360::get_video_mode(int p_screen) const {
    (void)p_screen;
    return video_mode;
}

void OS_Xbox360::get_fullscreen_mode_list(List<VideoMode> *p_list, int p_screen) const {
    (void)p_screen;
    p_list->push_back(video_mode);
}

int OS_Xbox360::get_video_driver_count() const { return 1; }
const char *OS_Xbox360::get_video_driver_name(int p_driver) const { (void)p_driver; return "xsdk software 2D/3D (limited)"; }
int OS_Xbox360::get_current_video_driver() const { return 0; }
int OS_Xbox360::get_audio_driver_count() const { return AudioDriverManager::get_driver_count(); }
const char *OS_Xbox360::get_audio_driver_name(int p_driver) const {
    AudioDriver *driver = AudioDriverManager::get_driver(p_driver);
    return driver ? driver->get_name() : "Unknown";
}
Size2 OS_Xbox360::get_window_size() const { return Size2(video_mode.width, video_mode.height); }
Point2 OS_Xbox360::get_window_position() const { return Point2(); }
void OS_Xbox360::set_window_position(const Point2 &p_position) { (void)p_position; }
void OS_Xbox360::set_window_size(const Size2 p_size) { (void)p_size; }
void OS_Xbox360::set_window_fullscreen(bool p_enabled) { (void)p_enabled; }
bool OS_Xbox360::is_window_fullscreen() const { return true; }
void OS_Xbox360::set_window_resizable(bool p_enabled) { (void)p_enabled; }
bool OS_Xbox360::is_window_resizable() const { return false; }
void OS_Xbox360::set_window_minimized(bool p_enabled) { (void)p_enabled; }
bool OS_Xbox360::is_window_minimized() const { return false; }
void OS_Xbox360::set_window_maximized(bool p_enabled) { (void)p_enabled; }
bool OS_Xbox360::is_window_maximized() const { return false; }
bool OS_Xbox360::is_window_focused() const { return true; }

bool OS_Xbox360::is_userfs_persistent() const {
    /* user:// maps to save:/ only while the XAM package is mounted. A failed
     * mount falls back to game:/, which is not persistent across title runs. */
    return user_data_mounted;
}

void OS_Xbox360::set_keep_screen_on(bool p_enabled) { (void)p_enabled; }
bool OS_Xbox360::is_keep_screen_on() const {
    /* A running title owns the display; there is no idle screen blanking mode. */
    return true;
}

void OS_Xbox360::set_ime_active(const bool p_active) { (void)p_active; }
void OS_Xbox360::set_ime_position(const Point2 &p_pos) { (void)p_pos; }
Point2 OS_Xbox360::get_ime_selection() const { return Point2(); }
String OS_Xbox360::get_ime_text() const { return String(); }
void OS_Xbox360::set_icon(const Ref<Image> &p_icon) { (void)p_icon; }
void OS_Xbox360::set_native_icon(const String &p_filename) { (void)p_filename; }
void OS_Xbox360::request_attention() {}
String OS_Xbox360::get_model_name() const { return "Xbox 360"; }
String OS_Xbox360::get_unique_id() const {
    /* xsdk exposes no stable console serial or device ID; do not invent one. */
    return String();
}
void OS_Xbox360::vibrate_handheld(int p_duration_ms) { (void)p_duration_ms; }
void OS_Xbox360::set_screen_orientation(ScreenOrientation p_orientation) {
    (void)p_orientation;
}
OS::ScreenOrientation OS_Xbox360::get_screen_orientation() const {
    return SCREEN_LANDSCAPE;
}

Error OS_Xbox360::shell_open(String p_uri) {
    (void)p_uri;
    /* Titles run in the Xbox shell without a desktop browser/URI handler. */
    return ERR_UNAVAILABLE;
}

Error OS_Xbox360::set_cwd(const String &p_cwd) {
    (void)p_cwd;
    /* xsdk has no process working directory; res:// and user:// are mapped to
     * game:/ and save:/ explicitly through OS::get_executable_path() and
     * OS_Xbox360::get_user_data_dir(). */
    return ERR_UNAVAILABLE;
}

Error OS_Xbox360::execute(const String &p_path, const List<String> &p_arguments, bool p_blocking,
        ProcessID *r_child_id, String *r_pipe, int *r_exitcode, bool read_stderr,
        Mutex *p_pipe_mutex, bool p_open_console) {
    (void)p_path; (void)p_arguments; (void)p_blocking; (void)r_child_id;
    (void)r_pipe; (void)r_exitcode; (void)read_stderr; (void)p_pipe_mutex; (void)p_open_console;
    return ERR_UNAVAILABLE;
}

Error OS_Xbox360::kill(const ProcessID &p_pid) { (void)p_pid; return ERR_UNAVAILABLE; }
bool OS_Xbox360::is_process_running(const ProcessID &p_pid) const { (void)p_pid; return false; }
bool OS_Xbox360::has_environment(const String &p_var) const { return getenv(p_var.utf8().get_data()) != nullptr; }
String OS_Xbox360::get_environment(const String &p_var) const {
    const char *value = getenv(p_var.utf8().get_data());
    return value ? String(value) : String();
}
bool OS_Xbox360::set_environment(const String &p_var, const String &p_value) const {
    return setenv(p_var.utf8().get_data(), p_value.utf8().get_data(), 1) == 0;
}

String OS_Xbox360::get_name() const { return "Xbox 360 (xsdk)"; }

String OS_Xbox360::get_locale() const {
    return String(xbox360_locale_for_language(xsdk_system_language()));
}

int OS_Xbox360::get_processor_count() const {
    /* Match xsdk sysconf(_SC_NPROCESSORS_ONLN): six hardware threads across
     * the console's three dual-threaded CPU cores. */
    return XSDK_HARDWARE_THREADS;
}

int OS_Xbox360::get_screen_count() const { return 1; }
int OS_Xbox360::get_current_screen() const { return 0; }
void OS_Xbox360::set_current_screen(int p_screen) { (void)p_screen; }
Point2 OS_Xbox360::get_screen_position(int p_screen) const { (void)p_screen; return Point2(); }
Size2 OS_Xbox360::get_screen_size(int p_screen) const {
    (void)p_screen;
    return Size2(video_mode.width, video_mode.height);
}
int OS_Xbox360::get_screen_dpi(int p_screen) const {
    (void)p_screen;
    /* No physical DPI query exists in xsdk; report a logical desktop DPI. */
    return 96;
}
float OS_Xbox360::get_screen_scale(int p_screen) const { (void)p_screen; return 1.0f; }
float OS_Xbox360::get_screen_max_scale() const { return 1.0f; }
float OS_Xbox360::get_screen_refresh_rate(int p_screen) const { (void)p_screen; return 60.0f; }

OS::PowerState OS_Xbox360::get_power_state() {
    /* A retail console runs from mains power and exposes no battery state. */
    return POWERSTATE_NO_BATTERY;
}
int OS_Xbox360::get_power_seconds_left() { return -1; }
int OS_Xbox360::get_power_percent_left() { return -1; }

bool OS_Xbox360::has_virtual_keyboard() const {
    /* Text entry uses OS_Xbox360::dialog_input_text() with XAM keyboard. */
    return false;
}
void OS_Xbox360::show_virtual_keyboard(const String &p_existing_text,
        const Rect2 &p_screen_rect, bool p_multiline, int p_max_input_length,
        int p_cursor_start, int p_cursor_end) {
    (void)p_existing_text; (void)p_screen_rect; (void)p_multiline;
    (void)p_max_input_length; (void)p_cursor_start; (void)p_cursor_end;
}
void OS_Xbox360::hide_virtual_keyboard() {}
int OS_Xbox360::get_virtual_keyboard_height() const { return 0; }

Error OS_Xbox360::native_video_play(String p_path, float p_volume,
        String p_audio_track, String p_subtitle_track) {
    (void)p_path; (void)p_volume; (void)p_audio_track; (void)p_subtitle_track;
    /* xsdk exposes no native video player; use VideoStreamPlayer in-engine. */
    return ERR_UNAVAILABLE;
}
bool OS_Xbox360::native_video_is_playing() const { return false; }
void OS_Xbox360::native_video_pause() {}
void OS_Xbox360::native_video_unpause() {}
void OS_Xbox360::native_video_stop() {}

String OS_Xbox360::get_system_dir(SystemDir p_dir, bool p_shared_storage) const {
    (void)p_dir;
    (void)p_shared_storage;
    /* xsdk exposes title/content/save drives, not the desktop system folders
     * represented by Godot's Documents/Downloads/etc. Do not return ".". */
    return String();
}

Error OS_Xbox360::move_to_trash(const String &p_path) {
    /* FATX has no recycle-bin/trash namespace. File deletion remains available
     * through DirAccess::remove(), but cannot be made reversible here. */
    (void)p_path;
    return ERR_UNAVAILABLE;
}

Error OS_Xbox360::dialog_show(String p_title, String p_description,
        Vector<String> p_buttons, Object *p_obj, String p_callback) {
    if (xam_dialog_active) return ERR_BUSY;
    if (p_buttons.size() > XBOX360_XAM_MESSAGE_BOX_MAX_BUTTONS) return ERR_INVALID_PARAMETER;

    xam_dialog_title = xbox360_string_to_utf16(p_title);
    xam_dialog_description = xbox360_string_to_utf16(p_description);
    const int button_count = p_buttons.size() > 0 ? p_buttons.size() : 1;
    xam_dialog_buttons.resize(button_count);
    xam_dialog_button_ptrs.resize(button_count);
    for (int i = 0; i < button_count; ++i) {
        const String label = p_buttons.size() > 0 ? p_buttons[i] : String("OK");
        xam_dialog_buttons.write[i] = xbox360_string_to_utf16(label);
        xam_dialog_button_ptrs.write[i] = xam_dialog_buttons[i].ptr();
    }

    xam_dialog_is_keyboard = false;
    xam_dialog_pressed = 0;
    xam_dialog_has_callback = p_obj != nullptr && p_callback != "";
    xam_dialog_object = xam_dialog_has_callback ? p_obj->get_instance_id() : ObjectID();
    xam_dialog_callback = xam_dialog_has_callback ? StringName(p_callback) : StringName();

    const uint32_t status = xsdk_xam_message_box(xbox360_dialog_user_index(),
            xam_dialog_title.ptr(), xam_dialog_description.ptr(),
            xam_dialog_button_ptrs.ptr(), (uint32_t)button_count,
            &xam_dialog_pressed, &xam_dialog_overlapped);
    const Xbox360XamDialogStartAction action = xbox360_xam_dialog_start_action(
            status, ERROR_IO_PENDING, ERROR_SUCCESS);
    if (action == XBOX360_XAM_DIALOG_START_PENDING) {
        xam_dialog_active = true;
        return OK;
    }
    if (action == XBOX360_XAM_DIALOG_START_SUCCESS) {
        if (xam_dialog_has_callback) {
            Object *target = ObjectDB::get_instance(xam_dialog_object);
            if (target) target->call_deferred(xam_dialog_callback, (int)xam_dialog_pressed);
        }
        clear_xam_dialog();
        return OK;
    }

    xsdk_log_write("godot: XAM message box could not be opened (0x%08X)", status);
    clear_xam_dialog();
    return ERR_CANT_CREATE;
}

Error OS_Xbox360::dialog_input_text(String p_title, String p_description, String p_partial,
        Object *p_obj, String p_callback) {
    if (!p_obj || p_callback == "") return FAILED;
    if (xam_dialog_active) return ERR_BUSY;

    xam_dialog_title = xbox360_string_to_utf16(p_title);
    xam_dialog_description = xbox360_string_to_utf16(p_description);
    xam_dialog_default_text = xbox360_string_to_utf16(p_partial);
    xam_dialog_keyboard_fallback = p_partial;
    xam_dialog_keyboard_text.resize(XBOX360_XAM_KEYBOARD_TEXT_CHARS);
    memset(xam_dialog_keyboard_text.ptrw(), 0,
            sizeof(uint16_t) * XBOX360_XAM_KEYBOARD_TEXT_CHARS);
    xam_dialog_is_keyboard = true;
    xam_dialog_has_callback = true;
    xam_dialog_object = p_obj->get_instance_id();
    xam_dialog_callback = StringName(p_callback);
    xam_dialog_pressed = 0;

    const uint32_t status = xsdk_xam_keyboard(xbox360_dialog_user_index(),
            xam_dialog_title.ptr(), xam_dialog_description.ptr(),
            xam_dialog_default_text.ptr(), xam_dialog_keyboard_text.ptrw(),
            XBOX360_XAM_KEYBOARD_TEXT_CHARS, &xam_dialog_overlapped);
    const Xbox360XamDialogStartAction action = xbox360_xam_dialog_start_action(
            status, ERROR_IO_PENDING, ERROR_SUCCESS);
    if (action == XBOX360_XAM_DIALOG_START_PENDING) {
        xam_dialog_active = true;
        return OK;
    }
    if (action == XBOX360_XAM_DIALOG_START_SUCCESS) {
        Object *target = ObjectDB::get_instance(xam_dialog_object);
        if (target) {
            target->call_deferred(xam_dialog_callback, true,
                    xbox360_string_from_utf16(xam_dialog_keyboard_text));
        }
        clear_xam_dialog();
        return OK;
    }

    Object *target = ObjectDB::get_instance(xam_dialog_object);
    if (target) target->call_deferred(xam_dialog_callback, false, xam_dialog_keyboard_fallback);
    xsdk_log_write("godot: XAM keyboard could not be opened (0x%08X)", status);
    clear_xam_dialog();
    return ERR_CANT_CREATE;
}

void OS_Xbox360::clear_xam_dialog() {
    xam_dialog_active = false;
    xam_dialog_is_keyboard = false;
    xam_dialog_has_callback = false;
    xam_dialog_pressed = 0;
    xam_dialog_object = ObjectID();
    xam_dialog_callback = StringName();
    xam_dialog_keyboard_fallback = String();
    xam_dialog_title.clear();
    xam_dialog_description.clear();
    xam_dialog_default_text.clear();
    xam_dialog_keyboard_text.clear();
    xam_dialog_buttons.clear();
    xam_dialog_button_ptrs.clear();
}

void OS_Xbox360::poll_xam_dialog() {
    if (!xam_dialog_active) return;
    const uint32_t status = xsdk_xam_wait(&xam_dialog_overlapped, 0, nullptr);
    const Xbox360XamDialogCompletionAction action = xbox360_xam_dialog_completion_action(
            status, ERROR_IO_INCOMPLETE, ERROR_SUCCESS);
    if (action == XBOX360_XAM_DIALOG_COMPLETION_WAIT) return;

    Object *target = xam_dialog_has_callback ? ObjectDB::get_instance(xam_dialog_object) : nullptr;
    if (xam_dialog_is_keyboard) {
        const bool success = action == XBOX360_XAM_DIALOG_COMPLETION_SUCCESS;
        const String value = success ? xbox360_string_from_utf16(xam_dialog_keyboard_text) :
                xam_dialog_keyboard_fallback;
        if (target) target->call_deferred(xam_dialog_callback, success, value);
        if (!success) xsdk_log_write("godot: XAM keyboard completed with status 0x%08X", status);
    } else if (action == XBOX360_XAM_DIALOG_COMPLETION_SUCCESS) {
        if (target) target->call_deferred(xam_dialog_callback, (int)xam_dialog_pressed);
    } else {
        xsdk_log_write("godot: XAM message box completed with status 0x%08X", status);
    }
    clear_xam_dialog();
}

String OS_Xbox360::get_data_path() const { return get_user_data_dir(); }
String OS_Xbox360::get_config_path() const { return get_user_data_dir(); }
String OS_Xbox360::get_cache_path() const { return get_user_data_dir(); }

String OS_Xbox360::get_user_data_dir() const {
    /* ProjectSettings globalizes user:// through this directory. Keep the
     * normal OS fallback if XAM could not mount a save package. */
    return String(xbox360_user_data_root(user_data_mounted));
}
MainLoop *OS_Xbox360::get_main_loop() const { return main_loop; }

OS::Date OS_Xbox360::get_date(bool p_utc) const {
    int64_t adjusted_time = (int64_t)get_unix_time();
    bool is_daylight = false;
    if (!p_utc) {
        adjusted_time += xbox360_windows_bias_to_local_seconds(
                get_console_bias_west_minutes(&is_daylight));
    }
    const Xbox360CalendarTime parts = xbox360_unix_seconds_to_calendar(adjusted_time);
    Date value;
    value.year = parts.year;
    value.month = (Month)parts.month;
    value.day = parts.day;
    value.weekday = (Weekday)parts.weekday;
    value.dst = is_daylight;
    return value;
}

OS::Time OS_Xbox360::get_time(bool p_utc) const {
    int64_t adjusted_time = (int64_t)get_unix_time();
    if (!p_utc) adjusted_time += xbox360_windows_bias_to_local_seconds(get_console_bias_west_minutes());
    const Xbox360CalendarTime parts = xbox360_unix_seconds_to_calendar(adjusted_time);
    Time value;
    value.hour = parts.hour;
    value.min = parts.minute;
    value.sec = parts.second;
    return value;
}

OS::TimeZoneInfo OS_Xbox360::get_time_zone_info() const {
    TimeZoneInfo value;
    value.bias = xbox360_windows_bias_to_godot(get_console_bias_west_minutes());
    value.name = "Console";
    return value;
}

uint64_t OS_Xbox360::get_unix_time() const {
    uint64_t system_time = 0;
    KeQuerySystemTime(&system_time);
    return system_time > WINDOWS_TO_UNIX_EPOCH_100NS ?
            (system_time - WINDOWS_TO_UNIX_EPOCH_100NS) / 10000000ULL : 0;
}

uint64_t OS_Xbox360::get_system_time_secs() const { return get_unix_time(); }
uint64_t OS_Xbox360::get_system_time_msecs() const {
    uint64_t system_time = 0;
    KeQuerySystemTime(&system_time);
    return system_time > WINDOWS_TO_UNIX_EPOCH_100NS ?
            (system_time - WINDOWS_TO_UNIX_EPOCH_100NS) / 10000ULL : 0;
}

double OS_Xbox360::get_subsecond_unix_time() const {
    uint64_t system_time = 0;
    KeQuerySystemTime(&system_time);
    if (system_time <= WINDOWS_TO_UNIX_EPOCH_100NS) return 0.0;
    return (double)(system_time - WINDOWS_TO_UNIX_EPOCH_100NS) / 10000000.0;
}

void OS_Xbox360::delay_usec(uint32_t p_usec) const {
    if (p_usec == 0) return;
    struct timespec request;
    request.tv_sec = (time_t)(p_usec / 1000000U);
    request.tv_nsec = (long)(p_usec % 1000000U) * 1000L;
    /* xsdk nanosleep waits until CLOCK_MONOTONIC reaches the deadline; a
     * single KeDelayExecutionThread call may return up to one time-base tick early. */
    (void)nanosleep(&request, NULL);
}

uint64_t OS_Xbox360::get_ticks_usec() const {
    /* xsdk's CLOCK_MONOTONIC is backed by the CPU time base. CLOCK_REALTIME /
     * KeQuerySystemTime can step, so it must not be used for Godot's elapsed
     * tick API when the display clock is not available. */
    struct timespec monotonic_now;
    memset(&monotonic_now, 0, sizeof(monotonic_now));
    if (clock_gettime(CLOCK_MONOTONIC, &monotonic_now) != 0) {
        ticks_mutex.lock();
        const uint64_t last = gpu_ticks_last_usec;
        ticks_mutex.unlock();
        return last;
    }
    const uint64_t monotonic_usec =
            xbox360_timespec_to_usec(monotonic_now.tv_sec, monotonic_now.tv_nsec);
    const uint64_t system_elapsed =
            xbox360_monotonic_elapsed_usec(ticks_start_usec, monotonic_usec);

    /* The xsdk GPU clock has a separate reset-at-open epoch. Bridge it to the
     * monotonic CPU clock, and preserve the last value when the GPU is closed
     * or its clock is reset. The lock protects audio-thread reads and rebases. */
    ticks_mutex.lock();
    uint64_t result = system_elapsed;
    uint64_t gpu_now = 0;
    if (RasterizerXbox360::get_gpu_clock(gpu_now)) {
        if (!gpu_ticks_active || gpu_now < gpu_ticks_start) {
            gpu_ticks_offset_usec = system_elapsed > gpu_ticks_last_usec ?
                    system_elapsed : gpu_ticks_last_usec;
            gpu_ticks_start = gpu_now;
            gpu_ticks_active = true;
        }
        result = gpu_ticks_offset_usec + xbox360_gpu_ticks_to_usec(gpu_now - gpu_ticks_start);
    }
    result = xbox360_monotonic_clamp_usec(result, gpu_ticks_last_usec);
    gpu_ticks_last_usec = result;
    ticks_mutex.unlock();
    return result;
}

bool OS_Xbox360::can_draw() const { return RasterizerXbox360::is_gpu_ready(); }
String OS_Xbox360::get_executable_path() const {
    return ExLoadedImageName ? String(ExLoadedImageName) : String("game:\\godot_xbox360.xex");
}

bool OS_Xbox360::_check_internal_feature_support(const String &p_feature) {
    return p_feature == "xbox360" || p_feature == "console";
}
