#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_Time.h"
#include "Cafe/OS/libs/coreinit/os_calendar.h"

namespace coreinit
{
	uint64 coreinit_GetMFTB()
	{
		// bus clock is 1/5th of core clock
		// timer clock is 1/4th of bus clock
		return PPCInterpreter_getMainCoreCycleCounter() / 20ULL;
	}

	uint64 OSGetSystemTime()
	{
		return coreinit_GetMFTB();
	}

	uint64 OSGetTime()
	{
		return OSGetSystemTime() + ppcCyclesSince2000TimerClock;
	}

	uint32 OSGetSystemTick()
	{
		return static_cast<uint32>(coreinit_GetMFTB());
	}

	uint32 OSGetTick()
	{
		uint64 osTime = OSGetTime();
		return static_cast<uint32>(osTime);
	}

	// the calendar's sums in os_calendar.c, on the guest's record
	uint64 OSCalendarTimeToTicks(OSCalendarTime_t* calendar)
	{
		return os_calendar_to_ticks((const uint8_t*)calendar);
	}

	void OSTicksToCalendarTime(uint64 ticks, OSCalendarTime_t* calenderStruct)
	{
		os_ticks_to_calendar(ticks, (uint8_t*)calenderStruct);
	}

	void InitializeTimeAndCalendar()
	{
		cafeExportRegister("coreinit", OSGetTime, LogType::Placeholder);
		cafeExportRegister("coreinit", OSGetSystemTime, LogType::Placeholder);
		cafeExportRegister("coreinit", OSGetTick, LogType::Placeholder);
		cafeExportRegister("coreinit", OSGetSystemTick, LogType::Placeholder);

		cafeExportRegister("coreinit", OSTicksToCalendarTime, LogType::Placeholder);
		cafeExportRegister("coreinit", OSCalendarTimeToTicks, LogType::Placeholder);
	}
};