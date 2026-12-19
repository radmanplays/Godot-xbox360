/**************************************************************************/
/*  os_xbox360.h                                                          */
/**************************************************************************/
/* Godot Engine - Xbox 360 xsdk platform OS interface.                    */
/* Copyright (c) 2014-present Godot Engine contributors.                  */
/* This file is distributed under the MIT license; see LICENSE.           */
/**************************************************************************/

#ifndef OS_XBOX360_H
#define OS_XBOX360_H

#include "drivers/unix/os_unix.h"
#include "core/image.h"
#include "core/os/mutex.h"
#include "core/object.h"
#include "main/input_default.h"
#include "servers/visual_server.h"
#include "xsdk/xam.h"
#include "core/os/os.h"

#include <stdint.h>

class OS_Xbox360 : public OS_Unix {
    VisualServer *visual_server;
    VideoMode video_mode;
    MainLoop *main_loop;
    InputDefault *input;
    XsdkSave user_data_save;
    bool user_data_mounted;

    bool force_quit;
    bool controller_connected[4];
    uint32_t controller_last_error[4];
    uint32_t controller_vibration_last_error[4];
    uint16_t last_buttons[4];
    float last_axes[4][6];
    uint64_t last_vibration_timestamp[4];
    uint16_t last_vibration_left[4];
    uint16_t last_vibration_right[4];
    uint64_t ticks_start_usec;
    mutable Mutex ticks_mutex;
    mutable bool gpu_ticks_active;
    mutable uint64_t gpu_ticks_start;
    mutable uint64_t gpu_ticks_offset_usec;
    mutable uint64_t gpu_ticks_last_usec;

    XAM_OVERLAPPED xam_dialog_overlapped;
    bool xam_dialog_active;
    bool xam_dialog_is_keyboard;
    bool xam_dialog_has_callback;
    uint32_t xam_dialog_pressed;
    ObjectID xam_dialog_object;
    StringName xam_dialog_callback;
    String xam_dialog_keyboard_fallback;
    Vector<uint16_t> xam_dialog_title;
    Vector<uint16_t> xam_dialog_description;
    Vector<uint16_t> xam_dialog_default_text;
    Vector<uint16_t> xam_dialog_keyboard_text;
    Vector<Vector<uint16_t> > xam_dialog_buttons;
    Vector<const uint16_t *> xam_dialog_button_ptrs;

    bool mount_user_data();
    void unmount_user_data();
    void poll_controller();
    void send_button(int p_device, int p_button, bool p_pressed);
    void send_axis(int p_device, int p_axis, float p_value);
    void release_controller_state(int p_device);
    void update_controller_vibration(int p_device);
    void poll_xam_dialog();
    void clear_xam_dialog();

protected:
    virtual void initialize_core();
    virtual Error initialize(const VideoMode &p_desired, int p_video_driver, int p_audio_driver);
    virtual void set_main_loop(MainLoop *p_main_loop);
    virtual void delete_main_loop();
    virtual void finalize();
    virtual void finalize_core();
    virtual bool _check_internal_feature_support(const String &p_feature);

public:
    virtual void alert(const String &p_alert, const String &p_title = "ALERT!");
    virtual void debug_break();
    virtual Error dialog_show(String p_title, String p_description, Vector<String> p_buttons,
            Object *p_obj, String p_callback);
    virtual Error dialog_input_text(String p_title, String p_description, String p_partial,
            Object *p_obj, String p_callback);
    virtual String get_stdin_string(bool p_block = true);

    virtual Point2 get_mouse_position() const;
    virtual int get_mouse_button_state() const;
    virtual MouseMode get_mouse_mode() const;
    virtual void set_mouse_mode(MouseMode p_mode);
    virtual void warp_mouse_position(const Point2 &p_to);
    virtual void set_window_title(const String &p_title);

    virtual void set_video_mode(const VideoMode &p_video_mode, int p_screen = 0);
    virtual VideoMode get_video_mode(int p_screen = 0) const;
    virtual void get_fullscreen_mode_list(List<VideoMode> *p_list, int p_screen = 0) const;
    virtual int get_video_driver_count() const;
    virtual const char *get_video_driver_name(int p_driver) const;
    virtual int get_current_video_driver() const;
    virtual int get_audio_driver_count() const;
    virtual const char *get_audio_driver_name(int p_driver) const;
    virtual Size2 get_window_size() const;
    virtual Point2 get_window_position() const;
    virtual void set_window_position(const Point2 &p_position);
    virtual void set_window_size(const Size2 p_size);
    virtual void set_window_fullscreen(bool p_enabled);
    virtual bool is_window_fullscreen() const;
    virtual void set_window_resizable(bool p_enabled);
    virtual bool is_window_resizable() const;
    virtual void set_window_minimized(bool p_enabled);
    virtual bool is_window_minimized() const;
    virtual void set_window_maximized(bool p_enabled);
    virtual bool is_window_maximized() const;
    virtual bool is_window_focused() const;
    virtual bool is_userfs_persistent() const;
    virtual void set_keep_screen_on(bool p_enabled);
    virtual bool is_keep_screen_on() const;
    virtual void set_ime_active(const bool p_active);
    virtual void set_ime_position(const Point2 &p_pos);
    virtual Point2 get_ime_selection() const;
    virtual String get_ime_text() const;
    virtual void set_icon(const Ref<Image> &p_icon);
    virtual void set_native_icon(const String &p_filename);
    virtual void request_attention();
    virtual String get_model_name() const;
    virtual String get_unique_id() const;
    virtual void vibrate_handheld(int p_duration_ms = 500);
    virtual void set_screen_orientation(ScreenOrientation p_orientation);
    virtual ScreenOrientation get_screen_orientation() const;

    virtual Error shell_open(String p_uri);
    virtual Error execute(const String &p_path, const List<String> &p_arguments, bool p_blocking = true,
            ProcessID *r_child_id = nullptr, String *r_pipe = nullptr, int *r_exitcode = nullptr,
            bool read_stderr = false, Mutex *p_pipe_mutex = nullptr, bool p_open_console = false);
    virtual Error set_cwd(const String &p_cwd);
    virtual Error kill(const ProcessID &p_pid);
    virtual bool is_process_running(const ProcessID &p_pid) const;
    virtual bool has_environment(const String &p_var) const;
    virtual String get_environment(const String &p_var) const;
    virtual bool set_environment(const String &p_var, const String &p_value) const;

    virtual String get_name() const;
    virtual String get_locale() const;
    virtual int get_processor_count() const;
    virtual int get_screen_count() const;
    virtual int get_current_screen() const;
    virtual void set_current_screen(int p_screen);
    virtual Point2 get_screen_position(int p_screen = -1) const;
    virtual Size2 get_screen_size(int p_screen = -1) const;
    virtual int get_screen_dpi(int p_screen = -1) const;
    virtual float get_screen_scale(int p_screen = -1) const;
    virtual float get_screen_max_scale() const;
    virtual float get_screen_refresh_rate(int p_screen = -1) const;
    virtual OS::PowerState get_power_state();
    virtual int get_power_seconds_left();
    virtual int get_power_percent_left();
    virtual bool has_virtual_keyboard() const;
    virtual void show_virtual_keyboard(const String &p_existing_text,
            const Rect2 &p_screen_rect = Rect2(), bool p_multiline = false,
            int p_max_input_length = -1, int p_cursor_start = -1, int p_cursor_end = -1);
    virtual void hide_virtual_keyboard();
    virtual int get_virtual_keyboard_height() const;
    virtual Error native_video_play(String p_path, float p_volume,
            String p_audio_track, String p_subtitle_track);
    virtual bool native_video_is_playing() const;
    virtual void native_video_pause();
    virtual void native_video_unpause();
    virtual void native_video_stop();
    virtual String get_system_dir(SystemDir p_dir, bool p_shared_storage = false) const;
    virtual Error move_to_trash(const String &p_path);
    virtual String get_data_path() const;
    virtual String get_config_path() const;
    virtual String get_cache_path() const;
    virtual String get_user_data_dir() const;
    virtual MainLoop *get_main_loop() const;
    virtual Date get_date(bool p_utc = false) const;
    virtual Time get_time(bool p_utc = false) const;
    virtual TimeZoneInfo get_time_zone_info() const;
    virtual uint64_t get_unix_time() const;
    virtual uint64_t get_system_time_secs() const;
    virtual uint64_t get_system_time_msecs() const;
    virtual double get_subsecond_unix_time() const;
    virtual void delay_usec(uint32_t p_usec) const;
    virtual uint64_t get_ticks_usec() const;
    virtual bool can_draw() const;

    virtual String get_executable_path() const;

    void run();
    OS_Xbox360();
    virtual ~OS_Xbox360();
};

#endif // OS_XBOX360_H
