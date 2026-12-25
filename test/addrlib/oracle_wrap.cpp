// The old address library (oracle_addrlib.h, oracle_addrlib.cpp,
// oracle_coord.cpp) in namespace oracle over the core's own LatteReg.h, and
// flat calls into it for addrlib_test.cpp.
#include "Common/precompiled.h"
#include "Cafe/HW/Latte/ISA/LatteReg.h"

#include "oracle.h"

namespace oracle
{
#include "oracle_addrlib.h"
#include "oracle_addrlib.cpp"
#include "oracle_coord.cpp"
} // namespace oracle

using namespace oracle::LatteAddrLib;

static void copy_out(const AddrSurfaceInfo_OUT& o, surf_result& r)
{
	r = {o.size, o.pitch, o.height, o.depth, o.surfSize, (uint32)o.hwTileMode, o.baseAlign, o.pitchAlign, o.heightAlign,
		 o.depthAlign, o.bpp, o.pixelPitch, o.pixelHeight, o.pixelBits, o.sliceSize, o.pitchTileMax, o.heightTileMax,
		 o.sliceTileMax, o.tileType, (uint32)o.tileIndex};
}

void oracle_surface_info(uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t dim, uint32_t tm, uint32_t aa,
						 uint32_t level, bool depth, bool scan, surf_result& r)
{
	AddrSurfaceInfo_OUT o;
	GX2CalculateSurfaceInfo((Latte::E_GX2SURFFMT)format, w, h, d, (Latte::E_DIM)dim, (Latte::E_GX2TILEMODE)tm, aa, level, &o,
							depth, scan);
	copy_out(o, r);
}

uint32_t oracle_mip_offset(uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t dim, uint32_t tm, uint32_t swizzle,
						   uint32_t aa, int32_t mip)
{
	return CalculateMipOffset((Latte::E_GX2SURFFMT)format, w, h, d, (Latte::E_DIM)dim, (Latte::E_HWTILEMODE)tm, swizzle, aa, mip);
}

void oracle_mip_slice(uint32_t phys, uint32_t phys_mip, uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t dim,
					  uint32_t tm, uint32_t swizzle, uint32_t aa, int32_t mip, int32_t slice, uint32_t* off, uint32_t* size,
					  int32_t* sub)
{
	CalculateMipAndSliceAddr(phys, phys_mip, (Latte::E_GX2SURFFMT)format, w, h, d, (Latte::E_DIM)dim, (Latte::E_HWTILEMODE)tm,
							 swizzle, aa, mip, slice, off, size, sub);
}

uint32_t oracle_linear(uint32_t x, uint32_t y, uint32_t slice, uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
					   uint32_t slices)
{
	return ComputeSurfaceAddrFromCoordLinear(x, y, slice, sample, bpp, pitch, height, slices);
}

uint32_t oracle_micro(uint32_t x, uint32_t y, uint32_t slice, uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t tm, bool depth)
{
	return ComputeSurfaceAddrFromCoordMicroTiled(x, y, slice, bpp, pitch, height, (Latte::E_HWTILEMODE)tm, depth);
}

uint32_t oracle_macro(uint32_t x, uint32_t y, uint32_t slice, uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
					  uint32_t samples, uint32_t tm, bool depth, uint32_t ps, uint32_t bs)
{
	return ComputeSurfaceAddrFromCoordMacroTiled(x, y, slice, sample, bpp, pitch, height, samples, (Latte::E_HWTILEMODE)tm, depth,
												 ps, bs);
}

uint32_t oracle_pixel_index(uint32_t x, uint32_t y, uint32_t z, uint32_t bpp, uint32_t tm, uint32_t type)
{
	return _ComputePixelIndexWithinMicroTile(x, y, z, bpp, (Latte::E_HWTILEMODE)tm, type);
}

uint32_t oracle_bank_swapped_width(uint32_t tm, uint32_t bpp, uint32_t samples, uint32_t pitch)
{
	return ComputeSurfaceBankSwappedWidth((Latte::E_HWTILEMODE)tm, bpp, samples, pitch);
}

struct oracle_cached
{
	CachedSurfaceAddrInfo info;
};

oracle_cached* oracle_setup_cached(uint32_t slice, uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t depth, uint32_t samples,
								   uint32_t tm, int is_depth, uint32_t ps, uint32_t bs, uint32_t* fields, unsigned count)
{
	static oracle_cached c;
	memset(&c, 0, sizeof(c));
	SetupCachedSurfaceAddrInfo(&c.info, slice, 0, bpp, pitch, height, depth, samples, (Latte::E_HWTILEMODE)tm, is_depth, ps, bs);
	const CachedSurfaceAddrInfo& i = c.info;
	const uint32_t f[] = {i.pixelOffsetMul, i.bytesPerPixel, i.microTileThickness, i.microTileBits, i.microTileBytes,
						  i.microTileType, i.rotation, i.macroTilePitch, i.macroTileHeight, i.macroTilePitchBits,
						  i.macroTileHeightBits, i.macroTilesPerRow, i.macroTileBytes, i.bankSwapWidth, i.sliceBytes,
						  i.sliceIn, i.c0};
	for (unsigned k = 0; k < count && k < sizeof(f) / sizeof(f[0]); k++)
		fields[k] = f[k];
	for (unsigned k = 0; k < 512; k++)
		fields[count + k] = i.microTilePixelIndexTable[k];
	return &c;
}

uint32_t oracle_cached_addr(uint32_t x, uint32_t y, oracle_cached* c)
{
	return ComputeSurfaceAddrFromCoordMacroTiledCached(x, y, &c->info);
}

uint32_t oracle_cached_tm04(uint32_t x, uint32_t y, oracle_cached* c)
{
	return ComputeSurfaceAddrFromCoordMacroTiledCached_tm04_sample1(x, y, &c->info);
}
