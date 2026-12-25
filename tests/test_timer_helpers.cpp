#include "timer_helpers.h"
#include <assert.h>
#include <stdint.h>

int main() {
    /* xsdk's 498.75-tick/us GPU clock, including arithmetic near UINT64_MAX. */
    assert(xbox360_gpu_ticks_to_usec(0) == 0);
    assert(xbox360_gpu_ticks_to_usec(498) == 0);
    assert(xbox360_gpu_ticks_to_usec(499) == 1);
    assert(xbox360_gpu_ticks_to_usec(1995) == 4);
    assert(xbox360_gpu_ticks_to_usec(1995ULL * 1000000ULL) == 4000000ULL);
    const uint64_t high = UINT64_MAX;
    const uint64_t expected_high = (high / 1995ULL) * 4ULL +
            ((high % 1995ULL) * 4ULL) / 1995ULL;
    assert(xbox360_gpu_ticks_to_usec(high) == expected_high);

    assert(xbox360_timespec_to_usec(0, 0) == 0);
    assert(xbox360_timespec_to_usec(1, 0) == 1000000ULL);
    assert(xbox360_timespec_to_usec(1, 999999999) == 1999999ULL);
    assert(xbox360_timespec_to_usec(12, 345678901) == 12345678ULL);
    assert(xbox360_timespec_to_usec(-1, 0) == 0);
    assert(xbox360_timespec_to_usec(1, -1) == 0);

    const Xbox360CalendarTime epoch = xbox360_unix_seconds_to_calendar(0);
    assert(epoch.year == 1970 && epoch.month == 1 && epoch.day == 1);
    assert(epoch.weekday == 4 && epoch.hour == 0 && epoch.minute == 0 && epoch.second == 0);

    const Xbox360CalendarTime before_epoch = xbox360_unix_seconds_to_calendar(-1);
    assert(before_epoch.year == 1969 && before_epoch.month == 12 && before_epoch.day == 31);
    assert(before_epoch.weekday == 3 && before_epoch.hour == 23 &&
            before_epoch.minute == 59 && before_epoch.second == 59);

    const Xbox360CalendarTime leap_day = xbox360_unix_seconds_to_calendar(951827696LL);
    assert(leap_day.year == 2000 && leap_day.month == 2 && leap_day.day == 29);
    assert(leap_day.weekday == 2 && leap_day.hour == 12 &&
            leap_day.minute == 34 && leap_day.second == 56);

    const Xbox360CalendarTime y2038 = xbox360_unix_seconds_to_calendar(2147483648LL);
    assert(y2038.year == 2038 && y2038.month == 1 && y2038.day == 19);
    assert(y2038.weekday == 2 && y2038.hour == 3 && y2038.minute == 14 && y2038.second == 8);

    const Xbox360CalendarTime y2100 = xbox360_unix_seconds_to_calendar(4107542400LL);
    assert(y2100.year == 2100 && y2100.month == 3 && y2100.day == 1);
    assert(y2100.weekday == 1 && y2100.hour == 0 && y2100.minute == 0 && y2100.second == 0);

    assert(xbox360_monotonic_elapsed_usec(100, 175) == 75);
    assert(xbox360_monotonic_elapsed_usec(175, 100) == 0);
    assert(xbox360_monotonic_clamp_usec(200, 190) == 200);
    assert(xbox360_monotonic_clamp_usec(180, 190) == 190);

    assert(xbox360_effective_windows_bias(300, 0, -60, 1) == 300);
    assert(xbox360_effective_windows_bias(300, 0, -60, 2) == 240);
    assert(xbox360_effective_windows_bias(300, 0, -60, 0) == 300);
    assert(xbox360_zone_is_daylight(2));
    assert(!xbox360_zone_is_daylight(1));
    assert(!xbox360_zone_is_daylight(0));
    assert(xbox360_windows_bias_to_godot(300) == -300);
    assert(xbox360_windows_bias_to_godot(-210) == 210);
    assert(xbox360_windows_bias_to_local_seconds(300) == -18000);
    return 0;
}
