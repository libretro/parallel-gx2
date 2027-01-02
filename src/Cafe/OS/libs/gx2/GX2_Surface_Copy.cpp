#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteDraw.h"
#include "Cafe/HW/Latte/Core/LatteAsyncCommands.h"
#include "Cafe/HW/Latte/Core/LatteSurfaceCopy.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "GX2.h"
#include "GX2_Resource.h"
#include "gx2_copy.h"

// Surface copy handling is complicated because of having to simulate unified memory
// GX2CopySurface supports two modes:
// - When source or destination surface have a tilemode of LINEAR_SPECIAL (16) -> Copy is done synchronously on the CPU
// - In all other cases -> Copy is done on the GPU via draw commands

// But in Cemu things are more complicated, we generally can't do pure CPU copies because a surface's texture data
// may only exist in VRAM right now. So we always need to delegate copying to the renderer thread (which has access to the texture cache)

// In Cemu we thus handle it like this:
// For GX2 CPU copies -> Submit as async command to the renderer (will be processed asap) and stall until completed
// For GX2 GPU copies -> Submit as HLE command to Latte's command queue to be executed in order

static_assert(sizeof(GX2Surface) == 0x74 && offsetof(GX2ColorBuffer, viewNumSlices) == 0x7C && offsetof(GX2DepthBuffer, viewNumSlices) == 0x7C, "the surfaces' layout");

static LatteSurfaceCopyParam _GX2CopyParam(const gx2cp_side_t& side)
{
	LatteSurfaceCopyParam p{};
	p.physDataAddr = side.addr;
	p.swizzle = side.swizzle;
	p.surfaceFormat = (Latte::E_GX2SURFFMT)side.format;
	p.heightInTexels = side.height;
	p.pitch = side.pitch;
	p.dim = (Latte::E_DIM)side.dim;
	p.tilemode = (Latte::E_GX2TILEMODE)side.tile_mode;
	p.aa = side.aa;
	p.sliceIndex = (sint32)side.slice;
	return p;
}

void GX2CopySurfaceInternal(GX2Surface* srcSurface, uint32 srcMip, uint32 srcSlice, GX2Surface* dstSurface, uint32 dstMip, uint32 dstSlice)
{
	if (!srcSurface || !dstSurface)
		return;
	gx2cp_t copy;
	if (!gx2cp_plan(&copy, (const uint8_t*)srcSurface, srcMip, srcSlice, (const uint8_t*)dstSurface, dstMip, dstSlice))
	{
		cemuLog_logDebugOnce(LogType::Force, "GX2CopySurface: mismatching mip or pixel size or a mip past the surface's");
		return;
	}
	cemuLog_log(LogType::GX2, "GX2CopySurface: src 0x{:08x} mip {} slice {} -> dst 0x{:08x} mip {} slice {}, {}x{}",
		copy.src.addr, srcMip, srcSlice, copy.dst.addr, dstMip, dstSlice, copy.width, copy.height);

	if (copy.cpu)
	{
		LatteSurfaceCopyRect copyRect{};
		copyRect.x = 0;
		copyRect.y = 0;
		copyRect.width = copy.width;
		copyRect.height = copy.height;
		LatteAsyncCommand_queueTextureCopy(_GX2CopyParam(copy.src), _GX2CopyParam(copy.dst), copyRect);
		// cpu copies have to be finished by the time GX2CopySurface returns
		// since we delegate the copy to the Latte thread, we have to wait for it to finish here
		LatteAsyncCommands_waitUntilAllProcessed();
		return;
	}

	// copy via GPU commands
	// for simplicity and performance Cemu uses a HLE command to handle surface copies,
	// a more accurate implementation would setup actual drawcalls to copy the texture data
	uint32 words[GX2CP_WORDS];
	uint32 n = gx2cp_words(words, &copy);
	GX2::GX2ReserveCmdSpace(n);
	for (uint32 i = 0; i < n; i++)
		gx2WriteGather_submitU32AsBE(words[i]);
}

void gx2Surface_GX2CopySurface(GX2Surface* srcSurface, uint32 srcMip, uint32 srcSlice, GX2Surface* dstSurface, uint32 dstMip, uint32 dstSlice)
{
	GX2CopySurfaceInternal(srcSurface, srcMip, srcSlice, dstSurface, dstMip, dstSlice);
}

void gx2Export_GX2CopySurface(PPCInterpreter_t* hCPU)
{
	if (hCPU->gpr[3] == MPTR_NULL || hCPU->gpr[6] == MPTR_NULL)
	{
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	GX2Surface* srcSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	uint32 srcMip = hCPU->gpr[4];
	uint32 srcSlice = hCPU->gpr[5];
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[6]);
	uint32 dstMip = hCPU->gpr[7];
	uint32 dstSlice = hCPU->gpr[8];
	gx2Surface_GX2CopySurface(srcSurface, srcMip, srcSlice, dstSurface, dstMip, dstSlice);
	osLib_returnFromFunction(hCPU, 0);
}

typedef struct
{
	sint32 left;
	sint32 top;
	sint32 right;
	sint32 bottom;
}GX2Rect_t;

typedef struct  
{
	sint32 x;
	sint32 y;
}GX2Point_t;

void gx2Export_GX2CopySurfaceEx(PPCInterpreter_t* hCPU)
{
	cemuLog_logDebug(LogType::Force, "GX2CopySurfaceEx(0x{:08x},{},{},0x{:08x},{},{},{},0x{:08x},0x{:08x})", hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5], hCPU->gpr[6], hCPU->gpr[7], hCPU->gpr[8], hCPU->gpr[9], hCPU->gpr[10], memory_readU32(hCPU->gpr[1]+0x8));
	GX2Surface* srcSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	uint32 srcMip = hCPU->gpr[4];
	uint32 srcSlice = hCPU->gpr[5];
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[6]);
	uint32 dstMip = hCPU->gpr[7];
	uint32 dstSlice = hCPU->gpr[8];
	sint32 rectCount = hCPU->gpr[9];
	MPTR rectSrcArrayMPTR = hCPU->gpr[10];
	MPTR pointDstArrayMPTR = memory_readU32(hCPU->gpr[1]+0x8);

	if (hCPU->gpr[3] == MPTR_NULL || hCPU->gpr[6] == MPTR_NULL || rectSrcArrayMPTR == MPTR_NULL)
	{
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	const uint8* rectSrc = (const uint8*)memory_getPointerFromVirtualOffset(rectSrcArrayMPTR);

#ifdef CEMU_DEBUG_ASSERT
	if( rectCount != 1 )
		assert_dbg();
	if( srcMip != 0 )
		assert_dbg();
	if( srcSlice != 0 )
		assert_dbg();
	if( dstMip != 0 )
		assert_dbg();
	if( dstSlice != 0 )
		assert_dbg();
#endif

	for(sint32 i=0; i<rectCount; i++)
	{
		// the whole of the source: GX2CopySurfaceEx acts like GX2CopySurface()
		if (gx2cp_whole_rect(rectSrc + i * sizeof(GX2Rect_t), (const uint8*)srcSurface))
			gx2Surface_GX2CopySurface(srcSurface, srcMip, srcSlice, dstSurface, dstMip, dstSlice);
	}

	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2ResolveAAColorBuffer(PPCInterpreter_t* hCPU)
{
	debug_printf("GX2ResolveAAColorBuffer(0x%08x,0x%08x,%d,%d)\n", hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5], hCPU->gpr[6]);
	if (hCPU->gpr[3] == MPTR_NULL || hCPU->gpr[4] == MPTR_NULL)
	{
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	GX2ColorBuffer* srcColorBuffer = (GX2ColorBuffer*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[4]);
	uint32 dstMip = hCPU->gpr[5];
	uint32 dstSlice = hCPU->gpr[6];

#ifdef CEMU_DEBUG_ASSERT
	if( srcColorBuffer->viewMip != 0 || srcColorBuffer->viewFirstSlice != 0 )
		assert_dbg();
#endif

	// surfaces of one size and hardware format
	if (!gx2cp_resolve((const uint8*)srcColorBuffer, (const uint8*)dstSurface, dstMip))
	{
		debug_printf("GX2ResolveAAColorBuffer(): size or format mismatch\n");
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	GX2CopySurfaceInternal(&srcColorBuffer->surface, srcColorBuffer->viewMip, srcColorBuffer->viewFirstSlice, dstSurface, dstMip, dstSlice);
	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2ConvertDepthBufferToTextureSurface(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2ConvertDepthBufferToTextureSurface(0x{:x}, 0x{:x}, {}, {})", hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5], hCPU->gpr[6]);
	if (hCPU->gpr[3] == MPTR_NULL || hCPU->gpr[4] == MPTR_NULL)
	{
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	GX2DepthBuffer* depthBuffer = (GX2DepthBuffer*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[4]);
	uint32 dstMip = hCPU->gpr[5];
	uint32 dstSlice = hCPU->gpr[6];

	if (dstMip != 0 || dstSlice != 0)
		cemuLog_logDebugOnce(LogType::Force, "GX2ConvertDepthBufferToTextureSurface: mip {} slice {}", dstMip, dstSlice);

	// in-place re-tiling (0 slices) doesn't need any actual copy operation
	uint32 numSlices = gx2cp_depth_slices((const uint8*)depthBuffer, (const uint8*)dstSurface);
	for (uint32 subSliceIndex = 0; subSliceIndex < numSlices; subSliceIndex++)
	{
		// send copy command to GPU
		GX2CopySurfaceInternal(&depthBuffer->surface, depthBuffer->viewMip.value(), depthBuffer->viewFirstSlice.value() + subSliceIndex, dstSurface, dstMip, dstSlice + subSliceIndex);
	}

	osLib_returnFromFunction(hCPU, 0);
}

namespace GX2
{
	void GX2SurfaceCopyInit()
	{
		osLib_addFunction("gx2", "GX2CopySurface", gx2Export_GX2CopySurface);
		osLib_addFunction("gx2", "GX2CopySurfaceEx", gx2Export_GX2CopySurfaceEx);
		osLib_addFunction("gx2", "GX2ResolveAAColorBuffer", gx2Export_GX2ResolveAAColorBuffer);
		osLib_addFunction("gx2", "GX2ConvertDepthBufferToTextureSurface", gx2Export_GX2ConvertDepthBufferToTextureSurface);
	}
};
