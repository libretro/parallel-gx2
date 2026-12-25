// The old calendar (oracle_time.inc, from coreinit_Time.cpp) in namespace
// oracle over the core's precompiled header, with its record as
// coreinit_Time.h had it, and flat calls into it for calendar_test.cpp
#include "Common/precompiled.h"

#include <stdint.h>

uint8* memory_base;

namespace oracle
{
	typedef struct
	{
		sint32be second;
		sint32be minute;
		sint32be hour;
		sint32be dayOfMonth;
		sint32be month;
		sint32be year;
		sint32be dayOfWeek;
		sint32be dayOfYear;
		sint32be millisecond;
		sint32be microsecond;
	} OSCalendarTime_t;
	static_assert(sizeof(OSCalendarTime_t) == 0x28);

#include "oracle_time.inc"
}

uint64_t oracle_to_ticks(const uint8_t* cal)
{
	oracle::OSCalendarTime_t c;
	memcpy(&c, cal, sizeof(c));
	return oracle::OSCalendarTimeToTicks(&c);
}

void oracle_to_calendar(uint64_t ticks, uint8_t* cal)
{
	oracle::OSCalendarTime_t c;
	memcpy(&c, cal, sizeof(c));
	oracle::OSTicksToCalendarTime(ticks, &c);
	memcpy(cal, &c, sizeof(c));
}
