#include <assert.h>
#include <errno.h>
#include "resource_path_helpers.h"
#include "tls_error_helpers.h"

int main() {
    assert(xbox360_path_root("res://main.tscn") == XBOX360_PATH_RES);
    assert(xbox360_path_root("RES:/main.tscn") == XBOX360_PATH_RES);
    assert(xbox360_path_root("user://save.cfg") == XBOX360_PATH_USER);
    assert(xbox360_path_root("USER:\\save.cfg") == XBOX360_PATH_USER);
    assert(xbox360_path_root("game:/godot_xbox360.xex") == XBOX360_PATH_GAME);
    assert(xbox360_path_root("save:/godot_user_data/config.cfg") == XBOX360_PATH_SAVE);
    assert(xbox360_path_root("save.cfg") == XBOX360_PATH_NATIVE);
    assert(xbox360_path_root("relative/dir/file.txt") == XBOX360_PATH_NATIVE);
    assert(xbox360_path_root("/absolute/path") == XBOX360_PATH_INVALID);
    assert(xbox360_path_root("cache:/file") == XBOX360_PATH_INVALID);
    assert(xbox360_path_root("http://example.com") == XBOX360_PATH_INVALID);
    assert(xbox360_path_root("") == XBOX360_PATH_INVALID);
    assert(xbox360_path_root(nullptr) == XBOX360_PATH_INVALID);

    assert(xbox360_path_mount_root(XBOX360_PATH_RES, false) != nullptr);
    assert(xbox360_path_mount_root(XBOX360_PATH_RES, true)[0] == 'g');
    assert(xbox360_path_mount_root(XBOX360_PATH_USER, true)[0] == 's');
    assert(xbox360_path_mount_root(XBOX360_PATH_USER, false)[0] == 'g');
    assert(xbox360_path_mount_root(XBOX360_PATH_SAVE, false)[0] == 's');
    assert(xbox360_path_mount_root(XBOX360_PATH_INVALID, true) == nullptr);
    assert(!xbox360_path_is_persistent_writable(XBOX360_PATH_RES, true));
    assert(!xbox360_path_is_persistent_writable(XBOX360_PATH_USER, false));
    assert(xbox360_path_is_persistent_writable(XBOX360_PATH_USER, true));
    assert(xbox360_path_is_persistent_writable(XBOX360_PATH_SAVE, true));

    assert(xbox360_socket_errno_class(EAGAIN) == XBOX360_SOCKET_ERR_WOULD_BLOCK);
#ifdef EWOULDBLOCK
    assert(xbox360_socket_errno_class(EWOULDBLOCK) == XBOX360_SOCKET_ERR_WOULD_BLOCK);
#endif
    assert(xbox360_socket_errno_class(EINTR) == XBOX360_SOCKET_ERR_RETRY);
    assert(xbox360_socket_errno_class(EPIPE) == XBOX360_SOCKET_ERR_RESET);
    assert(xbox360_socket_errno_class(ECONNRESET) == XBOX360_SOCKET_ERR_RESET);
    assert(xbox360_socket_errno_class(ETIMEDOUT) == XBOX360_SOCKET_ERR_TIMEOUT);
    assert(xbox360_socket_errno_class(ENETUNREACH) == XBOX360_SOCKET_ERR_UNREACHABLE);
    assert(xbox360_socket_errno_class(EINVAL) == XBOX360_SOCKET_ERR_OTHER);
    assert(xbox360_socket_errno_is_would_block(EAGAIN));
    assert(!xbox360_socket_errno_is_would_block(EINTR));
    assert(xbox360_mbedtls_errno_is_retryable(EAGAIN));
    assert(xbox360_mbedtls_errno_is_retryable(EINTR));
    assert(!xbox360_mbedtls_errno_is_retryable(ECONNRESET));
    assert(xbox360_socket_errno_closes_connection(EPIPE));
    assert(xbox360_socket_errno_closes_connection(ETIMEDOUT));
    assert(xbox360_socket_errno_closes_connection(ENETUNREACH));
    assert(!xbox360_socket_errno_closes_connection(EAGAIN));

    assert(xbox360_mbedtls_error_action(0) == XBOX360_TLS_ACTION_OK);
    assert(xbox360_mbedtls_error_action(XBOX360_MBEDTLS_ERR_SSL_WANT_READ) == XBOX360_TLS_ACTION_RETRY);
    assert(xbox360_mbedtls_error_action(XBOX360_MBEDTLS_ERR_SSL_WANT_WRITE) == XBOX360_TLS_ACTION_RETRY);
    assert(xbox360_mbedtls_error_action(XBOX360_MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) == XBOX360_TLS_ACTION_EOF);
    assert(xbox360_mbedtls_error_action(XBOX360_MBEDTLS_ERR_NET_RECV_FAILED) == XBOX360_TLS_ACTION_CONNECTION_ERROR);
    assert(xbox360_mbedtls_error_action(-1) == XBOX360_TLS_ACTION_CONNECTION_ERROR);
    return 0;
}
