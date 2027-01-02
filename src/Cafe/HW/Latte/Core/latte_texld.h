#ifndef LATTE_TEXLD_H
#define LATTE_TEXLD_H

/* The texture loader's walk over a surface's mip level (C89): where a
 * texel (a block, for compressed formats) lies, and the raw copies of a
 * level between the tiled surface and a linear image, by the surface's tile
 * mode, for the decoders and readback (LatteTextureLoader.h is its C++
 * face). */

#include <stdint.h>
#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"

#ifdef __cplusplus
extern "C" {
#endif

/* LatteTextureLoaderCtx; in C++ its tile mode is a Latte::E_HWTILEMODE and
 * its dump flag a bool, laid out the same */
typedef struct texld
{
   uint32_t physAddress;
   uint32_t physMipAddress;
   int32_t width;
   int32_t height;
   int32_t pitch;          /* stored elements per row */
   uint32_t mipLevels;
   uint32_t sliceIndex;
   int32_t stepX;
   int32_t stepY;
   uint32_t pipeSwizzle;
   uint32_t bankSwizzle;
#ifdef __cplusplus
   Latte::E_HWTILEMODE tileMode;
#else
   uint32_t tileMode;
#endif
   uint32_t bpp;
   uint8_t *inputData;
   int32_t minOffsetOutdated;
   int32_t maxOffsetOutdated;
   uint32_t surfaceInfoHeight;
   uint32_t surfaceInfoDepth;
   uint32_t levelOffset;   /* relative to physMipAddress */
   int32_t decodedTexelCountX;
   int32_t decodedTexelCountY;
   addrlib_cached_t computeAddrInfo;
#ifdef __cplusplus
   bool dump;
#else
   unsigned char dump;
#endif
   uint8_t *dumpRGBA;
} texld_t;

/* the texel (block) at pixel x, y */
uint8_t *texld_get_input(texld_t *ld, int32_t x, int32_t y);
/* as a linear surface has it */
uint8_t *texld_get_input_linear(texld_t *ld, int32_t x, int32_t y);

/* the level's texels (blocks, where compressed) of texel_bytes (1, 2, 4, 8
 * or 16) between the surface and the image at data, rows of
 * decodedTexelCountX: to the image, or into the surface where encode */
void texld_copy(texld_t *ld, uint8_t *data, uint32_t texel_bytes,
      int compressed, int encode);

/* the A1B5G5R5 texels of a decoded image (rows of decodedTexelCountX) with
 * red and blue swapped (TEXLD_5551_SWAP_RB), or as R5G5B5A1 for OpenGL
 * (TEXLD_5551_OPENGL), in place */
#define TEXLD_5551_SWAP_RB 0
#define TEXLD_5551_OPENGL  1
void texld_convert_5551(texld_t *ld, uint8_t *data, int kind);

/* a readback image's rows (pitch bytes apart) of texel_bytes texels into a
 * linear surface: the rows as they lie in the surface's slice, or texel by
 * texel at the linear addresses; or into any surface texel by texel */
void texld_write_linear_rows(texld_t *ld, const uint8_t *in, uint32_t pitch,
      uint32_t texel_bytes);
void texld_write_linear_texels(texld_t *ld, const uint8_t *in,
      uint32_t pitch, uint32_t texel_bytes);
void texld_write_texels(texld_t *ld, const uint8_t *in, uint32_t pitch,
      uint32_t texel_bytes);

#ifdef __cplusplus
}
#endif

#endif
