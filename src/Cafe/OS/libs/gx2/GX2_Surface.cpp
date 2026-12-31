#include "Cafe/OS/common/OSCommon.h"
#include "GX2.h"
#include "GX2_Surface.h"
#include "GX2_Resource.h"
#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteDraw.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "Cafe/OS/libs/gx2/gx2_surf.h"

namespace GX2
{

	// the surface's computations in C (gx2_surf.c), on the guest's struct
	static_assert(sizeof(GX2Surface) == GX2S_SIZE, "the surface's layout");
	static_assert(offsetof(GX2Surface, mipOffset) == 0x40 && sizeof(GX2Surface::mipOffset) / 4 == GX2S_MIP_OFFSETS, "the surface's layout");

	uint32 GX2GetSurfaceMipPitch(GX2Surface* surface, uint32 level)
	{
		if (!surface)
			return 0;
		return gx2s_mip_pitch((const uint8_t*)surface, level);
	}

	uint32 GX2GetSurfaceFormatBits(Latte::E_GX2SURFFMT surfaceFormat)
	{
		return gx2s_format_bits((uint32)surfaceFormat);
	}

	uint32 GX2GetSurfaceMipSliceSize(GX2Surface* surface, uint32 level)
	{
		if (!surface)
			return 0;
		return gx2s_mip_slice_size((const uint8_t*)surface, level);
	}

	uint32 GX2GetSurfaceSwizzleOffset(GX2Surface* surface, uint32 level)
	{
		if (!surface)
			return 0;
		return gx2s_swizzle_offset((const uint8_t*)surface, level);
	}

	uint32 GX2GetSurfaceSwizzle(GX2Surface* surface)
	{
		if (!surface)
			return 0;
		return gx2s_swizzle((const uint8_t*)surface);
	}

	uint32 GX2SurfaceIsCompressed(Latte::E_GX2SURFFMT surfaceFormat)
	{
		return gx2s_is_compressed((uint32)surfaceFormat) ? GX2_TRUE : GX2_FALSE;
	}

	void GX2CalcDepthBufferHiZInfo(GX2DepthBuffer* depthBuffer, uint32be* sizeOut, uint32be* alignOut)
	{
		// todo: implement
		if (sizeOut)
			*sizeOut = 0x1000;
		if (alignOut)
			*alignOut = 0x100;
	}

	void GX2CalcColorBufferAuxInfo(GX2ColorBuffer* colorBuffer, uint32be* sizeOut, uint32be* alignOut)
	{
		// todo: implement
		if (sizeOut)
			*sizeOut = 0x1000;
		if (alignOut)
			*alignOut = 0x100;
	}

	void GX2CalculateSurfaceInfo(GX2Surface* surfacePtr, uint32 level, LatteAddrLib::AddrSurfaceInfo_OUT* pSurfOut)
	{
		bool optimizeForDepthBuffer = (surfacePtr->resFlag & GX2_RESFLAG_USAGE_DEPTH_BUFFER) != 0;
		bool optimizeForScanBuffer = (surfacePtr->resFlag & GX2_RESFLAG_USAGE_SCAN_BUFFER) != 0;
		LatteAddrLib::GX2CalculateSurfaceInfo(surfacePtr->format, surfacePtr->width, surfacePtr->height, surfacePtr->depth, surfacePtr->dim, surfacePtr->tileMode, surfacePtr->aa, level, pSurfOut, optimizeForDepthBuffer, optimizeForScanBuffer);
	}

	void GX2CalcSurfaceSizeAndAlignment(GX2Surface* surface)
	{
		if (!surface)
			return;
		if (gx2s_calc_size((uint8_t*)surface))
			cemuLog_log(LogType::Force, "GX2CalcSurfaceSizeAndAlignment(): Uninitialized surface encountered");
	}

	Latte::E_ENDIAN_SWAP GetSurfaceFormatSwapMode(Latte::E_GX2SURFFMT fmt)
	{
		// swap mode is 0 for all formats
		return Latte::E_ENDIAN_SWAP::SWAP_NONE;
	}

	uint32 GetSurfaceColorBufferExportFormat(Latte::E_GX2SURFFMT fmt)
	{
		return gx2s_export_format((uint32)fmt);
	}

	uint32 GX2CheckSurfaceUseVsFormat(uint32 resFlags, uint32 surfaceFormat)
	{
		cemuLog_logDebug(LogType::Force, "GX2CheckSurfaceUseVsFormat - stub");
		return 1;
	}

	void GX2SetSurfaceSwizzle(GX2Surface* surface, uint32 newSwizzle)
	{
		if (!surface)
			return;
		gx2s_set_swizzle((uint8_t*)surface, newSwizzle);
	}

	void GX2SurfaceInit()
	{
		cafeExportRegister("gx2", GX2GetSurfaceMipPitch, LogType::GX2);
		cafeExportRegister("gx2", GX2GetSurfaceFormatBits, LogType::GX2);
		cafeExportRegister("gx2", GX2GetSurfaceMipSliceSize, LogType::GX2);
		cafeExportRegister("gx2", GX2GetSurfaceSwizzleOffset, LogType::GX2);
		cafeExportRegister("gx2", GX2GetSurfaceSwizzle, LogType::GX2);
		cafeExportRegister("gx2", GX2SurfaceIsCompressed, LogType::GX2);
		cafeExportRegister("gx2", GX2CalcDepthBufferHiZInfo, LogType::GX2);
		cafeExportRegister("gx2", GX2CalcColorBufferAuxInfo, LogType::GX2);
		cafeExportRegister("gx2", GX2CalcSurfaceSizeAndAlignment, LogType::GX2);
		cafeExportRegister("gx2", GX2CheckSurfaceUseVsFormat, LogType::GX2);
		cafeExportRegister("gx2", GX2SetSurfaceSwizzle, LogType::GX2);
	}
};