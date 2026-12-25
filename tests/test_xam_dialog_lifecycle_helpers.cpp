#include "xam_dialog_lifecycle_helpers.h"
#include <assert.h>
#include <stdint.h>

int main() {
    const uint32_t success = 0;
    const uint32_t pending = 0x000003E5u;
    const uint32_t incomplete = 0x000003E4u;
    const uint32_t cancelled = 0x00000005u;
    const uint32_t failure = 0x80070005u;

    assert(xbox360_xam_dialog_start_action(success, pending, success) ==
            XBOX360_XAM_DIALOG_START_SUCCESS);
    assert(xbox360_xam_dialog_start_action(pending, pending, success) ==
            XBOX360_XAM_DIALOG_START_PENDING);
    assert(xbox360_xam_dialog_start_action(cancelled, pending, success) ==
            XBOX360_XAM_DIALOG_START_FAILED);
    assert(xbox360_xam_dialog_start_action(failure, pending, success) ==
            XBOX360_XAM_DIALOG_START_FAILED);

    assert(xbox360_xam_dialog_completion_action(incomplete, incomplete, success) ==
            XBOX360_XAM_DIALOG_COMPLETION_WAIT);
    assert(xbox360_xam_dialog_completion_action(success, incomplete, success) ==
            XBOX360_XAM_DIALOG_COMPLETION_SUCCESS);
    assert(xbox360_xam_dialog_completion_action(cancelled, incomplete, success) ==
            XBOX360_XAM_DIALOG_COMPLETION_ERROR);
    assert(xbox360_xam_dialog_completion_action(failure, incomplete, success) ==
            XBOX360_XAM_DIALOG_COMPLETION_ERROR);

    assert(!xbox360_xam_dialog_should_exit(false, false, false));
    assert(xbox360_xam_dialog_should_exit(true, false, false));
    assert(xbox360_xam_dialog_should_exit(false, true, false));
    assert(!xbox360_xam_dialog_should_exit(true, false, true));
    assert(!xbox360_xam_dialog_should_exit(false, true, true));
    return 0;
}
