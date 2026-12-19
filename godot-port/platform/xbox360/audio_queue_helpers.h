#ifndef GODOT_XBOX360_AUDIO_QUEUE_HELPERS_H
#define GODOT_XBOX360_AUDIO_QUEUE_HELPERS_H

#include <stdbool.h>
#include <stdint.h>

/* xsdk_audio_next_frame() has a narrow result contract: success with a frame
 * ready to fill, timeout when no queue slot became free, and invalid handle
 * after the device closed. Keep those conditions distinct from a generic
 * device error so the feeder can terminate on an unexpected wait failure instead of retrying forever. */
enum Xbox360AudioFrameWaitAction {
    XBOX360_AUDIO_FRAME_READY,
    XBOX360_AUDIO_FRAME_TIMEOUT,
    XBOX360_AUDIO_FRAME_ERROR,
    XBOX360_AUDIO_FRAME_STOP
};

static inline Xbox360AudioFrameWaitAction xbox360_audio_frame_wait_action(
        uint32_t p_status, bool p_frame_valid, bool p_stopping,
        uint32_t p_success_status, uint32_t p_timeout_status, uint32_t p_closed_status) {
    if (p_stopping || p_status == p_closed_status) return XBOX360_AUDIO_FRAME_STOP;
    if (p_status == p_timeout_status) return XBOX360_AUDIO_FRAME_TIMEOUT;
    if (p_status != p_success_status || !p_frame_valid) return XBOX360_AUDIO_FRAME_ERROR;
    return XBOX360_AUDIO_FRAME_READY;
}

#endif
