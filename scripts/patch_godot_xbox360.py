#!/usr/bin/env python3
"""Apply the pinned Godot 3.5.3 xsdk compatibility changes."""
from pathlib import Path
import os
import re
import shutil
import sys
import tempfile

# Suffix of the same-directory temporary file used to publish a staged patch.
PATCH_TEMP_SUFFIX = ".xbox360-patch-tmp"

# Every source file this patch edits. Keep this list as the single source of
# truth: it drives both staging and the compatible-tree check.
REQUIRED_SOURCE_PATHS = [
    Path("SConstruct"),
    Path("drivers/SCsub"),
    Path("drivers/unix/SCsub"),
    Path("drivers/unix/os_unix.cpp"),
    Path("drivers/unix/net_socket_posix.cpp"),
    Path("drivers/unix/ip_unix.cpp"),
    Path("drivers/unix/file_access_unix.cpp"),
    Path("drivers/unix/dir_access_unix.cpp"),
    Path("thirdparty/mbedtls/library/entropy_poll.c"),
    Path("thirdparty/mbedtls/library/net_sockets.c"),
    Path("modules/fbx/fbx_parser/FBXCommon.h"),
    Path("thirdparty/embree/kernels/subdiv/bezier_curve.h"),
    Path("thirdparty/embree/kernels/geometry/pointi.h"),
]

def replace_once(path, old, new):
    text = path.read_text(encoding="utf-8")
    if new in text:
        return
    if old not in text:
        raise RuntimeError("Expected Godot 3.5.3 source fragment not found: " + str(path))
    path.write_text(text.replace(old, new, 1), encoding="utf-8")

HOST_SOURCE_PATHS = [
    Path("thirdparty/libpng/pngpriv.h"),
    Path("thirdparty/zlib/zutil.h"),
    Path("thirdparty/miniupnpc/src/connecthostport.c"),
    Path("drivers/wasapi/audio_driver_wasapi.cpp"),
]

def patch_host_compilers(root):
    """Editor host builds on current Xcode and MinGW compilers."""
    fixes = [
        # TARGET_OS_MAC is set on every modern Apple SDK: fp.h no longer exists
        # there, and zlib's classic Mac OS branch redefines fdopen.
        ("thirdparty/libpng/pngpriv.h",
         "defined(__SC__) || defined(TARGET_OS_MAC)\n", "defined(__SC__)\n"),
        ("thirdparty/zlib/zutil.h",
         "#if defined(MACOS) || defined(TARGET_OS_MAC)\n", "#if defined(MACOS)\n"),
        # GCC 14 rejects a struct timeval* where Winsock declares const char*.
        ("thirdparty/miniupnpc/src/connecthostport.c",
         "SO_RCVTIMEO, &timeout", "SO_RCVTIMEO, (const char *)&timeout"),
        ("thirdparty/miniupnpc/src/connecthostport.c",
         "SO_SNDTIMEO, &timeout", "SO_SNDTIMEO, (const char *)&timeout"),
        # Newer MinGW libuuid also defines this key: rename Godot's own copy.
        ("drivers/wasapi/audio_driver_wasapi.cpp",
         "DEFINE_PROPERTYKEY(PKEY_Device_FriendlyName,", "DEFINE_PROPERTYKEY(PKEY_Godot_FriendlyName,"),
        ("drivers/wasapi/audio_driver_wasapi.cpp",
         "GetValue(PKEY_Device_FriendlyName,", "GetValue(PKEY_Godot_FriendlyName,"),
    ]
    for relative_path, old, new in fixes:
        path = root / relative_path
        if not path.is_file():
            continue
        text = path.read_text(encoding="utf-8")
        if old in text:
            # Every occurrence: miniupnpc repeats the call in two functions.
            path.write_text(text.replace(old, new), encoding="utf-8")
        elif new not in text:
            raise RuntimeError("Expected Godot 3.5.3 source fragment not found: " + str(path))

def find_matching_brace(text, open_brace):
    depth = 0
    quote = None
    escaped = False
    line_comment = False
    block_comment = False
    index = open_brace
    while index < len(text):
        char = text[index]
        next_char = text[index + 1] if index + 1 < len(text) else ""
        if line_comment:
            if char == "\n":
                line_comment = False
        elif block_comment:
            if char == "*" and next_char == "/":
                block_comment = False
                index += 1
        elif quote:
            if escaped:
                escaped = False
            elif char == chr(92):
                escaped = True
            elif char == quote:
                quote = None
        elif char == "/" and next_char == "/":
            line_comment = True
            index += 1
        elif char == "/" and next_char == "*":
            block_comment = True
            index += 1
        elif char == '"' or char == "'":
            quote = char
        elif char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return index
        index += 1
    return -1

def wrap_function(path, signature, next_signature, stub):
    text = path.read_text(encoding="utf-8")
    start = text.find(signature)
    if start < 0:
        raise RuntimeError("Function not found in pinned source: " + signature)
    end = text.find(next_signature, start)
    if end < 0:
        raise RuntimeError("Function boundary not found after: " + signature)
    brace = text.find("{", start, end)
    close = find_matching_brace(text, brace) if brace >= 0 else -1
    if brace < 0 or close < 0 or close >= end:
        raise RuntimeError("Malformed function body: " + signature)
    body = text[brace + 1:close]
    if "#ifdef XBOX360_ENABLED" in body:
        return
    wrapped = text[start:brace + 1] + "\n#ifdef XBOX360_ENABLED\n" + stub + "\n#else\n" + body + "\n#endif\n}"
    path.write_text(text[:start] + wrapped + text[close + 1:], encoding="utf-8")

def apply_transaction(root, relative_paths, patch_callback):
    """Patch staged copies and publish them only after every transformation succeeds."""
    root = Path(root)
    with tempfile.TemporaryDirectory(prefix="godot-xbox360-patch-") as temporary:
        staged_root = Path(temporary)
        for relative_path in relative_paths:
            source = root / relative_path
            if not source.is_file():
                continue
            staged = staged_root / relative_path
            staged.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, staged)

        result = patch_callback(staged_root)
        if result != 0:
            return result

        # Prepare every replacement before changing the source tree. The final
        # os.replace operations are same-filesystem atomic file replacements.
        replacements = []
        try:
            for relative_path in relative_paths:
                staged = staged_root / relative_path
                destination = root / relative_path
                if not staged.is_file() or not destination.is_file():
                    continue
                if staged.read_bytes() == destination.read_bytes():
                    continue
                temporary_file = destination.with_name(destination.name + PATCH_TEMP_SUFFIX)
                shutil.copy2(staged, temporary_file)
                replacements.append((temporary_file, destination))

            for temporary_file, destination in replacements:
                os.replace(temporary_file, destination)
        finally:
            for temporary_file, _destination in replacements:
                if temporary_file.exists():
                    temporary_file.unlink()
    return 0

def _patch_tree(root):
    drivers_scsub = root / "drivers/SCsub"
    unix_scsub = root / "drivers/unix/SCsub"
    os_unix = root / "drivers/unix/os_unix.cpp"
    net_socket = root / "drivers/unix/net_socket_posix.cpp"
    ip_unix = root / "drivers/unix/ip_unix.cpp"
    file_access = root / "drivers/unix/file_access_unix.cpp"
    dir_access = root / "drivers/unix/dir_access_unix.cpp"
    mbedtls_entropy_poll = root / "thirdparty/mbedtls/library/entropy_poll.c"
    mbedtls_net_sockets = root / "thirdparty/mbedtls/library/net_sockets.c"
    fbx_common = root / "modules/fbx/fbx_parser/FBXCommon.h"
    embree_bezier_curve = root / "thirdparty/embree/kernels/subdiv/bezier_curve.h"
    embree_pointi = root / "thirdparty/embree/kernels/geometry/pointi.h"
    required_sources = [root / relative_path for relative_path in REQUIRED_SOURCE_PATHS]
    missing_sources = [str(path.relative_to(root)) for path in required_sources if not path.is_file()]
    if missing_sources:
        print("Not a compatible Godot source tree; missing: " + ", ".join(missing_sources), file=sys.stderr)
        return 2

    patch_host_compilers(root)

    # Godot 3.5.3 FBXCommon.h uses int64_t without including its declaration.
    # Make the upstream header self-contained across host compiler include orders.
    replace_once(fbx_common, "#include <string>", "#include <string>\n#include <cstdint>")

    # Embree's bundled debug stream operators refer to members absent from
    # these template types. Newer Clang/MinGW compilers diagnose the invalid
    # members at definition time; apply upstream RenderKit/embree#486 fix.
    replace_once(
        embree_bezier_curve,
        'return cout << "QuadraticBezierCurve ( (" << a.u.lower << ", " << a.u.upper << "), " << a.v0 << ", " << a.v1 << ", " << a.v2 << ")";',
        'return cout << "QuadraticBezierCurve (" << a.v0 << ", " << a.v1 << ", " << a.v2 << ")";',
    )
    replace_once(embree_pointi, "const PointMi& line", "const PointMi& point")
    replace_once(
        embree_pointi,
        'return cout << "Line" << M << "i {" << line.v0 << ", " << line.geomID() << ", " << line.primID() << "}";',
        'return cout << "Point" << M << "i {" << point.geomID() << ", " << point.primID() << "}";',
    )

    replace_once(
        drivers_scsub,
        'if env["platform"] != "server":',
        'if env["platform"] not in ["server", "xbox360"]:',
    )
    replace_once(
        unix_scsub,
        'env.add_source_files(env.drivers_sources, "*.cpp")',
        '''if env["platform"] == "xbox360":
\t# xsdk is an offline title environment: omit syslog and unsupported desktop-only sources.
\t# The POSIX TCP/UDP/IP/DNS adapters below are retained with explicit IPv4 restrictions.
\tenv.add_source_files(env.drivers_sources, [
\t\t"dir_access_unix.cpp",
\t\t"file_access_unix.cpp",
\t\t"ip_unix.cpp",
\t\t"net_socket_posix.cpp",
\t\t"os_unix.cpp",
\t\t"thread_posix.cpp",
\t])
else:
\tenv.add_source_files(env.drivers_sources, "*.cpp")'''
    )
    wrap_function(
        os_unix,
        "void OS_Unix::initialize_debugging()",
        "int OS_Unix::unix_initialize_audio(",
        "\t// Xbox titles have no POSIX signal delivery.\n\t(void)0;"
    )
    wrap_function(
        os_unix,
        "Error OS_Unix::execute(",
        "Error OS_Unix::kill(",
        "\t(void)p_path;\n\t(void)p_arguments;\n\t(void)p_blocking;\n\t(void)r_child_id;\n"
        "\t(void)r_pipe;\n\t(void)r_exitcode;\n\t(void)read_stderr;\n"
        "\t(void)p_pipe_mutex;\n\t(void)p_open_console;\n\treturn ERR_UNAVAILABLE;"
    )
    wrap_function(
        os_unix,
        "Error OS_Unix::kill(",
        "int OS_Unix::get_process_id() const",
        "\t(void)p_pid;\n\treturn ERR_UNAVAILABLE;"
    )
    wrap_function(
        os_unix,
        "bool OS_Unix::is_process_running(",
        "bool OS_Unix::has_environment(",
        "\t(void)p_pid;\n\treturn false;"
    )
    replace_once(os_unix, "#include <dlfcn.h>", "#ifndef XBOX360_ENABLED\n#include <dlfcn.h>\n#endif")
    replace_once(
        os_unix,
        "void OS_Unix::finalize_core() {\n\tNetSocketPosix::cleanup();\n}",
        "void OS_Unix::finalize_core() {\n#ifndef NO_NETWORK\n\tNetSocketPosix::cleanup();\n#endif\n}"
    )
    wrap_function(
        os_unix,
        "Error OS_Unix::open_dynamic_library(",
        "Error OS_Unix::close_dynamic_library(",
        "\t(void)p_path;\n\t(void)p_also_set_library_path;\n\tp_library_handle = nullptr;\n\treturn ERR_UNAVAILABLE;"
    )
    wrap_function(
        os_unix,
        "Error OS_Unix::close_dynamic_library(",
        "Error OS_Unix::get_dynamic_library_symbol_handle(",
        "\t(void)p_library_handle;\n\treturn ERR_UNAVAILABLE;"
    )
    wrap_function(
        os_unix,
        "Error OS_Unix::get_dynamic_library_symbol_handle(",
        "Error OS_Unix::set_cwd(",
        "\t(void)p_library_handle;\n\t(void)p_name;\n\t(void)p_optional;\n\tp_symbol_handle = nullptr;\n\treturn ERR_UNAVAILABLE;"
    )



    replace_once(
        dir_access,
        '#include "dir_access_unix.h"',
        '#include "dir_access_unix.h"\n#include "platform/xbox360/fatx_path_helpers.h"',
    )


    replace_once(
        dir_access,
        "\tint err = errno;\n\n\tif (success)",
        "\tint err = errno;\n\n\tif (success) {\n\t\treturn OK;\n\t};\n#ifdef XBOX360_ENABLED\n\tif (xbox360_fatx_errno_is_path_error(err)) return ERR_FILE_BAD_PATH;\n#endif\n\n\tif (err == EEXIST)",
    )
    replace_once(
        dir_access,
        "\tif (base != String() && !try_dir.begins_with(base)) {",
        "\tif (base != String() && !xbox360_fatx_path_prefix_case_insensitive(try_dir.utf8().get_data(), base.utf8().get_data())) {",
    )
    replace_once(
        dir_access,
        "\t\tif (!new_dir.begins_with(base)) {",
        "\t\tif (!xbox360_fatx_path_prefix_case_insensitive(new_dir.utf8().get_data(), base.utf8().get_data())) {",
    )
    replace_once(
        dir_access,
        "\t\tif (bd.begins_with(\"/\")) {",
        "\t\tif (bd.begins_with(\"/\") || bd.begins_with(\"\\\\\")) {",
    )
    replace_once(
        dir_access,
        "\t\tString bd = current_dir.replace_first(base, \"\");",
        "\t\tString bd;\n"
        "#ifdef XBOX360_ENABLED\n"
        "\t\tif (xbox360_fatx_path_prefix_case_insensitive(current_dir.utf8().get_data(), base.utf8().get_data())) {\n"
        "\t\t\tbd = current_dir.substr(base.length());\n"
        "\t\t} else {\n"
        "\t\t\tbd = current_dir.replace_first(base, \"\");\n"
        "\t\t}\n"
        "#else\n"
        "\t\tbd = current_dir.replace_first(base, \"\");\n"
        "#endif",
    )

    replace_once(
        dir_access,
        "\tif (!worked) {\n\t\treturn ERR_INVALID_PARAMETER;\n\t}",
        "\tif (!worked) {\n#ifdef XBOX360_ENABLED\n\t\tif (xbox360_fatx_errno_is_path_error(errno)) return ERR_FILE_BAD_PATH;\n#endif\n\t\treturn ERR_INVALID_PARAMETER;\n\t}",
    )
    replace_once(
        dir_access,
        "\treturn ::rename(p_path.utf8().get_data(), p_new_path.utf8().get_data()) == 0 ? OK : FAILED;",
        "\tconst int rename_result = ::rename(p_path.utf8().get_data(), p_new_path.utf8().get_data());\n\tif (rename_result == 0) return OK;\n#ifdef XBOX360_ENABLED\n\tif (xbox360_fatx_errno_is_path_error(errno)) return ERR_FILE_BAD_PATH;\n#endif\n\treturn FAILED;",
    )
    replace_once(
        dir_access,
        "\tif ((stat(p_path.utf8().get_data(), &flags) != 0)) {\n\t\treturn FAILED;\n\t}",
        "\tif ((stat(p_path.utf8().get_data(), &flags) != 0)) {\n#ifdef XBOX360_ENABLED\n\t\tif (xbox360_fatx_errno_is_path_error(errno)) return ERR_FILE_BAD_PATH;\n#endif\n\t\treturn FAILED;\n\t}",
    )
    replace_once(
        dir_access,
        "\tif (S_ISDIR(flags.st_mode)) {\n\t\treturn ::rmdir(p_path.utf8().get_data()) == 0 ? OK : FAILED;\n\t} else {\n\t\treturn ::unlink(p_path.utf8().get_data()) == 0 ? OK : FAILED;\n\t}",
        "\tint remove_result;\n\tif (S_ISDIR(flags.st_mode)) {\n\t\tremove_result = ::rmdir(p_path.utf8().get_data());\n\t} else {\n\t\tremove_result = ::unlink(p_path.utf8().get_data());\n\t}\n\tif (remove_result == 0) return OK;\n#ifdef XBOX360_ENABLED\n\tif (xbox360_fatx_errno_is_path_error(errno)) return ERR_FILE_BAD_PATH;\n#endif\n\treturn FAILED;",
    )

    # FATX has no symbolic links; never route read_link() to newlib's
    # unsupported readlink() stub.
    wrap_function(
        dir_access,
        "String DirAccessUnix::read_link(",
        "Error DirAccessUnix::create_link(",
        "\t(void)p_file;\n\treturn String();"
    )

    # xsdk returns ANSI directory names; do not mis-decode non-ASCII or
    # impossible FATX components as UTF-8 Godot strings.
    replace_once(
        dir_access,
        "\tdirent *entry = readdir(dir_stream);",
        """#ifdef XBOX360_ENABLED
\tdirent *entry = nullptr;
\tfor (;;) {
\t\tentry = readdir(dir_stream);
\t\tif (entry == nullptr) {
\t\t\tlist_dir_end();
\t\t\treturn "";
\t\t}
\t\tif (xbox360_fatx_component_supported(entry->d_name)) break;
\t\tprint_verbose("Xbox 360: skipped a directory entry outside the supported FATX ANSI filename subset.");
\t}
#else
\tdirent *entry = readdir(dir_stream);
#endif""",
    )

    # FATX does not implement POSIX symbolic links. Reject link creation
    # instead of relying on a host-style symlink() implementation.
    wrap_function(
        dir_access,
        "Error DirAccessUnix::create_link(",
        "uint64_t DirAccessUnix::get_space_left(",
        "\t(void)p_source;\n\t(void)p_target;\n\treturn ERR_UNAVAILABLE;"
    )


    # Godot's generic Unix entropy source opens /dev/urandom. xsdk instead
    # exposes cryptographic getentropy(), in chunks of at most 256 bytes.
    replace_once(
        mbedtls_entropy_poll,
        '#include "common.h"',
        '#include "common.h"\n#ifdef XBOX360_ENABLED\n#include <unistd.h>\n#include "../../../platform/xbox360/mbedtls_entropy_helpers.h"\n#endif'
    )
    # Accept the explicit Xbox target when the cross compiler does not define
    # GCC's generic Unix macros; both Mbed TLS POSIX source files use this guard.
    old_unix_guard = """#if !defined(unix) && !defined(__unix__) && !defined(__unix) && \\
    !defined(__APPLE__) && !defined(_WIN32) && !defined(__QNXNTO__) && \\
    !defined(__HAIKU__) && !defined(__midipix__)"""
    new_unix_guard = """#if !defined(XBOX360_ENABLED) && !defined(unix) && !defined(__unix__) && !defined(__unix) && \\
    !defined(__APPLE__) && !defined(_WIN32) && !defined(__QNXNTO__) && \\
    !defined(__HAIKU__) && !defined(__midipix__)"""
    replace_once(mbedtls_entropy_poll, old_unix_guard, new_unix_guard)
    replace_once(mbedtls_net_sockets, old_unix_guard, new_unix_guard)
    replace_once(
        mbedtls_net_sockets,
        '#include "common.h"',
        '#include "common.h"\n#ifdef XBOX360_ENABLED\n#include <errno.h>\n#include <stdbool.h>\n#include <poll.h>\n#include <time.h>\n#include "../../../platform/xbox360/poll_timeout_helpers.h"\n#include "../../../platform/xbox360/timer_helpers.h"\n#endif'
    )

    wrap_function(
        mbedtls_entropy_poll,
        "int mbedtls_platform_entropy_poll(void *data,\n                                  unsigned char *output, size_t len, size_t *olen)",
        "#endif /* _WIN32 && !EFIX64 && !EFI32 */",
        "\t(void)data;\n\t*olen = 0;\n"
        "\tif (xbox360_mbedtls_entropy_fill(output, len, getentropy) != 0) {\n"
        "\t\treturn MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;\n\t}\n"
        "\t*olen = len;\n\treturn 0;"
    )


    # Mbed TLS uses select() for per-socket waits, but xsdk socket descriptors
    # can exceed FD_SETSIZE. Its poll() implementation safely waits on one high fd.
    wrap_function(
        mbedtls_net_sockets,
        "int mbedtls_net_poll(",
        "/*\n * Portable usleep helper",
        "\tint fd = ctx->fd;\n"
        "\tif (fd < 0) return MBEDTLS_ERR_NET_INVALID_CONTEXT;\n"
        "\tif (rw & ~(MBEDTLS_NET_POLL_READ | MBEDTLS_NET_POLL_WRITE)) return MBEDTLS_ERR_NET_BAD_INPUT_DATA;\n"
        "\tstruct pollfd descriptor;\n"
        "\tdescriptor.fd = fd;\n\tdescriptor.events = 0;\n\tdescriptor.revents = 0;\n"
        "\tif (rw & MBEDTLS_NET_POLL_READ) descriptor.events |= POLLIN;\n"
        "\tif (rw & MBEDTLS_NET_POLL_WRITE) descriptor.events |= POLLOUT;\n"
        "\tconst bool finite_timeout = timeout != (uint32_t)-1;\n"
        "\tuint64_t start_usec = 0;\n"
        "\tif (finite_timeout) {\n"
        "\t\tstruct timespec start_time;\n"
        "\t\tif (clock_gettime(CLOCK_MONOTONIC, &start_time) != 0) return MBEDTLS_ERR_NET_POLL_FAILED;\n"
        "\t\tstart_usec = xbox360_timespec_to_usec(start_time.tv_sec, start_time.tv_nsec);\n\t}\n"
        "\tint ret;\n"
        "\tfor (;;) {\n"
        "\t\tint wait_ms = -1;\n"
        "\t\tif (finite_timeout) {\n"
        "\t\t\tstruct timespec now;\n"
        "\t\t\tif (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return MBEDTLS_ERR_NET_POLL_FAILED;\n"
        "\t\t\twait_ms = xbox360_poll_timeout_remaining_ms(start_usec, timeout, (uint32_t)-1,\n"
        "\t\t\t\txbox360_timespec_to_usec(now.tv_sec, now.tv_nsec));\n"
        "\t\t\tif (wait_ms == 0) { ret = 0; break; }\n\t\t}\n"
        "\t\tret = poll(&descriptor, 1, wait_ms);\n"
        "\t\tif (ret < 0 && errno == EINTR) continue;\n"
        "\t\tif (ret == 0 && finite_timeout) {\n"
        "\t\t\tstruct timespec now;\n"
        "\t\t\tif (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return MBEDTLS_ERR_NET_POLL_FAILED;\n"
        "\t\t\tif (xbox360_poll_timeout_remaining_ms(start_usec, timeout, (uint32_t)-1,\n"
        "\t\t\t\t\txbox360_timespec_to_usec(now.tv_sec, now.tv_nsec)) > 0) continue;\n\t\t}\n"
        "\t\tbreak;\n\t}\n"
        "\tif (ret < 0) return MBEDTLS_ERR_NET_POLL_FAILED;\n"
        "\tif (ret == 0) return 0;\n"
        "\tif (descriptor.revents & (POLLERR | POLLNVAL)) return MBEDTLS_ERR_NET_POLL_FAILED;\n"
        "\tret = 0;\n"
        "\tif (descriptor.revents & (POLLIN | POLLHUP)) ret |= MBEDTLS_NET_POLL_READ;\n"
        "\tif (descriptor.revents & POLLOUT) ret |= MBEDTLS_NET_POLL_WRITE;\n"
        "\treturn ret;"
    )
    wrap_function(
        mbedtls_net_sockets,
        "int mbedtls_net_recv_timeout(",
        "/*\n * Write at most 'len' characters",
        "\tint fd = ((mbedtls_net_context *)ctx)->fd;\n"
        "\tif (fd < 0) return MBEDTLS_ERR_NET_INVALID_CONTEXT;\n"
        "\tstruct pollfd descriptor;\n"
        "\tdescriptor.fd = fd;\n\tdescriptor.events = POLLIN;\n\tdescriptor.revents = 0;\n"
        "\tconst bool finite_timeout = timeout != 0;\n"
        "\tuint64_t start_usec = 0;\n"
        "\tif (finite_timeout) {\n"
        "\t\tstruct timespec start_time;\n"
        "\t\tif (clock_gettime(CLOCK_MONOTONIC, &start_time) != 0) return MBEDTLS_ERR_NET_RECV_FAILED;\n"
        "\t\tstart_usec = xbox360_timespec_to_usec(start_time.tv_sec, start_time.tv_nsec);\n\t}\n"
        "\tint ret;\n"
        "\tfor (;;) {\n"
        "\t\tint wait_ms = -1;\n"
        "\t\tif (finite_timeout) {\n"
        "\t\t\tstruct timespec now;\n"
        "\t\t\tif (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return MBEDTLS_ERR_NET_RECV_FAILED;\n"
        "\t\t\twait_ms = xbox360_poll_timeout_remaining_ms(start_usec, timeout, 0,\n"
        "\t\t\t\txbox360_timespec_to_usec(now.tv_sec, now.tv_nsec));\n"
        "\t\t\tif (wait_ms == 0) return MBEDTLS_ERR_SSL_TIMEOUT;\n\t\t}\n"
        "\t\tret = poll(&descriptor, 1, wait_ms);\n"
        "\t\tif (ret < 0) {\n"
        "\t\t\tif (errno == EINTR) return MBEDTLS_ERR_SSL_WANT_READ;\n"
        "\t\t\treturn MBEDTLS_ERR_NET_RECV_FAILED;\n\t\t}\n"
        "\t\tif (ret == 0 && finite_timeout) {\n"
        "\t\t\tstruct timespec now;\n"
        "\t\t\tif (clock_gettime(CLOCK_MONOTONIC, &now) != 0) return MBEDTLS_ERR_NET_RECV_FAILED;\n"
        "\t\t\tif (xbox360_poll_timeout_remaining_ms(start_usec, timeout, 0,\n"
        "\t\t\t\t\txbox360_timespec_to_usec(now.tv_sec, now.tv_nsec)) > 0) continue;\n\t\t}\n"
        "\t\tbreak;\n\t}\n"
        "\tif (ret == 0) return MBEDTLS_ERR_SSL_TIMEOUT;\n"
        "\tif (descriptor.revents & (POLLERR | POLLNVAL)) return MBEDTLS_ERR_NET_RECV_FAILED;\n"
        "\tif (!(descriptor.revents & (POLLIN | POLLHUP))) return MBEDTLS_ERR_NET_RECV_FAILED;\n"
        "\treturn mbedtls_net_recv(ctx, buf, len);"
    )

    # xsdk is IPv4-only and does not declare sockaddr_in6. Reject a peer with
    # any other address family instead of compiling Mbed TLS's IPv6 branch.
    replace_once(
        mbedtls_net_sockets,
        """        } else {
            struct sockaddr_in6 *addr6 = (struct sockaddr_in6 *) &client_addr;
            *ip_len = sizeof(addr6->sin6_addr.s6_addr);

            if (buf_size < *ip_len) {
                return MBEDTLS_ERR_NET_BUFFER_TOO_SMALL;
            }

            memcpy(client_ip, &addr6->sin6_addr.s6_addr, *ip_len);
        }""",
        """        } else {
#ifdef XBOX360_ENABLED
            return MBEDTLS_ERR_NET_ACCEPT_FAILED;
#else
            struct sockaddr_in6 *addr6 = (struct sockaddr_in6 *) &client_addr;
            *ip_len = sizeof(addr6->sin6_addr.s6_addr);

            if (buf_size < *ip_len) {
                return MBEDTLS_ERR_NET_BUFFER_TOO_SMALL;
            }

            memcpy(client_ip, &addr6->sin6_addr.s6_addr, *ip_len);
#endif
        }"""
    )

    # FATX names are limited to 42 characters. Godot's optional backup-save
    # suffix must fit too; otherwise write a valid final filename directly.
    replace_once(
        file_access,
        '#include "file_access_unix.h"',
        '#include "file_access_unix.h"\n#ifdef XBOX360_ENABLED\n#include "platform/xbox360/fatx_path_helpers.h"\n#endif'
    )
    replace_once(
        file_access,
        "\tpath = fix_path(p_path);\n",
        "\tpath = fix_path(p_path);\n#ifdef XBOX360_ENABLED\n\tif (!xbox360_fatx_path_supported(path.utf8().get_data())) {\n\t\tlast_error = ERR_FILE_BAD_PATH;\n\t\treturn last_error;\n\t}\n#endif\n"
    )
    # xsdk may reject the complete resolved path even when every FATX
    # component is valid. Preserve Godot's bad-path result for those resolver
    # failures instead of collapsing them into the generic open error.
    replace_once(
        file_access,
        """\t\tswitch (errno) {
\t\t\tcase ENOENT: {
\t\t\t\tlast_error = ERR_FILE_NOT_FOUND;
\t\t\t} break;
\t\t\tdefault: {
\t\t\t\tlast_error = ERR_FILE_CANT_OPEN;
\t\t\t} break;
\t\t}""",
        """\t\tswitch (errno) {
\t\t\tcase ENOENT: {
\t\t\t\tlast_error = ERR_FILE_NOT_FOUND;
\t\t\t} break;
#ifdef XBOX360_ENABLED
\t\t\tcase ENAMETOOLONG:
\t\t\tcase EILSEQ: {
\t\t\t\tlast_error = ERR_FILE_BAD_PATH;
\t\t\t} break;
#endif
\t\t\tdefault: {
\t\t\t\tlast_error = ERR_FILE_CANT_OPEN;
\t\t\t} break;
\t\t}""",
    )

    replace_once(
        file_access,
        """\tif (is_backup_save_enabled() && (p_mode_flags & WRITE) && !(p_mode_flags & READ)) {
\t\tsave_path = path;
\t\tpath = path + ".tmp";
\t}""",
        """\tif (is_backup_save_enabled() && (p_mode_flags & WRITE) && !(p_mode_flags & READ)) {
#ifdef XBOX360_ENABLED
\t\tif (xbox360_fatx_backup_path_fits(path.utf8().get_data())) {
#endif
\t\t\tsave_path = path;
\t\t\tpath = path + ".tmp";
#ifdef XBOX360_ENABLED
\t\t} else {
\t\t\tprint_verbose("Xbox 360: FATX filename limit prevents the .tmp backup path; writing directly.");
\t\t}
#endif
\t}
        """,
    )

    # xsdk's BSD socket API is IPv4-only. Reuse Godot's POSIX socket facade,
    # but compile out its IPv6 and ioctl dependencies instead of advertising
    # unsupported address families or unresolved libc symbols.
    replace_once(
        net_socket,
        "#include <sys/ioctl.h>",
        "#ifndef XBOX360_ENABLED\n#include <sys/ioctl.h>\n#endif"
    )
    # XAM's SO_ERROR only reports EIO after select has marked the socket in its error set.
    # Godot's POSIX poll path otherwise reads stale errno when it sees POLLERR.
    replace_once(
        net_socket,
        "\tif (ret < 0 || pfd.revents & POLLERR) {\n\t\t_get_socket_error();",
        "\tif (ret < 0 || pfd.revents & (POLLERR | POLLNVAL)) {\n"
        "#ifdef XBOX360_ENABLED\n"
        "\t\tif (pfd.revents & POLLNVAL) errno = EBADF;\n"
        "\t\telse if (pfd.revents & POLLERR) {\n"
        "\t\t\tint socket_error = 0;\n"
        "\t\t\tsocklen_t error_length = sizeof(socket_error);\n"
        "\t\t\tif (getsockopt(_sock, SOL_SOCKET, SO_ERROR, &socket_error, &error_length) == 0) errno = socket_error;\n"
        "\t\t}\n"
        "#endif\n"
        "\t\tif (pfd.revents & POLLNVAL) errno = EBADF;\n"
        "\t\telse _get_socket_error();"
    )
    replace_once(
        net_socket,
        "#define SOCK_IOCTL ioctl",
        "#ifndef XBOX360_ENABLED\n#define SOCK_IOCTL ioctl\n#else\n#define SOCK_IOCTL(...) (-1)\n#endif"
    )
    wrap_function(
        net_socket,
        "size_t NetSocketPosix::_set_addr_storage(",
        "void NetSocketPosix::_set_ip_port(",
        "\tmemset(p_addr, 0, sizeof(struct sockaddr_storage));\n"
        "\tif (p_ip_type != IP::TYPE_IPV4 && p_ip_type != IP::TYPE_ANY) return 0;\n"
        "\tif (!p_ip.is_wildcard() && !p_ip.is_ipv4()) return 0;\n"
        "\tstruct sockaddr_in *addr4 = (struct sockaddr_in *)p_addr;\n"
        "\taddr4->sin_family = AF_INET;\n"
        "\taddr4->sin_port = htons(p_port);\n"
        "\tif (p_ip.is_valid()) memcpy(&addr4->sin_addr.s_addr, p_ip.get_ipv4(), 4);\n"
        "\telse addr4->sin_addr.s_addr = INADDR_ANY;\n"
        "\treturn sizeof(sockaddr_in);"
    )
    wrap_function(
        net_socket,
        "void NetSocketPosix::_set_ip_port(",
        "NetSocket *NetSocketPosix::_create_func(",
        "\tif (p_addr->ss_family != AF_INET) {\n"
        "\t\tERR_PRINT(\"Xbox 360 socket returned a non-IPv4 address.\");\n"
        "\t\tr_ip = IP_Address();\n"
        "\t\tr_port = 0;\n"
        "\t\treturn;\n"
        "\t}\n"
        "\tstruct sockaddr_in *addr4 = (struct sockaddr_in *)p_addr;\n"
        "\tr_ip.set_ipv4((uint8_t *)&addr4->sin_addr.s_addr);\n"
        "\tr_port = ntohs(addr4->sin_port);"
    )
    wrap_function(
        net_socket,
        "_FORCE_INLINE_ Error NetSocketPosix::_change_multicast_group(",
        "void NetSocketPosix::_set_socket(",
        "\t(void)p_ip;\n\t(void)p_if_name;\n\t(void)p_add;\n\treturn ERR_UNAVAILABLE;"
    )
    wrap_function(
        net_socket,
        "bool NetSocketPosix::_can_use_ip(",
        "_FORCE_INLINE_ Error NetSocketPosix::_change_multicast_group(",
        "\tif (p_for_bind && !(p_ip.is_valid() || p_ip.is_wildcard())) return false;\n"
        "\tif (!p_for_bind && !p_ip.is_valid()) return false;\n"
        "\treturn p_ip.is_ipv4() || p_ip.is_wildcard();"
    )
    wrap_function(
        net_socket,
        "Error NetSocketPosix::open(",
        "void NetSocketPosix::close(",
        "\tERR_FAIL_COND_V(is_open(), ERR_ALREADY_IN_USE);\n"
        "\tERR_FAIL_COND_V(ip_type > IP::TYPE_ANY || ip_type < IP::TYPE_NONE, ERR_INVALID_PARAMETER);\n"
        "\tERR_FAIL_COND_V(ip_type == IP::TYPE_IPV6 || ip_type == IP::TYPE_NONE, ERR_UNAVAILABLE);\n"
        "\t// XSDK only exposes IPv4 sockets; TYPE_ANY is therefore IPv4-only.\n"
        "\tip_type = IP::TYPE_IPV4;\n"
        "\tconst int protocol = p_sock_type == TYPE_TCP ? IPPROTO_TCP : IPPROTO_UDP;\n"
        "\tconst int type = p_sock_type == TYPE_TCP ? SOCK_STREAM : SOCK_DGRAM;\n"
        "\t_sock = socket(AF_INET, type, protocol);\n"
        "\tERR_FAIL_COND_V(_sock == SOCK_EMPTY, FAILED);\n"
        "\t_ip_type = IP::TYPE_IPV4;\n"
        "\tif (protocol == IPPROTO_UDP) set_broadcasting_enabled(false);\n"
        "\t_is_stream = p_sock_type == TYPE_TCP;\n"
        "\t_set_close_exec_enabled(true);\n"
        "\treturn OK;"
    )
    wrap_function(
        net_socket,
        "Error NetSocketPosix::recvfrom(",
        "Error NetSocketPosix::send(",
        "\tERR_FAIL_COND_V(!is_open(), ERR_UNCONFIGURED);\n"
        "\tstruct sockaddr_in from;\n\tmemset(&from, 0, sizeof(from));\n"
        "\tsocklen_t len = sizeof(from);\n"
        "\tr_read = ::recvfrom(_sock, SOCK_BUF(p_buffer), p_len, p_peek ? MSG_PEEK : 0, (struct sockaddr *)&from, &len);\n"
        "\tif (r_read < 0) {\n"
        "\t\tNetError err = _get_socket_error();\n"
        "\t\tif (err == ERR_NET_WOULD_BLOCK) return ERR_BUSY;\n"
        "\t\tif (err == ERR_NET_BUFFER_TOO_SMALL) return ERR_OUT_OF_MEMORY;\n"
        "\t\treturn FAILED;\n\t}\n"
        "\tif (from.sin_family != AF_INET) return FAILED;\n"
        "\tr_ip.set_ipv4((uint8_t *)&from.sin_addr);\n"
        "\tr_port = ntohs(from.sin_port);\n"
        "\treturn OK;"
    )
    wrap_function(
        net_socket,
        "Error NetSocketPosix::sendto(",
        "Error NetSocketPosix::set_broadcasting_enabled(",
        "\tr_sent = 0;\n"
        "\tERR_FAIL_COND_V(!is_open(), ERR_UNCONFIGURED);\n"
        "\tERR_FAIL_COND_V(!_can_use_ip(p_ip, false), ERR_INVALID_PARAMETER);\n"
        "\tstruct sockaddr_storage addr;\n"
        "\tsize_t addr_size = _set_addr_storage(&addr, p_ip, p_port, _ip_type);\n"
        "\tERR_FAIL_COND_V(addr_size == 0, ERR_INVALID_PARAMETER);\n"
        "\tr_sent = ::sendto(_sock, SOCK_CBUF(p_buffer), p_len, 0, (struct sockaddr *)&addr, addr_size);\n"
        "\tif (r_sent < 0) {\n"
        "\t\tNetError err = _get_socket_error();\n"
        "\t\tif (err == ERR_NET_WOULD_BLOCK) return ERR_BUSY;\n"
        "\t\tif (err == ERR_NET_BUFFER_TOO_SMALL) return ERR_OUT_OF_MEMORY;\n"
        "\t\treturn FAILED;\n\t}\n"
        "\treturn OK;"
    )

    wrap_function(
        net_socket,
        "void NetSocketPosix::set_ipv6_only_enabled(",
        "void NetSocketPosix::set_tcp_no_delay_enabled(",
        "\t(void)p_enabled;\n"
        "\t// No-op: Xbox sockets are created as IPv4 only."
    )
    wrap_function(
        net_socket,
        "void NetSocketPosix::set_reuse_port_enabled(bool p_enabled)",
        "bool NetSocketPosix::is_open() const",
        "\tERR_FAIL_COND(!is_open());\n"
        "\t(void)p_enabled;\n"
        "\tstatic bool warned = false;\n"
        "\tif (!__atomic_exchange_n(&warned, true, __ATOMIC_RELAXED)) {\n"
        "\t\tprint_verbose(\"SO_REUSEPORT is unsupported on Xbox 360; request ignored.\");\n"
        "\t}"
    )

    wrap_function(
        net_socket,
        "int NetSocketPosix::get_available_bytes() const",
        "Ref<NetSocket> NetSocketPosix::accept(",
        "\tERR_FAIL_COND_V(!is_open(), -1);\n"
        "\t// xsdk does not expose FIONREAD/ioctl; callers must use recv/poll.\n"
        "\treturn -1;"
    )

    wrap_function(
        ip_unix,
        "static IP_Address _sockaddr2ip(",
        "void IP_Unix::_resolve_hostname(",
        "\tIP_Address ip;\n"
        "\tif (p_addr && p_addr->sa_family == AF_INET) {\n"
        "\t\tstruct sockaddr_in *addr = (struct sockaddr_in *)p_addr;\n"
        "\t\tip.set_ipv4((uint8_t *)&addr->sin_addr);\n"
        "\t}\n"
        "\treturn ip;"
    )
    wrap_function(
        ip_unix,
        "void IP_Unix::_resolve_hostname(",
        "#if defined(WINDOWS_ENABLED)",
        "\tif (p_type != TYPE_IPV4 && p_type != TYPE_ANY) return; // xsdk DNS resolves IPv4 only.\n"
        "\tstruct addrinfo hints;\n\tstruct addrinfo *result = nullptr;\n"
        "\tmemset(&hints, 0, sizeof(hints));\n\thints.ai_family = AF_INET;\n"
        "\tconst int error = getaddrinfo(p_hostname.utf8().get_data(), nullptr, &hints, &result);\n"
        "\tif (error != 0 || !result) { if (result) freeaddrinfo(result); return; }\n"
        "\tfor (struct addrinfo *entry = result; entry; entry = entry->ai_next) {\n"
        "\t\tif (!entry->ai_addr || entry->ai_family != AF_INET) continue;\n"
        "\t\tIP_Address ip = _sockaddr2ip(entry->ai_addr);\n"
        "\t\tif (ip.is_valid() && !r_addresses.find(ip)) r_addresses.push_back(ip);\n"
        "\t}\n\tfreeaddrinfo(result);"
    )
    ip_text = ip_unix.read_text(encoding="utf-8")
    old_family_check = "family != AF_INET && family != AF_INET6"
    if old_family_check in ip_text:
        ip_text = ip_text.replace(old_family_check, "family != AF_INET")
    elif "family != AF_INET" not in ip_text:
        raise RuntimeError("Expected IPv4/IPv6 interface family check in " + str(ip_unix))
    old_index = "String::num_uint64(if_nametoindex(ifa->ifa_name))"
    if old_index in ip_text:
        ip_text = ip_text.replace(old_index, "String::num_uint64(1)")
    elif "String::num_uint64(1)" not in ip_text:
        raise RuntimeError("Expected interface-index lookup in " + str(ip_unix))
    ip_unix.write_text(ip_text, encoding="utf-8")

    return 0

def main():
    if len(sys.argv) != 2:
        print("Usage: patch_godot_xbox360.py <godot-source>", file=sys.stderr)
        return 2
    root = Path(sys.argv[1]).resolve()
    paths = REQUIRED_SOURCE_PATHS + [path for path in HOST_SOURCE_PATHS if (root / path).is_file()]
    result = apply_transaction(root, paths, _patch_tree)
    if result == 0:
        print("Applied Godot 3.5.3 Xbox 360 Unix compatibility patch.")
    return result

if __name__ == "__main__":
    raise SystemExit(main())
