#include "audio_queue_helpers.h"
#include <assert.h>
#include <stdint.h>

int main() {
    const uint32_t success = 0;
    const uint32_t timeout = 0x00000102u;
    const uint32_t closed = 0xC0000008u;
    const uint32_t fault = 0xC0000001u;

    assert(xbox360_audio_frame_wait_action(success, true, false, success, timeout, closed) ==
            XBOX360_AUDIO_FRAME_READY);
    assert(xbox360_audio_frame_wait_action(success, false, false, success, timeout, closed) ==
            XBOX360_AUDIO_FRAME_ERROR);
    assert(xbox360_audio_frame_wait_action(timeout, false, false, success, timeout, closed) ==
            XBOX360_AUDIO_FRAME_TIMEOUT);
    assert(xbox360_audio_frame_wait_action(closed, false, false, success, timeout, closed) ==
            XBOX360_AUDIO_FRAME_STOP);
    assert(xbox360_audio_frame_wait_action(fault, false, false, success, timeout, closed) ==
            XBOX360_AUDIO_FRAME_ERROR);
    assert(xbox360_audio_frame_wait_action(timeout, false, true, success, timeout, closed) ==
            XBOX360_AUDIO_FRAME_STOP);
    assert(xbox360_audio_frame_wait_action(fault, false, true, success, timeout, closed) ==
            XBOX360_AUDIO_FRAME_STOP);
    return 0;
}
