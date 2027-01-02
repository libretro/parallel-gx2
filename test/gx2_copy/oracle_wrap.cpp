// The old surface copies (oracle_copy.inc) and CPU copy (oracle_soft.inc),
// from GX2_Surface_Copy.cpp, in
// namespace oracle over the core's precompiled header, the command buffer
// stood in for by one the words are read back from, the renderer's CPU
// copy by a record of what it was asked, guest memory by a buffer of the
// test's, and calls into them for gx2_copy_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/Core/LatteSurfaceCopy.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Command.h"
#include "Cafe/OS/libs/gx2/GX2_Surface.h"
#include "Cafe/OS/libs/gx2/GX2_Resource.h"
#include "oracle.h"

static uint32be s_buffer[2048];
static uint8_t s_memory[0x10000];
static oracle_out_t* s_out;
// the guest's memory MEMPTR reaches through
uint8* memory_base = s_memory;

namespace GX2
{
	GX2PerCoreCBState s_perCoreCBState[Espresso::CORE_COUNT];
	void GX2Command_ReadAhead(uint32 coreIndex) {}
	void GX2ReserveCmdSpace(uint32 reservedFreeSpaceInU32) {}

	// as GX2_Surface.cpp has it
	void GX2CalculateSurfaceInfo(GX2Surface* surfacePtr, uint32 level, LatteAddrLib::AddrSurfaceInfo_OUT* pSurfOut)
	{
		bool optimizeForDepthBuffer = (surfacePtr->resFlag & GX2_RESFLAG_USAGE_DEPTH_BUFFER) != 0;
		bool optimizeForScanBuffer = (surfacePtr->resFlag & GX2_RESFLAG_USAGE_SCAN_BUFFER) != 0;
		LatteAddrLib::GX2CalculateSurfaceInfo(surfacePtr->format, surfacePtr->width, surfacePtr->height, surfacePtr->depth, surfacePtr->dim, surfacePtr->tileMode, surfacePtr->aa, level, pSurfOut, optimizeForDepthBuffer, optimizeForScanBuffer);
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

uint8* memory_getPointerFromVirtualOffset(uint32 virtualOffset)
{
	return s_memory + virtualOffset;
}

uint32 memory_readU32(uint32 address)
{
	return *(uint32be*)(s_memory + address);
}

static void side(uint32_t* o, const LatteSurfaceCopyParam& p)
{
	o[0] = p.physDataAddr;
	o[1] = p.swizzle;
	o[2] = (uint32_t)p.surfaceFormat;
	o[3] = p.pitch;
	o[4] = (uint32_t)p.heightInTexels;
	o[5] = (uint32_t)p.sliceIndex;
	o[6] = (uint32_t)p.dim;
	o[7] = (uint32_t)p.tilemode;
	o[8] = (uint32_t)p.aa;
}

void LatteAsyncCommand_queueTextureCopy(const LatteSurfaceCopyParam& src, const LatteSurfaceCopyParam& dst, const LatteSurfaceCopyRect& rect)
{
	if (s_out->ncpu >= 64)
		return;
	uint32_t* o = s_out->cpu[s_out->ncpu++];
	side(o, src);
	side(o + 9, dst);
	o[18] = rect.width;
	o[19] = rect.height;
}

void LatteAsyncCommands_waitUntilAllProcessed() {}

static void Begin(oracle_out_t* out)
{
	s_out = out;
	out->ncpu = 0;
	GX2::s_perCoreCBState[0].bufferPtr = s_buffer;
	GX2::s_perCoreCBState[0].bufferSizeInU32s = 2048;
	GX2::s_perCoreCBState[0].currentWritePtr = s_buffer;
	GX2::s_perCoreCBState[0].readAheadAt = GX2::kReadAheadNever;
}

static void End(oracle_out_t* out)
{
	out->nwords = (uint32_t)(GX2::s_perCoreCBState[0].currentWritePtr - s_buffer);
	for (uint32_t i = 0; i < out->nwords; i++)
		out->words[i] = s_buffer[i];
}

#undef cemuLog_logDebug
#undef cemuLog_logDebugOnce
#define cemuLog_logDebug(...) do {} while (0)
#define cemuLog_logDebugOnce(...) do {} while (0)
#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void cemu_assert(bool) {}
	inline void debugBreakpoint() {}

	struct PPCInterpreter_t
	{
		uint32 gpr[32];
	};
	inline void osLib_returnFromFunction(PPCInterpreter_t* hCPU, uint32 v)
	{
		hCPU->gpr[3] = v;
	}

#include "oracle_copy.inc"
#include "oracle_soft.inc"
}

uint8_t* oracle_memory(void)
{
	return s_memory;
}

void oracle_copy(uint32_t src, uint32_t src_mip, uint32_t src_slice, uint32_t dst,
	uint32_t dst_mip, uint32_t dst_slice, oracle_out_t* out)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = src; c.gpr[4] = src_mip; c.gpr[5] = src_slice;
	c.gpr[6] = dst; c.gpr[7] = dst_mip; c.gpr[8] = dst_slice;
	Begin(out);
	oracle::gx2Export_GX2CopySurface(&c);
	End(out);
}

void oracle_copy_ex(uint32_t src, uint32_t src_mip, uint32_t src_slice, uint32_t dst,
	uint32_t dst_mip, uint32_t dst_slice, uint32_t rect_count, uint32_t rects, oracle_out_t* out)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[1] = 0xF000;
	*(uint32be*)(s_memory + 0xF008) = 0xF100; // the points, not read
	c.gpr[3] = src; c.gpr[4] = src_mip; c.gpr[5] = src_slice;
	c.gpr[6] = dst; c.gpr[7] = dst_mip; c.gpr[8] = dst_slice;
	c.gpr[9] = rect_count; c.gpr[10] = rects;
	Begin(out);
	oracle::gx2Export_GX2CopySurfaceEx(&c);
	End(out);
}

void oracle_resolve(uint32_t cb, uint32_t dst, uint32_t dst_mip, uint32_t dst_slice, oracle_out_t* out)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = cb; c.gpr[4] = dst; c.gpr[5] = dst_mip; c.gpr[6] = dst_slice;
	Begin(out);
	oracle::gx2Export_GX2ResolveAAColorBuffer(&c);
	End(out);
}

void oracle_depth(uint32_t db, uint32_t dst, uint32_t dst_mip, uint32_t dst_slice, oracle_out_t* out)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = db; c.gpr[4] = dst; c.gpr[5] = dst_mip; c.gpr[6] = dst_slice;
	Begin(out);
	oracle::gx2Export_GX2ConvertDepthBufferToTextureSurface(&c);
	End(out);
}

void oracle_software(uint8_t* in, uint32_t src_height, uint32_t src_pitch, uint32_t src_slice, uint32_t src_swizzle, uint32_t src_tm,
	uint8_t* out, uint32_t dst_height, uint32_t dst_pitch, uint32_t dst_slice, uint32_t dst_swizzle, uint32_t dst_tm,
	uint32_t width, uint32_t height, uint32_t bpp)
{
	oracle::gx2SurfaceCopySoftware(in, src_height, src_pitch, 1, src_slice, src_swizzle, src_tm,
		out, dst_height, dst_pitch, 1, dst_slice, dst_swizzle, dst_tm, width, height, bpp);
}
