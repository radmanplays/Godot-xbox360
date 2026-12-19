#ifndef GODOT_XBOX360_TLS_ERROR_HELPERS_H
#define GODOT_XBOX360_TLS_ERROR_HELPERS_H
#include <errno.h>

/* Godot 3.5.3 socket and Mbed TLS 2.28.4 error classification.
 * Pinned references:
 *   drivers/unix/net_socket_posix.cpp  (_get_socket_error, connect_to_host)
 *   modules/mbedtls/stream_peer_mbedtls.cpp (put_partial_data/get_partial_data)
 *   thirdparty/mbedtls/library/net_sockets.c (recv/send callbacks)
 * These helpers are host-tested; they do not replace a target TLS handshake. */
enum Xbox360SocketErrnoClass {
    XBOX360_SOCKET_ERR_WOULD_BLOCK = 0,
    XBOX360_SOCKET_ERR_RETRY,
    XBOX360_SOCKET_ERR_RESET,
    XBOX360_SOCKET_ERR_TIMEOUT,
    XBOX360_SOCKET_ERR_UNREACHABLE,
    XBOX360_SOCKET_ERR_OTHER
};

static inline enum Xbox360SocketErrnoClass xbox360_socket_errno_class(int p_errno) {
    if (p_errno == EAGAIN
#ifdef EWOULDBLOCK
            || p_errno == EWOULDBLOCK
#endif
    ) {
        return XBOX360_SOCKET_ERR_WOULD_BLOCK;
    }
    if (p_errno == EINTR) return XBOX360_SOCKET_ERR_RETRY;
    if (p_errno == EPIPE
#ifdef ECONNRESET
            || p_errno == ECONNRESET
#endif
#ifdef ECONNABORTED
            || p_errno == ECONNABORTED
#endif
    ) {
        return XBOX360_SOCKET_ERR_RESET;
    }
    if (p_errno == ETIMEDOUT) return XBOX360_SOCKET_ERR_TIMEOUT;
    if (p_errno == ENETUNREACH
#ifdef EHOSTUNREACH
            || p_errno == EHOSTUNREACH
#endif
    ) {
        return XBOX360_SOCKET_ERR_UNREACHABLE;
    }
    return XBOX360_SOCKET_ERR_OTHER;
}

/* Godot's NetSocketPosix::_get_socket_error() recognizes only EAGAIN /
 * EWOULDBLOCK as ERR_NET_WOULD_BLOCK; other errno values become
 * ERR_NET_OTHER (and callers return ERR_BUSY for would-block, FAILED
 * otherwise). Keep that behavior explicit for the xsdk/XAM port. */
static inline bool xbox360_socket_errno_is_would_block(int p_errno) {
    return xbox360_socket_errno_class(p_errno) == XBOX360_SOCKET_ERR_WOULD_BLOCK;
}

/* Whether the Mbed TLS socket callback should turn this errno into
 * MBEDTLS_ERR_SSL_WANT_READ / WANT_WRITE (or retry the poll). */
static inline bool xbox360_mbedtls_errno_is_retryable(int p_errno) {
    return xbox360_socket_errno_class(p_errno) == XBOX360_SOCKET_ERR_WOULD_BLOCK ||
            xbox360_socket_errno_class(p_errno) == XBOX360_SOCKET_ERR_RETRY;
}

/* Whether the socket layer should close the connection after this errno. */
static inline bool xbox360_socket_errno_closes_connection(int p_errno) {
    const enum Xbox360SocketErrnoClass value = xbox360_socket_errno_class(p_errno);
    return value == XBOX360_SOCKET_ERR_RESET || value == XBOX360_SOCKET_ERR_TIMEOUT ||
            value == XBOX360_SOCKET_ERR_UNREACHABLE;
}

/* Mbed TLS 2.28.4 result action for StreamPeerMbedTLS parity. */
enum Xbox360TlsActionResult {
    XBOX360_TLS_ACTION_OK = 0,
    XBOX360_TLS_ACTION_RETRY,
    XBOX360_TLS_ACTION_EOF,
    XBOX360_TLS_ACTION_CONNECTION_ERROR
};

/* Numerical values from Mbed TLS 2.28.4 ssl.h / net.h; kept here so the host
 * helper test does not need the thirdparty headers. */
enum {
    XBOX360_MBEDTLS_ERR_NET_RECV_FAILED = -0x004C,
    XBOX360_MBEDTLS_ERR_SSL_WANT_READ = -0x6900,
    XBOX360_MBEDTLS_ERR_SSL_WANT_WRITE = -0x6880,
    XBOX360_MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY = -0x7780
};

static inline enum Xbox360TlsActionResult xbox360_mbedtls_error_action(int p_result) {
    if (p_result == 0) return XBOX360_TLS_ACTION_OK;
    if (p_result == XBOX360_MBEDTLS_ERR_SSL_WANT_READ ||
            p_result == XBOX360_MBEDTLS_ERR_SSL_WANT_WRITE) {
        /* Godot 3.5.3 returns OK with zero bytes, not ERR_BUSY. */
        return XBOX360_TLS_ACTION_RETRY;
    }
    if (p_result == XBOX360_MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) {
        /* Godot maps a clean TLS close to ERR_FILE_EOF. */
        return XBOX360_TLS_ACTION_EOF;
    }
    return XBOX360_TLS_ACTION_CONNECTION_ERROR;
}

#endif
