#ifndef GODOT_XBOX360_RESOURCE_PATH_HELPERS_H
#define GODOT_XBOX360_RESOURCE_PATH_HELPERS_H
#include <stdbool.h>
#include <stddef.h>

/* Audit helper for Godot res://, user:// and game: path semantics on FATX.
 * res:// is read-only content beside the XEX (game:/). user:// is persistent
 * only when the XAM content-save package is mounted on save:/; otherwise it
 * shares the read-only game:/ fallback exposed by xbox360_user_data_root(). */
enum Xbox360PathRoot {
    XBOX360_PATH_INVALID = 0,
    XBOX360_PATH_RES,
    XBOX360_PATH_USER,
    XBOX360_PATH_GAME,
    XBOX360_PATH_SAVE,
    XBOX360_PATH_NATIVE
};

static inline bool xbox360_path_prefix_ci(const char *p_path, const char *p_prefix, size_t p_length) {
    if (!p_path || !p_prefix) return false;
    for (size_t i = 0; i < p_length; ++i) {
        unsigned char value = (unsigned char)p_path[i];
        unsigned char expected = (unsigned char)p_prefix[i];
        if (!value) return false;
        if (value == '\\') value = '/';
        if (expected == '\\') expected = '/';
        if (value >= 'A' && value <= 'Z') value = (unsigned char)(value - 'A' + 'a');
        if (expected >= 'A' && expected <= 'Z') expected = (unsigned char)(expected - 'A' + 'a');
        if (value != expected) return false;
    }
    return true;
}

static inline enum Xbox360PathRoot xbox360_path_root(const char *p_path) {
    if (!p_path || !p_path[0]) return XBOX360_PATH_INVALID;
    if (xbox360_path_prefix_ci(p_path, "res://", 6) || xbox360_path_prefix_ci(p_path, "res:/", 5) ||
            xbox360_path_prefix_ci(p_path, "res:\\", 5)) {
        return XBOX360_PATH_RES;
    }
    if (xbox360_path_prefix_ci(p_path, "user://", 7) || xbox360_path_prefix_ci(p_path, "user:\\", 6)) {
        return XBOX360_PATH_USER;
    }
    if (xbox360_path_prefix_ci(p_path, "game:/", 6) || xbox360_path_prefix_ci(p_path, "game:\\", 6)) {
        return XBOX360_PATH_GAME;
    }
    if (xbox360_path_prefix_ci(p_path, "save:/", 6) || xbox360_path_prefix_ci(p_path, "save:\\", 6)) {
        return XBOX360_PATH_SAVE;
    }
    /* Relative paths stay relative to the mounted content package (game:/)
     * through xsdk's FATX resolver; unsupported schemes are not rewritten. */
    if (p_path[0] == '/' || p_path[0] == '\\') return XBOX360_PATH_INVALID;
    for (const char *cursor = p_path; *cursor; ++cursor) {
        if (*cursor == ':') return XBOX360_PATH_INVALID;
        if (*cursor == '/' || *cursor == '\\') break;
    }
    return XBOX360_PATH_NATIVE;
}

/* Returns the FATX mount root that backs the Godot namespace, or NULL when the
 * path is invalid or uses an unsupported scheme. */
static inline const char *xbox360_path_mount_root(enum Xbox360PathRoot p_root, bool p_save_mounted) {
    switch (p_root) {
        case XBOX360_PATH_RES:
        case XBOX360_PATH_GAME:
            return "game:/";
        case XBOX360_PATH_USER:
            return p_save_mounted ? "save:/" : "game:/";
        case XBOX360_PATH_SAVE:
            return "save:/";
        case XBOX360_PATH_NATIVE:
            return "game:/";
        default:
            return NULL;
    }
}

/* user:// writes are persistent only when the save package is mounted. */
static inline bool xbox360_path_is_persistent_writable(enum Xbox360PathRoot p_root, bool p_save_mounted) {
    return p_save_mounted && (p_root == XBOX360_PATH_USER || p_root == XBOX360_PATH_SAVE);
}

#endif
