// The old clears, queries and stream out (oracle_clear.inc, from
// GX2_Blit.cpp, GX2_Query.cpp and GX2_Streamout.cpp) in namespace oracle
// over the core's precompiled header, the command buffer stood in for by
// one the words are read back from, guest memory by a buffer of the test's,
// and calls into them for gx2_clear_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Blit.h"
#include "Cafe/OS/libs/gx2/GX2_Surface.h"
#include "Cafe/OS/libs/gx2/GX2_Resource.h"
#include "Cafe/OS/libs/gx2/GX2_Streamout.h"
#include "Cafe/OS/libs/gx2/GX2_Query.h"
#include "oracle.h"

static uint32be s_buffer[256];
static uint8_t s_memory[0x10000];
// the guest's memory MEMPTR reaches through
uint8* memory_base = s_memory;

namespace GX2
{
	GX2PerCoreCBState s_perCoreCBState[Espresso::CORE_COUNT];
	void GX2Command_ReadAhead(uint32 coreIndex) {}
	void GX2ReserveCmdSpace(uint32 reservedFreeSpaceInU32) {}
}

namespace CafeSystem
{
	uint64 GetForegroundTitleId()
	{
		return 0x0005000010101010ULL; // not Xenoblade Chronicles X
	}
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
	return virtualOffset;
}

static void Begin()
{
	GX2::s_perCoreCBState[0].bufferPtr = s_buffer;
	GX2::s_perCoreCBState[0].bufferSizeInU32s = 256;
	GX2::s_perCoreCBState[0].currentWritePtr = s_buffer;
	GX2::s_perCoreCBState[0].readAheadAt = GX2::kReadAheadNever;
}

static uint32_t End(uint32_t* words)
{
	const uint32_t n = (uint32_t)(GX2::s_perCoreCBState[0].currentWritePtr - s_buffer);
	for (uint32_t i = 0; i < n; i++)
		words[i] = s_buffer[i];
	return n;
}

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace GX2
	{
		using ::GX2::GX2ReserveCmdSpace;
		using ::GX2::GX2ClearFlags;
		using ::GX2::GX2StreamOutBuffer;
	}
#include "oracle_clear.inc"
}

namespace O = oracle::GX2;

uint8_t* oracle_memory()
{
	return s_memory;
}

uint32_t oracle_clear_buffers(uint32_t* words, uint8_t* color, uint8_t* depth, const float rgba[4], float depth_value, uint32_t stencil, uint32_t flags)
{
	Begin();
	O::GX2ClearBuffersEx((GX2ColorBuffer*)color, (GX2DepthBuffer*)depth, rgba[0], rgba[1], rgba[2], rgba[3], depth_value, (uint8)stencil, (::GX2::GX2ClearFlags)flags);
	return End(words);
}

uint32_t oracle_clear_color(uint32_t* words, uint8_t* color, const float rgba[4])
{
	Begin();
	O::GX2ClearColor((GX2ColorBuffer*)color, rgba[0], rgba[1], rgba[2], rgba[3]);
	return End(words);
}

uint32_t oracle_clear_depth_stencil(uint32_t* words, uint8_t* depth, float depth_value, uint32_t stencil, uint32_t flags)
{
	Begin();
	O::GX2ClearDepthStencilEx((GX2DepthBuffer*)depth, depth_value, (uint8)stencil, (::GX2::GX2ClearFlags)flags);
	return End(words);
}

uint32_t oracle_set_clear(uint32_t* words, uint8_t* depth, float depth_value, uint32_t stencil, int which)
{
	Begin();
	if (which == 0)
		O::GX2SetClearDepthStencil((GX2DepthBuffer*)depth, depth_value, (uint8)stencil);
	else if (which == 1)
		O::GX2SetClearDepth((GX2DepthBuffer*)depth, depth_value);
	else
		O::GX2SetClearStencil((GX2DepthBuffer*)depth, (uint8)stencil);
	return End(words);
}

uint32_t oracle_query_begin(uint32_t* words, uint32_t type, uint8_t* query)
{
	Begin();
	O::GX2QueryBegin(type, (O::GX2Query*)query);
	return End(words);
}

uint32_t oracle_query_result(uint8_t* query, uint64_t* passed)
{
	uint64be r = 0xEEEEEEEEEEEEEEEEull;
	const uint32_t ok = O::GX2QueryGetOcclusionResult((O::GX2Query*)query, &r);
	*passed = r;
	return ok;
}

uint32_t oracle_conditional(uint32_t* words, uint32_t type, uint8_t* query, uint32_t dont_wait, uint32_t must_pass)
{
	Begin();
	O::GX2QueryBeginConditionalRender(type, (O::GX2Query*)query, dont_wait, must_pass);
	return End(words);
}

uint32_t oracle_so_buffer(uint32_t* words, uint32_t index, uint8_t* so)
{
	Begin();
	O::GX2SetStreamOutBuffer(index, (::GX2::GX2StreamOutBuffer*)so);
	return End(words);
}

uint32_t oracle_so_context(uint32_t* words, uint32_t index, uint8_t* so, uint32_t mode)
{
	Begin();
	O::GX2SetStreamOutContext(index, (::GX2::GX2StreamOutBuffer*)so, mode);
	return End(words);
}

uint32_t oracle_so_save(uint32_t* words, uint32_t index, uint8_t* so)
{
	Begin();
	O::GX2SaveStreamOutContext(index, (::GX2::GX2StreamOutBuffer*)so);
	return End(words);
}
