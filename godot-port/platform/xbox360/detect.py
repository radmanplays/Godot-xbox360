"""Godot 3.5 SCons platform detector for the experimental Xbox 360 xsdk port."""

import os
import subprocess


def _paths():
    root = os.path.abspath(os.environ.get("XSDK_ROOT", os.path.join(os.path.expanduser("~"), "xsdk")))
    toolchain = os.path.abspath(os.environ.get("XSDK_TOOLCHAIN", os.path.join(os.path.expanduser("~"), "xsdk-gcc")))
    prefix = os.path.join(toolchain, "bin", "powerpc-xsdk-elf-")
    return root, toolchain, prefix


def is_active():
    return True


def _has_xsdk_target(compiler):
    """Reject host or unrelated cross-compilers before SCons configures them."""
    try:
        result = subprocess.run(
            [compiler, "-dumpmachine"],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            universal_newlines=True,
            timeout=10,
            check=True,
        )
    except (OSError, subprocess.SubprocessError):
        return False
    return result.stdout.strip() == "powerpc-xsdk-elf"


def get_name():
    return "Xbox 360 (xsdk, software 2D/3D)"


def can_build():
    if os.name != "posix":
        return False
    root, toolchain, prefix = _paths()
    required = [
        os.path.join(root, "cmake", "xsdk.cmake"),
        os.path.join(root, "src", "xsdk.ld"),
        os.path.join(root, "tools", "elf2xex.py"),
        os.path.join(root, "build", "libxsdk.a"),
        prefix + "gcc",
        prefix + "g++",
        prefix + "ar",
        prefix + "ranlib",
    ]
    sdk_files_present = all(os.path.isfile(path) for path in required[:4])
    toolchain_programs_ready = all(os.path.isfile(path) and os.access(path, os.X_OK) for path in required[4:])
    if not (sdk_files_present and toolchain_programs_ready):
        return False
    return _has_xsdk_target(prefix + "gcc") and _has_xsdk_target(prefix + "g++")


def get_opts():
    return []


def get_flags():
    # Restricted runtime profile: no editor. Basic mesh-based 3D is rendered
    # by the CPU scene backend; it is not a full Xenos/GLES renderer.
    return [
        ("tools", False),
        ("disable_3d", False),
        ("disable_advanced_gui", True),
        ("builtin_bullet", True),
        ("builtin_enet", True),
        ("builtin_freetype", True),
        ("builtin_libogg", True),
        ("builtin_libpng", True),
        ("builtin_libtheora", True),
        ("builtin_libvorbis", True),
        ("builtin_libvpx", True),
        ("builtin_libwebp", True),
        ("builtin_mbedtls", True),
        ("builtin_opus", True),
        ("builtin_pcre2", True),
        ("builtin_squish", True),
        ("builtin_zlib", True),
        ("builtin_zstd", True),
        ("module_mbedtls_enabled", True),
        ("module_upnp_enabled", False),
        ("module_enet_enabled", False),
        ("module_gdnative_enabled", False),
        ("module_regex_enabled", True),
        ("module_webm_enabled", False),
        ("module_mobile_vr_enabled", False),
    ]


def configure(env):
    import os

    root, toolchain, prefix = _paths()
    if not can_build():
        raise EnvironmentError(
            "xsdk not ready. Set XSDK_ROOT and XSDK_TOOLCHAIN and build xsdk first; "
            "see https://github.com/xenosworks/xsdk/blob/main/docs/GETTING_STARTED.md"
        )

    env["XSDK_ROOT"] = root
    env["XSDK_TOOLCHAIN"] = toolchain
    # Godot 3.5's drivers/SCsub includes drivers/unix/SCsub for all platforms.
    # UNIX_ENABLED selects the OS_Unix code paths in the platform sources.
    env["CC"] = prefix + "gcc"
    env["CXX"] = prefix + "g++"
    env["LINK"] = prefix + "g++"
    env["AR"] = prefix + "ar"
    env["RANLIB"] = prefix + "ranlib"
    env["AS"] = prefix + "gcc"
    env["bits"] = "32"
    env["arch"] = "ppc"

    env["ENV"]["XSDK_ROOT"] = root
    env["ENV"]["XSDK_TOOLCHAIN"] = toolchain
    env.PrependENVPath("PATH", os.path.join(toolchain, "bin"))

    env.Prepend(CPPPATH=["#platform/xbox360", os.path.join(root, "include")])
    env.Append(LIBPATH=[os.path.join(root, "build")])
    env.Append(
        CPPDEFINES=[
            "UNIX_ENABLED",
            # Enable xsdk IPv4 sockets; unsupported IPv6/multicast behavior is
            # rejected by the Xbox-specific compatibility patch.
            "XBOX360_ENABLED",
            "PTHREAD_NO_RENAME",
            "_POSIX_TIMERS",
        ]
    )
    env.Append(
        CCFLAGS=[
            "-mcpu=cell",
            "-fno-pic",
            "-ffunction-sections",
            "-fdata-sections",
            "-pipe",
        ]
    )
    # Without an explicit level GCC builds the engine and CPU renderer at -O0.
    if env["target"] == "debug":
        env.Prepend(CCFLAGS=["-g"])
    elif env["optimize"] != "none":
        level = "-Os" if env["optimize"] == "size" else ("-O3" if env["target"] == "release" else "-O2")
        env.Prepend(CCFLAGS=[level])
    env.Append(
        LINKFLAGS=[
            "-static",
            "-nostdlib",
            "-T" + os.path.join(root, "src", "xsdk.ld"),
            "-Wl,--gc-sections",
        ]
    )
    env.Append(LIBS=["stdc++", "xsdk", "c", "m", "gcc"])
    # Keep circular references between newlib, libstdc++, and libxsdk resolvable.
    env["LINKCOM"] = "$LINK -o $TARGET $LINKFLAGS $SOURCES $_LIBDIRFLAGS -Wl,--start-group $_LIBFLAGS -Wl,--end-group"
