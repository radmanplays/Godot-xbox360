/**************************************************************************/
/*  godot_xbox360.cpp                                                     */
/**************************************************************************/
/* Godot Engine - Xbox 360 xsdk platform entry point.                     */
/* Copyright (c) 2014-present Godot Engine contributors.                  */
/* This file is distributed under the MIT license; see LICENSE.           */
/**************************************************************************/

#include "main/main.h"
#include "os_xbox360.h"
#include "sidecar_path.h"
#include "xsdk/log.h"
#include "xsdk/splash.h"

/* The PCK and the first scene take several seconds to load on a console. Show
 * the xsdk logo during that time instead of a black screen; the Godot boot
 * image then replaces it until the first scene frame. */
static const uint32_t BOOT_SPLASH_MS = 1500;

int main(int argc, char *argv[]) {
    OS_Xbox360 os;

    const NTSTATUS splash_status = xsdk_splash_show(BOOT_SPLASH_MS);
    if (!NT_SUCCESS(splash_status)) {
        xsdk_log_write("godot: xsdk_splash_show failed: 0x%08X", (unsigned)splash_status);
    }

    const CharString executable_path_utf8 = os.get_executable_path().utf8();
    const char *executable = executable_path_utf8.get_data();

    // XAM's normal title launch does not supply desktop-style command-line
    // options. Godot's PC exporter writes the PCK beside the XEX using the
    // same basename, so derive the sidecar path from the loaded XEX path. A launch
    // mechanism that supplies arguments can still override this default.
    char default_pack_path[260];
    if (!xbox360_make_sidecar_pck_path(executable, default_pack_path, sizeof(default_pack_path))) {
        return 255;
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
