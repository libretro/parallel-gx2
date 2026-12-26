// The old system info record (oracle_sysinfo.h, oracle_sysinfo.inc, from
// coreinit_SystemInfo.h and .cpp) in namespace oracle over the core's
// precompiled header, and a flat call into it for sysinfo_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

// PPCState.h's
#define ESPRESSO_CORE_CLOCK       1243125000
#define ESPRESSO_BUS_CLOCK        248625000
#define ESPRESSO_CORE_CLOCK_TO_TIMER_CLOCK(__cc) ((__cc)/20ULL)
#ifndef PPC_CORE_COUNT
#define PPC_CORE_COUNT 3
#endif

namespace oracle
{
	namespace coreinit
	{
#include "oracle_sysinfo.h"
#include "oracle_sysinfo.inc"
	}
}

void oracle_sysinfo(uint8_t* rec, uint64_t cycles)
{
	oracle::coreinit::oracle_fill((oracle::coreinit::OSSystemInfo*)rec, cycles);
}
