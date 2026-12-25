/* The guest's OSCalendarTime against its ticks (os_calendar.h) */

#include <retro_endianness.h>

#include "os_calendar.h"

#define CAL_SECOND 0x00
#define CAL_MINUTE 0x04
#define CAL_HOUR   0x08
#define CAL_MDAY   0x0C
#define CAL_MONTH  0x10
#define CAL_YEAR   0x14
#define CAL_WDAY   0x18
#define CAL_YDAY   0x1C
#define CAL_MSEC   0x20
#define CAL_USEC   0x24

/* days from 0000-01-01 to 2000-01-01 */
#define DAY_BIAS_2000 0xB2575
/* days in 400 years */
#define DAYS_400 146097

static const uint32_t s_month_start[2][12] =
{
   { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 },
   { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335 }
};

static uint32_t rd(const uint8_t *cal, unsigned at)
{
   return retro_get_unaligned_32be((void*)(cal + at));
}

static void wr(uint8_t *cal, unsigned at, uint32_t v)
{
   retro_set_unaligned_32be(cal + at, v);
}

static int is_leap(uint32_t year)
{
   return ((year & 3) == 0 && year % 100 != 0) || year % 400 == 0;
}

/* leap days before the year's first */
static uint32_t leap_days(uint32_t year)
{
   if (year == 0)
      return 0;
   return (year + 3) / 4 - (year - 1) / 100 + (year - 1) / 400;
}

/* a guest word as the console's sums sign-extend it */
static uint64_t sext(uint32_t v)
{
   return (v & 0x80000000u) ? (uint64_t)v | 0xFFFFFFFF00000000ULL : (uint64_t)v;
}

uint64_t os_calendar_to_ticks(const uint8_t *cal)
{
   const uint32_t year = rd(cal, CAL_YEAR);
   /* Project Zero: Maiden of Black Water (JPN) gives a month past 11 */
   const uint32_t month = rd(cal, CAL_MONTH) % 12;
   const uint64_t day_in_year = (uint32_t)(s_month_start[is_leap(year)][month] + rd(cal, CAL_MDAY) - 1);
   const uint64_t days = day_in_year + (uint32_t)(year * 365u) + leap_days(year) - DAY_BIAS_2000;
   const uint64_t secs = days * 86400u + sext(rd(cal, CAL_HOUR)) * 3600u
      + sext(rd(cal, CAL_MINUTE)) * 60u + sext(rd(cal, CAL_SECOND));
   const uint64_t sub = sext(rd(cal, CAL_MSEC)) * OS_TIMER_CLOCK / 1000u
      + sext(rd(cal, CAL_USEC)) * OS_TIMER_CLOCK / 1000000u;
   return secs * OS_TIMER_CLOCK + sub;
}

void os_ticks_to_calendar(uint64_t ticks, uint8_t *cal)
{
   /* floored: a time before 2000 is a day and second before it */
   const int negative = (ticks & 0x8000000000000000ULL) != 0;
   const uint64_t mag = negative ? 0u - ticks : ticks;
   uint64_t secs = mag / OS_TIMER_CLOCK;
   uint64_t sub = mag % OS_TIMER_CLOCK;
   uint64_t days, sec_of_day, year, year_start, shift = 0;
   int64_t day0;
   uint32_t day_in_year, month, mday;
   const uint32_t *starts;
   if (negative && sub)
   {
      secs++;
      sub = OS_TIMER_CLOCK - sub;
   }
   days = secs / 86400u;
   sec_of_day = secs % 86400u;
   if (negative && sec_of_day)
   {
      days++;
      sec_of_day = 86400u - sec_of_day;
   }

   wr(cal, CAL_USEC, (uint32_t)(sub * 1000000u / OS_TIMER_CLOCK % 1000u));
   wr(cal, CAL_MSEC, (uint32_t)(sub * 1000u / OS_TIMER_CLOCK % 1000u));
   /* 2000-01-01 was a Saturday */
   wr(cal, CAL_WDAY, negative ? (uint32_t)((7u - days % 7u + 6u) % 7u) : (uint32_t)((days + 6u) % 7u));
   wr(cal, CAL_SECOND, (uint32_t)(sec_of_day % 60u));
   wr(cal, CAL_MINUTE, (uint32_t)(sec_of_day / 60u % 60u));
   wr(cal, CAL_HOUR, (uint32_t)(sec_of_day / 3600u));

   /* days since 0000-01-01, moved by whole 400-year cycles to be positive */
   day0 = negative ? (int64_t)DAY_BIAS_2000 - (int64_t)days : (int64_t)(days + DAY_BIAS_2000);
   while (day0 < 0)
   {
      day0 += DAYS_400 * 1000;
      shift += 400000;
   }
   year = (uint64_t)day0 / 365u;
   year_start = year * 365u + leap_days((uint32_t)year);
   while (year_start > (uint64_t)day0)
   {
      year--;
      year_start -= is_leap((uint32_t)year) ? 366u : 365u;
   }
   wr(cal, CAL_YEAR, (uint32_t)(year - shift));

   day_in_year = (uint32_t)((uint64_t)day0 - year_start);
   wr(cal, CAL_YDAY, day_in_year);
   starts = s_month_start[is_leap((uint32_t)year)];
   month = 11;
   while (month > 0 && day_in_year < starts[month])
      month--;
   mday = day_in_year - starts[month];
   wr(cal, CAL_MONTH, month);
   wr(cal, CAL_MDAY, mday + 1);
}
