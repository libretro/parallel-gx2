#ifndef GX2_TEX_H
#define GX2_TEX_H

/* A GX2Texture's resource registers and a GX2Sampler's words (C89). The
 * texture (0x9C bytes) and sampler (12) are the guest's, big-endian words as
 * GX2_Texture.h lays them out. Fields are set as the registers' setters set
 * them: a value too wide for its field reaches the bits above it. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2T_SIZE          0x9C
#define GX2SMP_SIZE        12
#define GX2T_UNITS         18 /* texture units and samplers a stage has */

/* GX2InitTextureRegs */
void gx2t_init_regs(uint8_t *texture);
/* the image and mip addresses a texture's resource takes, swizzled */
void gx2t_addresses(const uint8_t *texture, uint32_t *image, uint32_t *mip);

void gx2smp_init(uint8_t *sampler, uint32_t clamp, uint32_t filter);
/* aniso a ratio, 0 for none; a filter not point or bilinear is point */
void gx2smp_xy_filter(uint8_t *sampler, uint32_t mag, uint32_t min,
      uint32_t aniso);
void gx2smp_zm_filter(uint8_t *sampler, uint32_t z, uint32_t mip);
/* in 1/64ths, held to the fields: a lod not a number is the bound nearest
 * none (0 for the least and bias, 16 for the most) */
void gx2smp_lod(uint8_t *sampler, float min_lod, float max_lod, float bias);
void gx2smp_clamping(uint8_t *sampler, uint32_t x, uint32_t y, uint32_t z);
void gx2smp_border(uint8_t *sampler, uint32_t type);
void gx2smp_depth_compare(uint8_t *sampler, uint32_t func);

RETRO_END_DECLS

#endif
