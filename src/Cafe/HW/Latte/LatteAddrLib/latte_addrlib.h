#ifndef CEMU_LATTE_ADDRLIB_H
#define CEMU_LATTE_ADDRLIB_H

/* Latte's surface address library: the size and alignment of a surface's
 * mip levels and slices, and where a pixel of it lies in memory, for the
 * tile modes of the GPU (4 banks, 2 pipes). LatteAddrLib.h is its C++
 * face. MSVC C89. */

#include <stdint.h>

#ifdef __cplusplus
#include "Cafe/HW/Latte/ISA/LatteReg.h"
extern "C" {
#endif

/* the hardware tile modes (Latte::E_HWTILEMODE) */
enum
{
   ADDR_TM_LINEAR_GENERAL = 0,
   ADDR_TM_LINEAR_ALIGNED,
   ADDR_TM_1D_TILED_THIN1,
   ADDR_TM_1D_TILED_THICK,
   ADDR_TM_2D_TILED_THIN1,
   ADDR_TM_2D_TILED_THIN2,
   ADDR_TM_2D_TILED_THIN4,
   ADDR_TM_2D_TILED_THICK,
   ADDR_TM_2B_TILED_THIN1,
   ADDR_TM_2B_TILED_THIN2,
   ADDR_TM_2B_TILED_THIN4,
   ADDR_TM_2B_TILED_THICK,
   ADDR_TM_3D_TILED_THIN1,
   ADDR_TM_3D_TILED_THICK,
   ADDR_TM_3B_TILED_THIN1,
   ADDR_TM_3B_TILED_THICK,
   ADDR_TM_LINEAR_SPECIAL = 16 /* GX2's own */
};

/* A surface's mip level as GX2 lays it out. In C++ its tile mode is a
 * Latte::E_HWTILEMODE, laid out the same. */
typedef struct addrlib_surface
{
   uint32_t size;
   uint32_t pitch;
   uint32_t height;
   uint32_t depth;
   uint64_t surfSize;
#ifdef __cplusplus
   Latte::E_HWTILEMODE hwTileMode;
#else
   uint32_t hwTileMode;
#endif
   uint32_t baseAlign;
   uint32_t pitchAlign;
   uint32_t heightAlign;
   uint32_t depthAlign;
   uint32_t bpp;
   uint32_t pixelPitch;
   uint32_t pixelHeight;
   uint32_t pixelBits;
   uint32_t sliceSize;
   uint32_t pitchTileMax;
   uint32_t heightTileMax;
   uint32_t sliceTileMax;
   void *pTileInfo;
   uint32_t tileType;
   int32_t tileIndex;
} addrlib_surface_t;

/* What a macro-tiled surface's pixel addresses share, worked out once
 * (addrlib_setup_cached) for each of them */
typedef struct addrlib_cached
{
   uint32_t slice;
   uint32_t sample;
   uint32_t bpp;
   uint32_t pitch;
   uint32_t height;
   uint32_t depth;
   uint32_t numSamples;
#ifdef __cplusplus
   Latte::E_HWTILEMODE tileMode;
#else
   uint32_t tileMode;
#endif
   int isDepth;
   uint32_t pipeSwizzle;
   uint32_t bankSwizzle;
   uint32_t pixelOffsetMul;
   uint32_t bytesPerPixel;
   uint32_t microTileThickness;
   uint32_t microTileBits;
   uint32_t microTileBytes;
   uint32_t microTileType;
   uint32_t rotation;
   uint32_t macroTilePitch;
   uint32_t macroTileHeight;
   uint32_t macroTilePitchBits;
   uint32_t macroTileHeightBits;
   uint32_t macroTilesPerRow;
   uint32_t macroTileBytes;
   uint32_t bankSwapWidth;
   uint32_t sliceBytes;
   uint32_t sliceIn;
   uint32_t c0;
   uint16_t microTilePixelIndexTable[8 * 8 * 8];
} addrlib_cached_t;

/* the bank rotation between slices */
uint32_t addrlib_rotation(uint32_t tile_mode);
uint32_t addrlib_bank_swapped_width(uint32_t tile_mode, uint32_t bpp,
      uint32_t num_samples, uint32_t pitch);

/* GX2CalculateSurfaceInfo: format an E_GX2SURFFMT, dim an E_DIM, tile
 * mode an E_GX2TILEMODE, aa the log2 of the samples */
void addrlib_surface_info(uint32_t format, uint32_t width, uint32_t height,
      uint32_t depth, uint32_t dim, uint32_t gx2_tile_mode, uint32_t aa,
      uint32_t level, addrlib_surface_t *out, int for_depth, int for_scan);
/* where mip level mip_index starts, from the first mip's start */
uint32_t addrlib_mip_offset(uint32_t format, uint32_t width, uint32_t height,
      uint32_t depth, uint32_t dim, uint32_t tile_mode, uint32_t swizzle,
      uint32_t aa, int32_t mip_index);
/* A slice's address and size in a mip level; for a thick tile mode the
 * whole tile of 4 slices, the slice's index in it in *sub_slice */
void addrlib_mip_slice_addr(uint32_t phys_addr, uint32_t phys_mip_addr,
      uint32_t format, uint32_t width, uint32_t height, uint32_t depth,
      uint32_t dim, uint32_t tile_mode, uint32_t swizzle, uint32_t aa,
      int32_t mip_index, int32_t slice_index, uint32_t *slice_offset,
      uint32_t *slice_size, int32_t *sub_slice);

/* a pixel's byte offset */
uint32_t addrlib_addr_linear(uint32_t x, uint32_t y, uint32_t slice,
      uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
      uint32_t num_slices);
uint32_t addrlib_addr_micro(uint32_t x, uint32_t y, uint32_t slice,
      uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t tile_mode,
      int is_depth);
uint32_t addrlib_addr_macro(uint32_t x, uint32_t y, uint32_t slice,
      uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
      uint32_t num_samples, uint32_t tile_mode, int is_depth,
      uint32_t pipe_swizzle, uint32_t bank_swizzle);
uint32_t addrlib_pixel_index(uint32_t x, uint32_t y, uint32_t z, uint32_t bpp,
      uint32_t tile_mode, uint32_t micro_tile_type);

void addrlib_setup_cached(addrlib_cached_t *info, uint32_t slice,
      uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
      uint32_t depth, uint32_t num_samples, uint32_t tile_mode, int is_depth,
      uint32_t pipe_swizzle, uint32_t bank_swizzle);
/* the cached layout for the addresses of whole micro tiles only (x and y
 * multiples of 8), one sample and a depth of 1: without the pixel index
 * table, but for the tiles' first pixels */
void addrlib_setup_cached_tiles(addrlib_cached_t *info, uint32_t slice,
      uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t tile_mode,
      uint32_t pipe_swizzle, uint32_t bank_swizzle);
uint32_t addrlib_addr_macro_cached(uint32_t x, uint32_t y,
      const addrlib_cached_t *info);
/* the same for tile mode 4 (2D thin1) and one sample */
uint32_t addrlib_addr_macro_cached_tm04(uint32_t x, uint32_t y,
      const addrlib_cached_t *info);

#ifdef __cplusplus
}
#endif

#endif
