#!/usr/bin/env python3
"""Apply the pinned Godot 3.5.3 xsdk compatibility changes."""
from pathlib import Path
import re
import sys

def replace_once(path, old, new):
    text = path.read_text(encoding="utf-8")
    if new in text:
        return
    if old not in text:
        raise RuntimeError("Expected Godot 3.5.3 source fragment not found: " + str(path))
    path.write_text(text.replace(old, new, 1), encoding="utf-8")

def wrap_function(path, signature, next_signature, stub):
    text = path.read_text(encoding="utf-8")
    start = text.find(signature)
    if start < 0:
        raise RuntimeError("Function not found in pinned source: " + signature)
    end = text.find(next_signature, start)
    if end < 0:
        raise RuntimeError("Function boundary not found after: " + signature)
    block = text[start:end]
    if "#ifdef XBOX360_ENABLED" in block:
        return
    brace = block.find("{")
    close = block.rfind("}")
    if brace < 0 or close < brace:
        raise RuntimeError("Malformed function body: " + signature)
    body = block[brace + 1:close]
    wrapped = block[:brace + 1] + "\n#ifdef XBOX360_ENABLED\n" + stub + "\n#else\n" + body + "\n#endif\n}\n\n"
    path.write_text(text[:start] + wrapped + text[end:], encoding="utf-8")

def main():
    if len(sys.argv) != 2:
        print("Usage: patch_godot_xbox360.py <godot-source>", file=sys.stderr)
        return 2
    root = Path(sys.argv[1]).resolve()
    drivers_scsub = root / "drivers/SCsub"
    unix_scsub = root / "drivers/unix/SCsub"
    os_unix = root / "drivers/unix/os_unix.cpp"
    if not (root / "SConstruct").is_file() or not drivers_scsub.is_file() or not unix_scsub.is_file() or not os_unix.is_file():
        print("Not a compatible Godot source tree.", file=sys.stderr)
        return 2

    replace_once(
        drivers_scsub,
        'if env["platform"] != "server":',
        'if env["platform"] not in ["server", "xbox360"]:',
    )
    replace_once(
        unix_scsub,
        'env.add_source_files(env.drivers_sources, "*.cpp")',
        '''if env["platform"] == "xbox360":
\t# xsdk is an offline title environment: omit POSIX networking and syslog sources.
\t# OS_Unix remains for filesystem, clock and thread services; title logging uses xsdk_log.
\tenv.add_source_files(env.drivers_sources, [
\t\t"dir_access_unix.cpp",
\t\t"file_access_unix.cpp",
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
    print("Applied Godot 3.5.3 Xbox 360 Unix compatibility patch.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
