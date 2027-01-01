// The old GX2Init argument parse, GX2Invalidate and context state restore
// (oracle_sync.inc, from GX2_Misc.cpp and GX2_ContextState.cpp) in
// namespace oracle over the core's precompiled header, the command buffer
// stood in for by one the words are read back from, guest memory by a
// buffer of the test's, and calls into them for gx2_sync_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Misc.h"
#include "oracle.h"

static uint32be s_buffer[512];
static uint8_t s_memory[0x20000];
// the guest's memory MEMPTR reaches through
uint8* memory_base = s_memory;

namespace GX2
{
	GX2PerCoreCBState s_perCoreCBState[Espresso::CORE_COUNT];
	void GX2Command_ReadAhead(uint32 coreIndex) {}
	void GX2ReserveCmdSpace(uint32 reservedFreeSpaceInU32) {}
}

uint32 PPCInterpreter_getCurrentCoreIndex()
{
	return 0;
}

void gx2WriteGather_submitU32AsBE(uint32 v)
{
	*GX2::s_perCoreCBState[0].currentWritePtr++ = v;
}

uint32 memory_getVirtualOffsetFromPointer(void* ptr)
{
	return ptr ? (uint32)((uint8_t*)ptr - s_memory) : MPTR_NULL;
}

uint32 memory_virtualToPhysical(uint32 virtualOffset)
{
	return virtualOffset ^ 0x40000000; // not the virtual address itself
}

static uint32 s_flush[2];

static void Begin()
{
	GX2::s_perCoreCBState[0].bufferPtr = s_buffer;
	GX2::s_perCoreCBState[0].bufferSizeInU32s = 512;
	GX2::s_perCoreCBState[0].currentWritePtr = s_buffer;
	GX2::s_perCoreCBState[0].readAheadAt = GX2::kReadAheadNever;
	s_flush[0] = 0xFFFFFFFF;
	s_flush[1] = 0;
}

static uint32_t End(uint32_t* words)
{
	const uint32_t n = (uint32_t)(GX2::s_perCoreCBState[0].currentWritePtr - s_buffer);
	for (uint32_t i = 0; i < n; i++)
		words[i] = s_buffer[i];
	return n;
}

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}

	void LatteBufferCache_notifyDCFlush(MPTR address, uint32 size)
	{
		s_flush[0] = address;
		s_flush[1] = size;
	}

	using ::GX2::GX2InvalidationFlag;
	using ::GX2::GX2ReserveCmdSpace;

#include "oracle_sync.inc"
}

uint8_t* oracle_memory(void)
{
	return s_memory;
}

void oracle_init_args(uint32_t addr, uint32_t* base, uint32_t* size)
{
	MEMPTR<void> b = nullptr;
	uint32 s = 0;
	oracle::InitArgs((betype<oracle::GX2InitArg>*)(s_memory + addr), b, s);
	*base = b.GetMPTR();
	*size = s;
}

uint32_t oracle_invalidate(uint32_t flags, uint32_t addr, uint32_t size,
	uint32_t* words, uint32_t* flush)
{
	Begin();
	oracle::GX2Invalidate((GX2::GX2InvalidationFlag)flags, addr, size);
	flush[0] = s_flush[0];
	flush[1] = s_flush[1];
	return End(words);
}

uint32_t oracle_restore(uint32_t addr, uint32_t* words)
{
	Begin();
	oracle::_GX2Context_WriteCmdRestoreState((oracle::GX2ContextState_t*)(s_memory + addr), 0);
	return End(words);
}

void oracle_areas(uint32_t* o, uint32_t* size)
{
	o[0] = offsetof(oracle::GX2HwContextState_t, areaConfigReg);
	o[1] = offsetof(oracle::GX2HwContextState_t, areaContextReg);
	o[2] = offsetof(oracle::GX2HwContextState_t, areaALUConst);
	o[3] = offsetof(oracle::GX2HwContextState_t, areaLoopConst);
	o[4] = offsetof(oracle::GX2HwContextState_t, areaResource);
	o[5] = offsetof(oracle::GX2HwContextState_t, areaSampler);
	*size = oracle::_GX2Context_CalcStateSize();
}
