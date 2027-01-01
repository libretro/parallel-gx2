// The old scan buffer sizes, scan buffer copy, semaphore, GPU fence and user
// time stamp (oracle_scan.inc, from GX2.cpp and GX2_Event.cpp) in namespace
// oracle over the core's precompiled header, the command buffer stood in
// for by one the words are read back from, guest memory by a buffer of the
// test's, the surface calculation by the size and alignment the test gives,
// and calls into them for gx2_scan_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Surface.h"
#include "oracle.h"

static uint32be s_buffer[256];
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

uint8* memory_getPointerFromVirtualOffset(uint32 virtualOffset)
{
	return s_memory + virtualOffset;
}

uint32 memory_getVirtualOffsetFromPointer(void* ptr)
{
	return ptr ? (uint32)((uint8_t*)ptr - s_memory) : MPTR_NULL;
}

uint32 memory_virtualToPhysical(uint32 virtualOffset)
{
	return virtualOffset ^ 0x40000000; // not the virtual address itself
}

void memory_writeU32(uint32 address, uint32 value)
{
	*(uint32be*)(s_memory + address) = value;
}

static uint32 s_imageSize, s_alignment, s_width, s_height;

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

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void cemu_assert(bool) {}

	struct PPCInterpreter_t
	{
		uint32 gpr[32];
	};
	inline uint32 PPCInterpreter_getCallParamU32(PPCInterpreter_t* hCPU, uint32 index)
	{
		return hCPU->gpr[3 + index];
	}
	inline void osLib_returnFromFunction(PPCInterpreter_t* hCPU, uint32 v)
	{
		hCPU->gpr[3] = v;
	}

	// GX2CalcSurfaceSizeAndAlignment's results, as the test gives them
	void _GX2InitScanBuffer(GX2ColorBuffer* colorBuffer, sint32 width, sint32 height, Latte::E_GX2SURFFMT format)
	{
		s_width = width;
		s_height = height;
		colorBuffer->surface.imageSize = s_imageSize;
		colorBuffer->surface.alignment = s_alignment;
	}

	using ::GX2::GX2ReserveCmdSpace;

#include "oracle_scan.inc"
}

uint8_t* oracle_memory(void)
{
	return s_memory;
}

uint32_t oracle_phys(uint32_t virt)
{
	return memory_virtualToPhysical(virt);
}

static uint32_t size_call(void (*f)(oracle::PPCInterpreter_t*), uint32_t mode, uint32_t image_size, uint32_t alignment,
	uint32_t buffering, uint32_t* w, uint32_t* h)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = mode;
	c.gpr[4] = 0x1A;
	c.gpr[5] = buffering;
	c.gpr[6] = 0x100;
	c.gpr[7] = 0x104;
	s_imageSize = image_size;
	s_alignment = alignment;
	f(&c);
	*w = s_width;
	*h = s_height;
	return *(uint32be*)(s_memory + 0x100);
}

uint32_t oracle_tv_size(uint32_t mode, uint32_t image_size, uint32_t alignment,
	uint32_t buffering, uint32_t* w, uint32_t* h)
{
	return size_call(oracle::gx2Export_GX2CalcTVSize, mode, image_size, alignment, buffering, w, h);
}

uint32_t oracle_drc_size(int32_t mode, uint32_t image_size, uint32_t alignment,
	uint32_t buffering, uint32_t* w, uint32_t* h)
{
	return size_call(oracle::gx2Export_GX2CalcDRCSize, (uint32_t)mode, image_size, alignment, buffering, w, h);
}

uint32_t oracle_copy(uint32_t addr, uint32_t target, uint32_t* words)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = addr;
	c.gpr[4] = target;
	Begin();
	oracle::gx2Export_GX2CopyColorBufferToScanBuffer(&c);
	return End(words);
}

uint32_t oracle_semaphore(uint32_t addr, int32_t mode, uint32_t* words)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = addr;
	c.gpr[4] = (uint32_t)mode;
	Begin();
	oracle::gx2Export_GX2SetSemaphore(&c);
	return End(words);
}

uint32_t oracle_fence(uint32_t addr, uint32_t mask, uint32_t op, uint32_t value,
	uint32_t* words)
{
	Begin();
	oracle::GX2SetGPUFence((uint32be*)(s_memory + addr), mask, op, value);
	return End(words);
}

uint32_t oracle_stamp(uint32_t addr, uint64_t value, uint32_t type,
	uint32_t interrupt, uint32_t* words)
{
	Begin();
	oracle::GX2SubmitUserTimeStamp((uint64*)(s_memory + addr), value, (oracle::GX2PipeEventType)type, interrupt);
	return End(words);
}
