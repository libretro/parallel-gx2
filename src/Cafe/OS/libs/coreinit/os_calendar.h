#ifndef COREINIT_OS_CALENDAR_H
#define COREINIT_OS_CALENDAR_H

/* The guest's OSCalendarTime against its ticks (the timer's clock since
 * 2000-01-01): the calendar is the guest's 0x28-byte record, big-endian
 * second, minute, hour, day of the month (1-31), month (0-11), year, day of
 * the week (0 Sunday), day of the year (0-365), millisecond, microsecond.
 * C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define OS_CALENDAR_SIZE 0x28
#define OS_TIMER_CLOCK 62156250u

/* the console's sum, in two's complement for a date before 2000; the day
 * of the week and of the year are not read */
uint64_t os_calendar_to_ticks(const uint8_t *cal);
/* ticks as the guest's signed time */
void os_ticks_to_calendar(uint64_t ticks, uint8_t *cal);

RETRO_END_DECLS

#endif
