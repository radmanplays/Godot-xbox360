/**************************************************************************/
/*  godot_xbox360.cpp                                                     */
/**************************************************************************/
/* Godot Engine - Xbox 360 xsdk platform entry point.                     */
/* Copyright (c) 2014-present Godot Engine contributors.                  */
/* This file is distributed under the MIT license; see LICENSE.           */
/**************************************************************************/

#include "main/main.h"
#include "os_xbox360.h"

int main(int argc, char *argv[]) {
    OS_Xbox360 os;

    const char *executable = (argc > 0 && argv && argv[0]) ? argv[0] : "game:\\godot_xbox360.xex";

    // XAM's normal title launch does not supply desktop-style command-line
    // options. Load the exported Godot PCK beside the title by default. A
    // launch mechanism that does supply arguments can override this default.
    char *default_arguments[] = {
        const_cast<char *>("--main-pack"),
        const_cast<char *>("game:\\godot_xbox360.pck")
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
