#ifndef GODOT_XBOX360_FATX_PATH_HELPERS_H
#define GODOT_XBOX360_FATX_PATH_HELPERS_H
#include <stdbool.h>
#include <stddef.h>
#include <errno.h>

/* FATX accepts filename components up to 42 characters. xsdk passes ANSI
 * path bytes to the kernel; UTF-8 bytes outside ASCII are rejected below. */
enum {
    XBOX360_FATX_MAX_COMPONENT_BYTES = 42,
    XBOX360_FATX_BACKUP_SUFFIX_BYTES = 4
};
/* xsdk's FATX resolver reports these errno values for invalid path components. */
static inline bool xbox360_fatx_errno_is_path_error(int p_error) {
    return p_error == ENAMETOOLONG || p_error == EILSEQ;
}
static inline size_t xbox360_fatx_component_length(const char *p_path) {
    if (!p_path) return 0;
    const char *component = p_path;
    const char *cursor = p_path;
    for (; *cursor; ++cursor) {
        if (*cursor == '/' || *cursor == '\\') component = cursor + 1;
    }
    return (size_t)(cursor - component);
}
/* xsdk's path.c passes ANSI_STRING bytes directly to the kernel. Godot's
 * UTF-8 paths must therefore stay in the ASCII subset, and every component
 * must fit FATX's 42-byte limit before any file or directory operation. */
static inline bool xbox360_fatx_path_supported(const char *p_path) {
    if (!p_path || !p_path[0]) return false;
    const char *component = p_path;
    for (const unsigned char *cursor = (const unsigned char *)p_path;; ++cursor) {
        const unsigned char value = *cursor;
        if (value && (value < 0x20 || value > 0x7E)) return false;
        if (value == '/' || value == '\\' || value == 0) {
            const size_t length = (size_t)((const char *)cursor - component);
            if (length > XBOX360_FATX_MAX_COMPONENT_BYTES) return false;
            component = (const char *)cursor + 1;
            if (value == 0) break;
        }
    }
    return true;
}
/* A readdir() name is one component, not a path. Reject names that
 * Godot would otherwise decode as UTF-8 even though xsdk's kernel path API
 * accepts only the ASCII subset used by this port. */
/* FATX drive lookup is ASCII case-insensitive. Compare root prefixes while
 * treating both path separators as equivalent, matching xsdk's resolver. */
static inline bool xbox360_fatx_path_prefix_case_insensitive(const char *p_path, const char *p_prefix) {
    if (!p_path || !p_prefix || !p_prefix[0]) return false;
    for (size_t i = 0; p_prefix[i]; ++i) {
        unsigned char path_value = (unsigned char)p_path[i];
        unsigned char prefix_value = (unsigned char)p_prefix[i];
        if (!path_value || path_value < 0x20 || path_value > 0x7E ||
                prefix_value < 0x20 || prefix_value > 0x7E) return false;
        if (path_value == '\\') path_value = '/';
        if (prefix_value == '\\') prefix_value = '/';
        if (path_value >= 'A' && path_value <= 'Z') path_value = (unsigned char)(path_value - 'A' + 'a');
        if (prefix_value >= 'A' && prefix_value <= 'Z') prefix_value = (unsigned char)(prefix_value - 'A' + 'a');
        if (path_value != prefix_value) return false;
    }
    return true;
}
static inline bool xbox360_fatx_component_supported(const char *p_component) {
    if (!p_component || !p_component[0]) return false;
    size_t length = 0;
    for (const unsigned char *cursor = (const unsigned char *)p_component; *cursor; ++cursor) {
        const unsigned char value = *cursor;
        if (value < 0x20 || value > 0x7E || value == '/' || value == '\\') return false;
        ++length;
        if (length > XBOX360_FATX_MAX_COMPONENT_BYTES) return false;
    }
    return true;
}
static inline bool xbox360_fatx_component_fits(const char *p_path) {
    const size_t length = xbox360_fatx_component_length(p_path);
    return length > 0 && length <= XBOX360_FATX_MAX_COMPONENT_BYTES;
}
static inline bool xbox360_fatx_backup_path_fits(const char *p_path) {
    const size_t length = xbox360_fatx_component_length(p_path);
    return length > 0 && length + XBOX360_FATX_BACKUP_SUFFIX_BYTES <= XBOX360_FATX_MAX_COMPONENT_BYTES;
}
#endif
