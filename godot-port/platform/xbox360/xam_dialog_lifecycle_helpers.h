#ifndef XBOX360_XAM_DIALOG_LIFECYCLE_HELPERS_H
#define XBOX360_XAM_DIALOG_LIFECYCLE_HELPERS_H

#include <stdbool.h>
#include <stdint.h>

typedef enum Xbox360XamDialogStartAction {
    XBOX360_XAM_DIALOG_START_FAILED = 0,
    XBOX360_XAM_DIALOG_START_SUCCESS,
    XBOX360_XAM_DIALOG_START_PENDING
} Xbox360XamDialogStartAction;

typedef enum Xbox360XamDialogCompletionAction {
    XBOX360_XAM_DIALOG_COMPLETION_ERROR = 0,
    XBOX360_XAM_DIALOG_COMPLETION_SUCCESS,
    XBOX360_XAM_DIALOG_COMPLETION_WAIT
} Xbox360XamDialogCompletionAction;

static inline Xbox360XamDialogStartAction xbox360_xam_dialog_start_action(
        uint32_t p_status, uint32_t p_pending_status, uint32_t p_success_status) {
    if (p_status == p_pending_status) return XBOX360_XAM_DIALOG_START_PENDING;
    if (p_status == p_success_status) return XBOX360_XAM_DIALOG_START_SUCCESS;
    return XBOX360_XAM_DIALOG_START_FAILED;
}

static inline Xbox360XamDialogCompletionAction xbox360_xam_dialog_completion_action(
        uint32_t p_status, uint32_t p_incomplete_status, uint32_t p_success_status) {
    if (p_status == p_incomplete_status) return XBOX360_XAM_DIALOG_COMPLETION_WAIT;
    if (p_status == p_success_status) return XBOX360_XAM_DIALOG_COMPLETION_SUCCESS;
    return XBOX360_XAM_DIALOG_COMPLETION_ERROR;
}

static inline bool xbox360_xam_dialog_should_exit(
        bool p_quit_requested, bool p_force_quit, bool p_dialog_active) {
    return (p_quit_requested || p_force_quit) && !p_dialog_active;
}

#endif
