#pragma once
#include "Cafe/HW/Latte/ISA/LatteReg.h"
#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"

// The surface address library is C (latte_addrlib.c); this is its C++ face.
namespace LatteAddrLib
{
	typedef addrlib_surface_t AddrSurfaceInfo_OUT;
	typedef addrlib_cached_t CachedSurfaceAddrInfo;

	static_assert(sizeof(Latte::E_HWTILEMODE) == sizeof(uint32), "the C keeps the tile mode in a uint32");

	inline bool IsHWTileMode(Latte::E_GX2TILEMODE tileMode)
	{
		return (uint32)tileMode < 16;
	}

	inline bool IsValidHWTileMode(Latte::E_HWTILEMODE tileMode)
	{
		return (uint32)tileMode < 16;
	}

	inline bool TM_IsThickAndMacroTiled(Latte::E_HWTILEMODE tileMode)
	{
		return
			tileMode == Latte::E_HWTILEMODE::TM_2D_TILED_THICK ||
			tileMode == Latte::E_HWTILEMODE::TM_2B_TILED_THICK ||
			tileMode == Latte::E_HWTILEMODE::TM_3D_TILED_THICK ||
			tileMode == Latte::E_HWTILEMODE::TM_3B_TILED_THICK;
	}

	inline uint32 ComputeSurfaceRotationFromTileMode(Latte::E_HWTILEMODE tileMode)
	{
		return addrlib_rotation((uint32)tileMode);
	}

	inline uint32 ComputeSurfaceBankSwappedWidth(Latte::E_HWTILEMODE tileMode, uint32 bpp, uint32 numSamples, uint32 pitch)
	{
		return addrlib_bank_swapped_width((uint32)tileMode, bpp, numSamples, pitch);
	}

	inline void GX2CalculateSurfaceInfo(Latte::E_GX2SURFFMT surfaceFormat, uint32 surfaceWidth, uint32 surfaceHeight, uint32 surfaceDepth, Latte::E_DIM surfaceDim, Latte::E_GX2TILEMODE surfaceTileMode, uint32 surfaceAA, uint32 level, AddrSurfaceInfo_OUT* pSurfOut, bool optimizeForDepthBuffer = false, bool optimizeForScanBuffer = false)
	{
		addrlib_surface_info((uint32)surfaceFormat, surfaceWidth, surfaceHeight, surfaceDepth, (uint32)surfaceDim, (uint32)surfaceTileMode, surfaceAA, level, pSurfOut, optimizeForDepthBuffer, optimizeForScanBuffer);
	}

	inline uint32 CalculateMipOffset(Latte::E_GX2SURFFMT format, uint32 width, uint32 height, uint32 depth, Latte::E_DIM dim, Latte::E_HWTILEMODE tileMode, uint32 swizzle, uint32 surfaceAA, sint32 mipIndex)
	{
		return addrlib_mip_offset((uint32)format, width, height, depth, (uint32)dim, (uint32)tileMode, swizzle, surfaceAA, mipIndex);
	}

	// a slice's aligned address and size in a mip level; for a thick tile
	// mode the whole tile of 4 slices, the slice's index in it in subSliceIndex
	inline void CalculateMipAndSliceAddr(uint32 physAddr, uint32 physMipAddr, Latte::E_GX2SURFFMT format, uint32 width, uint32 height, uint32 depth, Latte::E_DIM dim, Latte::E_HWTILEMODE tileMode, uint32 swizzle, uint32 surfaceAA, sint32 mipIndex, sint32 sliceIndex, uint32* outputSliceOffset, uint32* outputSliceSize, sint32* subSliceIndex)
	{
		addrlib_mip_slice_addr(physAddr, physMipAddr, (uint32)format, width, height, depth, (uint32)dim, (uint32)tileMode, swizzle, surfaceAA, mipIndex, sliceIndex, outputSliceOffset, outputSliceSize, subSliceIndex);
	}

	/* Pixel access */

	inline uint32 ComputeSurfaceAddrFromCoordLinear(uint32 x, uint32 y, uint32 slice, uint32 sample, uint32 bpp, uint32 pitch, uint32 height, uint32 numSlices)
	{
		return addrlib_addr_linear(x, y, slice, sample, bpp, pitch, height, numSlices);
	}

	inline uint32 ComputeSurfaceAddrFromCoordMicroTiled(uint32 x, uint32 y, uint32 slice, uint32 bpp, uint32 pitch, uint32 height, Latte::E_HWTILEMODE tileMode, bool isDepth)
	{
		return addrlib_addr_micro(x, y, slice, bpp, pitch, height, (uint32)tileMode, isDepth);
	}

	inline uint32 ComputeSurfaceAddrFromCoordMacroTiled(uint32 x, uint32 y, uint32 slice, uint32 sample, uint32 bpp, uint32 pitch, uint32 height, uint32 numSamples, Latte::E_HWTILEMODE tileMode, bool isDepth, uint32 pipeSwizzle, uint32 bankSwizzle)
	{
		return addrlib_addr_macro(x, y, slice, sample, bpp, pitch, height, numSamples, (uint32)tileMode, isDepth, pipeSwizzle, bankSwizzle);
	}

	inline uint32 _ComputePixelIndexWithinMicroTile(uint32 x, uint32 y, uint32 z, uint32 bpp, Latte::E_HWTILEMODE tileMode, uint32 microTileType)
	{
		return addrlib_pixel_index(x, y, z, bpp, (uint32)tileMode, microTileType);
	}

	// addr lib (optimized access)
	inline void SetupCachedSurfaceAddrInfo(CachedSurfaceAddrInfo* info, uint32 slice, uint32 sample, uint32 bpp, uint32 pitch, uint32 height, uint32 depth, uint32 numSamples, Latte::E_HWTILEMODE tileMode, int isDepth, uint32 pipeSwizzle, uint32 bankSwizzle)
	{
		addrlib_setup_cached(info, slice, sample, bpp, pitch, height, depth, numSamples, (uint32)tileMode, isDepth, pipeSwizzle, bankSwizzle);
	}

	inline uint32 ComputeSurfaceAddrFromCoordMacroTiledCached(uint32 x, uint32 y, CachedSurfaceAddrInfo* info)
	{
		return addrlib_addr_macro_cached(x, y, info);
	}

	inline uint32 ComputeSurfaceAddrFromCoordMacroTiledCached_tm04_sample1(uint32 x, uint32 y, CachedSurfaceAddrInfo* info)
	{
		return addrlib_addr_macro_cached_tm04(x, y, info);
	}
};
