// The old GX2 surface computations (oracle_surface.inc, from GX2_Surface.cpp)
// in namespace oracle over the core's precompiled header, the log stood in
// for, and flat calls into them for gx2_surface_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/OS/libs/gx2/GX2.h"
#include "Cafe/OS/libs/gx2/GX2_Surface.h"
#include "Cafe/OS/libs/gx2/GX2_Resource.h"
#include "oracle.h"

namespace oracle
{
	template<typename... T>
	inline void cemuLog_log(T&&...) {}
#undef cemuLog_logDebug
	template<typename... T>
	inline void cemuLog_logDebug(T&&...) {}
	namespace GX2
	{
		// as GX2_Surface.h declares it
		void GX2CalculateSurfaceInfo(GX2Surface* surfacePtr, uint32 level, LatteAddrLib::AddrSurfaceInfo_OUT* pSurfOut);
	}
#include "oracle_surface.inc"
}

void oracle_calc_size(uint8_t* surface)
{
	oracle::GX2::GX2CalcSurfaceSizeAndAlignment((GX2Surface*)surface);
}

uint32_t oracle_mip_pitch(uint8_t* surface, uint32_t level)
{
	return oracle::GX2::GX2GetSurfaceMipPitch((GX2Surface*)surface, level);
}

uint32_t oracle_mip_slice_size(uint8_t* surface, uint32_t level)
{
	return oracle::GX2::GX2GetSurfaceMipSliceSize((GX2Surface*)surface, level);
}

uint32_t oracle_swizzle_offset(uint8_t* surface, uint32_t level)
{
	return oracle::GX2::GX2GetSurfaceSwizzleOffset((GX2Surface*)surface, level);
}

uint32_t oracle_swizzle(uint8_t* surface)
{
	return oracle::GX2::GX2GetSurfaceSwizzle((GX2Surface*)surface);
}

void oracle_set_swizzle(uint8_t* surface, uint32_t swizzle)
{
	oracle::GX2::GX2SetSurfaceSwizzle((GX2Surface*)surface, swizzle);
}

uint32_t oracle_format_bits(uint32_t format)
{
	return oracle::GX2::GX2GetSurfaceFormatBits((Latte::E_GX2SURFFMT)format);
}

uint32_t oracle_is_compressed(uint32_t format)
{
	return oracle::GX2::GX2SurfaceIsCompressed((Latte::E_GX2SURFFMT)format);
}

uint32_t oracle_export_format(uint32_t format)
{
	return oracle::GX2::GetSurfaceColorBufferExportFormat((Latte::E_GX2SURFFMT)format);
}
