// The old draw and GX2R buffer code (oracle_drawbuf.inc, from GX2_Draw.cpp
// and GX2_Resource.cpp) in namespace oracle over the core's precompiled
// header, the command buffer stood in for by one the words are read back
// from and guest memory by a buffer of the test's, and calls into it for
// gx2_drawbuf_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Draw.h"
#include "Cafe/OS/libs/gx2/GX2_Resource.h"
#include "oracle.h"

static uint32be s_buffer[0x4100];
static uint8_t s_memory[0x20000];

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

void gx2WriteGather_submitU32AsLE(uint32 v)
{
	// the word as the host holds it: read back as written
	*(uint32*)GX2::s_perCoreCBState[0].currentWritePtr++ = v;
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
	GX2::s_perCoreCBState[0].bufferSizeInU32s = 0x4100;
	GX2::s_perCoreCBState[0].currentWritePtr = s_buffer;
	GX2::s_perCoreCBState[0].readAheadAt = GX2::kReadAheadNever;
}

static uint32_t End(uint32_t* words)
{
	const uint32_t n = (uint32_t)(GX2::s_perCoreCBState[0].currentWritePtr - s_buffer);
	memcpy(words, s_buffer, n * 4); // as held: the test reads the BE words swapped
	return n;
}

namespace oracle
{
	template<typename... T>
	inline void cemuLog_log(T&&...) {}
	namespace GX2
	{
		using ::GX2::GX2ReserveCmdSpace;
		using ::GX2::GX2PrimitiveMode2;
		using ::GX2::GX2IndexType;
	}
#include "oracle_drawbuf.inc"
}

uint8_t* oracle_memory()
{
	return s_memory;
}

uint32_t oracle_attrib(uint32_t* words, uint32_t index, uint32_t size, uint32_t stride, uint32_t addr)
{
	Begin();
	oracle::GX2::GX2SetAttribBuffer(index, size, stride, s_memory + addr);
	return End(words);
}

uint32_t oracle_immediate(uint32_t* words, uint32_t count, uint32_t type, uint32_t addr)
{
	Begin();
	oracle::GX2::GX2DrawIndexedImmediateEx((::GX2::GX2PrimitiveMode2)4, count, (::GX2::GX2IndexType)type, s_memory + addr, 7, 1);
	return End(words);
}

uint32_t oracle_allocation_size(uint32_t elementSize, uint32_t elementCount)
{
	::GX2RBuffer b{};
	b.elementSize = elementSize;
	b.elementCount = elementCount;
	return oracle::GX2::GX2RGetBufferAllocationSize(&b);
}

uint32_t oracle_alignment(uint32_t flags)
{
	return oracle::GX2::GX2RGetBufferAlignment(flags);
}
