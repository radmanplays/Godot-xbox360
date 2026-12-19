#include <assert.h>
#include <stdint.h>

#include "xam_dialog_helpers.h"

int main() {
    const uint32_t source[] = { 0x41U, 0x1F600U, 0xE9U, 0xD800U, 0x110000U };
    const size_t required = xbox360_utf16_encoded_length(source, sizeof(source) / sizeof(source[0]));
    assert(required == 6);
    uint16_t encoded[6] = {};
    size_t written = 0;
    assert(xbox360_utf16_encode(source, 5, encoded, 6, &written));
    assert(written == 6);
    assert(encoded[0] == 0x41U);
    assert(encoded[1] == 0xD83DU && encoded[2] == 0xDE00U);
    assert(encoded[3] == 0xE9U && encoded[4] == 0xFFFDU && encoded[5] == 0xFFFDU);
    assert(!xbox360_utf16_encode(source, 5, encoded, 5, &written));

    const uint16_t round_trip[] = { 0x41U, 0xD83DU, 0xDE00U, 0xE9U, 0xD800U, 0xDC00U };
    size_t index = 0;
    assert(xbox360_utf16_decode_next(round_trip, 6, &index) == 0x41U);
    assert(xbox360_utf16_decode_next(round_trip, 6, &index) == 0x1F600U);
    assert(xbox360_utf16_decode_next(round_trip, 6, &index) == 0xE9U);
    assert(xbox360_utf16_decode_next(round_trip, 6, &index) == 0x10000U);
    assert(index == 6);
    const uint16_t invalid[] = { 0xD800U, 0xDC00U, 0xD800U, 0x41U };
    index = 2;
    assert(xbox360_utf16_decode_next(invalid, 4, &index) == 0xFFFDU);
    assert(index == 3);
    return 0;
}
