#ifndef GODOT_XBOX360_SAVE_LIFECYCLE_HELPERS_H
#define GODOT_XBOX360_SAVE_LIFECYCLE_HELPERS_H
#include <stdbool.h>
#include <stdint.h>

typedef enum Xbox360SaveWaitAction {
    XBOX360_SAVE_WAIT_RETURN = 0,
    XBOX360_SAVE_WAIT_START,
    XBOX360_SAVE_WAIT_AGAIN
} Xbox360SaveWaitAction;

/* The first pending result starts an overlapped wait; only IO_INCOMPLETE
 * from an active wait retries it. Every other status is terminal. */
static inline Xbox360SaveWaitAction xbox360_save_wait_action(
        uint32_t p_status, uint32_t p_pending_status, uint32_t p_incomplete_status,
        bool p_wait_started) {
    if (!p_wait_started)
        return p_status == p_pending_status ? XBOX360_SAVE_WAIT_START : XBOX360_SAVE_WAIT_RETURN;
    return p_status == p_incomplete_status ? XBOX360_SAVE_WAIT_AGAIN : XBOX360_SAVE_WAIT_RETURN;
}

/* xsdk_save_unmount flushes then closes. The call's return value reports the
 * close path; XsdkSave::flush_result independently records the flush result. */
static inline bool xbox360_save_unmount_succeeded(
        uint32_t p_unmount_status, uint32_t p_flush_status, uint32_t p_success_status) {
    return p_unmount_status == p_success_status && p_flush_status == p_success_status;
}
#endif
