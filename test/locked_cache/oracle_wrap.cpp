// The old locked cache (oracle_lc.inc, from coreinit_LockedCache.cpp) in
// namespace oracle over the core's precompiled header, with the PPC
// registers, the core index, memory and its logging stood in for and its
// asserts - which stopped the process - thrown out of the call and noted,
// and flat calls into it for lc_test.cpp
#include "Common/precompiled.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

#include "oracle.h"

#ifndef PPC_CORE_COUNT
#define PPC_CORE_COUNT 3
#endif

uint8* memory_base;
bool oracle_stopped;

struct oracle_stop {};
#undef assert_dbg
#define assert_dbg() throw oracle_stop()

namespace oracle
{
	struct PPCInterpreter_t
	{
		uint32 gpr[32];
	};
	static unsigned s_core;
	inline uint32 PPCInterpreter_getCoreIndex(PPCInterpreter_t*) { return s_core; }
	inline void osLib_returnFromFunction(PPCInterpreter_t* hCPU, uint32 v) { hCPU->gpr[3] = v; }
	template<typename... T>
	bool cemuLog_log(T&&...) { return false; }
	inline uint8* memory_getPointerFromVirtualOffset(uint32 a) { return memory_base + a; }
	inline void LatteBufferCache_notifyDCFlush(uint32, uint32) {}

#include "oracle_lc.inc"
}


static uint32 call(void (*f)(oracle::PPCInterpreter_t*), unsigned core, uint32 r3)
{
	oracle::PPCInterpreter_t h = {};
	h.gpr[3] = r3;
	oracle::s_core = core;
	try
	{
		f(&h);
	}
	catch (oracle_stop&)
	{
		oracle_stopped = true;
		return 0;
	}
	return h.gpr[3];
}

uint32_t oracle_lc_alloc(unsigned core, uint32_t size) { return call(oracle::coreinit::coreinitExport_LCAlloc, core, size); }
void oracle_lc_dealloc(unsigned core, uint32_t addr) { call(oracle::coreinit::coreinitExport_LCDealloc, core, addr); }
uint32_t oracle_lc_unallocated(unsigned core) { return call(oracle::coreinit::coreinitExport_LCGetUnallocated, core, 0); }
uint32_t oracle_lc_allocatable(unsigned core) { return call(oracle::coreinit::coreinitExport_LCGetAllocatableSize, core, 0); }
void oracle_lc_enable(unsigned core) { call(oracle::coreinit::coreinitExport_LCEnableDMA, core, 0); }
void oracle_lc_disable(unsigned core) { call(oracle::coreinit::coreinitExport_LCDisableDMA, core, 0); }
uint32_t oracle_lc_enabled(unsigned core) { return call(oracle::coreinit::coreinitExport_LCIsDMAEnabled, core, 0); }
const uint8_t* oracle_lc_mask(unsigned core) { return oracle::coreinit::lcCacheMask[core]; }
uint32_t oracle_lc_blocks(unsigned core) { return oracle::coreinit::lcAllocatedBlocks[core]; }
uint32_t oracle_lc_addr(unsigned core) { return oracle::coreinit::lcAddr[core]; }

uint32_t oracle_lc_load_bytes(uint32_t blocks)
{
	// what the old LCLoadDMABlocks copied: the bytes it changed, from the
	// first 4 KiB of a buffer to the second
	static uint8 buf[128 * 32 * 2 + 64];
	memory_base = buf;
	for (unsigned i = 0; i < 128 * 32; i++)
		buf[i] = (uint8)(i % 255 + 1);
	memset(buf + 128 * 32, 0, sizeof(buf) - 128 * 32);
	oracle::PPCInterpreter_t h = {};
	h.gpr[3] = 128 * 32;
	h.gpr[4] = 0;
	h.gpr[5] = blocks;
	oracle::coreinit::coreinitExport_LCLoadDMABlocks(&h);
	uint32 n = 0;
	while (128 * 32 + n < sizeof(buf) && buf[128 * 32 + n])
		n++;
	return n;
}
