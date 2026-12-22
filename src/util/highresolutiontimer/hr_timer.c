/* The host's monotonic clock (hr_timer.h) */

#if defined(__APPLE__)
/* clock_gettime_nsec_np */
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#elif !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <time.h>
#endif

#include "hr_timer.h"

#define NS_PER_SECOND 1000000000u

uint64_t hr_timer_now(void)
{
#if defined(_WIN32)
   LARGE_INTEGER pc;
   QueryPerformanceCounter(&pc);
   return (uint64_t)pc.QuadPart;
#elif defined(__APPLE__)
   return clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW);
#else
   struct timespec t;
#ifdef CLOCK_MONOTONIC_RAW
   clock_gettime(CLOCK_MONOTONIC_RAW, &t);
#else
   clock_gettime(CLOCK_MONOTONIC, &t);
#endif
   return (uint64_t)t.tv_sec * NS_PER_SECOND + (uint64_t)t.tv_nsec;
#endif
}

uint64_t hr_timer_frequency(void)
{
#ifdef _WIN32
   /* fixed at boot, and read from shared memory */
   LARGE_INTEGER f;
   QueryPerformanceFrequency(&f);
   return (uint64_t)f.QuadPart;
#else
   /* the ticks are nanoseconds, whatever the clock's resolution */
   return NS_PER_SECOND;
#endif
}

uint64_t hr_timer_scale(uint64_t v, uint64_t mul, uint64_t div)
{
   return (v / div) * mul + (v % div) * mul / div;
}

uint64_t hr_timer_us_to_ticks(uint64_t us)
{
   return hr_timer_scale(us, hr_timer_frequency(), 1000000u);
}

uint64_t hr_timer_ticks_to_us(uint64_t ticks)
{
   return hr_timer_scale(ticks, 1000000u, hr_timer_frequency());
}
