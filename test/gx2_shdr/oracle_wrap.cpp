// The old shader setters, shader mode, uniform registers and uniform blocks
// (oracle_shdr.inc, from GX2_Shader.cpp and GX2_shader_legacy.cpp) in
// namespace oracle over the core's precompiled header, the command buffer
// stood in for by one the words are read back from, guest memory by a
// buffer of the test's, and calls into them for gx2_shdr_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Misc.h"
#include "Cafe/OS/libs/gx2/GX2_Shader.h"
#include "Cafe/OS/libs/gx2/GX2_Resource.h"
#include "oracle.h"

static uint32be s_buffer[0x1000];
static uint8_t s_memory[0x40000];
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

void gx2WriteGather_submitU32AsLE(uint32 v)
{
	memcpy(GX2::s_perCoreCBState[0].currentWritePtr++, &v, 4);
}

void gx2WriteGather_submitU32AsLEArray(uint32* v, uint32 numValues)
{
	memcpy(GX2::s_perCoreCBState[0].currentWritePtr, v, numValues * 4);
	GX2::s_perCoreCBState[0].currentWritePtr += numValues;
}

uint8* memory_getPointerFromVirtualOffset(uint32 virtualOffset)
{
	return s_memory + virtualOffset;
}

uint8* memory_getPointerFromVirtualOffsetAllowNull(uint32 virtualOffset)
{
	return virtualOffset ? s_memory + virtualOffset : nullptr;
}

uint32 memory_getVirtualOffsetFromPointer(void* ptr)
{
	return ptr ? (uint32)((uint8_t*)ptr - s_memory) : MPTR_NULL;
}

uint32 memory_virtualToPhysical(uint32 virtualOffset)
{
	return virtualOffset ^ 0x40000000; // not the virtual address itself
}

static uint32 s_sdk;
static int s_invalidated;

namespace GX2
{
	void GX2Invalidate(GX2InvalidationFlag, MPTR, uint32)
	{
		s_invalidated = 1;
	}
}

namespace coreinit
{
	uint32 __OSGetProcessSDKVersion()
	{
		return s_sdk;
	}
}

static void Begin()
{
	GX2::s_perCoreCBState[0].bufferPtr = s_buffer;
	GX2::s_perCoreCBState[0].bufferSizeInU32s = 0x1000;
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

#undef cemuLog_logOnce
#undef cemuLog_logDebugOnce
#define cemuLog_logOnce(...) do {} while (0)
#define cemuLog_logDebugOnce(...) do {} while (0)

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}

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

	using ::GX2::GX2ReserveCmdSpace;
	using ::GX2::GX2_SHADER_MODE;
	using ::GX2::GX2InvalidationFlag;
	using namespace ::Latte;

#include "oracle_shdr.inc"
}

uint8_t* oracle_memory(void)
{
	return s_memory;
}

uint32_t oracle_phys(uint32_t virt)
{
	return memory_virtualToPhysical(virt);
}

uint32_t oracle_fs(uint32_t addr, uint32_t* words)
{
	Begin();
	oracle::GX2SetFetchShader((GX2FetchShader*)(s_memory + addr));
	return End(words);
}

uint32_t oracle_vs(uint32_t addr, uint32_t* words)
{
	Begin();
	oracle::GX2SetVertexShader((GX2VertexShader*)(s_memory + addr));
	return End(words);
}

static uint32_t call(void (*f)(oracle::PPCInterpreter_t*), uint32_t addr, uint32_t* words)
{
	oracle::PPCInterpreter_t h = {};
	h.gpr[3] = addr;
	Begin();
	f(&h);
	return End(words);
}

uint32_t oracle_ps(uint32_t addr, uint32_t* words)
{
	return call(oracle::gx2Export_GX2SetPixelShader, addr, words);
}

uint32_t oracle_gs(uint32_t addr, uint32_t* words)
{
	return call(oracle::gx2Export_GX2SetGeometryShader, addr, words);
}

uint32_t oracle_cs(uint32_t addr, uint32_t* words)
{
	return call(oracle::gx2Export_GX2SetComputeShader, addr, words);
}

uint32_t oracle_mode(uint32_t mode, const uint32_t* a, uint32_t sdk,
	uint32_t* words, int* invalidated)
{
	s_sdk = sdk;
	s_invalidated = 0;
	Begin();
	oracle::GX2SetShaderModeEx((GX2::GX2_SHADER_MODE)mode, a[0], a[1], a[2], a[3], a[4], a[5]);
	*invalidated = s_invalidated;
	return End(words);
}

uint32_t oracle_ureg(uint32_t base, uint32_t offset, uint32_t size,
	uint32_t addr, uint32_t* words)
{
	Begin();
	oracle::_GX2SubmitUniformReg(base, offset, (uint32be*)(s_memory + addr), size);
	return End(words);
}

uint32_t oracle_ublock(uint32_t stage, uint32_t index, uint32_t addr,
	uint32_t size, uint32_t* words)
{
	static const uint32 bases[3] = {
		mmSQ_VTX_UNIFORM_BLOCK_START - mmSQ_TEX_RESOURCE_WORD0,
		mmSQ_PS_UNIFORM_BLOCK_START - mmSQ_TEX_RESOURCE_WORD0,
		mmSQ_GS_UNIFORM_BLOCK_START - mmSQ_TEX_RESOURCE_WORD0 };
	Begin();
	if (stage < 3)
		oracle::_GX2SubmitUniformBlock(bases[stage], index, addr, size);
	else
	{
		oracle::PPCInterpreter_t h = {};
		h.gpr[3] = addr;
		h.gpr[4] = index;
		h.gpr[5] = size;
		oracle::gx2Export_GX2RSetVertexUniformBlock(&h);
	}
	return End(words);
}
