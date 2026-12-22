/* The host's monotonic clock (src/util/highresolutiontimer/hr_timer.c):
 * it never goes back, it moves as the wall clock does at the frequency it
 * says, and microseconds and ticks convert both ways without overflowing
 * where a product would, as one did past five hours of uptime in
 * nanoseconds. C89, as the C89 lane builds it. */

#include <stdio.h>
#include <time.h>

#include "util/highresolutiontimer/hr_timer.h"

static int s_failures;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", \
   __FILE__, __LINE__, #c); s_failures++; } } while (0)

static void test_clock(void)
{
   const uint64_t f = hr_timer_frequency();
   uint64_t prev = hr_timer_now(), start, ticks;
   int backwards = 0;
   CHECK(f >= 1000000u);
#ifndef _WIN32
   CHECK(f == 1000000000u);
#endif
   /* across more than one whole second, where seconds and their fraction
    * meet */
   {
      const clock_t c0 = clock();
      while (clock() - c0 < CLOCKS_PER_SEC + CLOCKS_PER_SEC / 5)
      {
         const uint64_t t = hr_timer_now();
         if (t < prev)
            backwards++;
         prev = t;
      }
   }
   CHECK(backwards == 0);
   /* 200 ms of the C library's clock, busy so that processor time and
    * wall time go together, reads as at least that, and not wildly more */
   {
      const clock_t c0 = clock();
      start = hr_timer_now();
      while (clock() - c0 < CLOCKS_PER_SEC / 5)
         ;
      ticks = hr_timer_now() - start;
   }
   CHECK(hr_timer_ticks_to_us(ticks) >= 190000u);
   CHECK(hr_timer_ticks_to_us(ticks) < 5000000u);
}

static void test_conversions(void)
{
   const uint64_t f = hr_timer_frequency();
   const uint64_t day_us = (uint64_t)86400 * 1000000u;
   const uint64_t year_ticks = (uint64_t)365 * 86400 * f;
   CHECK(hr_timer_us_to_ticks(0) == 0);
   CHECK(hr_timer_us_to_ticks(1000000u) == f);
   CHECK(hr_timer_ticks_to_us(f) == 1000000u);
   CHECK(hr_timer_ticks_to_us(f / 2) == 500000u);
   /* a year of uptime: v * 1000000 is past 2^64 in nanoseconds */
   CHECK(hr_timer_ticks_to_us(year_ticks) == (uint64_t)365 * 86400 * 1000000u);
   CHECK(hr_timer_us_to_ticks(day_us * 365) == year_ticks);
   CHECK(hr_timer_ticks_to_us(hr_timer_us_to_ticks(day_us + 123456)) == day_us + 123456);
   /* rounding down, both parts */
   CHECK(hr_timer_scale(7, 3, 2) == 10);
   CHECK(hr_timer_scale(999999, 1, 1000000) == 0);
   CHECK(hr_timer_scale(((uint64_t)1 << 62) + 5, 3, 4) == ((uint64_t)3 << 60) + 3);
   CHECK(hr_timer_scale((uint64_t)0xFFFFFFFFFFFFFFFFu / 1000 * 1000, 1, 1000)
         == (uint64_t)0xFFFFFFFFFFFFFFFFu / 1000);
}

int main(void)
{
   test_clock();
   test_conversions();
   if (s_failures)
   {
      fprintf(stderr, "hr_timer_test: %d failed\n", s_failures);
      return 1;
   }
   printf("hr_timer_test: all passed\n");
   return 0;
}
