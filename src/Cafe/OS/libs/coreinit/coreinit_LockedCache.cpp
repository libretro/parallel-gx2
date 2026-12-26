#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/coreinit/coreinit.h"
#include "Cafe/HW/Latte/Core/LatteBufferCache.h"
#include "locked_cache.h"

/*
	Locked cache is mapped to the following memory regions:
			offset		size
	core0:	0xFFC00000	0x4000
	core1:	0xFFC40000	0x4000
	core2:	0xFFC80000	0x4000
*/

namespace coreinit
{
	// each core's, used only from the host thread that runs the core
	locked_cache_t lcCache[PPC_CORE_COUNT];

	MPTR lcAddr[] =
	{
		0xFFC00000, // core 0
		0xFFC40000, // core 1
		0xFFC80000  // core 2
	};

	static locked_cache_t* _lc(PPCInterpreter_t* hCPU)
	{
		return &lcCache[PPCInterpreter_getCoreIndex(hCPU)];
	}

	void coreinitExport_LCGetMaxSize(PPCInterpreter_t* hCPU)
	{
		osLib_returnFromFunction(hCPU, LC_SIZE);
	}

	void coreinitExport_LCAlloc(PPCInterpreter_t* hCPU)
	{
		const uint32 offset = lc_alloc(_lc(hCPU), hCPU->gpr[3]);
		osLib_returnFromFunction(hCPU, offset == LC_NONE ? MPTR_NULL : lcAddr[PPCInterpreter_getCoreIndex(hCPU)] + offset);
	}

	void coreinitExport_LCDealloc(PPCInterpreter_t* hCPU)
	{
		const MPTR base = lcAddr[PPCInterpreter_getCoreIndex(hCPU)];
		const MPTR addr = hCPU->gpr[3];
		if (addr >= base)
			lc_dealloc(_lc(hCPU), addr - base);
		osLib_returnFromFunction(hCPU, 0);
	}

	void coreinitExport_LCGetUnallocated(PPCInterpreter_t* hCPU)
	{
		osLib_returnFromFunction(hCPU, lc_unallocated(_lc(hCPU)));
	}

	void coreinitExport_LCGetAllocatableSize(PPCInterpreter_t* hCPU)
	{
		osLib_returnFromFunction(hCPU, lc_allocatable(_lc(hCPU)));
	}

	void coreinitExport_LCEnableDMA(PPCInterpreter_t* hCPU)
	{
		lc_dma_enable(_lc(hCPU));
		osLib_returnFromFunction(hCPU, 1);
	}

	void coreinitExport_LCDisableDMA(PPCInterpreter_t* hCPU)
	{
		lc_dma_disable(_lc(hCPU));
		osLib_returnFromFunction(hCPU, 1);
	}

	void coreinitExport_LCIsDMAEnabled(PPCInterpreter_t* hCPU)
	{
		osLib_returnFromFunction(hCPU, _lc(hCPU)->dma_enabled ? 1 : 0);
	}

	void coreinitExport_LCHardwareIsAvailable(PPCInterpreter_t* hCPU)
	{
		// on the real HW, LC is shared between processes and not all processes can access it. In the emulator we don't care and always return true.
		osLib_returnFromFunction(hCPU, 1);
	}

	void coreinitExport_LCLoadDMABlocks(PPCInterpreter_t* hCPU)
	{
		const uint32 transferSize = lc_dma_bytes(hCPU->gpr[5]);
		// copy right away, we don't emulate the DMAQueue currently
		if ((uint64)hCPU->gpr[3] + transferSize <= 0x100000000ull && (uint64)hCPU->gpr[4] + transferSize <= 0x100000000ull)
			memmove(memory_getPointerFromVirtualOffset(hCPU->gpr[3]), memory_getPointerFromVirtualOffset(hCPU->gpr[4]), transferSize);

		osLib_returnFromFunction(hCPU, 0);
	}

	void coreinitExport_LCStoreDMABlocks(PPCInterpreter_t* hCPU)
	{
		const uint32 transferSize = lc_dma_bytes(hCPU->gpr[5]);
		// copy right away, we don't emulate the DMAQueue currently
		if ((uint64)hCPU->gpr[3] + transferSize <= 0x100000000ull && (uint64)hCPU->gpr[4] + transferSize <= 0x100000000ull)
		{
			memcpy_qwords(memory_getPointerFromVirtualOffset(hCPU->gpr[3]), memory_getPointerFromVirtualOffset(hCPU->gpr[4]), transferSize / sizeof(uint64));
			LatteBufferCache_notifyDCFlush(hCPU->gpr[3], transferSize);
		}

		osLib_returnFromFunction(hCPU, 0);
	}

	void coreinitExport_LCWaitDMAQueue(PPCInterpreter_t* hCPU)
	{
		// todo: Implement (be aware DMA queue is per core)
		osLib_returnFromFunction(hCPU, 0);
	}

	void InitializeLC()
	{
		for (sint32 f = 0; f < PPC_CORE_COUNT; f++)
			lc_init(&lcCache[f]);

		osLib_addFunction("coreinit", "LCGetMaxSize", coreinitExport_LCGetMaxSize);

		osLib_addFunction("coreinit", "LCAlloc", coreinitExport_LCAlloc);
		osLib_addFunction("coreinit", "LCDealloc", coreinitExport_LCDealloc);
		osLib_addFunction("coreinit", "LCGetUnallocated", coreinitExport_LCGetUnallocated);
		osLib_addFunction("coreinit", "LCGetAllocatableSize", coreinitExport_LCGetAllocatableSize);

		osLib_addFunction("coreinit", "LCEnableDMA", coreinitExport_LCEnableDMA);
		osLib_addFunction("coreinit", "LCDisableDMA", coreinitExport_LCDisableDMA);
		osLib_addFunction("coreinit", "LCIsDMAEnabled", coreinitExport_LCIsDMAEnabled);
		osLib_addFunction("coreinit", "LCHardwareIsAvailable", coreinitExport_LCHardwareIsAvailable);

		osLib_addFunction("coreinit", "LCLoadDMABlocks", coreinitExport_LCLoadDMABlocks);
		osLib_addFunction("coreinit", "LCStoreDMABlocks", coreinitExport_LCStoreDMABlocks);
		osLib_addFunction("coreinit", "LCWaitDMAQueue", coreinitExport_LCWaitDMAQueue);
	}

}
