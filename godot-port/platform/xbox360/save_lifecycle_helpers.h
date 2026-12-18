#ifndef GODOT_XBOX360_SAVE_LIFECYCLE_HELPERS_H
#define GODOT_XBOX360_SAVE_LIFECYCLE_HELPERS_H
#include <stdbool.h>
#include <stdint.h>

/* xsdk_save_unmount flushes then closes. The call's return value reports the
 * close path; XsdkSave::flush_result independently records the flush result. */
static inline bool xbox360_save_unmount_succeeded(
        uint32_t p_unmount_status, uint32_t p_flush_status, uint32_t p_success_status) {
    return p_unmount_status == p_success_status && p_flush_status == p_success_status;
}
#endif
