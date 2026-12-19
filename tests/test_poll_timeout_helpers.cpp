#include "poll_timeout_helpers.h"
#include <assert.h>
#include <stdint.h>

int main() {
    const uint64_t start = 1000000ULL;
    assert(xbox360_poll_timeout_remaining_ms(start, UINT32_MAX, UINT32_MAX, start) == -1);
    assert(xbox360_poll_timeout_remaining_ms(start, 0, 0, start) == -1);
    assert(xbox360_poll_timeout_remaining_ms(start, 0, UINT32_MAX, start) == 0);
    assert(xbox360_poll_timeout_remaining_ms(start, UINT32_MAX, 0, start) == 0x7FFFFFFF);
    assert(xbox360_poll_timeout_remaining_ms(start, 100, UINT32_MAX, start) == 100);
    assert(xbox360_poll_timeout_remaining_ms(start, 100, UINT32_MAX, start + 1) == 100);
    assert(xbox360_poll_timeout_remaining_ms(start, 100, UINT32_MAX, start + 49001) == 51);
    assert(xbox360_poll_timeout_remaining_ms(start, 100, UINT32_MAX, start + 99999) == 1);
    assert(xbox360_poll_timeout_remaining_ms(start, 100, UINT32_MAX, start + 100000) == 0);
    assert(xbox360_poll_timeout_remaining_ms(start, 100, UINT32_MAX, start - 1) == 100);
    assert(xbox360_poll_timeout_remaining_ms(start, UINT32_MAX - 1U, UINT32_MAX, start) == 0x7FFFFFFF);
    return 0;
}
