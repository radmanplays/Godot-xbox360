#ifndef GODOT_XBOX360_POLL_TIMEOUT_HELPERS_H
#define GODOT_XBOX360_POLL_TIMEOUT_HELPERS_H

#include <stdint.h>

/* Convert a monotonic elapsed interval into poll()'s signed millisecond
 * timeout. The caller supplies the API-specific infinite-wait sentinel:
 * net_poll uses UINT32_MAX, while net_recv_timeout uses zero. Round positive
 * fractions up so poll() does not time out before the requested deadline. */
static inline int xbox360_poll_timeout_remaining_ms(uint64_t p_start_usec,
        uint32_t p_timeout_ms, uint32_t p_infinite_timeout, uint64_t p_now_usec) {
    if (p_timeout_ms == p_infinite_timeout) return -1;
    const uint64_t timeout_usec = (uint64_t)p_timeout_ms * 1000ULL;
    const uint64_t elapsed_usec = p_now_usec >= p_start_usec ?
            p_now_usec - p_start_usec : 0;
    if (elapsed_usec >= timeout_usec) return 0;
    const uint64_t remaining_usec = timeout_usec - elapsed_usec;
    const uint64_t remaining_ms = (remaining_usec + 999ULL) / 1000ULL;
    return remaining_ms > 0x7FFFFFFFULL ? 0x7FFFFFFF : (int)remaining_ms;
}

#endif
