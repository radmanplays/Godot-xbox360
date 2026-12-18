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
    net_socket = root / "drivers/unix/net_socket_posix.cpp"
    ip_unix = root / "drivers/unix/ip_unix.cpp"
    file_access = root / "drivers/unix/file_access_unix.cpp"
    dir_access = root / "drivers/unix/dir_access_unix.cpp"
    mbedtls_entropy_poll = root / "thirdparty/mbedtls/library/entropy_poll.c"
    mbedtls_net_sockets = root / "thirdparty/mbedtls/library/net_sockets.c"
    required_sources = [root / "SConstruct", drivers_scsub, unix_scsub, os_unix, net_socket, ip_unix, file_access, dir_access, mbedtls_entropy_poll, mbedtls_net_sockets]
    missing_sources = [str(path.relative_to(root)) for path in required_sources if not path.is_file()]
    if missing_sources:
        print("Not a compatible Godot source tree; missing: " + ", ".join(missing_sources), file=sys.stderr)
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
    replace_once(
        mbedtls_entropy_poll,
        """int mbedtls_platform_entropy_poll(void *data,
                                  unsigned char *output, size_t len, size_t *olen)
{
    FILE *file;
    size_t read_len;
    int ret = MBEDTLS_ERR_ERROR_CORRUPTION_DETECTED;
    ((void) data);

#if defined(HAVE_GETRANDOM)
    ret = getrandom_wrapper(output, len, 0);
    if (ret >= 0) {
        *olen = ret;
        return 0;
    } else if (errno != ENOSYS) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    /* Fall through if the system call isn't known. */
#else
    ((void) ret);
#endif /* HAVE_GETRANDOM */

#if defined(HAVE_SYSCTL_ARND)
    ((void) file);
    ((void) read_len);
    if (sysctl_arnd_wrapper(output, len) == -1) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    *olen = len;
    return 0;
#else

    *olen = 0;

    file = fopen("/dev/urandom", "rb");
    if (file == NULL) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }

    read_len = fread(output, 1, len, file);
    if (read_len != len) {
        fclose(file);
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }

    fclose(file);
    *olen = len;

    return 0;
#endif /* HAVE_SYSCTL_ARND */
}""",
        """int mbedtls_platform_entropy_poll(void *data,
                                  unsigned char *output, size_t len, size_t *olen)
{
#if defined(XBOX360_ENABLED)
    ((void) data);
    *olen = 0;
    if (xbox360_mbedtls_entropy_fill(output, len, getentropy) != 0) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    *olen = len;
    return 0;
#else
    FILE *file;
    size_t read_len;
    int ret = MBEDTLS_ERR_ERROR_CORRUPTION_DETECTED;
    ((void) data);

#if defined(HAVE_GETRANDOM)
    ret = getrandom_wrapper(output, len, 0);
    if (ret >= 0) {
        *olen = ret;
        return 0;
    } else if (errno != ENOSYS) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    /* Fall through if the system call isn't known. */
#else
    ((void) ret);
#endif /* HAVE_GETRANDOM */

#if defined(HAVE_SYSCTL_ARND)
    ((void) file);
    ((void) read_len);
    if (sysctl_arnd_wrapper(output, len) == -1) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    *olen = len;
    return 0;
#else
    *olen = 0;
    file = fopen("/dev/urandom", "rb");
    if (file == NULL) {
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    read_len = fread(output, 1, len, file);
    if (read_len != len) {
        fclose(file);
        return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    }
    fclose(file);
    *olen = len;
    return 0;
#endif /* HAVE_SYSCTL_ARND */
#endif /* XBOX360_ENABLED */
}"""
    )


    # PowerPC xsdk is POSIX-compatible but may not define GCC's generic Unix
    # compiler macros. Allow the Xbox platform explicitly in Mbed TLS guards.
    for mbedtls_source in [mbedtls_entropy_poll, mbedtls_net_sockets]:
        replace_once(
            mbedtls_source,
            """#if !defined(unix) && !defined(__unix__) && !defined(__unix) && \\
    !defined(__APPLE__) && !defined(_WIN32) && !defined(__QNXNTO__) && \\
    !defined(__HAIKU__) && !defined(__midipix__)""",
            """#if !defined(XBOX360_ENABLED) && !defined(unix) && !defined(__unix__) && !defined(__unix) && \\
    !defined(__APPLE__) && !defined(_WIN32) && !defined(__QNXNTO__) && \\
    !defined(__HAIKU__) && !defined(__midipix__)"""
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
    replace_once(
        net_socket,
        "#include <netinet/tcp.h>",
        "#include <netinet/tcp.h>\n#ifdef XBOX360_ENABLED\n#ifndef SO_REUSEPORT\n#define SO_REUSEPORT SO_REUSEADDR\n#endif\n#endif"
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
        "void NetSocketPosix::set_ipv6_only_enabled(",
        "void NetSocketPosix::set_tcp_no_delay_enabled(",
        "\t(void)p_enabled;\n"
        "\t// No-op: Xbox sockets are created as IPv4 only."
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
        "\tif (p_type == TYPE_IPV6) return; // xsdk DNS resolves IPv4 only.\n"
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

    print("Applied Godot 3.5.3 Xbox 360 Unix compatibility patch.")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
