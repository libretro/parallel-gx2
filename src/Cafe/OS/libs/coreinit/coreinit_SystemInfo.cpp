#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit_SystemInfo.h"
#include "Cafe/OS/libs/coreinit/os_sysinfo.h"

namespace coreinit
{
	static_assert(sizeof(OSSystemInfo) == OS_SYSINFO_SIZE);
	static_assert(ESPRESSO_BUS_CLOCK == OS_SYSINFO_BUS_CLOCK && ESPRESSO_CORE_CLOCK == OS_SYSINFO_CORE_CLOCK);

	SysAllocator<OSSystemInfo> g_system_info;

	const OSSystemInfo& OSGetSystemInfo()
	{
		return *g_system_info.GetPtr();
	}

	void InitializeSystemInfo()
	{
		cemu_assert(ppcCyclesSince2000 != 0);
		os_sysinfo_init((uint8*)g_system_info.GetPtr(), ppcCyclesSince2000);
		cafeExportRegister("coreinit", OSGetSystemInfo, LogType::Placeholder);
	}
}
