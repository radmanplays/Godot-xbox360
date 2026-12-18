#!/usr/bin/env python3
"""Apply the small Godot 3.5.3 Unix-driver adaptations required by xsdk."""
from pathlib import Path
import sys

def replace_once(path: Path, old: str, new: str) -> None:
    text = path.read_text(encoding="utf-8")
    if new in text:
        return
    if old not in text:
        raise RuntimeError(f"Expected Godot 3.5.3 source fragment not found: {path}")
    path.write_text(text.replace(old, new, 1), encoding="utf-8")

def main() -> int:
    if len(sys.argv) != 2:
        print("Usage: patch_godot_xbox360.py <godot-source>", file=sys.stderr)
        return 2
    root = Path(sys.argv[1]).resolve()
    unix_scsub = root / "drivers/unix/SCsub"
    os_unix = root / "drivers/unix/os_unix.cpp"
    if not (root / "SConstruct").is_file() or not unix_scsub.is_file() or not os_unix.is_file():
        print("Not a compatible Godot source tree.", file=sys.stderr)
        return 2

    replace_once(
        unix_scsub,
        'env.add_source_files(env.drivers_sources, "*.cpp")',
        '''if env["platform"] == "xbox360":
\t# xsdk is an offline title environment: omit POSIX networking sources.
\t# OS_Unix remains for filesystem, clock and thread services.
\tenv.add_source_files(env.drivers_sources, [
\t\t"dir_access_unix.cpp",
\t\t"file_access_unix.cpp",
\t\t"os_unix.cpp",
\t\t"syslog_logger.cpp",
\t\t"thread_posix.cpp",
\t])
else:
\tenv.add_source_files(env.drivers_sources, "*.cpp")'''
    )

    replace_once(
        os_unix,
        '#include <dlfcn.h>',
        '#ifndef XBOX360_ENABLED\n#include <dlfcn.h>\n#endif'
    )
    replace_once(
        os_unix,
        '''void OS_Unix::finalize_core() {
\tNetSocketPosix::cleanup();
}''',
        '''void OS_Unix::finalize_core() {
#ifndef NO_NETWORK
\tNetSocketPosix::cleanup();
#endif
}'''
    )
    replace_once(
        os_unix,
        '''Error OS_Unix::open_dynamic_library(const String p_path, void *&p_library_handle, bool p_also_set_library_path) {
\tString path = p_path;''',
        '''Error OS_Unix::open_dynamic_library(const String p_path, void *&p_library_handle, bool p_also_set_library_path) {
#ifdef XBOX360_ENABLED
\t(void)p_path;
\t(void)p_also_set_library_path;
\tp_library_handle = nullptr;
\treturn ERR_UNAVAILABLE;
#else
\tString path = p_path;'''
    )
    replace_once(
        os_unix,
        '''\treturn OK;
}

Error OS_Unix::close_dynamic_library(void *p_library_handle) {''',
        '''\treturn OK;
#endif
}

Error OS_Unix::close_dynamic_library(void *p_library_handle) {
#ifdef XBOX360_ENABLED
\t(void)p_library_handle;
\treturn ERR_UNAVAILABLE;
#else'''
    )
    replace_once(
        os_unix,
        '''\treturn OK;
}

Error OS_Unix::get_dynamic_library_symbol_handle(void *p_library_handle, const String p_name, void *&p_symbol_handle, bool p_optional) {''',
        '''\treturn OK;
#endif
}

Error OS_Unix::get_dynamic_library_symbol_handle(void *p_library_handle, const String p_name, void *&p_symbol_handle, bool p_optional) {
#ifdef XBOX360_ENABLED
\t(void)p_library_handle;
\t(void)p_name;
\t(void)p_optional;
\tp_symbol_handle = nullptr;
\treturn ERR_UNAVAILABLE;
#else'''
    )
    replace_once(
        os_unix,
        '''\treturn OK;
}

Error OS_Unix::set_cwd(const String &p_cwd) {''',
        '''\treturn OK;
#endif
}

Error OS_Unix::set_cwd(const String &p_cwd) {'''
    )
    print("Applied Godot 3.5.3 Xbox 360 Unix compatibility patch.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
