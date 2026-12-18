#ifndef XBOX360_SIDECAR_PATH_H
#define XBOX360_SIDECAR_PATH_H

#include <stddef.h>
#include <string.h>

/* Convert the loaded XEX path to the sidecar PCK path used by Godot's PC
 * export pipeline. The output buffer includes the trailing NUL byte. */
static inline bool xbox360_make_sidecar_pck_path(const char *p_image_path,
        char *r_pack_path, size_t p_capacity) {
    if (!p_image_path || !r_pack_path || p_capacity == 0) {
        return false;
    }

    const size_t image_length = strlen(p_image_path);
    if (image_length + 1 > p_capacity) {
        return false;
    }
    memcpy(r_pack_path, p_image_path, image_length + 1);

    char *last_separator = strrchr(r_pack_path, '\\');
    char *last_forward_separator = strrchr(r_pack_path, '/');
    if (!last_separator || (last_forward_separator && last_forward_separator > last_separator)) {
        last_separator = last_forward_separator;
    }

    char *extension = strrchr(r_pack_path, '.');
    if (extension && (!last_separator || extension > last_separator)) {
        const size_t extension_offset = (size_t)(extension - r_pack_path);
        if (extension_offset + sizeof(".pck") > p_capacity) {
            return false;
        }
        memcpy(extension, ".pck", sizeof(".pck"));
    } else {
        if (image_length + sizeof(".pck") > p_capacity) {
            return false;
        }
        memcpy(r_pack_path + image_length, ".pck", sizeof(".pck"));
    }

    return true;
}

#endif // XBOX360_SIDECAR_PATH_H
