#ifndef GODOT_XBOX360_TIMER_HELPERS_H
#define GODOT_XBOX360_TIMER_HELPERS_H

#include <stdint.h>
#ifndef __cplusplus
#include <stdbool.h>
#endif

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

typedef struct Xbox360CalendarTime {
    int year;
    int month;
    int day;
    int weekday; /* Sunday = 0, matching Godot's Weekday enum. */
    int hour;
    int minute;
    int second;
} Xbox360CalendarTime;

/* Convert with 64-bit Gregorian arithmetic rather than time_t/gmtime_r, whose
 * width is toolchain-dependent on 32-bit PowerPC and can reintroduce Y2038. */
static inline Xbox360CalendarTime xbox360_unix_seconds_to_calendar(int64_t unix_seconds) {
    int64_t days = unix_seconds / 86400;
    int64_t day_seconds = unix_seconds % 86400;
    if (day_seconds < 0) {
        day_seconds += 86400;
        --days;
    }
    const int64_t shifted_days = days + 719468;
    const int64_t era = (shifted_days >= 0 ? shifted_days : shifted_days - 146096) / 146097;
    const unsigned day_of_era = (unsigned)(shifted_days - era * 146097);
    const unsigned year_of_era =
            (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
    int64_t year = (int64_t)year_of_era + era * 400;
    const unsigned day_of_year = day_of_era -
            (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    const unsigned month_prime = (5 * day_of_year + 2) / 153;
    const unsigned day = day_of_year - (153 * month_prime + 2) / 5 + 1;
    const int month = (int)month_prime + (month_prime < 10 ? 3 : -9);
    year += month <= 2;
    int weekday = (int)((days + 4) % 7);
    if (weekday < 0) weekday += 7;

    Xbox360CalendarTime result;
    result.year = (int)year;
    result.month = month;
    result.day = (int)day;
    result.weekday = weekday;
    result.hour = (int)(day_seconds / 3600);
    result.minute = (int)((day_seconds / 60) % 60);
    result.second = (int)(day_seconds % 60);
    return result;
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
