#include "save_lifecycle_helpers.h"
#include <assert.h>
#include <stdint.h>
int main() {
    const uint32_t success = 0;
    const uint32_t failure = 0xC0000001u;
    const uint32_t pending = 0x00000103u;
    assert(xbox360_save_wait_action(success, pending, 0x00000102u, false) == XBOX360_SAVE_WAIT_RETURN);
    assert(xbox360_save_wait_action(failure, pending, 0x00000102u, false) == XBOX360_SAVE_WAIT_RETURN);
    assert(xbox360_save_wait_action(pending, pending, 0x00000102u, false) == XBOX360_SAVE_WAIT_START);
    assert(xbox360_save_wait_action(0x00000102u, pending, 0x00000102u, true) == XBOX360_SAVE_WAIT_AGAIN);
    assert(xbox360_save_wait_action(success, pending, 0x00000102u, true) == XBOX360_SAVE_WAIT_RETURN);
    assert(xbox360_save_wait_action(failure, pending, 0x00000102u, true) == XBOX360_SAVE_WAIT_RETURN);
    assert(xbox360_save_unmount_succeeded(success, success, success));
    assert(!xbox360_save_unmount_succeeded(failure, success, success));
    assert(!xbox360_save_unmount_succeeded(success, failure, success));
    assert(!xbox360_save_unmount_succeeded(pending, success, success));
    assert(!xbox360_save_unmount_succeeded(success, pending, success));
    return 0;
}
