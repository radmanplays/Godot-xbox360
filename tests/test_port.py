#!/usr/bin/env python3
"""Host-side static checks for the Godot/XSDK port scaffolding."""
from pathlib import Path
import os
import ast
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
PORT = ROOT / "godot-port/platform/xbox360"


def write_mock_network_sources(source):
    (source / "drivers/unix/net_socket_posix.cpp").write_text("""#include <sys/ioctl.h>
#include <netinet/tcp.h>
#define SOCK_IOCTL ioctl
size_t NetSocketPosix::_set_addr_storage(struct sockaddr_storage *p_addr, const IP_Address &p_ip, uint16_t p_port, IP::Type p_ip_type) { return 0; }
void NetSocketPosix::_set_ip_port(struct sockaddr_storage *p_addr, IP_Address &r_ip, uint16_t &r_port) {}
NetSocket *NetSocketPosix::_create_func() { return nullptr; }
bool NetSocketPosix::_can_use_ip(const IP_Address &p_ip, const bool p_for_bind) const { return true; }
_FORCE_INLINE_ Error NetSocketPosix::_change_multicast_group(IP_Address p_ip, String p_if_name, bool p_add) { return OK; }
void NetSocketPosix::_set_socket(SOCKET_TYPE p_sock, IP::Type p_ip_type, bool p_is_stream) {}
Error NetSocketPosix::open(Type p_sock_type, IP::Type &ip_type) { return OK; }
void NetSocketPosix::close() {}
Error NetSocketPosix::recvfrom(uint8_t *p_buffer, int p_len, int &r_read, IP_Address &r_ip, uint16_t &r_port, bool p_peek) { return OK; }
Error NetSocketPosix::send(const uint8_t *p_buffer, int p_len, int &r_sent) { return OK; }
Error NetSocketPosix::sendto(const uint8_t *p_buffer, int p_len, int &r_sent, IP_Address p_ip, uint16_t p_port) {
	struct sockaddr_storage addr;
	size_t addr_size = _set_addr_storage(&addr, p_ip, p_port, _ip_type);
	r_sent = ::sendto(_sock, SOCK_CBUF(p_buffer), p_len, 0, (struct sockaddr *)&addr, addr_size);
	return OK;
}
Error NetSocketPosix::set_broadcasting_enabled(bool p_enabled) { return OK; }
void NetSocketPosix::set_ipv6_only_enabled(bool p_enabled) {}
void NetSocketPosix::set_reuse_port_enabled(bool p_enabled) {}
bool NetSocketPosix::is_open() const { return false; }
void NetSocketPosix::set_tcp_no_delay_enabled(bool p_enabled) {}
int NetSocketPosix::get_available_bytes() const { return 0; }
Error NetSocketPosix::poll(PollType p_type, int p_timeout) const {
	if (ret < 0 || pfd.revents & POLLERR) {
		_get_socket_error();
		print_verbose("Error when polling socket.");
		return FAILED;
	}
	return OK;
}
Ref<NetSocket> NetSocketPosix::accept(IP_Address &r_ip, uint16_t &r_port) { return Ref<NetSocket>(); }
""", encoding="utf-8")
    (source / "drivers/unix/ip_unix.cpp").write_text("""static IP_Address _sockaddr2ip(struct sockaddr *p_addr) {
	IP_Address ip;

	if (p_addr->sa_family == AF_INET) {
		struct sockaddr_in *addr = (struct sockaddr_in *)p_addr;
		ip.set_ipv4((uint8_t *)&(addr->sin_addr));
	} else if (p_addr->sa_family == AF_INET6) {
		struct sockaddr_in6 *addr6 = (struct sockaddr_in6 *)p_addr;
		ip.set_ipv6(addr6->sin6_addr.s6_addr);
	};

	return ip;
};
void IP_Unix::_resolve_hostname(List<IP_Address> &r_addresses, const String &p_hostname, Type p_type) const {
	struct addrinfo hints;
	return;
}
#if defined(WINDOWS_ENABLED)
#endif
void IP_Unix::get_local_interfaces(Map<String, Interface_Info> *r_interfaces) const {
	family = ifa->ifa_addr->sa_family;
	if (family != AF_INET && family != AF_INET6) { continue; }
	info.index = String::num_uint64(if_nametoindex(ifa->ifa_name));
}
""", encoding="utf-8")


def write_mock_embree_sources(source):
    bezier = source / "thirdparty/embree/kernels/subdiv/bezier_curve.h"
    bezier.parent.mkdir(parents=True, exist_ok=True)
    bezier.write_text(
        'return cout << "QuadraticBezierCurve ( (" << a.u.lower << ", " << a.u.upper << "), " << a.v0 << ", " << a.v1 << ", " << a.v2 << ")";\\n',
        encoding="utf-8",
    )
    pointi = source / "thirdparty/embree/kernels/geometry/pointi.h"
    pointi.parent.mkdir(parents=True, exist_ok=True)
    pointi.write_text(
        'friend __forceinline embree_ostream operator<<(embree_ostream cout, const PointMi& line)\\n'
        '    {\\n'
        '      return cout << "Line" << M << "i {" << line.v0 << ", " << line.geomID() << ", " << line.primID() << "}";\\n'
        '    }\\n',
        encoding="utf-8",
    )


def write_mock_filesystem_sources(source):
    (source / "drivers/unix/file_access_unix.cpp").write_text(
        '#include "file_access_unix.h"\n'
        'Error FileAccessUnix::_open(const String &p_path, int p_mode_flags) {\n'
        '\tpath = fix_path(p_path);\n'
        '\tif (f == nullptr) {\n'
        '\t\tswitch (errno) {\n'
        '\t\t\tcase ENOENT: {\n'
        '\t\t\t\tlast_error = ERR_FILE_NOT_FOUND;\n'
        '\t\t\t} break;\n'
        '\t\t\tdefault: {\n'
        '\t\t\t\tlast_error = ERR_FILE_CANT_OPEN;\n'
        '\t\t\t} break;\n'
        '\t\t}\n'
        '\t\treturn last_error;\n'
        '\t}\n'
        '\tif (is_backup_save_enabled() && (p_mode_flags & WRITE) && !(p_mode_flags & READ)) {\n'
        '\t\tsave_path = path;\n'
        '\t\tpath = path + ".tmp";\n'
        '\t}\n'
        '}\n',
        encoding="utf-8",
    )
    (source / "drivers/unix/dir_access_unix.cpp").write_text(
        '#include "dir_access_unix.h"\n'
        'String DirAccessUnix::get_next() {\n'
        '\tdirent *entry = readdir(dir_stream);\n'
        '\tif (entry == nullptr) { list_dir_end(); return ""; }\n'
        '\treturn fix_unicode_name(entry->d_name);\n'
        '}\n'
        'String DirAccessUnix::get_current_dir() {\n'
        '\tString base = _get_root_path();\n'
        '\tif (base != "") {\n'
        '\t\tString bd = current_dir.replace_first(base, "");\n'
        '\t\tif (bd.begins_with(\"/\") || bd.begins_with(\"\\\\\")) {\n'
        '\t\t\treturn _get_root_string() + bd.substr(1, bd.length());\n'
        '\t\t} else {\n'
        '\t\t\treturn _get_root_string() + bd;\n'
        '\t\t}\n'
        '\t}\n'
        '\treturn current_dir;\n'
        '}\n'
        'Error DirAccessUnix::make_dir(String p_dir) {\n'
        '\tbool success = (mkdir(p_dir.utf8().get_data(), 0777) == 0);\n'
        '\tint err = errno;\n\n'
        '\tif (success) {\n'
        '\t\treturn OK;\n'
        '\t};\n'
        '\tif (err == EEXIST) { return ERR_ALREADY_EXISTS; }\n'
        '\treturn ERR_CANT_CREATE;\n'
        '}\n'
        'Error DirAccessUnix::change_dir(String p_dir) {\n'
        '\tbool worked = (chdir(try_dir.utf8().get_data()) == 0); // we can only give this utf8\n'
        '\tif (!worked) {\n'
        '\t\treturn ERR_INVALID_PARAMETER;\n'
        '\t}\n'
        '\tString base = _get_root_path();\n'
        '\tif (base != String() && !try_dir.begins_with(base)) {\n'
        '\t\tString new_dir;\n'
        '\t\tgetcwd(real_current_dir_name, 2048);\n'
        '\t\tnew_dir.parse_utf8(real_current_dir_name);\n'
        '\t\tif (!new_dir.begins_with(base)) {\n'
        '\t\t\ttry_dir = current_dir;\n'
        '\t\t}\n'
        '\t}\n'
        '\tcurrent_dir = try_dir;\n'
        '}\n'
        'Error DirAccessUnix::rename(String p_path, String p_new_path) {\n'
        '\treturn ::rename(p_path.utf8().get_data(), p_new_path.utf8().get_data()) == 0 ? OK : FAILED;\n'
        '}\n'
        'Error DirAccessUnix::remove(String p_path) {\n'
        '\tstruct stat flags;\n'
        '\tif ((stat(p_path.utf8().get_data(), &flags) != 0)) {\n'
        '\t\treturn FAILED;\n'
        '\t}\n'
        '\tif (S_ISDIR(flags.st_mode)) {\n'
        '\t\treturn ::rmdir(p_path.utf8().get_data()) == 0 ? OK : FAILED;\n'
        '\t} else {\n'
        '\t\treturn ::unlink(p_path.utf8().get_data()) == 0 ? OK : FAILED;\n'
        '\t}\n'
        '}\n'
        'String DirAccessUnix::read_link(String p_file) { return String(); }\n'
        'Error DirAccessUnix::create_link(String p_source, String p_target) {\n'
        '\treturn symlink(p_source.utf8().get_data(), p_target.utf8().get_data()) == 0 ? OK : FAILED;\n'
        '}\n'
        'uint64_t DirAccessUnix::get_space_left() { return 0; }\n',
        encoding="utf-8",
    )


def write_mock_mbedtls_sources(source):
    entropy = source / "thirdparty/mbedtls/library/entropy_poll.c"
    entropy.parent.mkdir(parents=True, exist_ok=True)
    entropy.write_text("""#include "common.h"
#if !defined(unix) && !defined(__unix__) && !defined(__unix) && \\
    !defined(__APPLE__) && !defined(_WIN32) && !defined(__QNXNTO__) && \\
    !defined(__HAIKU__) && !defined(__midipix__)
#error "Platform entropy sources only work on Unix and Windows"
#endif
int mbedtls_platform_entropy_poll(void *data,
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
}
#endif /* _WIN32 && !EFIX64 && !EFI32 */
""", encoding="utf-8")

    net = source / "thirdparty/mbedtls/library/net_sockets.c"
    net.write_text("""#include "common.h"
#if !defined(unix) && !defined(__unix__) && !defined(__unix) && \\
    !defined(__APPLE__) && !defined(_WIN32) && !defined(__QNXNTO__) && \\
    !defined(__HAIKU__) && !defined(__midipix__)
#error "This module only works on Unix and Windows, see MBEDTLS_NET_C in config.h"
#endif
int mbedtls_net_poll(mbedtls_net_context *ctx, uint32_t rw, uint32_t timeout) {
    return select(ctx->fd + 1, NULL, NULL, NULL, NULL);
}
/*
 * Portable usleep helper
 */
void mbedtls_net_usleep(unsigned long usec) {}
int mbedtls_net_recv_timeout(void *ctx, unsigned char *buf, size_t len, uint32_t timeout) {
    return select(((mbedtls_net_context *)ctx)->fd + 1, NULL, NULL, NULL, NULL);
}
/*
 * Write at most 'len' characters
 */
int mbedtls_net_send(void *ctx, const unsigned char *buf, size_t len) { return 0; }
void mbedtls_test_accept_ip_family(void) {
    if (client_addr.ss_family == AF_INET) {
            struct sockaddr_in *addr4 = (struct sockaddr_in *) &client_addr;
            *ip_len = sizeof(addr4->sin_addr.s_addr);
            memcpy(client_ip, &addr4->sin_addr.s_addr, *ip_len);
        } else {
            struct sockaddr_in6 *addr6 = (struct sockaddr_in6 *) &client_addr;
            *ip_len = sizeof(addr6->sin6_addr.s6_addr);

            if (buf_size < *ip_len) {
                return MBEDTLS_ERR_NET_BUFFER_TOO_SMALL;
            }

            memcpy(client_ip, &addr6->sin6_addr.s6_addr, *ip_len);
        }
}
""", encoding="utf-8")

class PortTests(unittest.TestCase):
    def test_front_buffer_upload_swaps_argb_for_ppc_scanout(self):
        helper = (PORT / "software_canvas.h").read_text(encoding="utf-8")
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("xbox360_argb_to_frontbuffer_word", helper)
        self.assertIn("upload_buffer[i] = xbox360_argb_to_frontbuffer_word(framebuffer[i])", renderer)
        self.assertIn("upload_buffer,", renderer)

    def test_xsdk_installer_patches_unix_network_and_dynamic_loading(self):
        patcher = ROOT / "scripts/patch_godot_xbox360.py"
        with tempfile.TemporaryDirectory() as temp_dir:
            source = Path(temp_dir)
            (source / "drivers/unix").mkdir(parents=True)
            fbx_header = source / "modules/fbx/fbx_parser/FBXCommon.h"
            fbx_header.parent.mkdir(parents=True, exist_ok=True)
            fbx_header.write_text("#include <string>\nconst int64_t SECOND = 1;\n", encoding="utf-8")
            (source / "drivers/SCsub").write_text(
                'Import("env")\n'
                'if env["platform"] != "server":\n'
                '    SConscript("gles3/SCsub")\n'
                '    SConscript("gles2/SCsub")\n'
                '    SConscript("gles_common/SCsub")\n'
                '    SConscript("gl_context/SCsub")\n'
                'else:\n'
                '    SConscript("dummy/SCsub")\n',
                encoding="utf-8",
            )
            (source / "SConstruct").write_text("# mock Godot source\n", encoding="utf-8")
            fbx_header = source / "modules/fbx/fbx_parser/FBXCommon.h"
            fbx_header.parent.mkdir(parents=True, exist_ok=True)
            fbx_header.write_text(
                "#ifndef FBXCOMMON_H\n"
                "#define FBXCOMMON_H\n"
                "#include <string>\n"
                "const int64_t SECOND = 1;\n"
                "#endif\n",
                encoding="utf-8",
            )
            (source / "drivers/unix/SCsub").write_text(
                'Import("env")\nenv.add_source_files(env.drivers_sources, "*.cpp")\n',
                encoding="utf-8",
            )
            (source / "drivers/unix/net_socket_posix.cpp").write_text(
                '#include <sys/ioctl.h>\n'
                '#include <fcntl.h>\n'
                '#include <netinet/tcp.h>\n'
                '#define SOCK_IOCTL ioctl\n'
                'size_t NetSocketPosix::_set_addr_storage(struct sockaddr_storage *p_addr, const IP_Address &p_ip, uint16_t p_port, IP::Type p_ip_type) { return 0; }\n'
                'void NetSocketPosix::_set_ip_port(struct sockaddr_storage *p_addr, IP_Address &r_ip, uint16_t &r_port) {}\n'
                'NetSocket *NetSocketPosix::_create_func() { return nullptr; }\n'
                'bool NetSocketPosix::_can_use_ip(const IP_Address &p_ip, const bool p_for_bind) const { return true; }\n'
                '_FORCE_INLINE_ Error NetSocketPosix::_change_multicast_group(IP_Address p_ip, String p_if_name, bool p_add) { return OK; }\n'
                'void NetSocketPosix::_set_socket(SOCKET_TYPE p_sock, IP::Type p_ip_type, bool p_is_stream) {}\n'
                'void NetSocketPosix::_set_close_exec_enabled(bool p_enabled) {\n'
                '\tint opts = fcntl(_sock, F_GETFD);\n'
                '\tfcntl(_sock, F_SETFD, opts | FD_CLOEXEC);\n'
                '}\n'
                'Error NetSocketPosix::open(Type p_sock_type, IP::Type &ip_type) { return OK; }\n'
                'void NetSocketPosix::close() {}\n'
                'Error NetSocketPosix::recvfrom(uint8_t *p_buffer, int p_len, int &r_read, IP_Address &r_ip, uint16_t &r_port, bool p_peek) { return OK; }\n'
                'Error NetSocketPosix::send(const uint8_t *p_buffer, int p_len, int &r_sent) { return OK; }\n'
                'Error NetSocketPosix::sendto(const uint8_t *p_buffer, int p_len, int &r_sent, IP_Address p_ip, uint16_t p_port) {\n'
                '\tstruct sockaddr_storage addr;\n'
                '\tsize_t addr_size = _set_addr_storage(&addr, p_ip, p_port, _ip_type);\n'
                '\tr_sent = ::sendto(_sock, SOCK_CBUF(p_buffer), p_len, 0, (struct sockaddr *)&addr, addr_size);\n'
                '\treturn OK;\n'
                '}\n'
                'Error NetSocketPosix::set_broadcasting_enabled(bool p_enabled) {\n'
                '\tint par = p_enabled ? 1 : 0;\n'
                '\treturn setsockopt(_sock, SOL_SOCKET, SO_BROADCAST, SOCK_CBUF(&par), sizeof(int)) != 0 ? FAILED : OK;\n'
                '}\n'
                'void NetSocketPosix::set_blocking_enabled(bool p_enabled) {\n'
                '\tint opts = fcntl(_sock, F_GETFL);\n'
                '\tif (p_enabled) fcntl(_sock, F_SETFL, opts & ~O_NONBLOCK);\n'
                '\telse fcntl(_sock, F_SETFL, opts | O_NONBLOCK);\n'
                '}\n'
                'void NetSocketPosix::set_ipv6_only_enabled(bool p_enabled) {}\n'
                'void NetSocketPosix::set_reuse_port_enabled(bool p_enabled) {}\n'
                'bool NetSocketPosix::is_open() const { return false; }\n'
                'void NetSocketPosix::set_tcp_no_delay_enabled(bool p_enabled) {\n'
                '\tint par = p_enabled ? 1 : 0;\n'
                '\tsetsockopt(_sock, IPPROTO_TCP, TCP_NODELAY, SOCK_CBUF(&par), sizeof(int));\n'
                '}\n'
                'void NetSocketPosix::set_reuse_address_enabled(bool p_enabled) {\n'
                '\tint par = p_enabled ? 1 : 0;\n'
                '\tsetsockopt(_sock, SOL_SOCKET, SO_REUSEADDR, SOCK_CBUF(&par), sizeof(int));\n'
                '}\n'
                'int NetSocketPosix::get_available_bytes() const { return 0; }\n'
                'Error NetSocketPosix::poll(PollType p_type, int p_timeout) const {\n'
                '\tif (ret < 0 || pfd.revents & POLLERR) {\n'
                '\t\t_get_socket_error();\n'
                '\t\tprint_verbose("Error when polling socket.");\n'
                '\t\treturn FAILED;\n'
                '\t}\n'
                '\treturn OK;\n'
                '}\n'
                'Ref<NetSocket> NetSocketPosix::accept(IP_Address &r_ip, uint16_t &r_port) { return Ref<NetSocket>(); }\n',
                encoding="utf-8",
            )
            (source / "drivers/unix/ip_unix.cpp").write_text(
                'static IP_Address _sockaddr2ip(struct sockaddr *p_addr) {\n'
                '\tIP_Address ip;\n'
                '\tif (p_addr->sa_family == AF_INET) {\n'
                '\t\tstruct sockaddr_in *addr = (struct sockaddr_in *)p_addr;\n'
                '\t\tip.set_ipv4((uint8_t *)&(addr->sin_addr));\n'
                '\t} else if (p_addr->sa_family == AF_INET6) {\n'
                '\t\tstruct sockaddr_in6 *addr6 = (struct sockaddr_in6 *)p_addr;\n'
                '\t\tip.set_ipv6(addr6->sin6_addr.s6_addr);\n'
                '\t};\n'
                '\treturn ip;\n'
                '};\n'
                'void IP_Unix::_resolve_hostname(List<IP_Address> &r_addresses, const String &p_hostname, Type p_type) const {\n'
                '\tstruct addrinfo hints;\n'
                '\treturn;\n'
                '}\n'
                '#if defined(WINDOWS_ENABLED)\n'
                '#endif\n'
                'void IP_Unix::get_local_interfaces(Map<String, Interface_Info> *r_interfaces) const {\n'
                '\tif (!ifa->ifa_addr) { continue; }\n'
                '\tfamily = ifa->ifa_addr->sa_family;\n'
                '\tif (family != AF_INET && family != AF_INET6) { continue; }\n'
                '\tinfo.index = String::num_uint64(if_nametoindex(ifa->ifa_name));\n'
                '}\n',
                encoding="utf-8",
            )
            (source / "drivers/unix/os_unix.cpp").write_text(
                '#include <dlfcn.h>\n'
                'void OS_Unix::initialize_debugging() {\n'
                '\\tstruct sigaction action;\n'
                '\\tsigaction(SIGINT, &action, nullptr);\n'
                '}\n'
                'int OS_Unix::unix_initialize_audio(int p_audio_driver) {\n'
                '\\treturn 0;\n'
                '}\n'
                'void OS_Unix::finalize_core() {\n'
                '\tNetSocketPosix::cleanup();\n'
                '}\n'
                'Error OS_Unix::execute(const String &p_path, const List<String> &p_arguments, bool p_blocking, ProcessID *r_child_id, String *r_pipe, int *r_exitcode, bool read_stderr, Mutex *p_pipe_mutex, bool p_open_console) {\n'
                '\\tfork();\n'
                '\\treturn OK;\n'
                '}\n'
                'Error OS_Unix::kill(const ProcessID &p_pid) {\n'
                '\\t::kill(p_pid, SIGKILL);\n'
                '\\treturn OK;\n'
                '}\n'
                'int OS_Unix::get_process_id() const {\n'
                '\\treturn getpid();\n'
                '}\n'
                'bool OS_Unix::is_process_running(const ProcessID &p_pid) const {\n'
                '\\twaitpid(p_pid, nullptr, WNOHANG);\n'
                '\\treturn true;\n'
                '}\n'
                'bool OS_Unix::has_environment(const String &p_var) const {\n'
                '\\treturn true;\n'
                '}\n'
                'Error OS_Unix::open_dynamic_library(const String p_path, void *&p_library_handle, bool p_also_set_library_path) {\n'
                '\tString path = p_path;\n'
                '\tdlopen(path.utf8().get_data(), RTLD_NOW);\n'
                '\treturn OK;\n'
                '}\n'
                'Error OS_Unix::close_dynamic_library(void *p_library_handle) {\n'
                '\tdlclose(p_library_handle);\n'
                '\treturn OK;\n'
                '}\n'
                'Error OS_Unix::get_dynamic_library_symbol_handle(void *p_library_handle, const String p_name, void *&p_symbol_handle, bool p_optional) {\n'
                '\tdlsym(p_library_handle, p_name.utf8().get_data());\n'
                '\treturn OK;\n'
                '}\n'
                'Error OS_Unix::set_cwd(const String &p_cwd) {\n',
                encoding="utf-8",
            )
            write_mock_filesystem_sources(source)
            write_mock_mbedtls_sources(source)
            write_mock_embree_sources(source)
            subprocess.check_call(["python3", str(patcher), str(source)])
            fbx_patched = fbx_header.read_text(encoding="utf-8")
            self.assertIn("#include <cstdint>", fbx_patched)
            self.assertEqual(fbx_patched.count("#include <cstdint>"), 1)
            embree_bezier = (source / "thirdparty/embree/kernels/subdiv/bezier_curve.h").read_text(encoding="utf-8")
            embree_pointi = (source / "thirdparty/embree/kernels/geometry/pointi.h").read_text(encoding="utf-8")
            self.assertIn('QuadraticBezierCurve (" << a.v0', embree_bezier)
            self.assertNotIn("a.u.lower", embree_bezier)
            self.assertIn("PointMi& point", embree_pointi)
            self.assertNotIn("line.v0", embree_pointi)
            subprocess.check_call(["python3", str(patcher), str(source)])
            self.assertEqual(fbx_header.read_text(encoding="utf-8").count("#include <cstdint>"), 1)
            self.assertNotIn("a.u.lower", (source / "thirdparty/embree/kernels/subdiv/bezier_curve.h").read_text(encoding="utf-8"))
            self.assertNotIn("line.v0", (source / "thirdparty/embree/kernels/geometry/pointi.h").read_text(encoding="utf-8"))
            drivers_scsub = (source / "drivers/SCsub").read_text(encoding="utf-8")
            unix_scsub = (source / "drivers/unix/SCsub").read_text(encoding="utf-8")
            os_unix = (source / "drivers/unix/os_unix.cpp").read_text(encoding="utf-8")
            self.assertIn('if env["platform"] not in ["server", "xbox360"]:', drivers_scsub)
            self.assertIn('SConscript("dummy/SCsub")', drivers_scsub)
            self.assertNotIn('SConscript("gles3/SCsub")', drivers_scsub.split('else:', 1)[1])
            self.assertIn('if env["platform"] == "xbox360":', unix_scsub)
            self.assertIn('"thread_posix.cpp"', unix_scsub)
            self.assertIn('"file_access_unix.cpp"', unix_scsub)
            self.assertIn('"net_socket_posix.cpp"', unix_scsub)
            self.assertIn('"ip_unix.cpp"', unix_scsub)
            self.assertNotIn('"syslog_logger.cpp"', unix_scsub)
            self.assertNotIn('"*.cpp")', unix_scsub.split('if env["platform"] == "xbox360":', 1)[1].split("else:", 1)[0])
            self.assertIn("#ifndef XBOX360_ENABLED", os_unix)
            self.assertIn("#ifdef XBOX360_ENABLED", os_unix)
            self.assertIn("#ifndef NO_NETWORK", os_unix)
            self.assertIn("p_library_handle = nullptr;", os_unix)
            debug_block = os_unix.split("void OS_Unix::initialize_debugging()", 1)[1].split("int OS_Unix::unix_initialize_audio", 1)[0]
            debug_xbox = debug_block.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("// Xbox titles have no POSIX signal delivery.", debug_xbox)
            self.assertNotIn("sigaction(SIGINT", debug_xbox)
            execute_block = os_unix.split("Error OS_Unix::execute(", 1)[1].split("Error OS_Unix::kill(", 1)[0]
            execute_xbox = execute_block.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("return ERR_UNAVAILABLE;", execute_xbox)
            self.assertNotIn("fork();", execute_xbox)
            kill_block = os_unix.split("Error OS_Unix::kill(", 1)[1].split("int OS_Unix::get_process_id()", 1)[0]
            kill_xbox = kill_block.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("return ERR_UNAVAILABLE;", kill_xbox)
            self.assertNotIn("::kill(", kill_xbox)
            running_block = os_unix.split("bool OS_Unix::is_process_running(", 1)[1].split("bool OS_Unix::has_environment(", 1)[0]
            running_xbox = running_block.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("return false;", running_xbox)
            self.assertNotIn("waitpid(", running_xbox)
            process_id = os_unix.split("int OS_Unix::get_process_id() const", 1)[1].split(
                "bool OS_Unix::is_process_running(", 1)[0]
            self.assertIn("return getpid();", process_id)
            self.assertNotIn("ERR_UNAVAILABLE", process_id)
            xbox_os = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
            self.assertIn("Error OS_Xbox360::execute(", xbox_os)
            self.assertIn("Error OS_Xbox360::kill(const ProcessID &p_pid)", xbox_os)
            self.assertIn("bool OS_Xbox360::is_process_running(const ProcessID &p_pid) const", xbox_os)
            process_stubs = xbox_os.split("Error OS_Xbox360::execute(", 1)[1].split(
                "bool OS_Xbox360::has_environment(", 1)[0]
            self.assertEqual(process_stubs.count("return ERR_UNAVAILABLE;"), 2)
            self.assertIn("return false;", process_stubs)
            net_socket = (source / "drivers/unix/net_socket_posix.cpp").read_text(encoding="utf-8")
            ip_unix = (source / "drivers/unix/ip_unix.cpp").read_text(encoding="utf-8")
            self.assertIn("ip_type = IP::TYPE_IPV4;", net_socket)
            close_exec = net_socket.split("void NetSocketPosix::_set_close_exec_enabled", 1)[1].split(
                "Error NetSocketPosix::open", 1)[0]
            self.assertIn("F_GETFD", close_exec)
            self.assertIn("F_SETFD", close_exec)
            self.assertIn("FD_CLOEXEC", close_exec)
            blocking = net_socket.split("void NetSocketPosix::set_blocking_enabled", 1)[1].split(
                "void NetSocketPosix::set_ipv6_only_enabled", 1)[0]
            self.assertIn("F_GETFL", blocking)
            self.assertIn("F_SETFL", blocking)
            self.assertIn("O_NONBLOCK", blocking)
            self.assertIn("SO_BROADCAST", net_socket)
            self.assertIn("TCP_NODELAY", net_socket)
            self.assertIn("SO_REUSEADDR", net_socket)
            sendto_block = net_socket.split("Error NetSocketPosix::sendto(", 1)[1].split(
                "Error NetSocketPosix::set_broadcasting_enabled(", 1)[0]
            self.assertIn("_can_use_ip(p_ip, false)", sendto_block)
            self.assertIn("addr_size == 0", sendto_block)
            self.assertLess(sendto_block.index("_can_use_ip(p_ip, false)"),
                    sendto_block.index("::sendto("))
            self.assertIn("return ERR_UNAVAILABLE;", net_socket)
            self.assertIn("xsdk does not expose FIONREAD/ioctl", net_socket)
            reuse_port = net_socket.split("void NetSocketPosix::set_reuse_port_enabled", 1)[1].split(
                "bool NetSocketPosix::is_open", 1)[0]
            reuse_port_xbox = reuse_port.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("SO_REUSEPORT is unsupported on Xbox 360", reuse_port_xbox)
            self.assertIn("__atomic_exchange_n(&warned, true, __ATOMIC_RELAXED)", reuse_port_xbox)
            self.assertNotIn("if (!warned)", reuse_port_xbox)
            self.assertIn("ERR_FAIL_COND(!is_open());", reuse_port_xbox)
            self.assertNotIn("setsockopt", reuse_port_xbox)
            self.assertNotIn("#define SO_REUSEPORT SO_REUSEADDR", net_socket)
            poll_error = net_socket.split("if (ret < 0 || pfd.revents & (POLLERR | POLLNVAL))", 1)[1].split(
                "return FAILED;", 1)[0]
            self.assertIn("getsockopt(_sock, SOL_SOCKET, SO_ERROR", poll_error)
            self.assertIn("errno = socket_error", poll_error)
            self.assertIn("if (pfd.revents & POLLNVAL) errno = EBADF;", poll_error)
            self.assertIn("else _get_socket_error();", poll_error)
            resolve_xbox = ip_unix.split("void IP_Unix::_resolve_hostname(", 1)[1].split("#else", 1)[0]
            self.assertIn("hints.ai_family = AF_INET;", resolve_xbox)
            self.assertIn("p_type != TYPE_IPV4 && p_type != TYPE_ANY", resolve_xbox)
            self.assertNotIn("p_type == TYPE_IPV6", resolve_xbox)
            self.assertNotIn("if_nametoindex", ip_unix)
            interface_scan = ip_unix.split("void IP_Unix::get_local_interfaces", 1)[1]
            self.assertIn("if (!ifa->ifa_addr)", interface_scan)
            self.assertLess(interface_scan.index("if (!ifa->ifa_addr)"),
                    interface_scan.index("family = ifa->ifa_addr->sa_family"))
            self.assertIn("info.index = String::num_uint64(1)", interface_scan)
            entropy = (source / "thirdparty/mbedtls/library/entropy_poll.c").read_text(encoding="utf-8")
            self.assertIn('#include "../../../platform/xbox360/mbedtls_entropy_helpers.h"', entropy)
            xbox_entropy = entropy.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("xbox360_mbedtls_entropy_fill(output, len, getentropy)", xbox_entropy)
            self.assertNotIn("/dev/urandom", xbox_entropy)
            self.assertIn("#if !defined(XBOX360_ENABLED) && !defined(unix)", entropy)
            self.assertIn("#ifdef XBOX360_ENABLED", xbox_entropy)
            net_sockets = (source / "thirdparty/mbedtls/library/net_sockets.c").read_text(encoding="utf-8")
            self.assertIn("#if !defined(XBOX360_ENABLED) && !defined(unix)", net_sockets)
            accept_function = net_sockets.split("void mbedtls_test_accept_ip_family(void)", 1)[1]
            xbox_net_accept = accept_function.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("return MBEDTLS_ERR_NET_ACCEPT_FAILED;", xbox_net_accept)
            self.assertNotIn("sockaddr_in6", xbox_net_accept)
            self.assertIn("#include <poll.h>", net_sockets)
            net_poll = net_sockets.split("int mbedtls_net_poll(", 1)[1].split(
                "Portable usleep helper", 1)[0]
            net_poll_xbox = net_poll.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("poll(&descriptor, 1, wait_ms)", net_poll_xbox)
            self.assertIn("xbox360_poll_timeout_remaining_ms", net_poll_xbox)
            self.assertIn("clock_gettime(CLOCK_MONOTONIC", net_poll_xbox)
            self.assertIn("timeout, (uint32_t)-1", net_poll_xbox)
            self.assertIn("#include <stdbool.h>", net_sockets)
            self.assertIn("errno == EINTR", net_poll_xbox)
            self.assertNotIn("select(", net_poll_xbox)
            self.assertNotIn("check_fd(fd, 1)", net_poll_xbox)
            self.assertIn("(POLLIN | POLLHUP)", net_poll_xbox)
            recv_timeout = net_sockets.split("int mbedtls_net_recv_timeout(", 1)[1].split(
                "Write at most 'len' characters", 1)[0]
            recv_timeout_xbox = recv_timeout.split("#ifdef XBOX360_ENABLED", 1)[1].split("#else", 1)[0]
            self.assertIn("poll(&descriptor, 1, wait_ms)", recv_timeout_xbox)
            self.assertIn("xbox360_poll_timeout_remaining_ms", recv_timeout_xbox)
            self.assertIn("clock_gettime(CLOCK_MONOTONIC", recv_timeout_xbox)
            self.assertIn("timeout, 0", recv_timeout_xbox)
            self.assertIn("timeout != 0", recv_timeout_xbox)
            self.assertIn("errno == EINTR", recv_timeout_xbox)
            self.assertNotIn("select(", recv_timeout_xbox)
            self.assertNotIn("check_fd(fd, 1)", recv_timeout_xbox)
            file_access = (source / "drivers/unix/file_access_unix.cpp").read_text(encoding="utf-8")
            self.assertIn('#include "platform/xbox360/fatx_path_helpers.h"', file_access)
            self.assertIn("xbox360_fatx_backup_path_fits(path.utf8().get_data())", file_access)
            self.assertIn("xbox360_fatx_path_supported(path.utf8().get_data())", file_access)
            self.assertIn("last_error = ERR_FILE_BAD_PATH;", file_access)
            self.assertIn("case ENAMETOOLONG:", file_access)
            self.assertIn("case EILSEQ:", file_access)
            self.assertIn("#ifdef XBOX360_ENABLED\n\t\t\tcase ENAMETOOLONG:", file_access)
            self.assertIn("return last_error;", file_access)
            self.assertIn("writing directly.", file_access)
            dir_access = (source / "drivers/unix/dir_access_unix.cpp").read_text(encoding="utf-8")
            read_link_xbox = dir_access.split("String DirAccessUnix::read_link(", 1)[1].split("#else", 1)[0]
            self.assertIn("return String();", read_link_xbox)
            self.assertNotIn("readlink(", read_link_xbox)
            link_xbox = dir_access.split("Error DirAccessUnix::create_link(", 1)[1].split("#else", 1)[0]
            self.assertIn("return ERR_UNAVAILABLE;", link_xbox)
            self.assertNotIn("symlink(", link_xbox)
            self.assertIn("xbox360_fatx_path_prefix_case_insensitive(try_dir.utf8().get_data(), base.utf8().get_data())", dir_access)
            self.assertIn("xbox360_fatx_path_prefix_case_insensitive(new_dir.utf8().get_data(), base.utf8().get_data())", dir_access)
            self.assertIn("bd = current_dir.substr(base.length());", dir_access)
            self.assertIn('bd.begins_with("/") || bd.begins_with("\\\\")', dir_access)
            self.assertIn("xbox360_fatx_component_supported(entry->d_name)", dir_access)
            self.assertIn("skipped a directory entry outside the supported FATX ANSI filename subset", dir_access)
            self.assertIn("if (entry == nullptr)", dir_access)
            self.assertIn("xbox360_fatx_errno_is_path_error(err)", dir_access)
            mkdir_block = dir_access.split("Error DirAccessUnix::make_dir", 1)[1].split("Error DirAccessUnix::change_dir", 1)[0]
            self.assertLess(mkdir_block.index("if (success)"), mkdir_block.index("xbox360_fatx_errno_is_path_error(err)"))
            self.assertIn("xbox360_fatx_errno_is_path_error(errno)", dir_access)
            self.assertIn("return ERR_FILE_BAD_PATH;", dir_access)
            self.assertIn("#ifdef XBOX360_ENABLED\n\t(void)p_source;", link_xbox)
            self.assertNotIn("\\t(void)p_source;", link_xbox)
            self.assertIn('#include "file_access_unix.h"\n#ifdef XBOX360_ENABLED', file_access)
            self.assertNotIn('\\n#ifdef XBOX360_ENABLED', file_access)
            subprocess.check_call(["python3", str(patcher), str(source)])
            self.assertEqual(os_unix, (source / "drivers/unix/os_unix.cpp").read_text(encoding="utf-8"))
            self.assertEqual(net_socket, (source / "drivers/unix/net_socket_posix.cpp").read_text(encoding="utf-8"))
            self.assertEqual(ip_unix, (source / "drivers/unix/ip_unix.cpp").read_text(encoding="utf-8"))
            self.assertEqual(file_access, (source / "drivers/unix/file_access_unix.cpp").read_text(encoding="utf-8"))
            self.assertEqual(dir_access, (source / "drivers/unix/dir_access_unix.cpp").read_text(encoding="utf-8"))


    def test_detector_enables_mbedtls_module(self):
        source = (PORT / "detect.py").read_text(encoding="utf-8")
        self.assertIn('("builtin_mbedtls", True)', source)
        self.assertIn('("module_mbedtls_enabled", True)', source)

    def test_detector_is_valid_and_checks_sdk(self):
        source = (PORT / "detect.py").read_text(encoding="utf-8")
        ast.parse(source)
        self.assertIn("powerpc-xsdk-elf-", source)
        self.assertIn("elf2xex.py", source)
        self.assertIn('("tools", False)', source)
        self.assertIn("_has_xsdk_target", source)
        self.assertIn('"-dumpmachine"', source)
        self.assertNotIn('"NO_NETWORK"', source)

    def test_detector_rejects_wrong_compiler_target(self):
        import importlib.util
        detector_path = PORT / "detect.py"
        spec = importlib.util.spec_from_file_location("xbox360_detect_test", detector_path)
        detector = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(detector)
        with tempfile.TemporaryDirectory() as temp_dir:
            compiler = Path(temp_dir) / "fake-g++"
            compiler.write_text("#!/bin/sh\nprintf '%s\\n' powerpc-xsdk-elf\n", encoding="utf-8")
            compiler.chmod(0o755)
            self.assertTrue(detector._has_xsdk_target(str(compiler)))
            compiler.write_text("#!/bin/sh\nprintf '%s\\n' x86_64-linux-gnu\n", encoding="utf-8")
            compiler.chmod(0o755)
            self.assertFalse(detector._has_xsdk_target(str(compiler)))
            self.assertFalse(detector._has_xsdk_target(str(Path(temp_dir) / "missing")))

    def test_platform_config_provides_libc_headers_without_gles(self):
        config = (PORT / "platform_config.h").read_text(encoding="utf-8")
        self.assertIn("#include <alloca.h>", config)
        self.assertNotIn("#include <malloc.h>", config)
        self.assertIn("Do not include <malloc.h> here", config)
        self.assertIn("#include <sys/stat.h>", config)
        self.assertIn("#define lstat stat", config)
        self.assertNotIn("#define GLES2_INCLUDE_H", config)
        self.assertNotIn("#define GLES3_INCLUDE_H", config)

    def test_platform_has_entry_os_audio_and_scons(self):
        for name in ("godot_xbox360.cpp", "os_xbox360.h", "os_xbox360.cpp", "audio_driver_xsdk.h", "audio_driver_xsdk.cpp", "rasterizer_xbox360.h", "rasterizer_xbox360.cpp", "software_canvas.h", "SCsub", "logo.svg", "logo.png", "platform_config.h"):
            self.assertTrue((PORT / name).is_file(), name)
        self.assertTrue((PORT / "timer_helpers.h").is_file())
        self.assertEqual((PORT / "logo.png").read_bytes()[:8], bytes((137, 80, 78, 71, 13, 10, 26, 10)))
        os_source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("Main::iteration()", os_source)
        self.assertIn("XamInputGetState", os_source)
        self.assertIn("joy_connection_changed", os_source)
        self.assertIn("RasterizerXbox360::make_current", os_source)
        self.assertIn("RasterizerXbox360::is_gpu_ready", os_source)
        self.assertNotIn("ResourceFormatDummyTexture", os_source)
        detector = (PORT / "detect.py").read_text(encoding="utf-8")
        self.assertNotIn('"SERVER_ENABLED"', detector)
        self.assertIn('"disable_3d", False', detector)

    def test_scene_renderer_exposes_basic_3d_meshes_lights_and_materials(self):
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        software_3d = (PORT / "software_3d.h").read_text(encoding="utf-8")
        detector = (PORT / "detect.py").read_text(encoding="utf-8")
        self.assertIn("class RasterizerSceneXbox360 : public RasterizerSceneDummy", header)
        self.assertIn("RasterizerScene *RasterizerXbox360::get_scene() { return &scene_xbox360; }", renderer)
        self.assertIn("VS::PRIMITIVE_TRIANGLES", renderer)
        self.assertIn("VS::PRIMITIVE_TRIANGLE_STRIP", renderer)
        self.assertIn("VS::PRIMITIVE_TRIANGLE_FAN", renderer)
        self.assertIn("mesh_surface_get_arrays", renderer)
        self.assertIn("model_view.basis.inverse().transposed()", renderer)
        self.assertIn("light_instance_create", renderer)
        self.assertIn("RasterizerStorageXbox360::mesh_get_aabb", renderer)
        self.assertIn("RasterizerStorageXbox360::light_get_aabb", renderer)
        self.assertIn("RasterizerStorageXbox360::get_base_type", renderer)
        self.assertIn("VS::LIGHT_DIRECTIONAL", renderer)
        self.assertIn("VS::LIGHT_OMNI", renderer)
        self.assertIn("VS::LIGHT_SPOT", renderer)
        self.assertIn('StringName("albedo")', renderer)
        self.assertIn('StringName("texture_albedo")', renderer)
        self.assertIn("texture_repeat", software_3d)
        self.assertIn("to_light = -light.direction", renderer)
        self.assertIn("instance->material_override", renderer)
        self.assertIn("instance->materials[surface]", renderer)
        self.assertIn("mesh_surface_get_material(mesh, surface)", renderer)
        self.assertIn("basis.elements[0][1] = rows[1]", renderer)
        self.assertIn("basis.elements[1][0] = rows[4]", renderer)
        self.assertNotIn("basis.elements[1][0] = rows[1]", renderer)
        self.assertIn("if (alpha != 0u)", software_3d)
        self.assertIn("target_pixels[offset] = (color & 0x00FFFFFFu) | 0xFF000000u;", software_3d)
        self.assertIn("target_depth[offset] = depth;", software_3d)
        self.assertIn("environment->fog_depth_enabled = p_enable;", renderer)
        self.assertIn("(environment->fog_depth_enabled || environment->fog_height_enabled)", renderer)
        self.assertIn("params_use_alpha_scissor", renderer)
        self.assertIn("emission_enabled", renderer)
        self.assertIn("xbox360_specular_factor", renderer)
        self.assertIn("get_texture_cache(RID p_texture)", header)
        self.assertNotIn("texture_cache.clear()", renderer)
        self.assertIn("texture_cache.push_back(entry)", renderer)
        self.assertIn("texture_get_revision", renderer)
        self.assertIn("texture_set_data_partial", renderer)
        self.assertIn("prune_texture_cache()", renderer)
        self.assertIn("cached_lit_colors", renderer)
        self.assertIn("prepare_vertex(ia)", renderer)
        self.assertIn("image->copy_internals_from(source_image)", renderer)
        self.assertIn("const uint64_t cache_budget = 16u * 1024u * 1024u", renderer)
        self.assertIn("xbox360_order_transparent_triangles(", renderer)
        self.assertNotIn("TransparentTriangleSort", header)
        self.assertIn("alpha_scissor", header)
        self.assertIn("software fallback and Xenos scene path initialized", renderer)
        self.assertIn('("disable_3d", False)', detector)

    def test_exporter_uses_owned_file_access_pointers(self):
        exporter = (PORT / "export/export.cpp").read_text(encoding="utf-8")
        self.assertIn("FileAccess *file = FileAccess::open(p_path, FileAccess::READ)", exporter)
        self.assertIn("FileAccess *file = FileAccess::open(p_path, FileAccess::WRITE)", exporter)
        self.assertIn("FileAccess *verify = FileAccess::open(p_path, FileAccess::READ)", exporter)
        self.assertEqual(exporter.count("memdelete(file)"), 3)
        self.assertEqual(exporter.count("memdelete(verify)"), 1)
        self.assertNotIn("Ref<FileAccess>", exporter)

    def test_xenos_gpu_backend_is_linked_and_falls_back_for_unsupported_frames(self):
        header = (PORT / "xenos_gpu_backend.h").read_text(encoding="utf-8")
        backend = (PORT / "xenos_gpu_backend.cpp").read_text(encoding="utf-8")
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        canvas_header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        scsub = (PORT / "SCsub").read_text(encoding="utf-8")
        self.assertIn('"xenos_gpu_backend.cpp"', scsub)
        self.assertIn("xsdk_shader_load", backend)
        self.assertIn("xsdk_shader_set_vertex_layout", backend)
        self.assertIn("xsdk_gpu_alloc", backend)
        self.assertIn("xsdk_gpu_free(vertex_buffers[i])", backend)
        self.assertIn("xsdk_gpu_draw_indexed(XSDK_PRIMITIVE_TRIANGLE_LIST", backend)
        self.assertIn("xsdk_gpu_set_vertices(0, xsdk_gpu_address(vertex_buffers[frame_slot]), vertex_bytes)", backend)
        self.assertIn("scene_index_address =\n                index_address + frame_background_vertices * sizeof(uint16_t)", backend)
        self.assertIn("index_count - frame_background_vertices", backend)
        self.assertIn("xsdk_gpu_resolve(p_front_buffer_address", backend)
        self.assertIn("xsdk_gpu_fence()", backend)
        self.assertIn("const uint32_t submitted_fence = xsdk_gpu_fence()", backend)
        self.assertIn("frame_fences[frame_slot].begin(submitted_fence)", backend)
        self.assertIn("slot_fence.is_pending()", backend)
        self.assertIn("xsdk_gpu_wait(fence, GPU_FRAME_WAIT_MS)", backend)
        self.assertIn("frame_fences[frame_slot].blocks_gpu_buffer_writes()", backend)
        self.assertIn("GPU_FRAME_SLOTS = XBOX360_XENOS_FRAME_SLOT_COUNT", header)
        present = backend.split("bool Xbox360XenosGpuBackend::present", 1)[1].split("void Xbox360XenosGpuBackend::finalize", 1)[0]
        self.assertNotIn("xsdk_gpu_wait", present)
        self.assertIn("xsdk_present_open(XSDK_DISPLAY_720P, 3, 1", renderer)
        self.assertIn("gpu_backend.device_closed()", renderer)
        self.assertNotIn("pending_gpu_work", backend)
        self.assertNotIn("pending_fence", backend)
        self.assertIn("GPU_VERTEX_CAPACITY = 49152", header)
        self.assertLess(49152, 65536)  # xSDK auto-indexed draw count is 16-bit.
        self.assertIn("gpu_backend->submit_triangle", renderer)
        self.assertIn("gpu_backend.present(address)", renderer)
        self.assertIn("gpu_backend.finalize()", renderer)
        self.assertIn("gpu_backend->mark_unsupported()", renderer)
        self.assertIn("gpu_backend->mark_unsupported()", canvas_header)
        self.assertIn("use_texture", renderer)
        self.assertIn("surface_transparent", renderer)
        self.assertIn("use_alpha_scissor", renderer)
        self.assertIn("texture_albedo", renderer)
        self.assertIn("XSDK_COMPARE_LESS", backend)
        # Shader/material/texture/viewport/CanvasItem frames must keep the
        # CPU renderer as the reference fallback rather than silently drop draws.
        self.assertIn("xsdk_texture_upload_rows", renderer)
        self.assertIn("if (gpu_backend.present(address))", renderer)

    def test_sidecar_pck_path_host_unit_test(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            exe = Path(temp_dir) / "sidecar_path_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_sidecar_path.cpp"), "-o", str(exe)
            ])
            subprocess.check_call([str(exe)])

    def test_software_3d_host_unit_test(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            exe = Path(temp_dir) / "software_3d_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_software_3d.cpp"), "-o", str(exe)
            ])
            subprocess.check_call([str(exe)])

    def test_software_3d_demo_is_default_project_scene(self):
        project = (ROOT / "godot-demo/project.godot").read_text(encoding="utf-8")
        scene = (ROOT / "godot-demo/scenes/Basic3D.tscn").read_text(encoding="utf-8")
        script = (ROOT / "godot-demo/scripts/Basic3D.gd").read_text(encoding="utf-8")
        self.assertIn('run/main_scene="res://scenes/Basic3D.tscn"', project)
        for token in ('type="CubeMesh"', 'type="SphereMesh"', 'type="WorldEnvironment"'):
            self.assertIn(token, scene)
        self.assertEqual(scene.count("flags_unshaded = true"), 2)
        self.assertNotIn('type="DirectionalLight"', scene)
        self.assertIn("rotate_y", script)
        resource_ids = re.findall(r'^\[(?:ext_resource|sub_resource).*?\bid=([0-9]+)', scene, re.MULTILINE)
        self.assertEqual(len(resource_ids), len(set(resource_ids)), "TSCN resource IDs must be unique")
        declared = set(resource_ids)
        referenced = re.findall(r'(?:ExtResource|SubResource)\(\s*([0-9]+)\s*\)', scene)
        self.assertTrue(set(referenced).issubset(declared), "TSCN must reference declared resources")

    def test_every_demo_scene_instances_the_scene_switch_button(self):
        script_path = ROOT / "godot-demo/scripts/SceneSwitch.gd"
        overlay_path = ROOT / "godot-demo/scenes/SceneSwitch.tscn"
        self.assertTrue(script_path.is_file(), "SceneSwitch.gd is missing")
        self.assertTrue(overlay_path.is_file(), "SceneSwitch.tscn is missing")
        script = script_path.read_text(encoding="utf-8")
        overlay = overlay_path.read_text(encoding="utf-8")
        self.assertIn(
                'const SCENES := ["res://scenes/Basic3D.tscn", "res://scenes/Showcase.tscn", "res://scenes/Main.tscn"]',
                script)
        self.assertIn("get_tree().change_scene(SCENES[index])", script)
        # Both desktop and hardware switch paths consume the explicit Y event.
        self.assertIn("InputEventJoypadButton", script)
        self.assertIn("set_process_input(true)", script)
        self.assertIn("JOY_XBOX_Y", script)
        self.assertNotIn("event.device == 0", script)
        self.assertIn("{ INPUT_GAMEPAD_Y, JOY_XBOX_Y }", (PORT / "os_xbox360.cpp").read_text(encoding="utf-8"))
        self.assertIn('type="Button"', overlay)
        self.assertIn("focus_mode = 0", overlay)
        for name in ("Basic3D", "Main", "Showcase"):
            scene = (ROOT / "godot-demo/scenes" / (name + ".tscn")).read_text(encoding="utf-8")
            switch_scene = "SceneSwitchController.tscn" if name == "Basic3D" else "SceneSwitch.tscn"
            self.assertIn('path="res://scenes/%s" type="PackedScene"' % switch_scene, scene, name)
            if name == "Basic3D":
                for canvas_node in ('type="CanvasLayer"', 'type="Label"', 'type="Button"'):
                    self.assertNotIn(canvas_node, scene, name)
                self.assertIn("ambient_light_sky_contribution = 0.0", scene, name)
            self.assertIn('instance=ExtResource(', scene, name)
            resource_ids = re.findall(r'^\[(?:ext_resource|sub_resource).*?\bid=([0-9]+)', scene, re.MULTILINE)
            self.assertEqual(len(resource_ids), len(set(resource_ids)), name + " resource IDs must be unique")
            declared = set(resource_ids)
            referenced = re.findall(r'(?:ExtResource|SubResource)\(\s*([0-9]+)\s*\)', scene)
            self.assertTrue(set(referenced).issubset(declared), name + " must reference declared resources")
            load_steps = int(re.search(r'load_steps=(\d+)', scene).group(1))
            self.assertGreaterEqual(load_steps, len(declared), name + " load_steps must cover every resource")

    def test_renderer_is_wired_to_xsdk_display(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        for token in ("xsdk_gpu_open", "xsdk_present_open", "xsdk_texture_upload_rows", "xsdk_present_end", "canvas_render_items"):
            self.assertIn(token, renderer)
        self.assertIn("RasterizerXbox360::make_current", (PORT / "os_xbox360.cpp").read_text(encoding="utf-8"))
        self.assertIn("rasterizer_xbox360.cpp", (PORT / "SCsub").read_text(encoding="utf-8"))
        self.assertIn("RasterizerCanvasXbox360", header)
        self.assertIn("framebuffer[i] = 0xFF000000u", renderer)
        self.assertIn("clear_color = Color(p_color.r * p_color.a", renderer)
        begin_frame = renderer.split("void RasterizerXbox360::begin_frame(double p_frame_step) {", 1)[1].split("void RasterizerXbox360::set_current_render_target", 1)[0]
        self.assertNotIn("framebuffer[i]", begin_frame)
        self.assertNotIn("clear_depth()", begin_frame)

    def test_console_boot_shows_a_splash_before_the_first_scene_frame(self):
        entry = (PORT / "godot_xbox360.cpp").read_text(encoding="utf-8")
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        # The xsdk logo must show while the PCK and first scene load.
        self.assertIn('#include "xsdk/splash.h"', entry)
        self.assertIn("xsdk_splash_show(BOOT_SPLASH_MS)", entry)
        self.assertLess(entry.index("xsdk_splash_show(BOOT_SPLASH_MS)"),
                entry.index("Main::setup("))
        # The engine boot image must reach the display instead of the dummy no-op.
        self.assertIn("virtual void set_boot_image(const Ref<Image> &p_image, const Color &p_color,", header)
        self.assertIn("void RasterizerXbox360::set_boot_image(const Ref<Image> &p_image, const Color &p_color,", renderer)
        boot_image = renderer.split("void RasterizerXbox360::set_boot_image(", 1)[1].split(
                "void RasterizerXbox360::present_frame(", 1)[0]
        self.assertIn("image->convert(Image::FORMAT_RGBA8)", boot_image)
        self.assertIn("p_scale", boot_image)
        self.assertIn("present_frame();", boot_image)

    def test_installer_failure_paths_are_non_destructive(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "godot"
            (source / "platform").mkdir(parents=True)
            (source / "SConstruct").write_text("# mock\n", encoding="utf-8")
            (source / "version.py").write_text("major = 3\nminor = 5\npatch = 3\n", encoding="utf-8")
            existing = source / "platform/xbox360"
            existing.mkdir()
            marker = existing / "keep.txt"
            marker.write_text("untouched\n", encoding="utf-8")
            result = subprocess.run(["bash", str(ROOT / "scripts/install_godot_port.sh")],
                    env={**__import__("os").environ, "GODOT_SOURCE": str(source)},
                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
            self.assertIn("Refusing to overwrite existing path", result.stderr)
            self.assertEqual(marker.read_text(encoding="utf-8"), "untouched\n")
            self.assertFalse((source / "platform/xbox360/detect.py").exists())
        with tempfile.TemporaryDirectory() as temporary:
            empty = Path(temporary) / "empty"
            (empty / "platform").mkdir(parents=True)
            result = subprocess.run(["bash", str(ROOT / "scripts/install_godot_port.sh")],
                    env={**__import__("os").environ, "GODOT_SOURCE": str(empty)},
                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 2)
            self.assertIn("Not a Godot source tree", result.stderr)
            self.assertFalse((empty / "platform/xbox360").exists())

    def test_docs_keep_the_console_run_and_the_open_editor_gate_consistent(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        demo = (ROOT / "godot-demo/README.md").read_text(encoding="utf-8")
        status = (ROOT / "docs/PORT_STATUS.md").read_text(encoding="utf-8")
        roadmap = (ROOT / "docs/ROADMAP.md").read_text(encoding="utf-8")
        # The first console run is recorded; no document may claim it never happened.
        for name, text in (("README.md", readme), ("godot-demo/README.md", demo),
                ("docs/PORT_STATUS.md", status)):
            self.assertNotIn("Nobody has run this title on a console", text, name)
            self.assertIn("0.5 FPS", text, name)
        # CI builds the current head, so "pending build" wording is stale.
        for name in ("README.md", "docs/PORT_STATUS.md", "docs/IMPLEMENTATION_CHECKLIST.md",
                "docs/ROADMAP.md", "godot-port/platform/xbox360/PORTING_NOTES.md"):
            text = (ROOT / name).read_text(encoding="utf-8")
            for stale in ("PowerPC build verification pending", "PowerPC CI run pending",
                    "requires a fresh pinned PowerPC build", "PowerPC cross-build and XEX packaging run is required",
                    "PowerPC template build and host editor/exporter validation are still in progress"):
                self.assertNotIn(stale, text, name)
        # The smoke test passes with synthetic templates; docs must not call it open.
        self.assertIn("export smoke test passes with synthetic templates", readme)
        self.assertNotIn("export smoke test is still open", readme)
        self.assertNotIn("editor workflow run remains open", roadmap)

    def test_audio_driver_reports_open_and_cleanup_failures(self):
        source = (PORT / "audio_driver_xsdk.cpp").read_text(encoding="utf-8")
        self.assertIn("xsdk_audio_open failed: 0x%08X", source)
        self.assertIn("close_audio_checked(\"sample allocation failure\")", source)
        self.assertIn("close_audio_checked(\"worker creation failure\")", source)
        self.assertIn("close_audio_checked(\"driver finish\")", source)
        helper = source.split("static void close_audio_checked(", 1)[1].split(
            "AudioDriverXsdk::AudioDriverXsdk()", 1)[0]
        self.assertIn("xsdk_audio_close()", helper)
        self.assertIn("p_reason", helper)
        self.assertIn("STATUS_SUCCESS", helper)


    def test_xsdk_audio_callback_patcher_is_idempotent(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            (root / "src" / "xsdk").mkdir(parents=True)
            (root / "src" / "xsdk" / "thread.h").write_text(
                "#include <stdint.h>\ntypedef int32_t NTSTATUS;\nNTSTATUS xsdk_thread_sleep(uint32_t milliseconds);\n",
                encoding="utf-8",
            )
            source = r"""#define _POSIX_C_SOURCE 200809L
#include "xsdk/thread.h"
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <time.h>

#define STATUS_SUCCESS ((NTSTATUS)0)
#define STATUS_INVALID_HANDLE ((NTSTATUS)0xC0000008u)
#define STATUS_UNSUCCESSFUL ((NTSTATUS)0xC0000001u)
#define ERROR_SUCCESS 0u
#define NT_SUCCESS(status) ((NTSTATUS)(status) >= 0)
#define SILENCE_SLOT 3u
#define XSDK_AUDIO_FRAME_FLOATS 6u

typedef struct {
    void (*callback)(const uint32_t *context);
    uint32_t context;
} XAUDIO_RENDER_DRIVER_CLIENT;

typedef struct {
	uint32_t driver;
	uint32_t frames_ahead;
    uint32_t slots;
    uint32_t queued;
    uint32_t taken;
    uint32_t silent;
    uint32_t fewest_queued;
    uint32_t freed_tick[4];
    uint32_t event;
    uint32_t event_object;
    float frames[(SILENCE_SLOT + 1u) * XSDK_AUDIO_FRAME_FLOATS];
} Audio;

static Audio audio;
static XAUDIO_RENDER_DRIVER_CLIENT registered_client;
static pthread_mutex_t test_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t test_condition = PTHREAD_COND_INITIALIZER;
static int block_submit;
static int submit_entered;
static int release_submit;
static int unregistered;
static uint32_t submitted_frames;
static int close_finished;
static NTSTATUS close_result;

static float *slot_frame(uint32_t slot) {
    return audio.frames + slot * XSDK_AUDIO_FRAME_FLOATS;
}
static uint32_t time_base(void) { return 0; }

void xsdk_log_write(const char *format, ...) { (void)format; }
NTSTATUS xsdk_thread_sleep(uint32_t milliseconds) {
    struct timespec delay;
    delay.tv_sec = milliseconds / 1000u;
    delay.tv_nsec = (long)(milliseconds % 1000u) * 1000000L;
    return nanosleep(&delay, 0) == 0 ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
}
NTSTATUS NtSetEvent(uint32_t event, const void *previous_state) {
    (void)event;
    (void)previous_state;
    return STATUS_SUCCESS;
}
uint32_t XAudioRegisterRenderDriverClient(const XAUDIO_RENDER_DRIVER_CLIENT *client, uint32_t *driver) {
    registered_client = *client;
    *driver = 1u;
    pthread_mutex_lock(&test_lock);
    unregistered = 0;
    pthread_mutex_unlock(&test_lock);
    return ERROR_SUCCESS;
}
uint32_t XAudioUnregisterRenderDriverClient(uint32_t driver) {
    (void)driver;
    pthread_mutex_lock(&test_lock);
    unregistered = 1;
    pthread_cond_broadcast(&test_condition);
    pthread_mutex_unlock(&test_lock);
    return ERROR_SUCCESS;
}
uint32_t XAudioSubmitRenderDriverFrame(uint32_t driver, const float *frame) {
    (void)driver;
    (void)frame;
    pthread_mutex_lock(&test_lock);
    ++submitted_frames;
    if (block_submit) {
        submit_entered = 1;
        pthread_cond_broadcast(&test_condition);
        while (!release_submit) pthread_cond_wait(&test_condition, &test_lock);
    }
    pthread_mutex_unlock(&test_lock);
    return ERROR_SUCCESS;
}
uint32_t KeSetEvent(void *event, uint32_t increment, uint32_t wait) {
    (void)event;
    (void)increment;
    (void)wait;
    return ERROR_SUCCESS;
}

static void callback(const uint32_t *context) {
    (void)context;
    const uint32_t driver = __atomic_load_n(&audio.driver, __ATOMIC_ACQUIRE);
    if (!driver) return;
    const uint32_t taken = audio.taken;
    const uint32_t queued = __atomic_load_n(&audio.queued, __ATOMIC_ACQUIRE);
    const uint32_t waiting = queued - taken;
    const float *frame = slot_frame(SILENCE_SLOT);
    if (waiting) {
        frame = slot_frame(taken % audio.slots);
        audio.freed_tick[(taken + 1) % audio.slots] = time_base();
        __atomic_store_n(&audio.taken, taken + 1, __ATOMIC_RELEASE);
    } else if (queued) {
        __atomic_store_n(&audio.silent, audio.silent + 1, __ATOMIC_RELAXED);
    }
    if (queued && waiting < audio.fewest_queued)
        __atomic_store_n(&audio.fewest_queued, waiting, __ATOMIC_RELAXED);
    (void)XAudioSubmitRenderDriverFrame(driver, frame);
    if (waiting)
        (void)KeSetEvent((void *)(uintptr_t)audio.event_object, 0, 0);
}
void xsdk_audio_queue_frame(void) {
    const uint32_t queued = audio.queued;
    assert(queued - __atomic_load_n(&audio.taken, __ATOMIC_ACQUIRE) < audio.frames_ahead);
    __atomic_store_n(&audio.queued, queued + 1, __ATOMIC_RELEASE);
}
static NTSTATUS create_once(void) { return STATUS_SUCCESS; }
NTSTATUS xsdk_audio_open(uint32_t frames_ahead) {
    if (create_once() != STATUS_SUCCESS) return STATUS_UNSUCCESSFUL;
    audio.frames_ahead = frames_ahead ? frames_ahead : 1u;
    audio.slots = audio.frames_ahead + 1u;
    audio.queued = 0;
    audio.taken = 0;
    audio.silent = 0;
    audio.fewest_queued = audio.frames_ahead;
    const XAUDIO_RENDER_DRIVER_CLIENT client = { .callback = callback, .context = 0 };
    return XAudioRegisterRenderDriverClient(&client, &audio.driver);
}
NTSTATUS xsdk_audio_close(void) {
    const uint32_t driver = __atomic_exchange_n(&audio.driver, 0, __ATOMIC_ACQ_REL);
    if (!driver) return STATUS_INVALID_HANDLE;
    const NTSTATUS status = NtSetEvent(audio.event, 0);
    const uint32_t result = XAudioUnregisterRenderDriverClient(driver);
    if (result != ERROR_SUCCESS) return STATUS_UNSUCCESSFUL;
    if (!NT_SUCCESS(status)) return status;
    return status;
}
NTSTATUS xsdk_audio_speakers(void) { return STATUS_SUCCESS; }

static void wait_for_flag(int *flag) {
    pthread_mutex_lock(&test_lock);
    while (!*flag) pthread_cond_wait(&test_condition, &test_lock);
    pthread_mutex_unlock(&test_lock);
}
static void *invoke_callback(void *unused) {
    (void)unused;
    registered_client.callback(&registered_client.context);
    return 0;
}
static void *close_device(void *unused) {
    (void)unused;
    close_result = xsdk_audio_close();
    __atomic_store_n(&close_finished, 1, __ATOMIC_RELEASE);
    return 0;
}

int main(void) {
    XAUDIO_RENDER_DRIVER_CLIENT stale;
    uint32_t before;

    assert(xsdk_audio_open(1) == STATUS_SUCCESS);
    /* The callback starts on silence; this is not counted as an underrun until
     * at least one frame has entered the queue and the callback drains it. */
    assert(audio.queued == 0 && audio.taken == 0 && audio.silent == 0);
    registered_client.callback(&registered_client.context);
    assert(audio.silent == 0);
    xsdk_audio_queue_frame();
    registered_client.callback(&registered_client.context);
    assert(audio.taken == 1 && audio.silent == 0);
    for (uint32_t i = 0; i < 32; ++i)
        registered_client.callback(&registered_client.context);
    assert(audio.silent == 32);
    assert(audio.fewest_queued == 0);
    assert(xsdk_audio_close() == STATUS_SUCCESS);

    assert(xsdk_audio_open(1) == STATUS_SUCCESS);
    stale = registered_client;
    assert(xsdk_audio_close() == STATUS_SUCCESS);
    before = submitted_frames;
    stale.callback(&stale.context);
    assert(submitted_frames == before);

    assert(xsdk_audio_open(1) == STATUS_SUCCESS);
    stale = registered_client;
    assert(xsdk_audio_close() == STATUS_SUCCESS);
    assert(xsdk_audio_open(1) == STATUS_SUCCESS);
    assert(audio.queued == 0 && audio.taken == 0 && audio.silent == 0);
    assert(audio.fewest_queued == audio.frames_ahead);
    before = submitted_frames;
    stale.callback(&stale.context);
    assert(submitted_frames == before);
    assert(xsdk_audio_close() == STATUS_SUCCESS);

    assert(xsdk_audio_open(1) == STATUS_SUCCESS);
    pthread_mutex_lock(&test_lock);
    block_submit = 1;
    submit_entered = 0;
    release_submit = 0;
    unregistered = 0;
    pthread_mutex_unlock(&test_lock);

    pthread_t callback_thread;
    pthread_t close_thread;
    assert(pthread_create(&callback_thread, 0, invoke_callback, 0) == 0);
    wait_for_flag(&submit_entered);
    assert(pthread_create(&close_thread, 0, close_device, 0) == 0);
    wait_for_flag(&unregistered);
    assert(__atomic_load_n(&close_finished, __ATOMIC_ACQUIRE) == 0);

    pthread_mutex_lock(&test_lock);
    release_submit = 1;
    pthread_cond_broadcast(&test_condition);
    pthread_mutex_unlock(&test_lock);

    assert(pthread_join(callback_thread, 0) == 0);
    assert(pthread_join(close_thread, 0) == 0);
    assert(close_result == STATUS_SUCCESS);
    assert(__atomic_load_n(&audio.callback_active, __ATOMIC_ACQUIRE) == 0);
    assert(__atomic_load_n(&close_finished, __ATOMIC_ACQUIRE) == 1);
    return 0;
}
"""
            audio_path = root / "src" / "audio.c"
            audio_path.write_text(source, encoding="utf-8")
            patcher = ROOT / "scripts" / "patch_xsdk_audio.py"
            command = ["python3", str(patcher), "--root", str(root), "--allow-unpinned"]
            subprocess.check_call(command)
            patched = audio_path.read_text(encoding="utf-8")
            self.assertIn("uint32_t generation;", patched)
            self.assertIn("uint32_t callback_active;", patched)
            self.assertIn("context ? context[0] : 0", patched)
            self.assertIn("__atomic_sub_fetch(&audio.callback_active", patched)
            self.assertIn(".context = generation", patched)
            self.assertIn("xsdk_thread_sleep(1)", patched)
            fixed_time_ns = 1_600_000_000_000_000_000
            os.utime(audio_path, ns=(fixed_time_ns, fixed_time_ns))
            subprocess.check_call(command)
            self.assertEqual(audio_path.read_text(encoding="utf-8"), patched)
            self.assertEqual(audio_path.stat().st_mtime_ns, fixed_time_ns)
            binary = root / "xsdk_audio_callback_barrier_test"
            subprocess.check_call([
                "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-pthread",
                str(audio_path), "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])

    def test_audio_driver_uses_xsdk(self):
        source = (PORT / "audio_driver_xsdk.cpp").read_text(encoding="utf-8")
        for token in ("xsdk_audio_open", "xsdk_audio_next_frame", "xsdk_audio_queue_frame", "xsdk_audio_close"):
            self.assertIn(token, source)
        self.assertIn("godot_interleaved_to_xsdk_planar", source)
        init_body = source.split("Error AudioDriverXsdk::init()", 1)[1].split("const NTSTATUS status", 1)[0]
        self.assertIn("finish();", init_body)
        self.assertIn("xsdk_audio_stats(&stats)", source)
        self.assertIn("frame_timeout_count", source)
        self.assertIn("frame_error_count", source)
        self.assertIn("speaker configuration query failed", source)
        self.assertIn("unknown speaker configuration", source)

    def test_software_canvas_host_unit_test(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            exe = Path(temp_dir) / "software_canvas_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_software_canvas.cpp"), "-o", str(exe)
            ])
            subprocess.check_call([str(exe)])

    def test_audio_converter_host_unit_test(self):
        compiler = "c++"
        with tempfile.TemporaryDirectory() as temp_dir:
            exe = Path(temp_dir) / "audio_helpers_test"
            subprocess.check_call([
                compiler, "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_audio_helpers.cpp"), "-o", str(exe)
            ])
            subprocess.check_call([str(exe)])

    def test_renderer_storage_reports_real_texture_dimensions(self):
        header = (ROOT / "godot-port/platform/xbox360/rasterizer_xbox360.h").read_text()
        source = (ROOT / "godot-port/platform/xbox360/rasterizer_xbox360.cpp").read_text()
        self.assertIn("class RasterizerStorageXbox360 : public RasterizerStorageDummy", header)
        self.assertIn("texture_get_width(RID p_texture) const", header)
        self.assertIn("texture_get_height(RID p_texture) const", header)
        self.assertIn("texture_size_with_proxy(RID p_texture) const", header)
        self.assertIn("return &storage_xbox360;", source)

    def test_nine_patch_honors_godot_default_scaling_mode(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        helper = (PORT / "nine_patch_helpers.h").read_text(encoding="utf-8")
        self.assertIn('get("rendering/2d/options/ninepatch_mode")', renderer)
        self.assertIn("xbox360_nine_patch_scale_ratio", renderer)
        self.assertIn("margin_begin / scale_ratio", helper)
        self.assertIn("margin_end / scale_ratio", helper)
        self.assertIn("source_extent - destination_end_margin * scale_ratio", helper)


    def test_3d_renderer_reports_unsupported_mesh_attributes_and_topologies(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("point and line mesh primitive topologies are unsupported", renderer)
        self.assertIn("normal map skipped because the surface has no complete normal, tangent and UV vertex data", renderer)
        self.assertIn("skeletal skinning skipped because the mesh bone/weight arrays or attached skeleton are incomplete", renderer)
        self.assertIn("unsupported_mesh_topology_logged", header)
        self.assertIn("unsupported_tangent_logged", header)
        self.assertIn("unsupported_skinning_logged", header)


    def test_3d_renderer_implements_culling_and_reports_unimplemented_scene_effects(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("material_get_cull_mode(surface_material)", renderer)
        self.assertIn("xbox360_software_3d_should_cull", renderer)
        self.assertIn("spatial shader source is retained for cull metadata, but shader compilation/execution is unsupported", renderer)
        self.assertIn("unsupported_material_shader_logged", header)
        self.assertIn("shadow maps and shadow receiving are unsupported", renderer)
        self.assertIn("storage->light_has_shadow(light_instance->light)", renderer)
        self.assertIn("bool shadow_requested = p_shadow_atlas.is_valid()", renderer)
        self.assertIn("reflection probes and reflection atlases are unsupported", renderer)
        self.assertIn("sky background has no usable panorama texture; using black", renderer)
        self.assertNotIn("sky environment rendering is unsupported", renderer)
        self.assertIn("environment_set_fog_depth", header)
        self.assertNotIn("if (p_transmit)", renderer)
        self.assertIn("xbox360_fog_sun_color(fog_color, sun_color", renderer)
        self.assertNotIn("sun-colored fog scattering", renderer)
        self.assertNotIn("fog gradient textures", renderer)
        self.assertNotIn("transparent fog transmission", renderer)
        self.assertIn("environment->fog_sun_amount = CLAMP(p_sun_amount, 0.0f, 1.0f)", renderer)
        self.assertIn("environment->fog_height_enabled = p_enable", renderer)
        self.assertIn("environment->fog_transmit_enabled = p_transmit", renderer)
        self.assertIn("environment_set_sky_custom_fov", header)
        self.assertIn("environment_set_sky_orientation", header)
        self.assertIn("environment->sky_orientation = p_orientation", renderer)
        self.assertIn("environment->sky_custom_fov = p_scale", renderer)
        self.assertIn("sky_create", renderer)
        self.assertIn("sky_set_texture", renderer)
        self.assertIn("environment_set_canvas_max_layer", header)
        self.assertIn("environment_get_canvas_max_layer", header)
        self.assertIn("environment->canvas_max_layer = p_max_layer", renderer)
        self.assertIn("return environment ? environment->canvas_max_layer : 0", renderer)
        self.assertIn('xsdk_log_write("godot 3D: environment %s is unsupported', renderer)
        self.assertIn("environment_set_glow", header)
        self.assertIn("xbox360_glow_extract", renderer)
        self.assertIn("xbox360_ssao_occlusion", renderer)
        self.assertIn("xbox360_dof_factor", renderer)
        self.assertIn("environment->tonemap_auto_exposure = p_auto_exposure", renderer)
        self.assertIn("xbox360_auto_exposure_adapt", renderer)
        self.assertIn("xbox360_order_transparent_triangles", renderer)
        self.assertIn("transparent_order_conflict_logged", header)
        self.assertIn("environment->fog_enabled", renderer)
        self.assertIn("environment->tonemap_mode", renderer)
        self.assertIn("environment->adjustment_enabled", renderer)
        self.assertIn("unsupported_environment_effects_logged", header)
        self.assertIn("ENV_BG_COLOR_SKY", renderer)
        self.assertIn("ENV_BG_CAMERA_FEED", renderer)
        self.assertIn("ENV_BG_KEEP", renderer)
        self.assertIn("set_debug_draw_mode", header)
        self.assertIn("VIEWPORT_DEBUG_DRAW_DISABLED", renderer)
        self.assertIn("camera-feed backgrounds", renderer)
        self.assertIn("unsupported_shadows_logged", header)
        self.assertIn("unsupported_reflections_logged", header)
        self.assertIn("UNSUPPORTED_INSTANCE_IMMEDIATE", header)
        self.assertIn("UNSUPPORTED_INSTANCE_PARTICLES", header)
        self.assertIn("UNSUPPORTED_INSTANCE_GI_PROBE", header)
        self.assertIn("UNSUPPORTED_INSTANCE_LIGHTMAP_CAPTURE", header)
        self.assertIn("VS::INSTANCE_IMMEDIATE", renderer)
        self.assertIn("VS::INSTANCE_PARTICLES", renderer)
        self.assertIn("VS::INSTANCE_GI_PROBE", renderer)
        self.assertIn("VS::INSTANCE_LIGHTMAP_CAPTURE", renderer)
        self.assertIn("report_unsupported_scene_instance", renderer)
        self.assertIn("unsupported_scene_instances_logged = 0", renderer)
        self.assertIn("unsupported_sky_logged", header)


    def test_canvas_renderer_lights_materials_and_unsupported_effects(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("Light *light = p_light", renderer)
        self.assertIn("light->next_ptr", renderer)
        self.assertIn("ci->light_mask & light->item_mask", renderer)
        self.assertIn("light->light_shader_xform", renderer)
        self.assertIn("intersects_transformed(light->xform_cache, light->rect_cache)", renderer)
        self.assertIn("canvas.begin_light_pass(&light_contexts[light_index])", renderer)
        self.assertIn("canvas.end_light_pass()", renderer)
        self.assertIn("candidate_light_count", renderer)
        self.assertIn("light_views.resize(candidate_light_count)", renderer)
        self.assertIn("light_contexts.resize(candidate_light_count)", renderer)
        self.assertNotIn("light_count >= 16", renderer)
        self.assertNotIn("more than 16 lights on one CanvasItem", renderer)
        self.assertIn("xbox360_canvas_light_blend", (PORT / "software_canvas.h").read_text(encoding="utf-8"))
        self.assertIn("material_get_canvas_light_mode", header)
        self.assertIn("xbox360_canvas_light_mode_from_shader_source", renderer)
        self.assertIn("ci->final_modulate", renderer)
        self.assertIn("ci->material.is_valid() || ci->material_owner", renderer)
        self.assertIn("normal_map.is_valid()", renderer)
        self.assertIn("line->antialiased", renderer)
        self.assertIn("polygon->bones.size() > 0 ||", renderer)
        self.assertIn("xbox360_skin_canvas_point", renderer)
        self.assertIn("log_canvas_unsupported_once", renderer)
        self.assertNotIn("unsupported_canvas_lights_logged", header)


    def test_canvas_command_dispatch_covers_pinned_godot_enum(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        expected = {
            "TYPE_LINE", "TYPE_POLYLINE", "TYPE_RECT", "TYPE_NINEPATCH",
            "TYPE_PRIMITIVE", "TYPE_POLYGON", "TYPE_MESH", "TYPE_MULTIMESH",
            "TYPE_PARTICLES", "TYPE_CIRCLE", "TYPE_TRANSFORM", "TYPE_CLIP_IGNORE",
        }
        dispatched = set(re.findall(r"case Command::(TYPE_[A-Z0-9_]+):", renderer))
        self.assertEqual(dispatched, expected)
        self.assertIn("unsupported_command_mask", header)
        self.assertIn("godot canvas: unsupported CanvasItem command type %d", renderer)
        self.assertIn("unsupported_unknown_logged", renderer)


    def test_renderer_matches_godot_35_canvas_command_layout(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("polyline->triangles", renderer)
        self.assertIn("polyline->multiline", renderer)
        self.assertIn("polygon->count", renderer)
        self.assertIn("xbox360_get_triangle_indices", renderer)
        self.assertIn("vertices are sequential triples", renderer)
        self.assertIn("draw_gradient_line", renderer)
        self.assertIn("ci->final_transform", renderer)
        self.assertNotIn("polyline->width", renderer)
        self.assertNotIn("p_transform * ci->final_transform", renderer)
        self.assertNotIn("transform.x.length()", renderer)
        self.assertNotIn("transform.y.length()", renderer)
        self.assertIn("transform.elements[0]", renderer)
        self.assertIn("transform.elements[1]", renderer)
        self.assertIn("CANVAS_RECT_TILE", renderer)
        self.assertIn("packed_modulate, repeat_uv", renderer)
        self.assertIn("Godot normalizes negative destination sizes", renderer)
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("get_gpu_clock(uint64_t &r_ticks)", header)
        self.assertIn("read_global_gpu_clock", renderer)

    def test_audio_allocation_failure_closes_device(self):
        source = (PORT / "audio_driver_xsdk.cpp").read_text(encoding="utf-8")
        self.assertIn("if (!samples)", source)
        self.assertIn("xsdk_audio_close();", source)
        self.assertIn("return ERR_OUT_OF_MEMORY;", source)

    def test_os_uses_godot_utc_flag_and_xam_timezone_bias(self):
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        helpers = (PORT / "timer_helpers.h").read_text(encoding="utf-8")
        self.assertIn("get_date(bool p_utc = false)", header)
        self.assertIn("get_time(bool p_utc = false)", header)
        self.assertIn("GetTimeZoneInformation(&info)", source)
        self.assertIn("if (!p_utc)", source)
        self.assertIn('value.name = "Console"', source)
        self.assertIn("xbox360_windows_bias_to_godot", helpers)
        self.assertIn("xbox360_unix_seconds_to_calendar", source)
        self.assertNotIn("gmtime_r", source)

    def test_local_date_dst_comes_from_xam_zone_id(self):
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        helpers = (PORT / "timer_helpers.h").read_text(encoding="utf-8")
        self.assertIn("get_console_bias_west_minutes(&is_daylight)", source)
        self.assertIn("value.dst = is_daylight", source)
        self.assertIn("xbox360_zone_is_daylight", helpers)

    def test_texture_rect_repeat_and_transpose_match_upstream(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("bool texture_repeat = false", renderer)
        self.assertIn("const bool repeat_uv = tile || texture_repeat", renderer)
        self.assertIn("const bool use_mirrored_repeat = mirrored_repeat && !tile", renderer)
        self.assertEqual(renderer.count("packed_modulate, repeat_uv, filter, use_mirrored_repeat, clip_uv"), 2)
        self.assertIn("texture->filter, texture->repeat, texture->mirrored_repeat", renderer)
        self.assertIn("region ? fabsf(source.size.x) : fabsf(rect.size.x)", renderer)
        self.assertIn("region ? fabsf(source.size.y) : fabsf(rect.size.y)", renderer)
        self.assertIn("bool repeat;", header)


    def test_mirrored_repeat_and_unsupported_sampler_flags(self):
        canvas = (PORT / "software_canvas.h").read_text(encoding="utf-8")
        software_3d = (PORT / "software_3d.h").read_text(encoding="utf-8")
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("xbox360_texture_wrap_coordinate(u, repeat_uv, mirrored_repeat)", canvas)
        self.assertIn("xbox360_texture_wrap_coordinate_double(u, repeat, mirrored_repeat)", software_3d)
        self.assertIn("VS::TEXTURE_FLAG_MIRRORED_REPEAT", renderer)
        self.assertIn("const bool use_mirrored_repeat = mirrored_repeat && !tile", renderer)
        features = (PORT / "rendering_features.h").read_text(encoding="utf-8")
        self.assertIn("VS::TEXTURE_FLAG_MIPMAPS", renderer)
        self.assertIn("VS::TEXTURE_FLAG_ANISOTROPIC_FILTER", renderer)
        self.assertIn("VS::TEXTURE_FLAG_CONVERT_TO_LINEAR", renderer)
        self.assertIn("build_rgba8_mip_chain", renderer)
        self.assertIn("Xbox360TextureSamplingView", renderer)
        self.assertIn("&texture_sampling.sampling", renderer)
        self.assertIn("xbox360_sample_texture_rgba8", features)
        self.assertIn("bool mipmaps;", header)
        self.assertNotIn("unsupported_texture_flags_logged", header)


    def test_texture_rect_clip_uv_matches_source_region(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        canvas = (PORT / "software_canvas.h").read_text(encoding="utf-8")
        self.assertIn("CANVAS_RECT_CLIP_UV", renderer)
        self.assertIn("fabsf(source.size.x)", renderer)
        self.assertIn("clip_uv, clip_min_u, clip_max_u, clip_min_v, clip_max_v", renderer)
        self.assertIn("xbox360_clamp_uv_component(u, clip_min_u, clip_max_u)", canvas)
        self.assertIn("xbox360_clamp_uv_component(v, clip_min_v, clip_max_v)", canvas)

    def test_canvas_2d_mesh_triangle_commands_are_supported(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        helper = (PORT / "software_canvas.h").read_text(encoding="utf-8")
        self.assertIn("case Command::TYPE_MESH", renderer)
        self.assertIn("void RasterizerCanvasXbox360::draw_mesh", renderer)
        self.assertIn("ARRAY_FLAG_USE_2D_VERTICES", renderer)
        self.assertIn("PRIMITIVE_TRIANGLE_STRIP", renderer)
        self.assertIn("xbox360_mesh_get_triangle_indices", renderer)
        self.assertIn("texture->repeat", renderer)
        self.assertIn("xbox360_mesh_get_triangle_indices", helper)

    def test_software_3d_texture_filter_flag_is_supported(self):
        renderer = (PORT / "software_3d.h").read_text(encoding="utf-8")
        scene = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("bool texture_filter = false", renderer)
        self.assertIn("bool filter)", renderer)
        self.assertIn("entry.mirrored_repeat = (texture_flags & VS::TEXTURE_FLAG_MIRRORED_REPEAT)", scene)
        self.assertIn("triangle.texture_filter", scene)
        self.assertIn("texture_repeat, texture_filter, texture_mirrored_repeat", scene)

    def test_canvas_multimesh_storage_and_2d_instancing(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        helper = (PORT / "multimesh_helpers.h").read_text(encoding="utf-8")
        self.assertIn("case Command::TYPE_MULTIMESH", renderer)
        self.assertIn("void RasterizerCanvasXbox360::draw_multimesh", renderer)
        self.assertIn("multimesh_instance_get_transform_2d", renderer)
        self.assertIn("multimesh_get_visible_instances", renderer)
        self.assertIn("virtual void _multimesh_set_as_bulk_array", header)
        interpolator = renderer.split("::_multimesh_get_interpolator", 1)[1].split("}", 1)[0]
        self.assertIn("return &m->interpolator;", interpolator)
        self.assertNotIn("(void)rid;", interpolator)
        self.assertIn("RasterizerStorage::MMInterpolator interpolator;", header)
        self.assertIn("xbox360_multimesh_compute_layout", helper)

    def test_tiled_rect_uvs_scale_with_destination_extent(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        helpers = (PORT / "software_canvas.h").read_text(encoding="utf-8")
        self.assertIn("region ? fabsf(source.size.x) : fabsf(rect.size.x)", source)
        self.assertIn("region ? fabsf(source.size.y) : fabsf(rect.size.y)", source)
        self.assertIn("fabsf(destination_size)", helpers)

    def test_os_uses_explicit_dialog_and_system_directory_services(self):
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("get_system_dir(SystemDir p_dir", header)
        self.assertIn("dialog_show(String p_title", header)
        self.assertIn("virtual Error dialog_input_text(String p_title", header)
        self.assertIn("dialog_input_text(String p_title", header)
        self.assertIn("String OS_Xbox360::get_system_dir", source)
        system_dir = source.split("String OS_Xbox360::get_system_dir", 1)[1].split(
            "Error OS_Xbox360::dialog_show", 1)[0]
        self.assertIn("return String();", system_dir)
        message_box = source.split("Error OS_Xbox360::dialog_show", 1)[1].split(
            "Error OS_Xbox360::dialog_input_text", 1)[0]
        text_input = source.split("Error OS_Xbox360::dialog_input_text", 1)[1].split(
            "String OS_Xbox360::get_user_data_dir", 1)[0]
        self.assertIn("xsdk_xam_message_box(", message_box)
        self.assertIn("xsdk_xam_keyboard(", text_input)
        self.assertNotIn("return ERR_UNAVAILABLE;", message_box)
        self.assertNotIn("return ERR_UNAVAILABLE;", text_input)
        stdin = source.split("String OS_Xbox360::get_stdin_string", 1)[1].split(
            "Point2 OS_Xbox360::get_mouse_position", 1)[0]
        self.assertIn("return String();", stdin)

    def test_debug_break_does_not_use_posix_signal_delivery(self):
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("virtual void debug_break();", header)
        method = source.split("void OS_Xbox360::debug_break()", 1)[1].split(
            "void OS_Xbox360::alert", 1)[0]
        self.assertIn("xsdk_log_write(", method)
        self.assertNotIn("raise(", method)
        self.assertNotIn("raise(", method)
        self.assertNotIn("signal(", method)

    def test_os_uses_unix_core_lifecycle(self):
        header = (ROOT / "godot-port/platform/xbox360/os_xbox360.h").read_text()
        source = (ROOT / "godot-port/platform/xbox360/os_xbox360.cpp").read_text()
        self.assertIn('#include "drivers/unix/os_unix.h"', header)
        self.assertIn("class OS_Xbox360 : public OS_Unix", header)
        self.assertIn("OS_Unix::initialize_core();", source)
        self.assertIn("OS_Unix::finalize_core();", source)

    def test_storage_uses_public_texture_api(self):
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("texture_get_data(p_texture, 0)", header)
        self.assertNotIn("texture_owner.getornull", header)
        self.assertNotIn("const DummyTexture", header)

    def test_os_unix_compile_paths_are_enabled(self):
        detector = (PORT / "detect.py").read_text(encoding="utf-8")
        self.assertIn('"UNIX_ENABLED"', detector)
        self.assertIn('"PTHREAD_NO_RENAME"', detector)
        self.assertIn('class OS_Xbox360 : public OS_Unix', (PORT / "os_xbox360.h").read_text(encoding="utf-8"))
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("virtual int get_processor_count() const;", header)
        self.assertIn('#include "xsdk/thread.h"', source)
        processor_count = source.split("int OS_Xbox360::get_processor_count() const", 1)[1].split("\n}", 1)[0]
        self.assertIn("return XSDK_HARDWARE_THREADS;", processor_count)
        self.assertIn("virtual Error move_to_trash(const String &p_path);", header)
        trash = source.split("Error OS_Xbox360::move_to_trash(", 1)[1].split("\n}", 1)[0]
        self.assertIn("return ERR_UNAVAILABLE;", trash)
        self.assertIn("(void)p_path;", trash)

    def test_audio_worker_is_stopped_by_audio_server_before_os_finalize(self):
        os_source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        finalize = os_source.split("void OS_Xbox360::finalize()", 1)[1].split("void OS_Xbox360::finalize_core()", 1)[0]
        self.assertNotIn("AudioDriverManager::finish();", finalize)
        self.assertIn("Main::cleanup() calls AudioServer::finish()", finalize)
        driver = (PORT / "audio_driver_xsdk.cpp").read_text(encoding="utf-8")
        self.assertIn("thread.start(AudioDriverXsdk::thread_func, this);", driver)
        self.assertIn("if (!thread.is_started())", driver)
        self.assertIn("thread.wait_to_finish();", driver)

    def test_display_initialization_failure_is_propagated(self):
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        initialize = source.split("Error OS_Xbox360::initialize(", 1)[1].split("void OS_Xbox360::finalize()", 1)[0]
        self.assertIn("if (!RasterizerXbox360::is_gpu_ready())", initialize)
        self.assertIn("return ERR_CANT_CREATE;", initialize)

    def test_custom_linker_inputs_are_scons_dependencies(self):
        scsub = (PORT / "SCsub").read_text(encoding="utf-8")
        self.assertIn('xsdk_linker_script = os.path.join(xsdk_root, "src", "xsdk.ld")', scsub)
        self.assertIn('xsdk_library = os.path.join(xsdk_root, "build", "libxsdk.a")', scsub)
        self.assertIn("env.Depends(prog, [xsdk_linker_script, xsdk_library])", scsub)

    def test_ticks_use_a_single_epoch(self):
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("clock_gettime(CLOCK_MONOTONIC", source)
        self.assertIn("nanosleep(&request, NULL)", source)
        self.assertNotIn("KeDelayExecutionThread(USER_MODE, 0, &interval)", source)
        self.assertIn("ticks_start_usec", source)
        self.assertIn("xbox360_monotonic_elapsed_usec", source)
        self.assertIn("xbox360_monotonic_clamp_usec", source)
        self.assertIn("gpu_ticks_offset_usec", source)
        self.assertIn("ticks_mutex.lock()", source)
        self.assertIn("RasterizerXbox360::get_gpu_clock(gpu_now)", source)
        self.assertNotIn("KeQuerySystemTime(&ticks_start_100ns)", source)

    def test_build_script_rebuilds_patched_xsdk_before_godot(self):
        build = (ROOT / "scripts/build_godot_port.sh").read_text(encoding="utf-8")
        patch = build.index("patch_xsdk_audio.py")
        fatx_patch = build.index("patch_xsdk_fatx_paths.py", patch)
        rebuild = build.index("build/libxsdk.a", fatx_patch)
        godot = build.index('scons platform=xbox360', rebuild)
        self.assertLess(patch, fatx_patch)
        self.assertLess(fatx_patch, rebuild)
        self.assertLess(rebuild, godot)

    def test_source_version_is_checked_for_git_and_archive_trees(self):
        install = (ROOT / "scripts/install_godot_port.sh").read_text(encoding="utf-8")
        build = (ROOT / "scripts/build_godot_port.sh").read_text(encoding="utf-8")
        self.assertIn("PINNED_COMMIT", install)
        self.assertIn("version.py", install)
        self.assertIn("PINNED_COMMIT", build)
        self.assertIn("version.py", build)
        with tempfile.TemporaryDirectory() as temp_dir:
            source = Path(temp_dir) / "valid-godot"
            source.mkdir()
            (source / "platform").mkdir()
            (source / "drivers/unix").mkdir(parents=True)
            fbx_header = source / "modules/fbx/fbx_parser/FBXCommon.h"
            fbx_header.parent.mkdir(parents=True, exist_ok=True)
            fbx_header.write_text("#include <string>\nconst int64_t SECOND = 1;\n", encoding="utf-8")
            (source / "drivers/SCsub").write_text(
                'Import("env")\nif env["platform"] != "server":\n'
                '    SConscript("gles3/SCsub")\nelse:\n'
                '    SConscript("dummy/SCsub")\n',
                encoding="utf-8",
            )
            (source / "drivers/unix/SCsub").write_text('Import("env")\nenv.add_source_files(env.drivers_sources, "*.cpp")\n', encoding="utf-8")
            (source / "drivers/unix/os_unix.cpp").write_text('#include <dlfcn.h>\nvoid OS_Unix::initialize_debugging() {\n\tsigaction(SIGINT, nullptr, nullptr);\n}\nint OS_Unix::unix_initialize_audio(int p_audio_driver) {\n\treturn 0;\n}\nvoid OS_Unix::finalize_core() {\n\tNetSocketPosix::cleanup();\n}\nError OS_Unix::execute(const String &p_path, const List<String> &p_arguments, bool p_blocking, ProcessID *r_child_id, String *r_pipe, int *r_exitcode, bool read_stderr, Mutex *p_pipe_mutex, bool p_open_console) {\n\tfork();\n\treturn OK;\n}\nError OS_Unix::kill(const ProcessID &p_pid) {\n\t::kill(p_pid, SIGKILL);\n\treturn OK;\n}\nint OS_Unix::get_process_id() const {\n\treturn getpid();\n}\nbool OS_Unix::is_process_running(const ProcessID &p_pid) const {\n\twaitpid(p_pid, nullptr, WNOHANG);\n\treturn true;\n}\nbool OS_Unix::has_environment(const String &p_var) const {\n\treturn true;\n}\nError OS_Unix::open_dynamic_library(const String p_path, void *&p_library_handle, bool p_also_set_library_path) {\n\tString path = p_path;\n\treturn OK;\n}\nError OS_Unix::close_dynamic_library(void *p_library_handle) {\n\treturn OK;\n}\nError OS_Unix::get_dynamic_library_symbol_handle(void *p_library_handle, const String p_name, void *&p_symbol_handle, bool p_optional) {\n\treturn OK;\n}\nError OS_Unix::set_cwd(const String &p_cwd) {\n', encoding="utf-8")
            write_mock_network_sources(source)
            write_mock_filesystem_sources(source)
            write_mock_mbedtls_sources(source)
            write_mock_embree_sources(source)
            (source / "SConstruct").write_text("# mock\n", encoding="utf-8")
            (source / "version.py").write_text("major = 3\nminor = 5\npatch = 3\n", encoding="utf-8")
            subprocess.check_call(["bash", str(ROOT / "scripts/install_godot_port.sh")], env={
                **__import__("os").environ, "GODOT_SOURCE": str(source)
            })
            self.assertTrue((source / "platform/xbox360/detect.py").is_file())

        with tempfile.TemporaryDirectory() as temp_dir:
            source = Path(temp_dir) / "wrong-godot"
            source.mkdir()
            (source / "platform").mkdir()
            (source / "SConstruct").write_text("# mock\n", encoding="utf-8")
            (source / "version.py").write_text("major = 4\nminor = 0\npatch = 0\n", encoding="utf-8")
            result = subprocess.run(["bash", str(ROOT / "scripts/install_godot_port.sh")], env={
                **__import__("os").environ, "GODOT_SOURCE": str(source)
            }, capture_output=True, text=True)
            self.assertEqual(result.returncode, 3)
            self.assertIn("Expected a Godot 3.5.3", result.stderr)

    def test_nightly_editor_matrix_uses_supported_runners_and_rejects_partial_releases(self):
        workflow = (ROOT / ".github/workflows/nightly-editor.yml").read_text(encoding="utf-8")
        self.assertIn("os: macos-15-intel", workflow)
        self.assertIn("os: macos-15", workflow)
        self.assertNotIn("os: macos-13", workflow)
        self.assertNotIn("os: macos-14", workflow)
        self.assertIn("nightly-editor-windows-x86_64", workflow)
        self.assertIn("nightly-editor-macos-x86_64", workflow)
        self.assertIn("nightly-editor-macos-arm64", workflow)
        self.assertIn("refusing to publish an incomplete nightly", workflow)
        self.assertIn("github.event_name != 'pull_request'", workflow)
        self.assertIn("branches:\n      - main", workflow)
        self.assertIn("scripts/patch_godot_xbox360.py", workflow)
        self.assertEqual(workflow.count("actions/cache/restore@v4"), 3)
        self.assertEqual(workflow.count("actions/cache/save@v4"), 3)
        self.assertEqual(workflow.count("SCONS_CACHE: ${{ runner.temp }}/scons-cache"), 3)

    def test_ci_git_caches_restore_worktree_and_check_required_files(self):
        powerpc = (ROOT / ".github/workflows/powerpc-build.yml").read_text(encoding="utf-8")
        editor = (ROOT / ".github/workflows/editor-export-validation.yml").read_text(encoding="utf-8")
        for workflow in (powerpc, editor):
            self.assertIn("reset --hard", workflow)
            self.assertIn('[ -f "$GODOT_SOURCE/SConstruct" ]', workflow)
            self.assertIn('[ -d "$GODOT_SOURCE/platform" ]', workflow)
            self.assertIn('[ -f "$GODOT_SOURCE/drivers/SCsub" ]', workflow)
        self.assertIn('[ ! -f "$XSDK_ROOT/src/audio.c" ]', powerpc)
        self.assertIn('test -f "$XSDK_ROOT/src/audio.c"', powerpc)
        self.assertIn('[ ! -f "$XSDK_ROOT/tools/toolchain/build.sh" ]', powerpc)
        self.assertIn('test -f "$XSDK_ROOT/tools/toolchain/build.sh"', powerpc)
        # Reproduce the .git-only cache path: checkout alone leaves the worktree
        # missing, while reset --hard restores the required source files.
        with tempfile.TemporaryDirectory() as temporary:
            temp = Path(temporary)
            origin = temp / "origin"
            origin.mkdir()
            subprocess.check_call(["git", "init", "-q", str(origin)])
            subprocess.check_call(["git", "-C", str(origin), "config", "user.name", "Test"])
            subprocess.check_call(["git", "-C", str(origin), "config", "user.email", "test@example.com"])
            (origin / "src").mkdir()
            (origin / "src/audio.c").write_text("int audio(void) { return 0; }\n", encoding="utf-8")
            subprocess.check_call(["git", "-C", str(origin), "add", "src/audio.c"])
            subprocess.check_call(["git", "-C", str(origin), "commit", "-q", "-m", "fixture"])
            commit = subprocess.check_output(["git", "-C", str(origin), "rev-parse", "HEAD"], text=True).strip()
            cache = temp / "cache"
            shutil.copytree(origin / ".git", cache / ".git")
            restored = temp / "restored"
            shutil.copytree(cache, restored)
            subprocess.check_call(["git", "-C", str(restored), "checkout", "--detach", commit])
            self.assertFalse((restored / "src/audio.c").exists())
            subprocess.check_call(["git", "-C", str(restored), "reset", "--hard", commit])
            self.assertEqual((restored / "src/audio.c").read_text(encoding="utf-8"),
                    "int audio(void) { return 0; }\n")

    def test_runtime_defaults_to_sidecar_pack(self):
        entry = (PORT / "godot_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("--main-pack", entry)
        self.assertIn('#include "sidecar_path.h"', entry)
        self.assertIn("xbox360_make_sidecar_pck_path", entry)
        self.assertTrue((PORT / "sidecar_path.h").is_file())
        self.assertIn("XamInputGetState", (PORT / "os_xbox360.cpp").read_text(encoding="utf-8"))

    def test_package_script_places_xex_and_pck_together(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            temp = Path(temp_dir)
            xex = temp / "runtime.xex"
            pck = temp / "project.pck"
            out = temp / "dist"
            xex.write_bytes(b"mock xex")
            pck.write_bytes(b"mock pck")
            subprocess.check_call([
                "bash", str(ROOT / "scripts/package_game.sh"), str(out)
            ], env={
                **__import__("os").environ,
                "GODOT_XEX": str(xex),
                "GODOT_PCK": str(pck),
            })
            self.assertEqual((out / "godot_xbox360.xex").read_bytes(), b"mock xex")
            self.assertEqual((out / "godot_xbox360.pck").read_bytes(), b"mock pck")

    def test_documentation_is_explicit_about_renderer_boundary(self):
        notes = (PORT / "PORTING_NOTES.md").read_text(encoding="utf-8").lower()
        self.assertIn("software canvas", notes)
        self.assertIn("does not implement", notes)
        self.assertIn("viewport", notes)


    def test_native_editor_exporter_registers_xbox360_xex_and_sidecar_pack(self):
        exporter = (PORT / "export/export.cpp").read_text(encoding="utf-8")
        header = (PORT / "export/export.h").read_text(encoding="utf-8")
        scsub = (PORT / "SCsub").read_text(encoding="utf-8")
        self.assertIn("register_xbox360_exporter", header)
        self.assertIn("class EditorExportPlatformXbox360 : public EditorExportPlatformPC", exporter)
        self.assertIn('set_name("Xbox 360")', exporter)
        self.assertIn('set_extension("xex")', exporter)
        self.assertIn('set_release_32("xbox360_release.xex")', exporter)
        self.assertIn('set_debug_32("xbox360_debug.xex")', exporter)
        self.assertIn('E->get().default_value = false', exporter)
        self.assertIn('p_option == "binary_format/64_bits" || p_option == "texture_format/s3tc"', exporter)
        self.assertIn('option == "texture_format/etc2"', exporter)
        self.assertIn('r_features->push_back("xbox360")', exporter)
        self.assertIn('r_features->push_back("powerpc")', exporter)
        self.assertIn("EditorExport::get_singleton()->add_export_platform(platform)", exporter)
        self.assertIn("const uint64_t bytes_read = file->get_buffer(xex.data(), length)", exporter)
        self.assertIn("bytes_read != length || read_error != OK", exporter)
        self.assertIn("file->store_buffer(xex.data(), xex.size())", exporter)
        self.assertIn("file->flush()", exporter)
        self.assertIn("std::vector<uint8_t> verify_buffer(64 * 1024)", exporter)
        self.assertIn("verify_length == xex.size()", exporter)
        self.assertIn("std::memcmp(verify_buffer.data(), xex.data() + verify_offset", exporter)
        self.assertIn("if (!verified || verify_error != OK)", exporter)
        # Godot 3.5.3's SConstruct discovers editor exporters by export/export.cpp.
        # The overlay is copied as a complete platform directory by the installer.
        self.assertTrue((PORT / "export/export.cpp").is_file())
        self.assertIn("export/export.cpp", "platform/xbox360/export/export.cpp")


    def test_viewport_renderer_implements_independent_targets(self):
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("struct RenderTargetData", header)
        self.assertIn("virtual RID render_target_create()", header)
        self.assertIn("render_target_update_texture", source)
        self.assertIn("configure_current_render_target", source)
        self.assertIn("xbox360_argb_source_over", source)
        revision_path = source.split("uint32_t RasterizerStorageXbox360::texture_get_revision", 1)[1].split("void RasterizerStorageXbox360::texture_allocate", 1)[0]
        select_path = source.split("void RasterizerXbox360::set_current_render_target", 1)[1].split("void RasterizerXbox360::restore_render_target", 1)[0]
        self.assertIn("texture_revisions[i].render_target", revision_path)
        self.assertIn("target->used = true;", revision_path)
        self.assertNotIn("target->used = true;", select_path)
        self.assertNotIn("(void)p_render_target;\n}", source[source.index("void RasterizerXbox360::set_current_render_target"):source.index("void RasterizerXbox360::clear_render_target")])

    def test_no_sampling_viewport_targets_do_not_publish_or_mark_used(self):
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        helper = (PORT / "viewport_helpers.h").read_text(encoding="utf-8")
        get_texture = source.split("RID RasterizerStorageXbox360::render_target_get_texture", 1)[1].split(
            "uint32_t RasterizerStorageXbox360::render_target_get_depth_texture_id", 1)[0]
        revision = source.split("uint32_t RasterizerStorageXbox360::texture_get_revision", 1)[1].split(
            "void RasterizerStorageXbox360::texture_allocate", 1)[0]
        update = source.split("void RasterizerStorageXbox360::render_target_update_texture", 1)[1].split(
            "void RasterizerStorageXbox360::bump_texture_revision", 1)[0]
        self.assertIn("xbox360_viewport_target_sampleable", helper)
        self.assertIn("xbox360_viewport_target_sampleable", get_texture)
        self.assertIn("xbox360_viewport_target_sampleable", revision)
        self.assertIn("RENDER_TARGET_NO_SAMPLING", update)
        self.assertIn("target->used = false", source)


    def test_light_shadows_and_sky_reflections_are_reported(self):
        platform = ROOT / "godot-port/platform/xbox360"
        renderer = (platform / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        header = (platform / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("RasterizerStorageXbox360::canvas_light_shadow_buffer_create", renderer)
        self.assertIn("unsupported feature: 2D light shadows", renderer)
        self.assertIn("sky radiance and reflection maps are unsupported", renderer)
        self.assertIn("unsupported_canvas_light_shadows_logged = false", header)
        self.assertIn("unsupported_sky_reflections_logged = false", header)

    def test_disabled_engine_modules_stay_recorded(self):
        detect = (ROOT / "godot-port/platform/xbox360/detect.py").read_text(encoding="utf-8")
        features = (ROOT / "FEATURES.md").read_text(encoding="utf-8")
        for module in ("enet", "upnp", "gdnative", "webm", "mobile_vr"):
            flag = "module_%s_enabled" % module
            self.assertRegex(detect, flag + r"\W+False")
            self.assertIn(flag, features)

    def test_viewport_unsupported_flags_are_reported(self):
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        for flag in (
                "UNSUPPORTED_RT_MSAA", "UNSUPPORTED_RT_FXAA", "UNSUPPORTED_RT_DEBANDING",
                "UNSUPPORTED_RT_SHARPEN", "UNSUPPORTED_RT_DEPTH_TEXTURE", "UNSUPPORTED_RT_EXTERNAL_TEXTURE"):
            self.assertIn(flag, header)
        self.assertIn("multisample antialiasing", renderer)
        self.assertIn("external render-target textures", renderer)
        self.assertIn("UNSUPPORTED_RT_DIMENSIONS", header)
        self.assertIn("UNSUPPORTED_RT_MEMORY_LIMIT", header)
        self.assertIn("UNSUPPORTED_RT_ALLOCATION", header)
        self.assertIn("p_width == target->width && p_height == target->height", renderer)
        self.assertIn("render-target allocation failure", renderer)
        resize = renderer.split("void RasterizerStorageXbox360::render_target_set_size", 1)[1].split("RID RasterizerStorageXbox360::render_target_get_texture", 1)[0]
        self.assertIn("render_target_update_texture(p_render_target)", resize)
        self.assertIn("report_unsupported_render_target_effect", renderer)

    def test_viewport_helpers(self):
        helper = PORT / "viewport_helpers.h"
        self.assertTrue(helper.is_file())
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "viewport_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_viewport_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])


    def test_nine_patch_canvas_command_is_implemented(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("case Command::TYPE_NINEPATCH", renderer)
        self.assertIn("draw_nine_patch(canvas", renderer)
        self.assertIn("XBOX360_NINE_PATCH_TILE_FIT", (PORT / "nine_patch_helpers.h").read_text(encoding="utf-8"))

    def test_nine_patch_helpers(self):
        helper = PORT / "nine_patch_helpers.h"
        self.assertTrue(helper.is_file())
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "nine_patch_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_nine_patch_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])


    def test_audio_driver_matches_godot_channel_pairs_and_xsdk_frame_layout(self):
        driver = (PORT / "audio_driver_xsdk.cpp").read_text(encoding="utf-8")
        converter = (PORT / "audio_frame_converter.h").read_text(encoding="utf-8")
        self.assertIn("channels = 6;", driver)
        self.assertIn("speaker_mode = SPEAKER_SURROUND_51;", driver)
        self.assertIn("audio_server_process(XSDK_AUDIO_FRAME_SAMPLES, driver->samples)", driver)
        self.assertIn("driver->samples, (uint32_t)driver->channels, frame, XSDK_AUDIO_FRAME_SAMPLES", driver)
        self.assertIn("channel * frame_samples + sample", converter)
        self.assertIn("source[sample * source_channels + channel]", converter)


    def test_audio_worker_handles_queue_timeout_and_closed_device(self):
        source = (PORT / "audio_driver_xsdk.cpp").read_text(encoding="utf-8")
        self.assertIn("xbox360_audio_frame_wait_action(", source)
        self.assertIn("case XBOX360_AUDIO_FRAME_STOP:", source)
        self.assertIn("case XBOX360_AUDIO_FRAME_TIMEOUT:", source)
        self.assertIn("case XBOX360_AUDIO_FRAME_ERROR:", source)
        self.assertIn('xsdk_log_write("godot audio: xsdk frame queue closed unexpectedly")', source)
        self.assertIn("xsdk_audio_queue_frame();", source)
        error_case = source[source.index("case XBOX360_AUDIO_FRAME_ERROR:"):source.index("case XBOX360_AUDIO_FRAME_READY:")]
        self.assertIn("xsdk frame wait failed", error_case)
        self.assertIn("worker_failed.set()", error_case)
        self.assertIn("active.clear()", error_case)
        self.assertIn("return;", error_case)
        self.assertIn("!worker_failed.is_set()", source)
        finish = source[source.index("void AudioDriverXsdk::finish()"):]
        self.assertLess(finish.index('close_audio_checked("driver finish")'), finish.index("thread.wait_to_finish()"))
        self.assertIn("close_audio_checked", finish)
        self.assertIn("xsdk_audio_close failed", source)

    def test_audio_queue_helpers(self):
        helper = PORT / "audio_queue_helpers.h"
        self.assertTrue(helper.is_file())
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "audio_queue_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_audio_queue_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])

    def test_save_lifecycle_helpers(self):
        helper = PORT / "save_lifecycle_helpers.h"
        self.assertTrue(helper.is_file())
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "save_lifecycle_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_save_lifecycle_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])

    def test_xam_dialogs_are_pumped_from_the_frame_loop(self):
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        self.assertIn("xsdk_xam_message_box", source)
        self.assertIn("xsdk_xam_keyboard", source)
        self.assertIn("xsdk_xam_wait(&xam_dialog_overlapped, 0, nullptr)", source)
        self.assertIn("xsdk_system_ui_open()", source)
        self.assertIn("poll_xam_dialog()", source)
        self.assertIn("XAM_OVERLAPPED xam_dialog_overlapped", header)
        self.assertIn("Vector<uint16_t> xam_dialog_keyboard_text", header)
        self.assertIn("call_deferred(xam_dialog_callback", source)
        self.assertIn("while (!xbox360_xam_dialog_should_exit(quit_requested, force_quit, xam_dialog_active))", source)
        self.assertIn("xbox360_xam_dialog_should_exit(quit_requested, force_quit, xam_dialog_active)", source)
        self.assertIn("xbox360_xam_dialog_start_action", source)
        self.assertIn("xbox360_xam_dialog_completion_action", source)
        keyboard_start = source.split("Error OS_Xbox360::dialog_input_text", 1)[1].split(
            "void OS_Xbox360::clear_xam_dialog", 1)[0]
        self.assertIn("xbox360_xam_dialog_start_action", keyboard_start)
        self.assertNotIn("if (status == ERROR_IO_PENDING)", keyboard_start)
        message_box = source.split("Error OS_Xbox360::dialog_show", 1)[1].split(
            "Error OS_Xbox360::dialog_input_text", 1)[0]
        self.assertLess(message_box.index("p_buttons.size() > XBOX360_XAM_MESSAGE_BOX_MAX_BUTTONS"),
                message_box.index("xam_dialog_buttons.resize(button_count)"))


    def test_shader_source_is_retained_for_material_render_modes(self):
        header = (PORT / "rasterizer_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("struct ShaderData : public RID_Data", header)
        self.assertIn("RID_Owner<ShaderData> shader_owner", header)
        self.assertIn("virtual RID shader_create()", header)
        self.assertIn("virtual void shader_set_code", header)
        self.assertIn("virtual String shader_get_code", header)
        self.assertIn("shader->code = p_code", source)
        self.assertIn("shader_get_code(shader)", source)
        free_method = source.split("bool RasterizerStorageXbox360::free", 1)[1].split("RID RasterizerStorageXbox360::_multimesh_create", 1)[0]
        self.assertIn("shader_owner.owns(p_rid)", free_method)
        self.assertIn("shader_owner.free(p_rid)", free_method)


    def test_texture_wrap_helpers(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "texture_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_texture_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])


    def test_material_cull_mode_helper(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "material_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_material_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])

    def test_xam_dialog_lifecycle_state_machine(self):
        helper = PORT / "xam_dialog_lifecycle_helpers.h"
        self.assertTrue(helper.is_file())
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "xam_dialog_lifecycle_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_xam_dialog_lifecycle_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])


    def test_xam_dialog_utf16_helpers(self):
        helper = PORT / "xam_dialog_helpers.h"
        self.assertTrue(helper.is_file())
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "xam_dialog_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_xam_dialog_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])


    def test_xam_save_wait_reports_long_pending_operations(self):
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        wait = source.split("static uint32_t xbox360_wait_for_save", 1)[1].split(
            "struct Xbox360ButtonMapping", 1)[0]
        self.assertIn("xsdk_save_wait(p_save, 30000)", wait)
        self.assertIn("xbox360_save_wait_action(p_status, ERROR_IO_PENDING, ERROR_IO_INCOMPLETE, true)", wait)
        self.assertIn("XBOX360_SAVE_WAIT_AGAIN", wait)
        self.assertIn("XAM save operation remains pending", wait)
        self.assertIn("wait_intervals * 30U", wait)


    def test_elapsed_ticks_use_monotonic_clock_not_wall_clock(self):
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        helpers = (PORT / "timer_helpers.h").read_text(encoding="utf-8")
        self.assertIn("clock_gettime(CLOCK_MONOTONIC", source)
        self.assertNotIn("KeQuerySystemTime(&ticks_start", source)
        self.assertIn("ticks_start_usec", header)
        self.assertIn("xbox360_monotonic_clamp_usec", source)
        self.assertIn("xbox360_timespec_to_usec", helpers)


    def test_timer_helpers_calendar_clock_and_timezone_contracts(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "timer_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_timer_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])

            # net_sockets.c includes this header as C, not C++. Keep its public
            # calendar return type valid in both language modes.
            c_source = Path(temp_dir) / "timer_helpers_c_test.c"
            c_source.write_text(
                '#include "timer_helpers.h"\n'
                'int main(void) {\n'
                '    Xbox360CalendarTime value = xbox360_unix_seconds_to_calendar(0);\n'
                '    return (value.year == 1970 && value.month == 1 && value.day == 1) ? 0 : 1;\n'
                '}\n',
                encoding="utf-8",
            )
            c_binary = Path(temp_dir) / "timer_helpers_c_test"
            subprocess.check_call([
                "cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(c_source), "-o", str(c_binary),
            ])
            subprocess.check_call([str(c_binary)])


    def test_poll_timeout_remaining_milliseconds(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "poll_timeout_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_poll_timeout_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])


    def test_controller_connection_transitions_drive_xam_polling(self):
        helper = (PORT / "controller_input_helpers.h").read_text(encoding="utf-8")
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("xbox360_controller_connection_transition", helper)
        self.assertIn("xbox360_controller_connection_transition(controller_connected[device], true)", source)
        self.assertIn("xbox360_trigger_axis_index(0), xbox360_trigger_axis_index(1)", source)
        self.assertIn("xbox360_vibration_expired(now, timestamp, duration)", source)
        self.assertIn("xbox360_trigger_axis_index(i - 4)", source)
        self.assertNotIn("JOY_AXIS_6, JOY_AXIS_7", source)
        self.assertIn("XBOX360_CONTROLLER_DISCONNECTED", helper)
        self.assertIn("xbox360_controller_poll_action", helper)
        self.assertIn("XBOX360_CONTROLLER_POLL_DISCONNECTED", source)
        self.assertIn("XBOX360_CONTROLLER_CONNECTED", source)
        for mapping in (
                "{ INPUT_GAMEPAD_A, JOY_XBOX_A }",
                "{ INPUT_GAMEPAD_B, JOY_XBOX_B }",
                "{ INPUT_GAMEPAD_X, JOY_XBOX_X }",
                "{ INPUT_GAMEPAD_Y, JOY_XBOX_Y }",
                "{ INPUT_GAMEPAD_LEFT_SHOULDER, JOY_L }",
                "{ INPUT_GAMEPAD_RIGHT_SHOULDER, JOY_R }",
                "{ INPUT_GAMEPAD_GUIDE, JOY_GUIDE }",
                "{ INPUT_GAMEPAD_DPAD_UP, JOY_DPAD_UP }",
                "{ INPUT_GAMEPAD_DPAD_RIGHT, JOY_DPAD_RIGHT }"):
            self.assertIn(mapping, source)
        self.assertIn("XamInputGetState((uint32_t)device, 0, &state)", source)
        self.assertIn("XamInputSetState((uint32_t)p_device, 0, &vibration)", source)
        self.assertIn("input->stop_joy_vibration(p_device)", source)
        self.assertIn("xbox360_axis_needs_event(last_axes[device][i], axes[i])", source)
        self.assertIn("xbox360_axis_neutral_value(i)", source)
        self.assertIn("send_axis(p_device, i < 4 ? i : xbox360_trigger_axis_index(i - 4), neutral_value)", source)
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "controller_input_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_controller_input_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])
        self.assertIn("magnitude < 10", (PORT / "audio_frame_converter.h").read_text(encoding="utf-8"))
        self.assertIn("return previous != current;", helper)
        retry_block = source.split("if (poll_action == XBOX360_CONTROLLER_POLL_RETRY)", 1)[1].split(
            "controller_last_error[device] = ERROR_SUCCESS;", 1)[0]
        self.assertLess(retry_block.index("update_controller_vibration(device)"),
                retry_block.index("continue;"))


    def test_os_data_config_and_cache_roots_use_title_user_storage(self):
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        for method in ("get_data_path", "get_config_path", "get_cache_path"):
            self.assertIn("virtual String " + method + "() const;", header)
            self.assertIn("String OS_Xbox360::" + method + "() const { return get_user_data_dir(); }", source)


    def test_os_reports_save_flush_failure_separately_from_close(self):
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("const uint32_t flush_status = user_data_save.flush_result;", source)
        self.assertIn("xbox360_save_unmount_succeeded(status, flush_status, ERROR_SUCCESS)", source)
        self.assertIn("close 0x%08X, flush 0x%08X", source)

    def test_textured_canvas_quad_applies_filter_to_both_triangles(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        quad = renderer.split("static void draw_textured_quad", 1)[1].split("static void draw_nine_patch", 1)[0]
        self.assertEqual(quad.count("packed_modulate, repeat_uv, filter, use_mirrored_repeat, clip_uv"), 2)

    def test_xsdk_fatx_path_patcher_is_idempotent(self):
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            (root / "src").mkdir()
            source = """#include <errno.h>
#include <stddef.h>
enum { XSDK_PATH_BYTES = 260 };
static const char *start_path(const char *path, const char *base, char resolved[XSDK_PATH_BYTES]) { return path; }
static int append_names(char resolved[XSDK_PATH_BYTES], const char *path)
{
	size_t root = 1;
	size_t length = 1;
	size_t name_bytes = 4;
	if (name_bytes > 0 && path[name_bytes - 1] == ':') {
		if (!start_at_drive(resolved, path, name_bytes)) return ENAMETOOLONG;
		return 0;
	} else if (name_bytes == 2 && path[0] == '.' && path[1] == '.') {
		return 0;
		} else if (name_bytes > 0 && !(name_bytes == 1 && path[0] == '.')) {
			const size_t separator_bytes = length > root ? 1 : 0;
		if (length + separator_bytes + name_bytes >= 260) return ENAMETOOLONG;
		return 0;
	}
	return 0;
}
int xsdk_path_resolve(int dir_fd, const char *path, char resolved[XSDK_PATH_BYTES]) {
	char base[XSDK_PATH_BYTES] = {0};
	const char *rest = start_path(path, base, resolved);
	if (!rest) return ENAMETOOLONG;
	return append_names(resolved, rest);
}
"""
            path_file = root / "src" / "path.c"
            path_file.write_text(source, encoding="utf-8")
            patcher = ROOT / "scripts" / "patch_xsdk_fatx_paths.py"
            command = ["python3", str(patcher), "--root", str(root), "--allow-unpinned"]
            subprocess.check_call(command)
            patched = path_file.read_text(encoding="utf-8")
            self.assertIn("xbox360_fatx_component_error", patched)
            self.assertIn("const int drive_error = xbox360_fatx_drive_prefix_error(path, name_bytes - 1);", patched)
            self.assertIn("xbox360_fatx_drive_prefix_error", patched)
            self.assertIn("const int initial_drive_error", patched)
            self.assertIn("name_bytes - 1", patched)
            self.assertIn("if (length == 0)", patched)
            self.assertIn("FATX_MAX_COMPONENT_BYTES", patched)
            self.assertIn("return EILSEQ;", patched)
            self.assertIn("if (component_error) return component_error;", patched)
            fixed_time_ns = 1_600_000_000_000_000_000
            os.utime(path_file, ns=(fixed_time_ns, fixed_time_ns))
            subprocess.check_call(command)
            self.assertEqual(path_file.read_text(encoding="utf-8"), patched)
            self.assertEqual(path_file.stat().st_mtime_ns, fixed_time_ns)

    def test_fatx_path_helpers(self):
        helper = PORT / "fatx_path_helpers.h"
        self.assertTrue(helper.is_file())
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "fatx_path_helpers_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_fatx_path_helpers.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])

    def test_xex_template_title_id_override_is_explicit(self):
        source = (PORT / "SCsub").read_text(encoding="utf-8")
        self.assertIn('title_id = os.environ.get("XBOX360_TITLE_ID", "474F4432")', source)
        self.assertIn('"--title-id", shlex.quote(title_id)', source)

    def test_xex_build_verifies_the_generated_manifest(self):
        build = (ROOT / "scripts/build_godot_port.sh").read_text(encoding="utf-8")
        verifier = ROOT / "scripts/verify_build_manifest.py"
        self.assertTrue(verifier.is_file())
        self.assertIn('verify_build_manifest', (ROOT / "scripts/write_build_manifest.py").read_text(encoding="utf-8"))
        self.assertIn('verify_build_manifest.py" "$ROOT_DIR/godot-port/$XBOX360_XEX_NAME"', build)

    def test_xex_build_writes_pinned_checksum_manifest(self):
        build = (ROOT / "scripts/build_godot_port.sh").read_text(encoding="utf-8")
        manifest = (ROOT / "scripts/write_build_manifest.py").read_text(encoding="utf-8")
        self.assertIn("scripts/write_build_manifest.py", build)
        self.assertIn('"$ROOT_DIR/godot-port/$XBOX360_XEX_NAME"', build)
        self.assertIn("PINNED_GODOT_COMMIT = \"6c814135b69d4e703956bacc2073b4b179ff5a00\"", manifest)
        self.assertIn("PINNED_XSDK_COMMIT = \"9e6de98f6b5d737bce0fecd2864edae94bdd2637\"", manifest)
        self.assertIn('"sha256": sha256_file(xex_path)', manifest)

    def test_xex_title_metadata_validation_is_wired_into_build(self):
        helper = PORT / "title_metadata.py"
        self.assertTrue(helper.is_file())
        scsub = (PORT / "SCsub").read_text(encoding="utf-8")
        build = (ROOT / "scripts/build_godot_port.sh").read_text(encoding="utf-8")
        self.assertIn("from title_metadata import validate_title_metadata", scsub)
        self.assertIn("validate_title_metadata(", scsub)
        self.assertIn("title_metadata.py", build)
        self.assertIn("XBOX360_TITLE_ID XBOX360_TITLE_NAME XBOX360_TITLE_VERSION", build)
        self.assertIn("title_metadata.py", scsub)

    def test_user_data_root_is_explicit_with_and_without_xam_save(self):
        helper = PORT / "user_data_path.h"
        self.assertTrue(helper.is_file())
        source = (PORT / "os_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn('return String(xbox360_user_data_root(user_data_mounted));', source)
        with tempfile.TemporaryDirectory() as temp_dir:
            binary = Path(temp_dir) / "user_data_path_test"
            subprocess.check_call([
                "c++", "-std=c++11", "-Wall", "-Wextra", "-Werror",
                "-I", str(PORT), str(ROOT / "tests/test_user_data_path.cpp"),
                "-o", str(binary),
            ])
            subprocess.check_call([str(binary)])


    def test_os_dialog_overrides_are_declared_once(self):
        header = (PORT / "os_xbox360.h").read_text(encoding="utf-8")
        self.assertEqual(len(re.findall(r"\bvirtual\s+Error\s+dialog_show\s*\(", header)), 1)
        self.assertEqual(len(re.findall(r"\bvirtual\s+Error\s+dialog_input_text\s*\(", header)), 1)

    def test_font_glyphs_use_the_implemented_textured_region_path(self):
        renderer = (PORT / "rasterizer_xbox360.cpp").read_text(encoding="utf-8")
        self.assertIn("case Command::TYPE_RECT:", renderer)
        self.assertIn("draw_textured_quad(canvas, item_transform, rect->rect, rect->source", renderer)
        self.assertIn("get_texture_cache(rect->texture)", renderer)
        self.assertIn("image->convert(Image::FORMAT_RGBA8)", renderer)
        software_tests = (ROOT / "tests/test_software_canvas.cpp").read_text(encoding="utf-8")
        self.assertIn("glyph_texel", software_tests)
        self.assertIn("0xFF406080u", software_tests)


if __name__ == "__main__":
    unittest.main(verbosity=2)
