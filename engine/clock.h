#ifndef SANOPENDREAS_GAME_CLOCK_H
#define SANOPENDREAS_GAME_CLOCK_H

#include <stdint.h>

typedef struct {
    unsigned hour, minute, day, month, weekday;
    uint32_t minutes_passed;
} sa_clock;

// CClock::Update rolls over on >=. CClock::OffsetClockByADay uses >,
// so a script can reach the last day that natural midnight skips.
static inline void sa_clock_advance_date(sa_clock *clock, int midnight) {
    static const uint8_t days[12] = {31, 29, 31, 30, 31, 30,
                                     31, 31, 30, 31, 30, 31};
    if (!clock->month || clock->month > 12) clock->month = 1;
    if (!clock->day) clock->day = 1;
    clock->weekday = clock->weekday >= 7 ? 1 : clock->weekday + 1;
    if (++clock->day + midnight > days[clock->month - 1]) {
        clock->day = 1;
        clock->month = clock->month >= 12 ? 1 : clock->month + 1;
    }
}

static inline void sa_clock_next_day(sa_clock *clock) {
    sa_clock_advance_date(clock, 0);
}

// One GTA game minute elapses per real second. Returns true on an hour boundary.
static inline int sa_clock_next_minute(sa_clock *clock) {
    clock->minutes_passed++;
    if (++clock->minute < 60) return 0;
    clock->minute = 0;
    if (++clock->hour < 24) return 1;
    clock->hour = 0;
    sa_clock_advance_date(clock, 1);
    return 1;
}

#endif
