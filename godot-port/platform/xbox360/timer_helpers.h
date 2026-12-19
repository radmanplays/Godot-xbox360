#ifndef GODOT_XBOX360_TIMER_HELPERS_H
#define GODOT_XBOX360_TIMER_HELPERS_H

#include <stdint.h>

/* xsdk documents its GPU clock at 498.75 ticks per microsecond (1995/4).
 * Split the division to avoid overflowing when converting a long-running
 * 64-bit counter. */
static inline uint64_t xbox360_gpu_ticks_to_usec(uint64_t ticks) {
    return (ticks / 1995ULL) * 4ULL + ((ticks % 1995ULL) * 4ULL) / 1995ULL;
}

/* xsdk CLOCK_MONOTONIC supplies nonnegative seconds/nanoseconds from the CPU
 * time base. Keep conversion and epoch subtraction testable on the host. */
static inline uint64_t xbox360_timespec_to_usec(int64_t seconds, int64_t nanoseconds) {
    if (seconds < 0 || nanoseconds < 0) return 0;
    return (uint64_t)seconds * 1000000ULL + (uint64_t)nanoseconds / 1000ULL;
}

static inline uint64_t xbox360_monotonic_elapsed_usec(uint64_t start, uint64_t now) {
    return now >= start ? now - start : 0;
}

static inline uint64_t xbox360_monotonic_clamp_usec(uint64_t candidate, uint64_t last) {
    return candidate >= last ? candidate : last;
}

/* Windows/XAM time-zone bias is minutes west of UTC; Godot's TimeZoneInfo
 * uses minutes east of UTC. Standard/daylight adjustments are added only for
 * the state reported by GetTimeZoneInformation. */
static inline int32_t xbox360_effective_windows_bias(int32_t bias,
        int32_t standard_bias, int32_t daylight_bias, uint32_t zone_id) {
    if (zone_id == 1U) return bias + standard_bias; /* TIME_ZONE_ID_STANDARD */
    if (zone_id == 2U) return bias + daylight_bias; /* TIME_ZONE_ID_DAYLIGHT */
    return bias; /* no DST or an unavailable state */
}

static inline bool xbox360_zone_is_daylight(uint32_t zone_id) {
    return zone_id == 2U; /* TIME_ZONE_ID_DAYLIGHT */
}

static inline int32_t xbox360_windows_bias_to_godot(int32_t minutes_west) {
    return -minutes_west;
}

static inline int64_t xbox360_windows_bias_to_local_seconds(int32_t minutes_west) {
    return -(int64_t)minutes_west * 60;
}

#endif
