#ifndef GODOT_XBOX360_MBEDTLS_ENTROPY_HELPERS_H
#define GODOT_XBOX360_MBEDTLS_ENTROPY_HELPERS_H

#include <stddef.h>
#include <stdint.h>

/* xsdk's getentropy() follows POSIX and rejects requests larger than 256
 * bytes. Mbed TLS may ask its platform entropy source for a larger buffer,
 * so split the request without weakening the underlying XeCryptRandom source. */
enum { XBOX360_GETENTROPY_MAX_BYTES = 256 };

typedef int (*Xbox360GetEntropyFn)(void *p_buffer, size_t p_length);

static inline int xbox360_mbedtls_entropy_fill(
        unsigned char *p_output, size_t p_length, Xbox360GetEntropyFn p_getentropy) {
    if ((!p_output && p_length != 0) || !p_getentropy) return -1;

    while (p_length > 0) {
        const size_t max_chunk = (size_t)XBOX360_GETENTROPY_MAX_BYTES;
        const size_t chunk = p_length > max_chunk ? max_chunk : p_length;
        if (p_getentropy(p_output, chunk) != 0) return -1;
        p_output += chunk;
        p_length -= chunk;
    }
    return 0;
}

#endif
