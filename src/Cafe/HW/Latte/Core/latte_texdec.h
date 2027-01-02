#ifndef LATTE_TEXDEC_H
#define LATTE_TEXDEC_H

/* The texture decoders that convert their texels (C89): a level of a Latte
 * surface into the layout a renderer takes, texel by texel or 4x4 block by
 * block, over the loader's walk (latte_texld.h), and the BC block decoders
 * they are made of. LatteTextureLoader.h's decoders hand through. */

#include <stdint.h>
#include "latte_texld.h"

#ifdef __cplusplus
extern "C" {
#endif

enum
{
   TEXDEC_ZERO32,            /* R24_X8, X24_G8_UINT, NullData32 */
   TEXDEC_ZERO64,            /* NullData64, the 10_10_10_2 to RGBA16 ones */
   TEXDEC_R4G4_TO_RGBA4,
   TEXDEC_R4G4_TO_ABGR4,
   TEXDEC_R4G4_TO_RGBA8,
   TEXDEC_R4G4_TO_RG8,
   TEXDEC_R4G4B4A4,
   TEXDEC_R4G4B4A4_TO_RGBA8,
   TEXDEC_R5G6B5_SWAP_RB,
   TEXDEC_R5G6B5_TO_RGBA8,
   TEXDEC_R5G5B5A1_SWAP_RB_TO_RGBA8,
   TEXDEC_A1B5G5R5_VULKAN,
   TEXDEC_A1B5G5R5_VULKAN_TO_RGBA8,
   TEXDEC_BC1_FLOAT,         /* to RGBA32F */
   TEXDEC_BC2_FLOAT,
   TEXDEC_BC3_FLOAT,
   TEXDEC_BC4_FLOAT,         /* to RG32F, green 0 */
   TEXDEC_BC5_FLOAT,
   TEXDEC_BC5_SNORM_FLOAT,
   TEXDEC_BC1_RGBA8,
   TEXDEC_BC2_RGBA8,
   TEXDEC_BC3_RGBA8,
   TEXDEC_BC1_RGB5A1,
   TEXDEC_BC4_R8,
   TEXDEC_BC5_RG8,
   TEXDEC_COUNT
};

/* the level into out: width x height texels (pixels, for the BC ones) */
void texdec_decode(int kind, texld_t *ld, uint8_t *out);

/* a BC block's 16 pixels, row by row */
void texdec_bc1_float(const uint8_t *in, float *rgba);
void texdec_bc2_float(const uint8_t *in, float *rgba);
void texdec_bc3_float(const uint8_t *in, float *rgba);
void texdec_bc4_float(const uint8_t *in, float *r);
void texdec_bc5_float(const uint8_t *in, float *rg);
void texdec_bc5_snorm_float(const uint8_t *in, float *rg);
void texdec_bc1_rgba8(const uint8_t *in, uint32_t *rgba);
void texdec_bc2_rgba8(const uint8_t *in, uint32_t *rgba);
void texdec_bc3_rgba8(const uint8_t *in, uint32_t *rgba);
void texdec_bc4_r8(const uint8_t *in, uint8_t *r);
void texdec_bc5_rg8(const uint8_t *in, uint8_t *rg);
/* an RGBA8 pixel as R5G5B5A1 (R in the top bits), rounded */
uint16_t texdec_pack5551(uint32_t rgba);

#ifdef __cplusplus
}
#endif

#endif
