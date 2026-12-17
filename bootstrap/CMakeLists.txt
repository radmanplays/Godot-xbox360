cmake_minimum_required(VERSION 3.25)
project(godot_xbox360_bootstrap C)

add_executable(godot_xbox360_bootstrap src/main.c)
set_target_properties(godot_xbox360_bootstrap PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS ON
)
target_compile_options(godot_xbox360_bootstrap PRIVATE
    -Wall
    -Wextra
    -Werror
)

# xsdk supplies the startup object, low-level runtime, XEX packer and linker script.
# This produces a bootable SDK test title, not a Godot game runtime.
xsdk_add_xex(godot_xbox360_bootstrap
    TITLE_ID 0x474F4431
    NAME "Godot Xbox 360 Bootstrap"
    VERSION 0.1.0.0
)
