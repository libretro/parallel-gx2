#include "Cafe/OS/common/OSCommon.h"
#include "coreinit_Atomic.h"
#include "guest_atomic.h"

// The guest's OS*Atomic over guest_atomic.c, on the word in guest memory

namespace coreinit
{
	/* 32bit atomic operations */

	uint32 OSSwapAtomic(uint32be* mem, uint32 newValue)
	{
		return gatomic_swap32(mem, newValue);
	}

	bool OSCompareAndSwapAtomic(uint32be* mem, uint32 compareValue, uint32 swapValue)
	{
		// seen in GTA3 homebrew port
		return gatomic_cas32(mem, compareValue, swapValue, nullptr);
	}

	bool OSCompareAndSwapAtomicEx(uint32be* mem, uint32 compareValue, uint32 swapValue, uint32be* previousValue)
	{
		// seen in GTA3 homebrew port
		uint32 prev = 0;
		const bool r = gatomic_cas32(mem, compareValue, swapValue, &prev);
		*previousValue = prev;
		return r;
	}

	uint32 OSAddAtomic(uint32be* mem, uint32 adder)
	{
		// used by SDL Wii U port
		return gatomic_add32(mem, adder);
	}

	/* 64bit atomic operations */

	uint64 OSSwapAtomic64(uint64be* mem, uint64 newValue)
	{
		return gatomic_swap64(mem, newValue);
	}

	uint64 OSSetAtomic64(uint64be* mem, uint64 newValue)
	{
		return gatomic_swap64(mem, newValue);
	}

	uint64 OSGetAtomic64(uint64be* mem)
	{
		return gatomic_get64(mem);
	}

	uint64 OSAddAtomic64(uint64be* mem, uint64 adder)
	{
		return gatomic_add64(mem, adder);
	}

	uint64 OSAndAtomic64(uint64be* mem, uint64 val)
	{
		return gatomic_and64(mem, val);
	}

	uint64 OSOrAtomic64(uint64be* mem, uint64 val)
	{
		return gatomic_or64(mem, val);
	}

	bool OSCompareAndSwapAtomic64(uint64be* mem, uint64 compareValue, uint64 swapValue)
	{
		return gatomic_cas64(mem, compareValue, swapValue, nullptr);
	}

	bool OSCompareAndSwapAtomicEx64(uint64be* mem, uint64 compareValue, uint64 swapValue, uint64be* previousValue)
	{
		uint64 prev = 0;
		const bool r = gatomic_cas64(mem, compareValue, swapValue, &prev);
		*previousValue = prev;
		return r;
	}

	void InitializeAtomic()
	{
		// 32bit atomic operations
		cafeExportRegister("coreinit", OSSwapAtomic, LogType::Placeholder);
		cafeExportRegister("coreinit", OSCompareAndSwapAtomic, LogType::Placeholder);
		cafeExportRegister("coreinit", OSCompareAndSwapAtomicEx, LogType::Placeholder);
		cafeExportRegister("coreinit", OSAddAtomic, LogType::Placeholder);

		// 64bit atomic operations
		cafeExportRegister("coreinit", OSSetAtomic64, LogType::Placeholder);
		cafeExportRegister("coreinit", OSGetAtomic64, LogType::Placeholder);
		cafeExportRegister("coreinit", OSSwapAtomic64, LogType::Placeholder);
		cafeExportRegister("coreinit", OSAddAtomic64, LogType::Placeholder);
		cafeExportRegister("coreinit", OSAndAtomic64, LogType::Placeholder);
		cafeExportRegister("coreinit", OSOrAtomic64, LogType::Placeholder);
		cafeExportRegister("coreinit", OSCompareAndSwapAtomic64, LogType::Placeholder);
		cafeExportRegister("coreinit", OSCompareAndSwapAtomicEx64, LogType::Placeholder);
	}
}
