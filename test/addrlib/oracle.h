// Flat calls into the old address library (oracle_wrap.cpp), and what its
// surface info came to, for addrlib_test.cpp
#pragma once

#include <cstdint>

struct surf_result
{
	uint32_t size, pitch, height, depth;
	uint64_t surfSize;
	uint32_t hwTileMode, baseAlign, pitchAlign, heightAlign, depthAlign, bpp, pixelPitch, pixelHeight, pixelBits, sliceSize,
		pitchTileMax, heightTileMax, sliceTileMax, tileType, tileIndex;
};

void oracle_surface_info(uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t dim, uint32_t tm, uint32_t aa,
						 uint32_t level, bool depth, bool scan, surf_result& r);
uint32_t oracle_mip_offset(uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t dim, uint32_t tm, uint32_t swizzle,
						   uint32_t aa, int32_t mip);
void oracle_mip_slice(uint32_t phys, uint32_t phys_mip, uint32_t format, uint32_t w, uint32_t h, uint32_t d, uint32_t dim,
					  uint32_t tm, uint32_t swizzle, uint32_t aa, int32_t mip, int32_t slice, uint32_t* off, uint32_t* size,
					  int32_t* sub);
uint32_t oracle_linear(uint32_t x, uint32_t y, uint32_t slice, uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
					   uint32_t slices);
uint32_t oracle_micro(uint32_t x, uint32_t y, uint32_t slice, uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t tm, bool depth);
uint32_t oracle_macro(uint32_t x, uint32_t y, uint32_t slice, uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
					  uint32_t samples, uint32_t tm, bool depth, uint32_t ps, uint32_t bs);
uint32_t oracle_pixel_index(uint32_t x, uint32_t y, uint32_t z, uint32_t bpp, uint32_t tm, uint32_t type);
uint32_t oracle_bank_swapped_width(uint32_t tm, uint32_t bpp, uint32_t samples, uint32_t pitch);

struct oracle_cached;
// the cached info's derived fields (count of them) then its 512 pixel indices
oracle_cached* oracle_setup_cached(uint32_t slice, uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t depth, uint32_t samples,
								   uint32_t tm, int is_depth, uint32_t ps, uint32_t bs, uint32_t* fields, unsigned count);
uint32_t oracle_cached_addr(uint32_t x, uint32_t y, oracle_cached* c);
uint32_t oracle_cached_tm04(uint32_t x, uint32_t y, oracle_cached* c);
