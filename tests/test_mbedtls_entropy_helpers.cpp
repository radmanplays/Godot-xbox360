#include "mbedtls_entropy_helpers.h"

#include <assert.h>
#include <string.h>

struct EntropyFixture {
    size_t calls;
    size_t lengths[4];
    int fail_call;
};
static EntropyFixture *current_fixture = nullptr;

static int fake_getentropy(void *p_buffer, size_t p_length) {
    EntropyFixture *fixture = current_fixture;
    const size_t call = fixture->calls++;
    assert(call < 4);
    fixture->lengths[call] = p_length;
    if ((int)call == fixture->fail_call) return -1;
    memset(p_buffer, 0xA5, p_length);
    return 0;
}

int main() {
    unsigned char bytes[600];
    memset(bytes, 0, sizeof(bytes));
    EntropyFixture fixture = {0, {0, 0, 0, 0}, -1};
    current_fixture = &fixture;
    assert(xbox360_mbedtls_entropy_fill(bytes, sizeof(bytes), fake_getentropy) == 0);
    assert(fixture.calls == 3);
    assert(fixture.lengths[0] == 256);
    assert(fixture.lengths[1] == 256);
    assert(fixture.lengths[2] == 88);
    for (size_t i = 0; i < sizeof(bytes); ++i) assert(bytes[i] == 0xA5);

    fixture = EntropyFixture{0, {0, 0, 0, 0}, 1};
    current_fixture = &fixture;
    memset(bytes, 0, sizeof(bytes));
    assert(xbox360_mbedtls_entropy_fill(bytes, sizeof(bytes), fake_getentropy) == -1);
    assert(fixture.calls == 2);
    assert(bytes[0] == 0xA5);
    assert(bytes[255] == 0xA5);
    assert(bytes[256] == 0);

    fixture = EntropyFixture{0, {0, 0, 0, 0}, -1};
    current_fixture = &fixture;
    assert(xbox360_mbedtls_entropy_fill(nullptr, 1, fake_getentropy) == -1);
    assert(xbox360_mbedtls_entropy_fill(bytes, 0, nullptr) == -1);
    assert(xbox360_mbedtls_entropy_fill(nullptr, 0, fake_getentropy) == 0);
    return 0;
}
