// proc_ui's old callback lists and memory size (oracle_procui.inc, from
// proc_ui.cpp) in namespace oracle over the core's precompiled header, the
// alarm stood in for by its size, and flat calls into them by guest address
// for procui_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		struct OSAlarm_t { uint8 _a[0x58]; };
	}
	namespace Espresso { constexpr int CORE_COUNT = 3; }
	static uint32 s_coreThreadStackSize;
#include "oracle_procui.inc"
}

static oracle::ProcUICallbackList s_list;

void oracle_set_base(uint8_t* base) { memory_base = base; s_list.first = nullptr; }

void oracle_add(uint32_t entry, uint32_t func, uint32_t param, uint64_t delay, int32_t priority)
{
	oracle::oracle_add((oracle::ProcUIInternalCallbackEntry*)(memory_base + entry), MEMPTR<void>(func).GetPtr(), MEMPTR<void>(param).GetPtr(), delay, priority, s_list);
}

uint32_t oracle_head() { return s_list.first.GetMPTR(); }

uint32_t oracle_memory_size(uint32_t stack, uint32_t callbacks)
{
	oracle::s_coreThreadStackSize = stack;
	return oracle::ProcUICalcMemorySize(callbacks);
}
