/**************************************************************************/
/*  godot_xbox360.cpp                                                     */
/**************************************************************************/
/* Godot Engine - Xbox 360 xsdk platform entry point.                     */
/* Copyright (c) 2014-present Godot Engine contributors.                  */
/* This file is distributed under the MIT license; see LICENSE.           */
/**************************************************************************/

#include "main/main.h"
#include "os_xbox360.h"

#include <stddef.h>
#include <string.h>

int main(int argc, char *argv[]) {
    OS_Xbox360 os;

    const CharString executable_path_utf8 = os.get_executable_path().utf8();
    const char *executable = executable_path_utf8.get_data();

    // XAM's normal title launch does not supply desktop-style command-line
    // options. Godot's PC exporter writes the PCK beside the XEX using the
    // same basename, so derive the sidecar path from the loaded XEX path. A launch
    // mechanism that supplies arguments can still override this default.
    char default_pack_path[260];
    strncpy(default_pack_path, executable, sizeof(default_pack_path) - 1);
    default_pack_path[sizeof(default_pack_path) - 1] = '\0';
    char *last_separator = strrchr(default_pack_path, '\\');
    char *last_forward_separator = strrchr(default_pack_path, '/');
    if (!last_separator || (last_forward_separator && last_forward_separator > last_separator)) {
        last_separator = last_forward_separator;
    }
    char *extension = strrchr(default_pack_path, '.');
    if (extension && (!last_separator || extension > last_separator)) {
        strcpy(extension, ".pck");
    } else {
        const size_t used = strlen(default_pack_path);
        if (used + sizeof(".pck") <= sizeof(default_pack_path)) {
            strcpy(default_pack_path + used, ".pck");
        }
    }

    char *default_arguments[] = {
        const_cast<char *>("--main-pack"),
        default_pack_path
    };
    const int setup_argc = argc > 1 ? argc - 1 : 2;
    char **setup_argv = argc > 1 ? &argv[1] : default_arguments;

    Error error = Main::setup(executable, setup_argc, setup_argv);
    if (error != OK) {
        return error == ERR_HELP ? 0 : 255;
    }

    if (Main::start()) {
        os.run();
    }
    Main::cleanup();
    return os.get_exit_code();
}
