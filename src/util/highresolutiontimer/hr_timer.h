#ifndef UTIL_HIGHRESOLUTIONTIMER_HR_TIMER_H
#define UTIL_HIGHRESOLUTIONTIMER_HR_TIMER_H

/* The host's monotonic clock, in ticks of hr_timer_frequency() a second:
 * QueryPerformanceCounter on Windows, nanoseconds elsewhere. C89. */

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

uint64_t hr_timer_now(void);
uint64_t hr_timer_frequency(void);

/* without overflowing for any value that fits the result */
uint64_t hr_timer_us_to_ticks(uint64_t us);
uint64_t hr_timer_ticks_to_us(uint64_t ticks);
/* v * mul / div without overflowing in between, where the result fits */
uint64_t hr_timer_scale(uint64_t v, uint64_t mul, uint64_t div);

RETRO_END_DECLS

#endif
