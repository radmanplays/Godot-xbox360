#ifndef GODOT_XBOX360_USER_DATA_PATH_H
#define GODOT_XBOX360_USER_DATA_PATH_H

/* Godot 3.5.3's base OS::get_user_data_dir() returns ".". Do not let the
 * Xbox port's user:// behavior depend on the title's process working dir:
 * use the XAM save drive when mounted, otherwise the title content drive.
 * The game:/ fallback is not persistent storage. */
static inline const char *xbox360_user_data_root(bool p_save_mounted) {
    return p_save_mounted ? "save:/" : "game:/";
}

#endif
