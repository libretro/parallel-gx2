// The old command pool take, padding, submission, display list call and
// patch (oracle_cmd.inc, from GX2_Command.cpp) in namespace oracle over the
// core's precompiled header, the ring and the command buffer stood in for
// by buffers the words are read back from, guest memory by a buffer of the
// test's, and calls into them for gx2_cmdbuf_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/TCL/TCL.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Shader.h"
#include "oracle.h"

static uint8_t s_memory[0x400000];
static uint32be s_cb[64];
static uint32be s_ring[16];
static uint32 s_ringLen, s_ringFlags;
// the guest's memory MEMPTR reaches through
uint8* memory_base = s_memory;

uint32 memory_virtualToPhysical(uint32 virtualOffset)
{
	return virtualOffset ^ 0x40000000; // not the virtual address itself
}

uint32 PPCInterpreter_getCurrentCoreIndex()
{
	return 0;
}

namespace GX2
{
	GX2PerCoreCBState s_perCoreCBState[Espresso::CORE_COUNT];
	void GX2Command_ReadAhead(uint32 coreIndex) {}
	void GX2ReserveCmdSpace(uint32 reservedFreeSpaceInU32) {}
}

void gx2WriteGather_submitU32AsBE(uint32 v)
{
	*GX2::s_perCoreCBState[0].currentWritePtr++ = v;
}

namespace TCL
{
	int TCLSubmitToRing(uint32be* cmd, uint32 cmdLen, betype<TCLSubmissionFlag>* controlFlags, uint64be* timestampValueOut)
	{
		for (uint32 i = 0; i < cmdLen && i < 16; i++)
			s_ring[i] = cmd[i];
		s_ringLen = cmdLen;
		s_ringFlags = (uint32)controlFlags->value();
		return 0;
	}
}

namespace coreinit
{
	uint32 OSGetCoreId()
	{
		return 0;
	}
}

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}

	struct GX2CommandState
	{
		MEMPTR<uint32be> commandPoolBase;
		uint32 commandPoolSizeInU32s;
		MEMPTR<uint32be> gpuCommandReadPtr;
		uint64be lastSubmissionTime;
	};
	static GX2CommandState s_state;
	static GX2CommandState* s_commandState = &s_state;
	static uint32 s_readIndex;
	using ::GX2::s_perCoreCBState;
	using ::GX2::GX2ReserveCmdSpace;

	uint32 GX2Command_GetPoolGPUReadIndex()
	{
		return s_readIndex;
	}

#include "oracle_cmd.inc"
}

uint8_t* oracle_memory(void)
{
	return s_memory;
}

uint32_t oracle_phys(uint32_t virt)
{
	return memory_virtualToPhysical(virt);
}

uint32_t oracle_take(uint32_t base, uint32_t pool, uint32_t read, uint32_t write,
	uint32_t need, uint32_t* start)
{
	auto& cb = GX2::s_perCoreCBState[0];
	oracle::s_state.commandPoolBase = (uint32be*)(s_memory + base);
	oracle::s_state.commandPoolSizeInU32s = pool;
	oracle::s_readIndex = read;
	cb.bufferPtr = write ? (uint32be*)(s_memory + base) + write : nullptr;
	cb.bufferSizeInU32s = 0;
	uint32be* p;
	uint32 size;
	if (!oracle::Take(need, p, size))
		return 0;
	*start = (uint32_t)(p - (uint32be*)(s_memory + base));
	return size;
}

uint32_t oracle_read_ahead(uint32_t words, uint32_t size)
{
	// GX2Command_ReadAhead's step as it was
	const uint32 left = size - words;
	return std::min<uint32>(std::max<uint32>(GX2::kReadAheadFirst, words), left);
}

uint32_t oracle_pad(uint32_t written)
{
	auto& cb = GX2::s_perCoreCBState[0];
	cb.bufferPtr = s_cb;
	cb.currentWritePtr = s_cb + written;
	oracle::GX2Command_PadCurrentBuffer();
	return (uint32_t)(cb.currentWritePtr - s_cb) - written;
}

uint32_t oracle_submit(uint32_t buffer, uint32_t words, uint32_t completion, int marker,
	uint32_t* out, uint32_t* flags)
{
	oracle::GX2Command_SubmitCommandBuffer((uint32be*)(s_memory + buffer), words,
		completion ? (MEMPTR<uint32be>*)(s_memory + completion) : nullptr, marker);
	for (uint32 i = 0; i < s_ringLen; i++)
		out[i] = s_ring[i];
	*flags = s_ringFlags;
	return s_ringLen;
}

uint32_t oracle_call(uint32_t addr, uint32_t size, uint32_t* out)
{
	auto& cb = GX2::s_perCoreCBState[0];
	cb.bufferPtr = s_cb;
	cb.currentWritePtr = s_cb;
	oracle::GX2CallDisplayList(addr, size);
	uint32_t n = (uint32_t)(cb.currentWritePtr - s_cb);
	for (uint32 i = 0; i < n; i++)
		out[i] = s_cb[i];
	return n;
}

uint32_t oracle_patch(uint32_t dl, uint32_t type, uint32_t offset, uint32_t shader)
{
	uint32be* d = (uint32be*)(s_memory + dl);
	d[offset / 4 + 2] = 0xFFFFFFFF;
	oracle::GX2PatchDisplayList(d, (oracle::GX2_PATCH_TYPE)type, offset, s_memory + shader);
	return d[offset / 4 + 2];
}
