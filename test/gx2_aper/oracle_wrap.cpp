// The old tiling apertures (oracle_aper.inc, from GX2_TilingAperture.cpp,
// its declaration of the texture loader's start left out) in namespace
// oracle, the texture loader's start and input (oracle_loader.inc) before
// it, over the core's precompiled header, guest memory and the aperture area by
// a buffer of the test's, and calls into them for gx2_aper_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "Cafe/HW/Latte/Core/LatteTextureLoader.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Surface.h"
#include "Cafe/OS/libs/gx2/GX2_Resource.h"
#include "oracle.h"

// guest memory below 32 MB and the 32 MB aperture area after it
static uint8_t* s_memory = (uint8_t*)calloc(0x4000000, 1);
uint8* memory_base = s_memory;

uint8_t* oracle_ptr(uint32_t addr)
{
	if (addr >= MEMORY_TILINGAPERTURE_AREA_ADDR)
		return s_memory + 0x2000000 + (addr - MEMORY_TILINGAPERTURE_AREA_ADDR);
	return s_memory + addr;
}

uint8* memory_getPointerFromVirtualOffset(uint32 virtualOffset)
{
	return oracle_ptr(virtualOffset);
}

uint8* memory_getPointerFromPhysicalOffset(uint32 physicalOffset)
{
	return oracle_ptr(physicalOffset);
}

void memory_writeU32(uint32 address, uint32 value)
{
	*(uint32be*)oracle_ptr(address) = value;
}

namespace CafeSystem
{
	uint64 GetForegroundTitleId()
	{
		return 0;
	}
}

namespace GX2
{
	// as GX2_Surface.cpp has it
	void GX2CalculateSurfaceInfo(GX2Surface* surfacePtr, uint32 level, LatteAddrLib::AddrSurfaceInfo_OUT* pSurfOut)
	{
		bool optimizeForDepthBuffer = (surfacePtr->resFlag & GX2_RESFLAG_USAGE_DEPTH_BUFFER) != 0;
		bool optimizeForScanBuffer = (surfacePtr->resFlag & GX2_RESFLAG_USAGE_SCAN_BUFFER) != 0;
		LatteAddrLib::GX2CalculateSurfaceInfo(surfacePtr->format, surfacePtr->width, surfacePtr->height, surfacePtr->depth, surfacePtr->dim, surfacePtr->tileMode, surfacePtr->aa, level, pSurfOut, optimizeForDepthBuffer, optimizeForScanBuffer);
	}
}

// the texture loader's start and input, as LatteTextureLoader.cpp has them
#include "oracle_loader.inc"

namespace oracle
{
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void debugBreakpoint() {}

	struct PPCInterpreter_t
	{
		uint32 gpr[32];
	};
	inline void osLib_returnFromFunction(PPCInterpreter_t* hCPU, uint32 v)
	{
		hCPU->gpr[3] = v;
	}

#include "oracle_aper.inc"
}

void oracle_alloc(uint32_t surface, uint32_t mip, uint32_t slice, uint32_t* addr, uint32_t* handle)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = surface; c.gpr[4] = mip; c.gpr[5] = slice; c.gpr[6] = 0;
	c.gpr[7] = 0x10; c.gpr[8] = 0x14;
	oracle::gx2Export_GX2AllocateTilingApertureEx(&c);
	*handle = *(uint32be*)(s_memory + 0x10);
	*addr = *(uint32be*)(s_memory + 0x14);
}

uint32_t oracle_last_size(void)
{
	return oracle::activeTilingAperature[oracle::activeTilingAperatureCount - 1].size;
}

void oracle_free(uint32_t handle)
{
	oracle::PPCInterpreter_t c = {};
	c.gpr[3] = handle;
	oracle::gx2Export_GX2FreeTilingAperture(&c);
}

uint32_t oracle_place(const uint32_t* ranges, uint32_t count, uint32_t size)
{
	for (uint32_t i = 0; i < count; i++)
	{
		oracle::activeTilingAperature[i].addr = ranges[i * 2];
		oracle::activeTilingAperature[i].size = ranges[i * 2 + 1];
	}
	oracle::activeTilingAperatureCount = count;
	uint32_t r = oracle::GX2TilingAperature_allocateTilingMemory(size);
	oracle::activeTilingAperatureCount = 0;
	return r;
}

void loader_fast(uint32_t slice, uint32_t image, uint32_t mip, uint32_t format, uint32_t dim,
	uint32_t width, uint32_t height, uint32_t depth, uint32_t levels, uint32_t pitch,
	uint32_t tile_mode, uint32_t swizzle, uint8_t* aperture, int write)
{
	// as GX2_TilingAperture.cpp runs it now
	LatteTextureLoaderCtx ctx{};
	::LatteTextureLoader_begin(&ctx, slice, 0, image, mip, (Latte::E_GX2SURFFMT)format, (Latte::E_DIM)dim,
		width, height, depth, levels, pitch, (Latte::E_HWTILEMODE)tile_mode, swizzle);
	ctx.decodedTexelCountX = pitch;
	ctx.decodedTexelCountY = height;
	if (write)
		optimizedDecodeLoops<uint32, 1, true, false>(&ctx, aperture);
	else
		optimizedDecodeLoops<uint32, 1, false, false>(&ctx, aperture);
}
